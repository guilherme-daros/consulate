#ifndef CONSULATE_RP2040_HAL_DMA_HPP
#define CONSULATE_RP2040_HAL_DMA_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/Ops.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/regs/svd/Dma.hpp"

// Move-only RAII RP2040 DMA channel driver built on SVD-generated regs::svd::Dma.
// Aborts and cleans up the channel on destruction if still owned and active.

namespace rp2040::hal {

inline constexpr unsigned kDmaChannelCount = 12u;

using DmaDataSize = regs::svd::DmaCh0CtrlTrigDataSize;
using DmaDreq = regs::svd::DmaCh0CtrlTrigTreqSel;

// What the sniffer computes over the data of the one channel it watches (SNIFF_CTRL.CALC). The `Reflected` variants
// feed each byte in bit-reversed, which is what the common file and network CRCs do.
using DmaSniffMode = regs::svd::DmaSniffCtrlCalc;

// Largest address ring: the address wraps on a 2^15 = 32 KiB boundary.
inline constexpr unsigned kDmaMaxRingBits = 15u;

namespace dma_detail {
// The DMA reads and writes memory the compiler cannot see it touching. This keeps ordinary accesses to a buffer on the
// right side of starting a transfer and of seeing it finish.
inline void compiler_barrier() noexcept { asm volatile("" ::: "memory"); }
}  // namespace dma_detail

struct DmaConfig {
  DmaDataSize data_size = DmaDataSize::SizeWord;
  bool incr_read = true;
  bool incr_write = true;
  DmaDreq dreq = DmaDreq::Permanent;
  unsigned chain_to = 0u;  // 0..11, 16 and above traps. Set equal to channel index to disable chaining
  bool high_priority = false;
  bool irq_quiet = false;
  bool byte_swap = false;
  // Address ring: when not 0, one of the two addresses wraps on a 2^ring_bits byte boundary, so the buffer there must
  // be that size and aligned to it. `ring_write` picks the write address, otherwise the read address wraps.
  unsigned ring_bits = 0u;  // 0..15, more traps
  bool ring_write = false;
  bool sniff = false;  // let DmaSniffer see this channel's data
};

template <unsigned Channel, typename AtomicOps = rp2040::HwAtomicOps>
class DmaChannel {
  static_assert(Channel < kDmaChannelCount, "RP2040 only provides 12 DMA channels (0..11)");

 public:
  using Regs = regs::svd::Dma<AtomicOps>;
  static constexpr unsigned kChannel = Channel;
  static constexpr std::uint32_t kMask = std::uint32_t{1} << Channel;

  constexpr DmaChannel() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(&regs::svd::dma()) {}

  constexpr explicit DmaChannel(Regs& regs) noexcept : regs_(&regs) {}

  ~DmaChannel() noexcept {
    if (regs_ != nullptr && is_busy()) {
      abort();
    }
  }

  DmaChannel(const DmaChannel&) = delete;
  DmaChannel& operator=(const DmaChannel&) = delete;

  DmaChannel(DmaChannel&& other) noexcept : regs_(other.regs_) { other.regs_ = nullptr; }

  DmaChannel& operator=(DmaChannel&& other) noexcept {
    if (this != &other) {
      if (regs_ != nullptr && is_busy()) {
        abort();
      }
      regs_ = other.regs_;
      other.regs_ = nullptr;
    }
    return *this;
  }

  static constexpr DmaConfig default_config() noexcept {
    DmaConfig cfg{};
    cfg.chain_to = Channel;
    return cfg;
  }

  void configure(const DmaConfig& cfg, bool trigger = false) noexcept {
    const std::uint32_t ctrl_val = encode_ctrl(cfg);
    dma_detail::compiler_barrier();
    if (trigger) {
      ch_reg_raw(3u)->write_raw(ctrl_val);  // CTRL_TRIG (+0x0c)
    } else {
      ch_reg_raw(4u)->write_raw(ctrl_val);  // AL1_CTRL (+0x10, non-triggering)
    }
  }

  void set_read_addr(std::uintptr_t addr) noexcept { ch_reg_raw(0u)->write_raw(static_cast<std::uint32_t>(addr)); }
  void set_write_addr(std::uintptr_t addr) noexcept { ch_reg_raw(1u)->write_raw(static_cast<std::uint32_t>(addr)); }
  void set_transfer_count(std::uint32_t count) noexcept { ch_reg_raw(2u)->write_raw(count); }

