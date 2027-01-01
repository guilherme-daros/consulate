#ifndef CONSULATE_RP2040_HAL_I2C_HPP
#define CONSULATE_RP2040_HAL_I2C_HPP

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "mmio/Ops.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/I2cInterrupts.hpp"
#include "rp2040/hal/I2cSetup.hpp"
#include "rp2040/hal/I2cTiming.hpp"
#include "rp2040/hal/I2cTransfer.hpp"
#include "rp2040/regs/svd/I2c.hpp"

// RP2040 Synopsys DW_apb_i2c (I2C0 / I2C1) HAL driver built on regs::svd::I2c.
// Satisfies drivers::I2cBus with std::expected + std::span<std::byte> I/O.

namespace rp2040::hal {

struct I2cSlaveRxByte {
  std::uint8_t data = 0u;
  bool first_data_byte = false;
};

template <unsigned Index, typename AtomicOps = rp2040::HwAtomicOps>
class I2c {
  static_assert(Index < 2u, "RP2040 only has I2C0 and I2C1");

 public:
  using Regs = regs::svd::I2c<AtomicOps>;

  constexpr I2c() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(regs::svd::i2c<Index>()) {}

  constexpr explicit I2c(Regs& regs) noexcept : regs_(regs) {}

  I2c(const I2c&) = delete;
  I2c& operator=(const I2c&) = delete;

  I2c(I2c&&) noexcept = default;
  I2c& operator=(I2c&&) noexcept = default;

  [[nodiscard]] static constexpr bool is_reserved_addr(std::uint8_t addr7) noexcept {
    return detail::i2c::is_reserved_addr(addr7);
  }

  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init(const I2cConfig& cfg = {}) noexcept {
    return detail::i2c::init_master(regs_, cfg);
  }

  [[nodiscard]] std::expected<void, drivers::BusError> init_slave(std::uint8_t own_addr7,
                                                                  const I2cConfig& cfg = {}) noexcept {
    return detail::i2c::init_slave(regs_, own_addr7, cfg);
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
    if (!detail::i2c::has_valid_timing(cfg)) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    detail::i2c::mux_pins(sda, scl, cfg);
    return init(cfg);
  }

  template <unsigned SdaPin, unsigned SclPin>
    requires(pinmap::is_i2c_sda(SdaPin, Index) && pinmap::is_i2c_scl(SclPin, Index))
  [[nodiscard]] std::expected<void, drivers::BusError> init_slave(std::uint8_t own_addr7,
                                                                  GpioPin<SdaPin, AtomicOps>& sda,
                                                                  GpioPin<SclPin, AtomicOps>& scl,
                                                                  const I2cConfig& cfg = {}) noexcept {
    if (!detail::i2c::is_valid_slave_addr(own_addr7) || !detail::i2c::has_valid_timing(cfg)) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    detail::i2c::mux_pins(sda, scl, cfg);
    return init_slave(own_addr7, cfg);
  }

  void deinit() noexcept { regs_.ic_enable.template clear<typename Regs::IcEnable::Enable>(); }

  [[nodiscard]] bool is_enabled() const noexcept { return detail::i2c::is_enabled(regs_); }

  [[nodiscard]] bool is_readable() const noexcept {
    return regs_.ic_status.template read<typename Regs::IcStatus::Rfne>();
  }

  [[nodiscard]] bool is_writable() const noexcept {
    return regs_.ic_status.template read<typename Regs::IcStatus::Tfnf>();
  }

  [[nodiscard]] I2cSlaveRxByte slave_read_byte() noexcept {
    using Cmd = typename Regs::IcDataCmd;
    const auto raw = regs_.ic_data_cmd.read();
    if constexpr (std::is_same_v<AtomicOps, mmio::MemoryOps>) {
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

  void clear_rd_req() noexcept { detail::i2c::clear_rd_req(regs_); }

  void clear_tx_abrt() noexcept { detail::i2c::clear_tx_abrt(regs_); }

  void clear_stop_det() noexcept { detail::i2c::clear_stop_det(regs_); }

  void clear_restart_det() noexcept { detail::i2c::clear_restart_det(regs_); }

  void clear_all_intr() noexcept { detail::i2c::clear_all_intr(regs_); }

  template <typename WaitFn = void (*)()>
  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write(std::uint8_t addr7, std::span<const std::byte> data,
                                                                    WaitFn&& on_wait) noexcept {
    return detail::i2c::write(regs_, addr7, data, on_wait);
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write(std::uint8_t addr7,
                                                                    std::span<const std::byte> data) noexcept {
    return write(addr7, data, [] {});
  }

  template <typename WaitFn = void (*)()>
  [[nodiscard]] std::expected<std::size_t, drivers::BusError> read(std::uint8_t addr7, std::span<std::byte> dst,
                                                                   WaitFn&& on_wait) noexcept {
    return detail::i2c::read(regs_, addr7, dst, on_wait);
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
    return detail::i2c::write_read(regs_, addr7, tx, rx, on_wait);
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write_read(std::uint8_t addr7,
                                                                         std::span<const std::byte> tx,
                                                                         std::span<std::byte> rx) noexcept {
    return write_read(addr7, tx, rx, [] {});
  }

  template <typename WaitFn = void (*)()>
  [[nodiscard]] std::expected<bool, drivers::BusError> probe(std::uint8_t addr7, WaitFn&& on_wait) noexcept {
    return detail::i2c::probe(regs_, addr7, on_wait);
  }

  [[nodiscard]] std::expected<bool, drivers::BusError> probe(std::uint8_t addr7) noexcept {
    return probe(addr7, [] {});
  }

  template <typename Callback, typename WaitFn = void (*)()>
  [[nodiscard]] std::expected<std::size_t, drivers::BusError> scan_bus(Callback&& on_found, WaitFn&& on_wait) noexcept {
    return detail::i2c::scan_bus(regs_, on_found, on_wait);
  }

  template <typename Callback>
  [[nodiscard]] std::expected<std::size_t, drivers::BusError> scan_bus(Callback&& on_found) noexcept {
    return scan_bus(on_found, [] {});
  }

  [[nodiscard]] Regs& regs() noexcept { return regs_; }
  [[nodiscard]] const Regs& regs() const noexcept { return regs_; }

 private:
  Regs& regs_;
};

static_assert(drivers::I2cBus<I2c<0>>);

}  // namespace rp2040::hal

#endif
