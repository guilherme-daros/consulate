#ifndef CONSULATE_RP2040_HAL_SPI_HPP
#define CONSULATE_RP2040_HAL_SPI_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "mmio/AtomicOps.hpp"
#include "rp2040/regs/svd/Spi.hpp"

// RP2040 ARM PL022 SPI0 / SPI1 HAL driver built on SVD-generated regs::svd::Spi.
// Satisfies drivers::SpiBus with std::expected + std::span<std::byte> I/O.

namespace rp2040::hal {

enum class SpiMode : std::uint8_t {
  Mode0 = 0,  // CPOL=0, CPHA=0
  Mode1 = 1,  // CPOL=0, CPHA=1
  Mode2 = 2,  // CPOL=1, CPHA=0
  Mode3 = 3,  // CPOL=1, CPHA=1
};

struct SpiConfig {
  std::uint32_t baudrate_hz = 1'000'000u;
  std::uint32_t peri_clock_hz = 125'000'000u;
  SpiMode mode = SpiMode::Mode0;
  std::uint8_t data_bits = 8u;  // 4..16
  bool slave = false;
};

struct SpiDividers {
  std::uint8_t prescale = 2u;  // SSPCPSR even 2..254
  std::uint8_t postdiv = 1u;   // SCR + 1 (1..256)
  std::uint32_t actual_hz = 0u;
};

[[nodiscard]] constexpr SpiDividers compute_spi_dividers(std::uint32_t peri_clock_hz,
                                                         std::uint32_t target_baud_hz) noexcept {
  if (peri_clock_hz == 0u || target_baud_hz == 0u) {
    return {};
  }
  // Find smallest even prescale (2..254) such that peri_clock / (prescale * 256) <= target_baud.
  std::uint32_t prescale = 2u;
  for (; prescale <= 254u; prescale += 2u) {
    if (peri_clock_hz < static_cast<std::uint64_t>(prescale + 2u) * 256u * target_baud_hz) {
      break;
    }
  }
  if (prescale > 254u) {
    prescale = 254u;
  }

  std::uint32_t postdiv = 256u;
  for (; postdiv > 1u; --postdiv) {
    if (peri_clock_hz / (prescale * (postdiv - 1u)) > target_baud_hz) {
      break;
    }
  }
  const std::uint32_t actual = peri_clock_hz / (prescale * postdiv);
  return SpiDividers{
      .prescale = static_cast<std::uint8_t>(prescale),
      .postdiv = static_cast<std::uint8_t>(postdiv),
      .actual_hz = actual,
  };
}

template <unsigned Index, typename AtomicOps = mmio::Rp2040AtomicOps>
class Spi {
  static_assert(Index < 2u, "RP2040 only has SPI0 and SPI1");

 public:
  using Regs = regs::svd::Spi<AtomicOps>;

  constexpr Spi() noexcept
    requires std::is_same_v<AtomicOps, mmio::Rp2040AtomicOps>
      : regs_(regs::svd::spi<Index>()) {}

  constexpr explicit Spi(Regs& regs) noexcept : regs_(regs) {}

  Spi(const Spi&) = delete;
  Spi& operator=(const Spi&) = delete;

  Spi(Spi&&) noexcept = default;
  Spi& operator=(Spi&&) noexcept = default;

  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init(const SpiConfig& cfg = {}) noexcept {
    if (cfg.baudrate_hz == 0u || cfg.peri_clock_hz == 0u || cfg.data_bits < 4u || cfg.data_bits > 16u) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }

    using Cr0 = typename Regs::Sspcr0;
    using Cr1 = typename Regs::Sspcr1;
    using Cpsr = typename Regs::Sspcpsr;
    using Dmacr = typename Regs::Sspdmacr;

    regs_.sspcr1.template clear<typename Cr1::Sse>();

    const SpiDividers divs = compute_spi_dividers(cfg.peri_clock_hz, cfg.baudrate_hz);
    regs_.sspcpsr.write(Cpsr::Cpsdvsr::value(divs.prescale));

