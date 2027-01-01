#ifndef CONSULATE_RP2040_HAL_I2CINTERRUPTS_HPP
#define CONSULATE_RP2040_HAL_I2CINTERRUPTS_HPP

#include <type_traits>

#include "mmio/Ops.hpp"
#include "rp2040/regs/svd/I2c.hpp"

// Clearing the interrupt flags of an I2C block: each flag is cleared by reading its own register. Simulated registers
// do not react to a read, so the host build changes the flags itself.

namespace rp2040::hal::detail::i2c {

template <typename AtomicOps>
void clear_rd_req(regs::svd::I2c<AtomicOps>& hw) noexcept {
  (void)hw.ic_clr_rd_req.read();
  if constexpr (std::is_same_v<AtomicOps, mmio::MemoryOps>) {
    using Intr = typename regs::svd::I2c<AtomicOps>::IcIntrStat;
    mmio::simulate_hw_state(hw.ic_intr_stat, hw.ic_intr_stat.read() & ~Intr::RRdReq::shifted_mask);
  }
}

template <typename AtomicOps>
void clear_tx_abrt(regs::svd::I2c<AtomicOps>& hw) noexcept {
  (void)hw.ic_clr_tx_abrt.read();
  if constexpr (std::is_same_v<AtomicOps, mmio::MemoryOps>) {
    using Intr = typename regs::svd::I2c<AtomicOps>::IcIntrStat;
    mmio::simulate_hw_state(hw.ic_intr_stat, hw.ic_intr_stat.read() & ~Intr::RTxAbrt::shifted_mask);
    mmio::simulate_hw_state(hw.ic_tx_abrt_source, 0u);
  }
}

template <typename AtomicOps>
void clear_stop_det(regs::svd::I2c<AtomicOps>& hw) noexcept {
  (void)hw.ic_clr_stop_det.read();
  if constexpr (std::is_same_v<AtomicOps, mmio::MemoryOps>) {
    using Intr = typename regs::svd::I2c<AtomicOps>::IcIntrStat;
    mmio::simulate_hw_state(hw.ic_intr_stat, hw.ic_intr_stat.read() & ~Intr::RStopDet::shifted_mask);
  }
}

template <typename AtomicOps>
void clear_restart_det(regs::svd::I2c<AtomicOps>& hw) noexcept {
  (void)hw.ic_clr_restart_det.read();
  if constexpr (std::is_same_v<AtomicOps, mmio::MemoryOps>) {
    using Intr = typename regs::svd::I2c<AtomicOps>::IcIntrStat;
    mmio::simulate_hw_state(hw.ic_intr_stat, hw.ic_intr_stat.read() & ~Intr::RRestartDet::shifted_mask);
  }
}

template <typename AtomicOps>
void clear_all_intr(regs::svd::I2c<AtomicOps>& hw) noexcept {
  (void)hw.ic_clr_intr.read();
  (void)hw.ic_clr_restart_det.read();
  if constexpr (std::is_same_v<AtomicOps, mmio::MemoryOps>) {
    mmio::simulate_hw_state(hw.ic_intr_stat, 0u);
    mmio::simulate_hw_state(hw.ic_tx_abrt_source, 0u);
  }
}

}  // namespace rp2040::hal::detail::i2c

#endif
