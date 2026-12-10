#ifndef CONSULATE_RP2040_HAL_I2C_HPP
#define CONSULATE_RP2040_HAL_I2C_HPP

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "mmio/AtomicOps.hpp"
#include "rp2040/regs/svd/I2c.hpp"

// RP2040 Synopsys DW_apb_i2c (I2C0 / I2C1) HAL driver built on regs::svd::I2c.
// Satisfies drivers::I2cBus with std::expected + std::span<std::byte> I/O.

namespace rp2040::hal {

struct I2cConfig {
  std::uint32_t baudrate_hz = 100'000u;
  std::uint32_t sys_clock_hz = 125'000'000u;
};

struct I2cTiming {
  std::uint16_t hcnt = 0u;
  std::uint16_t lcnt = 0u;
  std::uint8_t spklen = 1u;
  std::uint16_t sda_tx_hold = 1u;
  std::uint32_t actual_hz = 0u;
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

  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init(const I2cConfig& cfg = {}) noexcept {
    const I2cTiming timing = compute_i2c_timing(cfg.sys_clock_hz, cfg.baudrate_hz);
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

    regs_.ic_enable.template set<typename En::Enable>();
    return timing.actual_hz;
  }

  void deinit() noexcept { regs_.ic_enable.template clear<typename Regs::IcEnable::Enable>(); }

  [[nodiscard]] bool is_enabled() const noexcept {
    return regs_.ic_enable.template read<typename Regs::IcEnable::Enable>();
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

    set_target_address(addr7);

    using Cmd = typename Regs::IcDataCmd;
    using RawIntr = typename Regs::IcRawIntrStat;
    using Status = typename Regs::IcStatus;

    for (std::size_t i = 0; i < data.size(); ++i) {
      while (!regs_.ic_status.template read<typename Status::Tfnf>()) {
        if (auto err = check_abort()) {
          return std::unexpected(*err);
        }
        on_wait();
      }
      const bool is_last = (i + 1u == data.size());
      regs_.ic_data_cmd.write(Cmd::Dat::value(std::to_integer<std::uint8_t>(data[i])), Cmd::Cmd::value(false),
                              Cmd::Stop::value(is_last));
    }

    // Wait for TX FIFO to drain or TX_ABRT
    while (!regs_.ic_raw_intr_stat.template read<typename RawIntr::TxEmpty>()) {
      if (auto err = check_abort()) {
        return std::unexpected(*err);
      }
      on_wait();
    }
    if (auto err = check_abort()) {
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

    set_target_address(addr7);

    using Cmd = typename Regs::IcDataCmd;
    using Status = typename Regs::IcStatus;

    for (std::size_t i = 0; i < dst.size(); ++i) {
      while (!regs_.ic_status.template read<typename Status::Tfnf>()) {
        if (auto err = check_abort()) {
          return std::unexpected(*err);
        }
        on_wait();
      }
      const bool is_last = (i + 1u == dst.size());
      regs_.ic_data_cmd.write(Cmd::Cmd::value(true), Cmd::Stop::value(is_last));

      while (!regs_.ic_status.template read<typename Status::Rfne>()) {
        if (auto err = check_abort()) {
          return std::unexpected(*err);
        }
        on_wait();
      }
      dst[i] = static_cast<std::byte>(regs_.ic_data_cmd.read() & 0xffu);
    }
    return dst.size();
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> read(std::uint8_t addr7,
                                                                   std::span<std::byte> dst) noexcept {
    return read(addr7, dst, [] {});
  }

  [[nodiscard]] Regs& regs() noexcept { return regs_; }
  [[nodiscard]] const Regs& regs() const noexcept { return regs_; }

 private:
  void set_target_address(std::uint8_t addr7) noexcept {
    using En = typename Regs::IcEnable;
    regs_.ic_enable.template clear<typename En::Enable>();
    regs_.ic_tar.write(Regs::IcTar::IcTarField::value(addr7));
    regs_.ic_enable.template set<typename En::Enable>();
  }

  [[nodiscard]] std::expected<void, drivers::BusError> check_abort_result() noexcept {
    using Abrt = typename Regs::IcTxAbrtSource;
    const std::uint32_t src = regs_.ic_tx_abrt_source.read();
    if (src == 0u) {
      return {};
    }
    (void)regs_.ic_clr_tx_abrt.read();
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