  void start_transfer(std::uintptr_t read_addr, std::uintptr_t write_addr, std::uint32_t count,
                      const DmaConfig& cfg = default_config()) noexcept {
    set_read_addr(read_addr);
    set_write_addr(write_addr);
    set_transfer_count(count);
    configure(cfg, /*trigger=*/true);
  }

  // MULTI_CHAN_TRIGGER acts on the 1 bits written, the same single store as a write-1-to-clear.
  void trigger() noexcept {
    dma_detail::compiler_barrier();
    regs_->multi_chan_trigger.clear_flags_mask(kMask);
  }

  [[nodiscard]] bool is_busy() const noexcept {
    constexpr std::uint32_t kBusyMask = Regs::Ch0CtrlTrig::Busy::shifted_mask;
    const auto busy = (ch_reg_raw(3u)->read() & kBusyMask) != 0u;
    dma_detail::compiler_barrier();
    return busy;
  }

  template <typename WaitFn = void (*)()>
  void wait_blocking(WaitFn&& on_wait) const noexcept {
    while (is_busy()) {
      on_wait();
    }
  }

  void wait_blocking() const noexcept {
    while (is_busy()) {
    }
  }

  void abort() noexcept {
    regs_->chan_abort.clear_flags_mask(kMask);
    if constexpr (!std::is_same_v<AtomicOps, mmio::MemoryOps>) {
      // CHAN_ABORT can clear while a transfer is still in flight (RP2040-E13), so wait for BUSY as well.
      while ((regs_->chan_abort.read() & kMask) != 0u || is_busy()) {
      }
    }
  }

  // Clears the channel's enable bit: a transfer in progress pauses, and a chain trigger no longer starts it. Disable
  // both channels of a chained pair before aborting them, or one can restart the other.
  void disable() noexcept { ch_reg_raw(4u)->write_raw(ch_reg_raw(4u)->read() & ~std::uint32_t{1u}); }

  // The channel counts the requests its peripheral has raised and it has not served yet, and the count survives an
  // abort. Clearing it (which also restarts the handshake with the peripheral) before reusing a paced channel stops a
  // restarted stream from reading or writing on requests left over from the last one.
  void clear_dreq_counter() noexcept {
    auto* base = reinterpret_cast<typename Regs::Ch0DbgCtdreq*>(&regs_->ch0_dbg_ctdreq);
    (base + Channel * 16u)->clear_flags_mask(1u);  // any write clears
  }

  // Completion interrupts. The DMA has two lines (DMA_IRQ_0 and DMA_IRQ_1), and each channel picks which of them it
  // raises. A pending flag stays until cleared, so the handler must call clear_irq().
  template <unsigned IrqIndex = 0u>
  void set_irq_enabled(bool enable) noexcept {
    static_assert(IrqIndex < 2u, "The RP2040 DMA has two interrupt lines");
    auto& inte = [this]() -> auto& {
      if constexpr (IrqIndex == 0u) {
        return regs_->inte0;
      } else {
        return regs_->inte1;
      }
    }();
    if (enable) {
      inte.set_mask(kMask);
    } else {
      inte.clear_mask(kMask);
    }
  }

  template <unsigned IrqIndex = 0u>
  [[nodiscard]] bool irq_pending() const noexcept {
    static_assert(IrqIndex < 2u, "The RP2040 DMA has two interrupt lines");
    if constexpr (IrqIndex == 0u) {
      return (regs_->ints0.read() & kMask) != 0u;
    } else {
      return (regs_->ints1.read() & kMask) != 0u;
    }
  }

  template <unsigned IrqIndex = 0u>
  void clear_irq() noexcept {
    static_assert(IrqIndex < 2u, "The RP2040 DMA has two interrupt lines");
    if constexpr (IrqIndex == 0u) {
      regs_->ints0.clear_flags_mask(kMask);
    } else {
      regs_->ints1.clear_flags_mask(kMask);
    }
  }

