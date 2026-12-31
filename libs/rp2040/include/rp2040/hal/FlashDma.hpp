#ifndef CONSULATE_RP2040_HAL_FLASHDMA_HPP
#define CONSULATE_RP2040_HAL_FLASHDMA_HPP

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <type_traits>

#include "rp2040/AtomicOps.hpp"
#include "rp2040/hal/Dma.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/hal/Nvic.hpp"
#include "rp2040/regs/svd/Ssi.hpp"
#include "rp2040/regs/svd/XipCtrl.hpp"

// Two ways to copy a block of flash to RAM with the DMA, past the cache, so that the code in it stays:
//
//   auto stream = hal::FlashStream<0>{};            // in the background, in the gaps that the running code leaves
//   if (stream.start(offset, block)) {
//     while (stream.busy()) { ... other work ... }
//   }
//
//   auto dma = hal::DmaChannel<0>{};                // as fast as the flash goes, and nothing else runs meanwhile
//   auto read = hal::read_flash_bulk(dma, offset, block);
//
// Offsets count from the start of flash, like hal::Flash's; flash_offset_of() gives the one of a constant.

namespace rp2040::hal {

// Where something in flash is, as an offset. Worked out when it runs: a difference that the linker works out would be
// wrong for an image that is moved to another slot when it is installed (scripts/rpimg refuses to build one).
[[nodiscard]] inline std::uint32_t flash_offset_of(const void* address) noexcept {
  auto value = reinterpret_cast<std::uintptr_t>(address);
  asm volatile("" : "+r"(value));
  return static_cast<std::uint32_t>(value - kFlashXipBase);
}

enum class FlashReadError : std::uint8_t {
  UnalignedOffset,  // not at a whole word
  Empty,
  TooLong,  // for one bulk read
  OutOfBounds,
  Busy,     // the chip's one stream is in use, or the DMA channel is
  Overrun,  // other DMA channels kept this one waiting for too long; the block is not complete
};

namespace flash_detail {

// What both take: whole words inside flash, at least one and at most `max_words`.
[[nodiscard]] constexpr std::optional<FlashReadError> check_read(std::uint32_t offset, std::size_t words,
                                                                 std::size_t max_words) noexcept {
  if ((offset & 3u) != 0u) {
    return FlashReadError::UnalignedOffset;
  }
  if (words == 0u) {
    return FlashReadError::Empty;
  }
  if (offset > kFlashSizeBytes || words > (kFlashSizeBytes - offset) / 4u) {
    return FlashReadError::OutOfBounds;
  }
  if (words > max_words) {
    return FlashReadError::TooLong;
  }
  return std::nullopt;
}

// Whether any DMA channel still waits for words of the stream. The stream's own counter is no answer: it is 0 while the
// last words are on their way through the FIFO.
template <typename AtomicOps>
[[nodiscard]] bool stream_running(const regs::svd::Dma<AtomicOps>& dma) noexcept {
  using Ctrl = typename regs::svd::Dma<AtomicOps>::Ch0CtrlTrig;
  for (auto channel = 0u; channel < kDmaChannelCount; ++channel) {
    const auto& ctrl = *(&dma.ch0_ctrl_trig + channel * 16u);  // a channel has 16 registers
    if (ctrl.template read<typename Ctrl::Busy>() &&
        ctrl.template read<typename Ctrl::TreqSel>() == DmaDreq::XipStream) {
      return true;
    }
  }
  return false;
}

}  // namespace flash_detail

// Reads flash in the background through the XIP streaming hardware, which only uses the bus to the flash when no code
// needs it. The chip has one stream, so only one FlashStream can run at a time, whatever its channel. Stop it before
// anything turns the flash off (hal::Flash). The destructor stops it.
template <unsigned Channel, typename AtomicOps = rp2040::HwAtomicOps>
class FlashStream {
 public:
  using XipRegs = regs::svd::XipCtrl<AtomicOps>;
  using Dma = DmaChannel<Channel, AtomicOps>;

  // The stream's FIFO on the fast bus. In XIP_CTRL, where it is too, the DMA would wait behind the code's own reads.
  static constexpr std::uintptr_t kFifo = 0x50400000u;

