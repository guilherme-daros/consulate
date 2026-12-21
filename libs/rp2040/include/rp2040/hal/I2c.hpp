#ifndef CONSULATE_RP2040_HAL_I2C_HPP
#define CONSULATE_RP2040_HAL_I2C_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "mmio/AtomicOps.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/regs/svd/I2c.hpp"

// RP2040 Synopsys DW_apb_i2c (I2C0 / I2C1) HAL driver built on regs::svd::I2c.
// Satisfies drivers::I2cBus with std::expected + std::span<std::byte> I/O.

namespace rp2040::hal {

struct I2cConfig {
  std::uint32_t baudrate_hz = 100'000u;
  std::uint32_t sys_clock_hz = 125'000'000u;
  // Only used by the init()/init_slave() overloads that take the pins: enable the pads' internal pull-ups on SDA/SCL
  // (about 50-80 kOhm, fine for short buses; turn off when the board has its own pull-ups).
  bool internal_pull_ups = true;
};

struct I2cTiming {
  std::uint16_t hcnt = 0u;
  std::uint16_t lcnt = 0u;
  std::uint8_t spklen = 1u;
  std::uint16_t sda_tx_hold = 1u;
  std::uint32_t actual_hz = 0u;
};

struct I2cSlaveRxByte {
  std::uint8_t data = 0u;
  bool first_data_byte = false;
};

// Matches pico-sdk hardware_i2c SCL high/low/spike-filter/SDA-hold calculation.
[[nodiscard]] constexpr I2cTiming compute_i2c_timing(std::uint32_t sys_clock_hz, std::uint32_t baudrate_hz) noexcept {
  if (sys_clock_hz == 0u || baudrate_hz == 0u) {
    return {};
  }
  const std::uint32_t period = (sys_clock_hz + baudrate_hz / 2u) / baudrate_hz;
  const std::uint32_t lcnt = (period * 3u) / 5u;  // 60% low
  const std::uint32_t hcnt = period - lcnt;       // 40% high
  if (hcnt > 0xffffu || lcnt > 0xffffu || hcnt < 8u || lcnt < 8u) {
    return {};
  }
  const std::uint32_t spklen = (lcnt < 16u) ? 1u : (lcnt / 16u);
  const std::uint32_t sda_hold = (baudrate_hz < 1'000'000u)
                                     ? (((sys_clock_hz * 3u) / 10'000'000u) + 1u)     // ~300 ns for Standard/Fast
                                     : (((sys_clock_hz * 12u) / 100'000'000u) + 1u);  // ~120 ns for Fast+

  return I2cTiming{
      .hcnt = static_cast<std::uint16_t>(hcnt),
      .lcnt = static_cast<std::uint16_t>(lcnt),
      .spklen = static_cast<std::uint8_t>(spklen > 0xffu ? 0xffu : spklen),
      .sda_tx_hold = static_cast<std::uint16_t>(sda_hold > (lcnt - 2u) ? (lcnt - 2u) : sda_hold),
      .actual_hz = sys_clock_hz / period,
  };
}

template <unsigned Index, typename AtomicOps = mmio::Rp2040AtomicOps>
class I2c {
  static_assert(Index < 2u, "RP2040 only has I2C0 and I2C1");

 public:
  using Regs = regs::svd::I2c<AtomicOps>;

  constexpr I2c() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : regs_(regs::svd::i2c<Index>()) {}

  constexpr explicit I2c(Regs& regs) noexcept : regs_(regs) {}

  I2c(const I2c&) = delete;
  I2c& operator=(const I2c&) = delete;

  I2c(I2c&&) noexcept = default;
  I2c& operator=(I2c&&) noexcept = default;

  [[nodiscard]] static constexpr bool is_reserved_addr(std::uint8_t addr7) noexcept {
    return (addr7 & 0x78u) == 0u || (addr7 & 0x78u) == 0x78u;
  }

  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init(const I2cConfig& cfg = {}) noexcept {
    const auto timing = compute_i2c_timing(cfg.sys_clock_hz, cfg.baudrate_hz);
    if (timing.actual_hz == 0u) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }

    using Con = typename Regs::IcCon;
    using En = typename Regs::IcEnable;
    using Dma = typename Regs::IcDmaCr;

