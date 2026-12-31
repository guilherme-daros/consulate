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

namespace flash_detail {

// What both take: whole words inside flash, at least one and at most `max_words`.
[[nodiscard]] constexpr std::optional<FlashError> check_read(std::uint32_t offset, std::size_t words,
                                                             std::size_t max_words) noexcept {
  if ((offset & 3u) != 0u) {
    return FlashError::UnalignedOffset;
  }
  if (words == 0u || words > max_words || offset > kFlashSizeBytes || words > (kFlashSizeBytes - offset) / 4u) {
    return FlashError::OutOfBounds;
  }
  return std::nullopt;
}

}  // namespace flash_detail

// Reads flash in the background through the XIP streaming hardware, which only uses the bus to the flash when no code
// needs it. Stop it before anything turns the flash off (hal::Flash, read_flash_bulk). The destructor stops it.
template <unsigned Channel, typename AtomicOps = rp2040::HwAtomicOps>
class FlashStream {
 public:
  using XipRegs = regs::svd::XipCtrl<AtomicOps>;
  using Dma = DmaChannel<Channel, AtomicOps>;

  // The stream's FIFO on the fast bus. The same FIFO in XIP_CTRL is slower and stalls the code in flash.
  static constexpr std::uintptr_t kFifo = 0x50400000u;
  static constexpr std::size_t kMaxWords = (std::size_t{1u} << 22u) - 1u;

  FlashStream() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(regs::svd::xipctrl()) {}
  FlashStream(XipRegs& regs, typename Dma::Regs& dma) noexcept : regs_(regs), dma_(dma) {}

  FlashStream(const FlashStream&) = delete;
  FlashStream& operator=(const FlashStream&) = delete;
  ~FlashStream() { stop(); }

  // Fills `block` from `offset`. It must stay alive and untouched until busy() is false. A stream that is still running
  // is stopped first.
  [[nodiscard]] std::expected<void, FlashError> start(std::uint32_t offset, std::span<std::uint32_t> block) noexcept {
    if (const auto wrong = flash_detail::check_read(offset, block.size(), kMaxWords); wrong.has_value()) {
      return std::unexpected(*wrong);
    }
    stop();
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

  // Ends it early; the rest of the block keeps what it had.
  void stop() noexcept {
    regs_.stream_ctr.write_raw(0u);
    if (dma_.is_busy()) {
      dma_.abort();
    }
    while (!regs_.stat.template read<typename XipRegs::Stat::FifoEmpty>()) {
      static_cast<void>(regs_.stream_fifo.read());
    }
  }

 private:
  XipRegs& regs_;
  Dma dma_;
};

namespace flash_detail {

#if defined(__arm__) || defined(__thumb__)

// In RAM, like the functions in Flash.hpp: from the first write to the SSI until the last one nothing can be read from
// flash as code is. Plain addresses, as the register classes' functions could be in flash.
[[gnu::noinline, gnu::section(".time_critical.flash_dma.read_bulk")]] inline void read_bulk_in_sram(
    std::uint32_t offset, std::uint32_t* block, std::uint32_t words, unsigned channel) noexcept {
  using DmaCtrl = regs::svd::Dma<rp2040::HwAtomicOps>::Ch0CtrlTrig;
  using Dmacr = regs::svd::Ssi<rp2040::HwAtomicOps>::Dmacr;
  const auto reg = [] [[gnu::always_inline]] (std::uintptr_t address)->volatile std::uint32_t& {
    return *reinterpret_cast<volatile std::uint32_t*>(address);
  };
  constexpr auto kCtrlr1 = regs::svd::kSsiBase + 0x04u;
  constexpr auto kSsienr = regs::svd::kSsiBase + 0x08u;
  constexpr auto kDmacr = regs::svd::kSsiBase + 0x4cu;
  constexpr auto kDr0 = regs::svd::kSsiBase + 0x60u;
  constexpr auto kContinuousRead = std::uint32_t{0xa0u};  // boot2 left the flash waiting for an address and these bits
  const auto dma = regs::svd::kDmaBase + channel * 0x40u;

  // The rest of the SSI's settings for running code are right for this too.
  reg(kSsienr) = 0u;
  reg(kCtrlr1) = words - 1u;
  reg(kDmacr) = Dmacr::Tdmae::shifted_mask | Dmacr::Rdmae::shifted_mask;
  reg(kSsienr) = 1u;

  reg(dma + 0x00u) = kDr0;
  reg(dma + 0x04u) = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(block));
  reg(dma + 0x08u) = words;
  // The SSI puts the first byte on top; only its path to the cache turns words round by itself.
  reg(dma + 0x0cu) =
      DmaCtrl::Bswap::shifted_mask | (static_cast<std::uint32_t>(DmaDreq::XipSsirx) << DmaCtrl::TreqSel::offset) |
      (channel << DmaCtrl::ChainTo::offset) | DmaCtrl::IncrWrite::shifted_mask |
      (static_cast<std::uint32_t>(DmaDataSize::SizeWord) << DmaCtrl::DataSize::offset) | DmaCtrl::En::shifted_mask;
  reg(kDr0) = (offset << 8u) | kContinuousRead;
  while ((reg(dma + 0x0cu) & DmaCtrl::Busy::shifted_mask) != 0u) {
  }

  reg(kSsienr) = 0u;
  reg(kCtrlr1) = 0u;  // one word at a time again
  reg(kDmacr) = 0u;
  reg(kSsienr) = 1u;
}

#endif

}  // namespace flash_detail

inline constexpr std::size_t kFlashBulkMaxWords = 65536u;  // the SSI counts to that

// Reads flash with all of its bandwidth, and returns when it is done: 4 KB take about 135 us at 125 MHz. Interrupts are
// masked for that long. No code can run from flash meanwhile, so a second core must be held still, and no other DMA
// channel may read flash. It needs the flash as boot2 sets it up (quad, continuous read). `dma` must be idle.
template <unsigned Channel>
[[nodiscard]] std::expected<void, FlashError> read_flash_bulk([[maybe_unused]] DmaChannel<Channel>& dma,
                                                              std::uint32_t offset,
                                                              std::span<std::uint32_t> block) noexcept {
  if (const auto wrong = flash_detail::check_read(offset, block.size(), kFlashBulkMaxWords); wrong.has_value()) {
    return std::unexpected(*wrong);
  }
#if defined(__arm__) || defined(__thumb__)
  dma.clear_dreq_counter();
  const auto quiet = ScopedIrqDisable{};
  dma_detail::compiler_barrier();
  flash_detail::read_bulk_in_sram(offset, block.data(), static_cast<std::uint32_t>(block.size()), Channel);
  dma_detail::compiler_barrier();
  return {};
#else
  return std::unexpected(FlashError::RomLookupFailed);
#endif
}

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_FLASHDMA_HPP