  FlashStream() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(regs::svd::xipctrl()), dma_regs_(regs::svd::dma()) {}
  FlashStream(XipRegs& regs, typename Dma::Regs& dma) noexcept : regs_(regs), dma_regs_(dma), dma_(dma) {}

  FlashStream(const FlashStream&) = delete;
  FlashStream& operator=(const FlashStream&) = delete;
  ~FlashStream() { stop(); }

  // Fills `block` from `offset`. It must stay alive and untouched until busy() is false. If this one is still running,
  // it is stopped first, unless what it is asked for is refused. Busy if another one runs.
  // Not from an interrupt handler or the other core while another start() may be under way.
  [[nodiscard]] std::expected<void, FlashReadError> start(std::uint32_t offset,
                                                          std::span<std::uint32_t> block) noexcept {
    if (const auto wrong = flash_detail::check_read(offset, block.size(), kFlashSizeBytes / 4u); wrong.has_value()) {
      return std::unexpected(*wrong);
    }
    stop();
    if (flash_detail::stream_running(dma_regs_)) {
      return std::unexpected(FlashReadError::Busy);
    }
    regs_.stream_ctr.write_raw(0u);  // what an earlier program left
    empty_fifo();
    dma_.clear_dreq_counter();
    auto config = Dma::default_config();
    config.incr_read = false;
    config.dreq = DmaDreq::XipStream;
    dma_.start_transfer(kFifo, reinterpret_cast<std::uintptr_t>(block.data()), static_cast<std::uint32_t>(block.size()),
                        config);
    regs_.stream_addr.write_raw(static_cast<std::uint32_t>(kFlashXipBase) + offset);
    regs_.stream_ctr.write_raw(static_cast<std::uint32_t>(block.size()));
    return {};
  }

  [[nodiscard]] bool busy() const noexcept { return dma_.is_busy(); }

  // Ends it early; the rest of the block keeps what it had. Nothing if its DMA channel is not busy, as the stream may
  // be another's. Nothing else may use that channel while this object is there.
  void stop() noexcept {
    if (!dma_.is_busy()) {
      return;
    }
    regs_.stream_ctr.write_raw(0u);
    dma_.abort();
    empty_fifo();
  }

 private:
  // Only while no channel takes words out.
  void empty_fifo() noexcept {
    while (!regs_.stat.template read<typename XipRegs::Stat::FifoEmpty>()) {
      static_cast<void>(regs_.stream_fifo.read());
    }
  }

