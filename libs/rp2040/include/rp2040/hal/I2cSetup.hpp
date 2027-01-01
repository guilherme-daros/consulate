#ifndef CONSULATE_RP2040_HAL_I2CSETUP_HPP
#define CONSULATE_RP2040_HAL_I2CSETUP_HPP

#include <cstdint>
#include <expected>

#include "drivers/Concepts.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/I2cInterrupts.hpp"
#include "rp2040/hal/I2cTiming.hpp"
#include "rp2040/regs/svd/I2c.hpp"

// Setting an I2C block up as a master or as a slave. Nothing is touched when the settings are invalid.

namespace rp2040::hal::detail::i2c {

[[nodiscard]] constexpr bool is_reserved_addr(std::uint8_t addr7) noexcept {
  return (addr7 & 0x78u) == 0u || (addr7 & 0x78u) == 0x78u;
}

[[nodiscard]] constexpr bool is_valid_slave_addr(std::uint8_t addr7) noexcept {
  return addr7 < 0x80u && !is_reserved_addr(addr7);
}

[[nodiscard]] constexpr bool has_valid_timing(const I2cConfig& cfg) noexcept {
  return compute_i2c_timing(cfg.sys_clock_hz, cfg.baudrate_hz).actual_hz != 0u;
}

template <unsigned SdaPin, unsigned SclPin, typename AtomicOps>
void mux_pins(GpioPin<SdaPin, AtomicOps>& sda, GpioPin<SclPin, AtomicOps>& scl, const I2cConfig& cfg) noexcept {
  const auto pull = cfg.internal_pull_ups ? Pull::Up : Pull::None;
  sda.set_pulls(pull).set_function(GpioFunction::I2c);
  scl.set_pulls(pull).set_function(GpioFunction::I2c);
}

template <typename AtomicOps>
void set_timing(regs::svd::I2c<AtomicOps>& hw, const I2cTiming& timing) noexcept {
  using Regs = regs::svd::I2c<AtomicOps>;
  hw.ic_fs_scl_hcnt.write_raw(timing.hcnt);
  hw.ic_fs_scl_lcnt.write_raw(timing.lcnt);
  hw.ic_fs_spklen.write_raw(timing.spklen);
  hw.ic_sda_hold.modify(Regs::IcSdaHold::IcSdaTxHold::value(timing.sda_tx_hold));
}

template <typename AtomicOps>
[[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init_master(regs::svd::I2c<AtomicOps>& hw,
                                                                          const I2cConfig& cfg) noexcept {
  const auto timing = compute_i2c_timing(cfg.sys_clock_hz, cfg.baudrate_hz);
  if (timing.actual_hz == 0u) {
    return std::unexpected(drivers::BusError::InvalidArg);
  }

  using Regs = regs::svd::I2c<AtomicOps>;
  using Con = typename Regs::IcCon;
  using En = typename Regs::IcEnable;
  using Dma = typename Regs::IcDmaCr;

  hw.ic_enable.template clear<typename En::Enable>();

  hw.ic_con.write(Con::MasterMode::value(true), Con::Speed::value(regs::svd::I2cIcConSpeed::Fast),
                  Con::IcRestartEn::value(true), Con::IcSlaveDisable::value(true), Con::TxEmptyCtrl::value(true));

  hw.ic_tx_tl.write_raw(0u);
  hw.ic_rx_tl.write_raw(0u);
  hw.ic_dma_cr.template set<typename Dma::Tdmae, typename Dma::Rdmae>();

  set_timing(hw, timing);

  hw.ic_intr_mask.write_raw(0u);
  clear_all_intr(hw);

  hw.ic_enable.template set<typename En::Enable>();
  return timing.actual_hz;
}

template <typename AtomicOps>
[[nodiscard]] std::expected<void, drivers::BusError> init_slave(regs::svd::I2c<AtomicOps>& hw, std::uint8_t own_addr7,
                                                                const I2cConfig& cfg) noexcept {
  if (!is_valid_slave_addr(own_addr7)) {
    return std::unexpected(drivers::BusError::InvalidArg);
  }
  const auto timing = compute_i2c_timing(cfg.sys_clock_hz, cfg.baudrate_hz);
  if (timing.actual_hz == 0u) {
    return std::unexpected(drivers::BusError::InvalidArg);
  }

  using Regs = regs::svd::I2c<AtomicOps>;
  using Con = typename Regs::IcCon;
  using En = typename Regs::IcEnable;
  using Mask = typename Regs::IcIntrMask;

  hw.ic_enable.template clear<typename En::Enable>();
  hw.ic_sar.write(Regs::IcSar::IcSarField::value(own_addr7));

  set_timing(hw, timing);

  hw.ic_con.write(Con::MasterMode::value(false), Con::Speed::value(regs::svd::I2cIcConSpeed::Fast),
                  Con::Ic10bitaddrSlave::value(false), Con::IcSlaveDisable::value(false),
                  Con::StopDetIfaddressed::value(true), Con::RxFifoFullHldCtrl::value(true));

  hw.ic_ack_general_call.write(Regs::IcAckGeneralCall::AckGenCall::value(false));
  hw.ic_dma_cr.write_raw(0u);  // a block switched over from master mode must not keep its DMA requests
  hw.ic_rx_tl.write_raw(0u);
  hw.ic_tx_tl.write_raw(0u);
  hw.ic_intr_mask.write(Mask::MRxFull::value(true), Mask::MRdReq::value(true), Mask::MTxAbrt::value(true),
                        Mask::MStopDet::value(true), Mask::MRestartDet::value(true));

  clear_all_intr(hw);
  hw.ic_enable.template set<typename En::Enable>();
  return {};
}

}  // namespace rp2040::hal::detail::i2c

#endif