    const bool cpol = (static_cast<std::uint8_t>(cfg.mode) & 0x2u) != 0u;
    const bool cpha = (static_cast<std::uint8_t>(cfg.mode) & 0x1u) != 0u;
    regs_.sspcr0.write(Cr0::Dss::value(static_cast<std::uint32_t>(cfg.data_bits - 1u)), Cr0::Frf::value(0u),
                       Cr0::Spo::value(cpol), Cr0::Sph::value(cpha),
                       Cr0::Scr::value(static_cast<std::uint32_t>(divs.postdiv - 1u)));

    regs_.sspcr1.modify(Cr1::Ms::value(cfg.slave));
    regs_.sspdmacr.template set<typename Dmacr::Txdmae, typename Dmacr::Rxdmae>();
    regs_.sspcr1.template set<typename Cr1::Sse>();

    return divs.actual_hz;
  }

  void deinit() noexcept { regs_.sspcr1.template clear<typename Regs::Sspcr1::Sse>(); }

  void set_loopback(bool enable) noexcept { regs_.sspcr1.modify(Regs::Sspcr1::Lbm::value(enable)); }

  [[nodiscard]] bool is_enabled() const noexcept { return regs_.sspcr1.template read<typename Regs::Sspcr1::Sse>(); }
  [[nodiscard]] bool is_busy() const noexcept { return regs_.sspsr.template read<typename Regs::Sspsr::Bsy>(); }
  [[nodiscard]] bool is_writable() const noexcept { return regs_.sspsr.template read<typename Regs::Sspsr::Tnf>(); }
  [[nodiscard]] bool is_readable() const noexcept { return regs_.sspsr.template read<typename Regs::Sspsr::Rne>(); }

  // Full-duplex transfer: clocks out tx bytes while capturing rx bytes simultaneously.
  // If tx and rx differ in length, both must match or one may be empty (tx-only / rx-only).
  template <typename WaitFn = void (*)()>
  [[nodiscard]] std::expected<std::size_t, drivers::BusError> transfer(std::span<const std::byte> tx,
                                                                       std::span<std::byte> rx,
                                                                       WaitFn&& on_wait) noexcept {
    if (!is_enabled()) {
      return std::unexpected(drivers::BusError::NotEnabled);
    }
    if (!tx.empty() && !rx.empty() && tx.size() != rx.size()) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }

    const std::size_t len = std::max(tx.size(), rx.size());
    constexpr std::size_t kFifoDepth = 8u;
    std::size_t rx_remaining = len;
    std::size_t tx_remaining = len;
    std::size_t tx_idx = 0u;
    std::size_t rx_idx = 0u;

    while (rx_remaining > 0u || tx_remaining > 0u) {
      bool progressed = false;
      if (tx_remaining > 0u && is_writable() && (rx_remaining - tx_remaining) < kFifoDepth) {
        const std::uint8_t out_byte = (tx_idx < tx.size()) ? std::to_integer<std::uint8_t>(tx[tx_idx++]) : 0xffu;
        regs_.sspdr.write_raw(out_byte);
        --tx_remaining;
        progressed = true;
      }
      if (rx_remaining > 0u && is_readable()) {
        const auto in_byte = static_cast<std::byte>(regs_.sspdr.read() & 0xffu);
        if (rx_idx < rx.size()) {
          rx[rx_idx++] = in_byte;
        }
        --rx_remaining;
        progressed = true;
      }
      if (!progressed) {
        on_wait();
      }
    }
    return len;
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> transfer(std::span<const std::byte> tx,
                                                                       std::span<std::byte> rx) noexcept {
    return transfer(tx, rx, [] {});
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> write(std::span<const std::byte> tx) noexcept {
    return transfer(tx, std::span<std::byte>{});
  }

  [[nodiscard]] std::expected<std::size_t, drivers::BusError> read(std::span<std::byte> rx) noexcept {
    return transfer(std::span<const std::byte>{}, rx);
  }

  [[nodiscard]] Regs& regs() noexcept { return regs_; }
  [[nodiscard]] const Regs& regs() const noexcept { return regs_; }

 private:
  Regs& regs_;
};

static_assert(drivers::SpiBus<Spi<0>>);

}  // namespace rp2040::hal

#endif