  XipRegs& regs_;
  typename Dma::Regs& dma_regs_;
  Dma dma_;
};

inline constexpr std::size_t kFlashBulkMaxWords = 65536u;  // the SSI counts to that

#if defined(__arm__) || defined(__thumb__)

namespace flash_detail {

// In RAM, like the functions in Flash.hpp: from the first write to the SSI until the last one nothing can be read from
// flash as code is. Plain addresses, as the register classes' functions could be in flash. False if words were lost.
[[nodiscard, gnu::noinline, gnu::section(".time_critical.flash_dma.read_bulk")]] inline bool read_bulk_in_sram(
    std::uint32_t offset, std::uint32_t* block, std::uint32_t words, unsigned channel) noexcept {
  using DmaCtrl = regs::svd::Dma<rp2040::HwAtomicOps>::Ch0CtrlTrig;
  using Ssi = regs::svd::Ssi<rp2040::HwAtomicOps>;
  const auto reg = [] [[gnu::always_inline]] (std::uintptr_t address)->volatile std::uint32_t& {
    return *reinterpret_cast<volatile std::uint32_t*>(address);
  };
  constexpr auto kCtrlr1 = regs::svd::kSsiBase + 0x04u;
  constexpr auto kSsienr = regs::svd::kSsiBase + 0x08u;
  constexpr auto kSr = regs::svd::kSsiBase + 0x28u;
  constexpr auto kRisr = regs::svd::kSsiBase + 0x34u;
  constexpr auto kRxoicr = regs::svd::kSsiBase + 0x3cu;
  constexpr auto kDmacr = regs::svd::kSsiBase + 0x4cu;
  constexpr auto kDr0 = regs::svd::kSsiBase + 0x60u;
  constexpr auto kContinuousRead = std::uint32_t{0xa0u};  // boot2 left the flash waiting for an address and these bits
  constexpr auto kChanAbort = regs::svd::kDmaBase + 0x444u;
  const auto dma = regs::svd::kDmaBase + channel * 0x40u;

  // A read that a stream had under way may not be cut off: the flash would miss the bits that keep it in this mode.
  while ((reg(kSr) & Ssi::Sr::Busy::shifted_mask) != 0u) {
  }
  // The rest of the SSI's settings for running code are right for this too.
  reg(kSsienr) = 0u;
  static_cast<void>(std::uint32_t{reg(kRxoicr)});  // reading it clears the overrun flag
  reg(kCtrlr1) = words - 1u;
  reg(kDmacr) = Ssi::Dmacr::Tdmae::shifted_mask | Ssi::Dmacr::Rdmae::shifted_mask;
  reg(kSsienr) = 1u;

  reg(dma + 0x00u) = kDr0;
  reg(dma + 0x04u) = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(block));
  reg(dma + 0x08u) = words;
  // The SSI puts the first byte on top; only its path to the cache turns words round by itself.
  reg(dma + 0x0cu) =
      DmaCtrl::IrqQuiet::shifted_mask | DmaCtrl::HighPriority::shifted_mask | DmaCtrl::Bswap::shifted_mask |
      (static_cast<std::uint32_t>(DmaDreq::XipSsirx) << DmaCtrl::TreqSel::offset) |
      (channel << DmaCtrl::ChainTo::offset) | DmaCtrl::IncrWrite::shifted_mask |
      (static_cast<std::uint32_t>(DmaDataSize::SizeWord) << DmaCtrl::DataSize::offset) | DmaCtrl::En::shifted_mask;
  reg(kDr0) = (offset << 8u) | kContinuousRead;
  // The SSI does not wait for the DMA. Words that found its FIFO full never come, and the DMA would wait for them.
  auto complete = true;
  while ((reg(dma + 0x0cu) & DmaCtrl::Busy::shifted_mask) != 0u) {
    if (complete && (reg(kRisr) & Ssi::Risr::Rxoir::shifted_mask) != 0u) {
      complete = false;
      reg(kChanAbort) = std::uint32_t{1u} << channel;
    }
  }

  reg(kSsienr) = 0u;
  reg(kCtrlr1) = 0u;  // one word at a time again
  reg(kDmacr) = 0u;
  static_cast<void>(std::uint32_t{reg(kRxoicr)});  // reading it clears the overrun flag
  reg(kSsienr) = 1u;
  return complete;
}

}  // namespace flash_detail

// Reads flash with all of its bandwidth, and returns when it is done: 4 KB take about 140 us at 125 MHz, and the
// longest block about 9 ms. Interrupts are masked for that long. No code can run from flash meanwhile, so a second core
// must be held still, and no other DMA channel may read flash. It needs the flash as boot2 sets it up (quad, continuous
// read). Busy if `dma` or a FlashStream is running. It does not raise the channel's interrupt.
template <unsigned Channel>
[[nodiscard]] std::expected<void, FlashReadError> read_flash_bulk(DmaChannel<Channel>& dma, std::uint32_t offset,
                                                                  std::span<std::uint32_t> block) noexcept {
  if (const auto wrong = flash_detail::check_read(offset, block.size(), kFlashBulkMaxWords); wrong.has_value()) {
    return std::unexpected(*wrong);
  }
  const auto quiet = ScopedIrqDisable{};
  if (dma.is_busy() || flash_detail::stream_running(regs::svd::dma())) {
    return std::unexpected(FlashReadError::Busy);
  }
  regs::svd::xipctrl().stream_ctr.write_raw(0u);  // a stream that nothing reads would go on
  dma.clear_dreq_counter();
  dma_detail::compiler_barrier();
  const auto complete =
      flash_detail::read_bulk_in_sram(offset, block.data(), static_cast<std::uint32_t>(block.size()), Channel);
  dma_detail::compiler_barrier();
  if (!complete) {
    return std::unexpected(FlashReadError::Overrun);
  }
  return {};
}

#endif

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_FLASHDMA_HPP