    regs_.ic_enable.template clear<typename En::Enable>();

    regs_.ic_con.write(Con::MasterMode::value(true), Con::Speed::value(regs::svd::I2cIcConSpeed::Fast),
                       Con::IcRestartEn::value(true), Con::IcSlaveDisable::value(true), Con::TxEmptyCtrl::value(true));

    regs_.ic_tx_tl.write_raw(0u);
    regs_.ic_rx_tl.write_raw(0u);
    regs_.ic_dma_cr.template set<typename Dma::Tdmae, typename Dma::Rdmae>();

    regs_.ic_fs_scl_hcnt.write_raw(timing.hcnt);
    regs_.ic_fs_scl_lcnt.write_raw(timing.lcnt);
    regs_.ic_fs_spklen.write_raw(timing.spklen);
    regs_.ic_sda_hold.modify(Regs::IcSdaHold::IcSdaTxHold::value(timing.sda_tx_hold));

    regs_.ic_intr_mask.write_raw(0u);
    clear_all_intr();

    regs_.ic_enable.template set<typename En::Enable>();
    return timing.actual_hz;
  }

  [[nodiscard]] std::expected<void, drivers::BusError> init_slave(std::uint8_t own_addr7,
                                                                  const I2cConfig& cfg = {}) noexcept {
    if (own_addr7 >= 0x80u || is_reserved_addr(own_addr7)) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    const auto timing = compute_i2c_timing(cfg.sys_clock_hz, cfg.baudrate_hz);
    if (timing.actual_hz == 0u) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }

    using Con = typename Regs::IcCon;
    using En = typename Regs::IcEnable;
    using Mask = typename Regs::IcIntrMask;

    regs_.ic_enable.template clear<typename En::Enable>();
    regs_.ic_sar.write(Regs::IcSar::IcSarField::value(own_addr7));

    regs_.ic_fs_scl_hcnt.write_raw(timing.hcnt);
    regs_.ic_fs_scl_lcnt.write_raw(timing.lcnt);
    regs_.ic_fs_spklen.write_raw(timing.spklen);
    regs_.ic_sda_hold.modify(Regs::IcSdaHold::IcSdaTxHold::value(timing.sda_tx_hold));

    regs_.ic_con.write(Con::MasterMode::value(false), Con::Speed::value(regs::svd::I2cIcConSpeed::Fast),
                       Con::Ic10bitaddrSlave::value(false), Con::IcSlaveDisable::value(false),
                       Con::StopDetIfaddressed::value(true), Con::RxFifoFullHldCtrl::value(true));

    regs_.ic_ack_general_call.write(Regs::IcAckGeneralCall::AckGenCall::value(false));
    regs_.ic_dma_cr.write_raw(0u);  // a block switched over from master mode must not keep its DMA requests
    regs_.ic_rx_tl.write_raw(0u);
    regs_.ic_tx_tl.write_raw(0u);
    regs_.ic_intr_mask.write(Mask::MRxFull::value(true), Mask::MRdReq::value(true), Mask::MTxAbrt::value(true),
                             Mask::MStopDet::value(true), Mask::MRestartDet::value(true));