  // Where another channel writes to reprogram this one (control blocks): a write to the first starts a transfer from
  // the address written; writing 0 there does not start it, which ends a list of blocks.
  [[nodiscard]] std::uintptr_t read_addr_trigger_reg() const noexcept {
    return reinterpret_cast<std::uintptr_t>(ch_reg_raw(15u));
  }

  [[nodiscard]] bool owns_channel() const noexcept { return regs_ != nullptr; }

 private:
  [[nodiscard]] static constexpr std::uint32_t encode_ctrl(const DmaConfig& cfg) noexcept {
    using Ctrl = typename Regs::Ch0CtrlTrig;
    std::uint32_t v = 0u;
    v |= Ctrl::En::value(true).shifted();
    v |= Ctrl::HighPriority::value(cfg.high_priority).shifted();
    v |= Ctrl::DataSize::value(cfg.data_size).shifted();
    v |= Ctrl::IncrRead::value(cfg.incr_read).shifted();
    v |= Ctrl::IncrWrite::value(cfg.incr_write).shifted();
    v |= Ctrl::ChainTo::value(cfg.chain_to).shifted();
    v |= Ctrl::TreqSel::value(cfg.dreq).shifted();
    v |= Ctrl::IrqQuiet::value(cfg.irq_quiet).shifted();
    v |= Ctrl::Bswap::value(cfg.byte_swap).shifted();
    v |= Ctrl::RingSize::value(static_cast<regs::svd::DmaCh0CtrlTrigRingSize>(cfg.ring_bits)).shifted();
    v |= Ctrl::RingSel::value(cfg.ring_write).shifted();
    v |= Ctrl::SniffEn::value(cfg.sniff).shifted();
    return v;
  }

  // Each DMA channel occupies 16 contiguous 32-bit words (0x40 bytes) starting at ch0_read_addr.
  [[nodiscard]] auto* ch_reg_raw(std::size_t word_offset) const noexcept {
    auto* base = reinterpret_cast<typename Regs::Ch0ReadAddr*>(&regs_->ch0_read_addr);
    return base + (Channel * 16u) + word_offset;
  }

  Regs* regs_{nullptr};
};

// The DMA's one checksum unit: it watches the data of a single channel (whose DmaConfig has `sniff` set) and
// accumulates into SNIFF_DATA as the transfer runs.
template <typename AtomicOps = rp2040::HwAtomicOps>
class DmaSniffer {
 public:
  using Regs = regs::svd::Dma<AtomicOps>;
  using Ctrl = typename Regs::SniffCtrl;

  constexpr DmaSniffer() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(regs::svd::dma()) {}

  constexpr explicit DmaSniffer(Regs& regs) noexcept : regs_(regs) {}

  // Watches `channel` (0..11, 16 and above traps), starting from `seed`. `reverse_out` and `invert_out` change what
  // result() reads, not what is accumulated.
  void enable(unsigned channel, DmaSniffMode mode, std::uint32_t seed, bool reverse_out = false,
              bool invert_out = false) noexcept {
    regs_.sniff_data.write_raw(seed);
    regs_.sniff_ctrl.write_raw(Ctrl::En::value(true).shifted() | Ctrl::Dmach::value(channel).shifted() |
                               Ctrl::Calc::value(mode).shifted() | Ctrl::OutRev::value(reverse_out).shifted() |
                               Ctrl::OutInv::value(invert_out).shifted());
  }

  // The CRC-32 of zip, PNG and Ethernet. Use byte transfers to get the same value as software over the same bytes.
  void enable_crc32(unsigned channel) noexcept {
    enable(channel, DmaSniffMode::Crc32r, 0xffffffffu, /*reverse_out=*/true, /*invert_out=*/true);
  }

  // CRC-16/CCITT-FALSE: polynomial 0x1021, seed 0xffff, nothing reversed. Byte transfers, as above.
  void enable_crc16_ccitt(unsigned channel) noexcept { enable(channel, DmaSniffMode::Crc16, 0xffffu); }

  // Plain 32-bit sum of the transferred items.
  void enable_sum(unsigned channel) noexcept { enable(channel, DmaSniffMode::Sum, 0u); }

  [[nodiscard]] std::uint32_t result() const noexcept { return regs_.sniff_data.read(); }

  void disable() noexcept { regs_.sniff_ctrl.write_raw(0u); }

 private:
  Regs& regs_;
};

}  // namespace rp2040::hal

#endif
