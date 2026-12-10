#ifndef CONSULATE_RP2040_HAL_DMA_HPP
#define CONSULATE_RP2040_HAL_DMA_HPP

#include <cstdint>
#include <type_traits>

#include "mmio/AtomicOps.hpp"
#include "rp2040/regs/svd/Dma.hpp"

// Move-only RAII RP2040 DMA channel driver built on SVD-generated regs::svd::Dma.
// Aborts and cleans up the channel on destruction if still owned and active.

namespace rp2040::hal {

inline constexpr unsigned kDmaChannelCount = 12u;

using DmaDataSize = regs::svd::DmaCh0CtrlTrigDataSize;
using DmaDreq = regs::svd::DmaCh0CtrlTrigTreqSel;

struct DmaConfig {
  DmaDataSize data_size = DmaDataSize::SizeWord;
  bool incr_read = true;
  bool incr_write = true;
  DmaDreq dreq = DmaDreq::Permanent;
  unsigned chain_to = 0u;  // Set equal to channel index to disable chaining
  bool high_priority = false;
  bool irq_quiet = false;
  bool byte_swap = false;
};

template <unsigned Channel, typename AtomicOps = mmio::Rp2040AtomicOps>
class DmaChannel {
  static_assert(Channel < kDmaChannelCount, "RP2040 only provides 12 DMA channels (0..11)");

 public:
  using Regs = regs::svd::Dma<AtomicOps>;
  static constexpr unsigned kChannel = Channel;
  static constexpr std::uint32_t kMask = std::uint32_t{1} << Channel;

  constexpr DmaChannel() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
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

  void trigger() noexcept { regs_->multi_chan_trigger.write_raw(kMask); }

  [[nodiscard]] bool is_busy() const noexcept {
    constexpr std::uint32_t kBusyMask = Regs::Ch0CtrlTrig::Busy::shifted_mask;
    return (ch_reg_raw(3u)->read() & kBusyMask) != 0u;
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
    if constexpr (!std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      while ((regs_->chan_abort.read() & kMask) != 0u) {
      }
    }
  }

  void set_irq0_enabled(bool enable) noexcept {
    if (enable) {
      regs_->inte0.set_mask(kMask);
    } else {
      regs_->inte0.clear_mask(kMask);
    }
  }

  [[nodiscard]] bool irq0_pending() const noexcept { return (regs_->ints0.read() & kMask) != 0u; }

  void ack_irq0() noexcept { regs_->ints0.clear_flags_mask(kMask); }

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
    v |= Ctrl::ChainTo::value(cfg.chain_to & 0xfu).shifted();
    v |= Ctrl::TreqSel::value(cfg.dreq).shifted();
    v |= Ctrl::IrqQuiet::value(cfg.irq_quiet).shifted();
    v |= Ctrl::Bswap::value(cfg.byte_swap).shifted();
    return v;
  }

  // Each DMA channel occupies 16 contiguous 32-bit words (0x40 bytes) starting at ch0_read_addr.
  [[nodiscard]] auto* ch_reg_raw(std::size_t word_offset) const noexcept {
    auto* base = reinterpret_cast<typename Regs::Ch0ReadAddr*>(&regs_->ch0_read_addr);
    return base + (Channel * 16u) + word_offset;
  }

  Regs* regs_{nullptr};
};

}  // namespace rp2040::hal

#endif