    clear_all_intr();
    regs_.ic_enable.template set<typename En::Enable>();
    return {};
  }

  // Pin-aware setup: muxes SDA and SCL to the I2C function (with the internal pull-ups of `cfg.internal_pull_ups`) and
  // then does what init() / init_slave() do. The pins are typed, so a pair that cannot be this I2C block (SDA and SCL
  // on the wrong parity, or on the other block) does not compile: I2c<0> takes GP0/1, 4/5, 8/9, ... and I2c<1> takes
  // GP2/3, 6/7, 10/11, ... (RP2040 datasheet, GPIO function table). The block itself still has to be out of reset.
  // Nothing is touched when `cfg` is invalid.
  template <unsigned SdaPin, unsigned SclPin>
    requires(pinmap::is_i2c_sda(SdaPin, Index) && pinmap::is_i2c_scl(SclPin, Index))
  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init(GpioPin<SdaPin, AtomicOps>& sda,
                                                                     GpioPin<SclPin, AtomicOps>& scl,
                                                                     const I2cConfig& cfg = {}) noexcept {
    if (compute_i2c_timing(cfg.sys_clock_hz, cfg.baudrate_hz).actual_hz == 0u) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    mux_pins(sda, scl, cfg);
    return init(cfg);
  }

  template <unsigned SdaPin, unsigned SclPin>
    requires(pinmap::is_i2c_sda(SdaPin, Index) && pinmap::is_i2c_scl(SclPin, Index))
  [[nodiscard]] std::expected<void, drivers::BusError> init_slave(std::uint8_t own_addr7,
                                                                  GpioPin<SdaPin, AtomicOps>& sda,
                                                                  GpioPin<SclPin, AtomicOps>& scl,
                                                                  const I2cConfig& cfg = {}) noexcept {
    if (own_addr7 >= 0x80u || is_reserved_addr(own_addr7) ||
        compute_i2c_timing(cfg.sys_clock_hz, cfg.baudrate_hz).actual_hz == 0u) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    mux_pins(sda, scl, cfg);
    return init_slave(own_addr7, cfg);
  }

  void deinit() noexcept { regs_.ic_enable.template clear<typename Regs::IcEnable::Enable>(); }

  [[nodiscard]] bool is_enabled() const noexcept {
    return regs_.ic_enable.template read<typename Regs::IcEnable::Enable>();
  }

  [[nodiscard]] bool is_readable() const noexcept {
    return regs_.ic_status.template read<typename Regs::IcStatus::Rfne>();
  }

  [[nodiscard]] bool is_writable() const noexcept {
    return regs_.ic_status.template read<typename Regs::IcStatus::Tfnf>();
  }

  [[nodiscard]] I2cSlaveRxByte slave_read_byte() noexcept {
    using Cmd = typename Regs::IcDataCmd;
    const auto raw = regs_.ic_data_cmd.read();
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      using Status = typename Regs::IcStatus;
      mmio::simulate_hw_state(regs_.ic_status, regs_.ic_status.read() & ~Status::Rfne::shifted_mask);
    }
    return I2cSlaveRxByte{
        .data = static_cast<std::uint8_t>(Cmd::Dat::extract(raw)),
        .first_data_byte = Cmd::FirstDataByte::extract(raw),
    };
  }

  void slave_write_byte(std::uint8_t byte) noexcept {
    using Cmd = typename Regs::IcDataCmd;
    regs_.ic_data_cmd.write(Cmd::Dat::value(byte));
  }

  [[nodiscard]] std::uint32_t read_intr_stat() const noexcept { return regs_.ic_intr_stat.read(); }

  void clear_rd_req() noexcept {
    (void)regs_.ic_clr_rd_req.read();
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      using Intr = typename Regs::IcIntrStat;
      mmio::simulate_hw_state(regs_.ic_intr_stat, regs_.ic_intr_stat.read() & ~Intr::RRdReq::shifted_mask);
    }
  }

  void clear_tx_abrt() noexcept {
    (void)regs_.ic_clr_tx_abrt.read();
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      using Intr = typename Regs::IcIntrStat;
      mmio::simulate_hw_state(regs_.ic_intr_stat, regs_.ic_intr_stat.read() & ~Intr::RTxAbrt::shifted_mask);
      mmio::simulate_hw_state(regs_.ic_tx_abrt_source, 0u);
    }
  }

  void clear_stop_det() noexcept {
    (void)regs_.ic_clr_stop_det.read();
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      using Intr = typename Regs::IcIntrStat;
      mmio::simulate_hw_state(regs_.ic_intr_stat, regs_.ic_intr_stat.read() & ~Intr::RStopDet::shifted_mask);
    }
  }

  void clear_restart_det() noexcept {
    (void)regs_.ic_clr_restart_det.read();
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      using Intr = typename Regs::IcIntrStat;
      mmio::simulate_hw_state(regs_.ic_intr_stat, regs_.ic_intr_stat.read() & ~Intr::RRestartDet::shifted_mask);
    }
  }

  void clear_all_intr() noexcept {
    (void)regs_.ic_clr_intr.read();
    (void)regs_.ic_clr_restart_det.read();
    if constexpr (std::is_same_v<AtomicOps, mmio::SimulatedRp2040AtomicOps>) {
      mmio::simulate_hw_state(regs_.ic_intr_stat, 0u);
      mmio::simulate_hw_state(regs_.ic_tx_abrt_source, 0u);
    }
  }

  template <typename WaitFn = void (*)()>
  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write(std::uint8_t addr7, std::span<const std::byte> data,
                                                                    WaitFn&& on_wait) noexcept {
    if (!is_enabled()) {
      return std::unexpected(drivers::BusError::NotEnabled);
    }
    if (addr7 >= 0x80u || data.empty()) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }

    if (!prepare_target(addr7, on_wait)) {
      return std::unexpected(abort_on_timeout());
    }

    using Cmd = typename Regs::IcDataCmd;
    using RawIntr = typename Regs::IcRawIntrStat;
    using Status = typename Regs::IcStatus;

    for (auto i = std::size_t{0u}; i < data.size(); ++i) {
      while (!regs_.ic_status.template read<typename Status::Tfnf>()) {
        if (const auto err = check_abort()) {
          return std::unexpected(*err);
        }
        if (!wait_step(on_wait)) {
          return std::unexpected(abort_on_timeout());
        }
      }
      if (const auto err = check_abort()) {
        return std::unexpected(*err);
      }
      const auto is_last = (i + 1u == data.size());
      regs_.ic_data_cmd.write(Cmd::Dat::value(std::to_integer<std::uint8_t>(data[i])), Cmd::Cmd::value(false),
                              Cmd::Stop::value(is_last));
    }

    // Wait for TX FIFO to drain or TX_ABRT
    while (!regs_.ic_raw_intr_stat.template read<typename RawIntr::TxEmpty>()) {
      if (const auto err = check_abort()) {
        return std::unexpected(*err);
      }
      if (!wait_step(on_wait)) {
        return std::unexpected(abort_on_timeout());
      }
    }
    while (regs_.ic_status.template read<typename Status::MstActivity>()) {
      if (const auto err = check_abort()) {
        return std::unexpected(*err);
      }
      if (!wait_step(on_wait)) {
        return std::unexpected(abort_on_timeout());
      }
    }
    if (const auto err = check_abort()) {
      return std::unexpected(*err);
    }
    return data.size();
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write(std::uint8_t addr7,
                                                                    std::span<const std::byte> data) noexcept {
    return write(addr7, data, [] {});
  }

  template <typename WaitFn = void (*)()>
  [[nodiscard]] std::expected<std::size_t, drivers::BusError> read(std::uint8_t addr7, std::span<std::byte> dst,
                                                                   WaitFn&& on_wait) noexcept {
    if (!is_enabled()) {
      return std::unexpected(drivers::BusError::NotEnabled);
    }
    if (addr7 >= 0x80u || dst.empty()) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }

    if (!prepare_target(addr7, on_wait)) {
      return std::unexpected(abort_on_timeout());
    }

    using Cmd = typename Regs::IcDataCmd;
    using Status = typename Regs::IcStatus;

    for (auto i = std::size_t{0u}; i < dst.size(); ++i) {
      while (!regs_.ic_status.template read<typename Status::Tfnf>()) {
        if (const auto err = check_abort()) {
          return std::unexpected(*err);
        }
        if (!wait_step(on_wait)) {
          return std::unexpected(abort_on_timeout());
        }
      }
      if (const auto err = check_abort()) {
        return std::unexpected(*err);
      }
      const auto is_last = (i + 1u == dst.size());
      regs_.ic_data_cmd.write(Cmd::Cmd::value(true), Cmd::Stop::value(is_last));

      while (!regs_.ic_status.template read<typename Status::Rfne>()) {
        if (const auto err = check_abort()) {
          return std::unexpected(*err);
        }
        if (!wait_step(on_wait)) {
          return std::unexpected(abort_on_timeout());
        }
      }
      if (const auto err = check_abort()) {
        return std::unexpected(*err);
      }
      dst[i] = static_cast<std::byte>(regs_.ic_data_cmd.read() & 0xffu);
    }
    while (regs_.ic_status.template read<typename Status::MstActivity>()) {
      if (const auto err = check_abort()) {
        return std::unexpected(*err);
      }
      if (!wait_step(on_wait)) {
        return std::unexpected(abort_on_timeout());
      }
    }
    if (const auto err = check_abort()) {
      return std::unexpected(*err);
    }
    return dst.size();
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> read(std::uint8_t addr7,
                                                                   std::span<std::byte> dst) noexcept {
    return read(addr7, dst, [] {});
  }

  template <typename WaitFn = void (*)()>
  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write_read(std::uint8_t addr7,
                                                                         std::span<const std::byte> tx,
                                                                         std::span<std::byte> rx,
                                                                         WaitFn&& on_wait) noexcept {
    if (!is_enabled()) {
      return std::unexpected(drivers::BusError::NotEnabled);
    }
    if (addr7 >= 0x80u || tx.empty() || rx.empty()) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }

    if (!prepare_target(addr7, on_wait)) {
      return std::unexpected(abort_on_timeout());
    }

    using Cmd = typename Regs::IcDataCmd;
    using Status = typename Regs::IcStatus;

    for (auto i = std::size_t{0u}; i < tx.size(); ++i) {
      while (!regs_.ic_status.template read<typename Status::Tfnf>()) {
        if (const auto err = check_abort()) {
          return std::unexpected(*err);
        }
        if (!wait_step(on_wait)) {
          return std::unexpected(abort_on_timeout());
        }
      }
      if (const auto err = check_abort()) {
        return std::unexpected(*err);
      }
      regs_.ic_data_cmd.write(Cmd::Dat::value(std::to_integer<std::uint8_t>(tx[i])), Cmd::Cmd::value(false),
                              Cmd::Stop::value(false), Cmd::Restart::value(false));
    }

    for (auto i = std::size_t{0u}; i < rx.size(); ++i) {
      while (!regs_.ic_status.template read<typename Status::Tfnf>()) {
        if (const auto err = check_abort()) {
          return std::unexpected(*err);
        }
        if (!wait_step(on_wait)) {
          return std::unexpected(abort_on_timeout());
        }
      }
      if (const auto err = check_abort()) {
        return std::unexpected(*err);
      }
      const auto is_first = (i == 0u);
      const auto is_last = (i + 1u == rx.size());
      regs_.ic_data_cmd.write(Cmd::Cmd::value(true), Cmd::Restart::value(is_first), Cmd::Stop::value(is_last));

      while (!regs_.ic_status.template read<typename Status::Rfne>()) {
        if (const auto err = check_abort()) {
          return std::unexpected(*err);
        }
        if (!wait_step(on_wait)) {
          return std::unexpected(abort_on_timeout());
        }
      }
      if (const auto err = check_abort()) {
        return std::unexpected(*err);
      }
      rx[i] = static_cast<std::byte>(regs_.ic_data_cmd.read() & 0xffu);
    }
    while (regs_.ic_status.template read<typename Status::MstActivity>()) {
      if (const auto err = check_abort()) {
        return std::unexpected(*err);
      }
      if (!wait_step(on_wait)) {
        return std::unexpected(abort_on_timeout());
      }
    }
    if (const auto err = check_abort()) {
      return std::unexpected(*err);
    }
    return rx.size();
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write_read(std::uint8_t addr7,
                                                                         std::span<const std::byte> tx,
                                                                         std::span<std::byte> rx) noexcept {
    return write_read(addr7, tx, rx, [] {});
  }

  template <typename WaitFn = void (*)()>
  [[nodiscard]] std::expected<bool, drivers::BusError> probe(std::uint8_t addr7, WaitFn&& on_wait) noexcept {
    if (addr7 >= 0x80u) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    if (!is_enabled()) {
      return std::unexpected(drivers::BusError::NotEnabled);
    }
    if (is_reserved_addr(addr7)) {
      return false;
    }

    auto dummy = std::array<std::byte, 1>{};
    const auto res = read(addr7, dummy, on_wait);
    if (res.has_value()) {
      return true;
    }
    if (res.error() == drivers::BusError::NackAddress) {
      return false;
    }
    return std::unexpected(res.error());
  }

  [[nodiscard]] std::expected<bool, drivers::BusError> probe(std::uint8_t addr7) noexcept {
    return probe(addr7, [] {});
  }

  template <typename Callback, typename WaitFn = void (*)()>
  [[nodiscard]] std::expected<std::size_t, drivers::BusError> scan_bus(Callback&& on_found, WaitFn&& on_wait) noexcept {
    if (!is_enabled()) {
      return std::unexpected(drivers::BusError::NotEnabled);
    }
    auto found = std::size_t{0u};
    for (auto addr = std::uint8_t{0u}; addr < 0x80u; ++addr) {
      if (is_reserved_addr(addr)) {
        continue;
      }
      const auto present = probe(addr, on_wait);
      if (!present.has_value()) {
        return std::unexpected(present.error());
      }
      if (*present) {
        on_found(addr);
        ++found;
      }
    }
    return found;
  }

  template <typename Callback>
  [[nodiscard]] std::expected<std::size_t, drivers::BusError> scan_bus(Callback&& on_found) noexcept {
    return scan_bus(on_found, [] {});
  }

  [[nodiscard]] Regs& regs() noexcept { return regs_; }
  [[nodiscard]] const Regs& regs() const noexcept { return regs_; }

 private:
  // The caller gave up: ask the controller to abort the transfer (it finishes the byte on the wire, then releases the
  // bus with a STOP) so SCL is not left held. The abort bit clears itself in hardware; the wait is bounded anyway.
  template <unsigned SdaPin, unsigned SclPin>
  static void mux_pins(GpioPin<SdaPin, AtomicOps>& sda, GpioPin<SclPin, AtomicOps>& scl,
                       const I2cConfig& cfg) noexcept {
    const auto pull = cfg.internal_pull_ups ? Pull::Up : Pull::None;
    sda.set_pulls(pull).set_function(GpioFunction::I2c);
    scl.set_pulls(pull).set_function(GpioFunction::I2c);
  }

  [[nodiscard]] drivers::BusError abort_on_timeout() noexcept {
    using En = typename Regs::IcEnable;
    regs_.ic_enable.template set<typename En::Abort>();
    for (auto spin = 0u; spin < 1000u && regs_.ic_enable.template read<typename En::Abort>(); ++spin) {
    }
    clear_tx_abrt();
    return drivers::BusError::Timeout;
  }

  template <typename WaitFn>
  [[nodiscard]] static bool wait_step(WaitFn& on_wait) noexcept {
    if constexpr (std::is_convertible_v<std::invoke_result_t<WaitFn&>, bool>) {
      return static_cast<bool>(on_wait());
    } else {
      on_wait();
      return true;
    }
  }

  template <typename WaitFn>
  [[nodiscard]] bool prepare_target(std::uint8_t addr7, WaitFn& on_wait) noexcept {
    using En = typename Regs::IcEnable;
    using EnStat = typename Regs::IcEnableStatus;
    regs_.ic_enable.template clear<typename En::Enable>();
    while (regs_.ic_enable_status.template read<typename EnStat::IcEn>()) {
      if (!wait_step(on_wait)) {
        return false;
      }
    }
    regs_.ic_tar.write(Regs::IcTar::IcTarField::value(addr7));
    regs_.ic_enable.template set<typename En::Enable>();
    return true;
  }

  [[nodiscard]] std::expected<void, drivers::BusError> check_abort_result() noexcept {
    using Abrt = typename Regs::IcTxAbrtSource;
    const auto src = regs_.ic_tx_abrt_source.read();
    if (src == 0u) {
      return {};
    }
    clear_tx_abrt();
    if ((src & Abrt::ArbLost::shifted_mask) != 0u) {
      return std::unexpected(drivers::BusError::ArbitrationLost);
    }
    if ((src & Abrt::Abrt7bAddrNoack::shifted_mask) != 0u) {
      return std::unexpected(drivers::BusError::NackAddress);
    }
    return std::unexpected(drivers::BusError::NackData);
  }

  [[nodiscard]] std::optional<drivers::BusError> check_abort() noexcept {
    const auto res = check_abort_result();
    if (!res.has_value()) {
      return res.error();
    }
    return std::nullopt;
  }

  Regs& regs_;
};

static_assert(drivers::I2cBus<I2c<0>>);

}  // namespace rp2040::hal

#endif
