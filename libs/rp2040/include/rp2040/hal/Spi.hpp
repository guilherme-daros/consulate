#ifndef CONSULATE_RP2040_HAL_SPI_HPP
#define CONSULATE_RP2040_HAL_SPI_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <type_traits>

#include "drivers/Concepts.hpp"
#include "mmio/Ops.hpp"
#include "rp2040/AtomicOps.hpp"
#include "rp2040/PinMap.hpp"
#include "rp2040/hal/Gpio.hpp"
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

enum class SpiIrq : std::uint32_t {
  RxOverrun = 1u << 0u,
  RxTimeout = 1u << 1u,
  RxHalfFull = 1u << 2u,
  TxHalfEmpty = 1u << 3u,
};

[[nodiscard]] constexpr std::uint32_t operator|(SpiIrq a, SpiIrq b) noexcept {
  return static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b);
}

[[nodiscard]] constexpr std::uint32_t operator|(std::uint32_t a, SpiIrq b) noexcept {
  return a | static_cast<std::uint32_t>(b);
}

[[nodiscard]] constexpr std::uint32_t operator|(SpiIrq a, std::uint32_t b) noexcept {
  return static_cast<std::uint32_t>(a) | b;
}

struct SpiConfig {
  std::uint32_t baudrate_hz = 1'000'000u;
  std::uint32_t peri_clock_hz = 125'000'000u;
  SpiMode mode = SpiMode::Mode0;
  std::uint8_t data_bits = 8u;  // 4..16
  bool slave = false;
};

struct SpiDividers {
  std::uint8_t prescale = 2u;  // SSPCPSR even 2..254
  std::uint16_t postdiv = 1u;  // SCR + 1 (1..256)
  std::uint32_t actual_hz = 0u;
};

[[nodiscard]] constexpr SpiDividers compute_spi_dividers(std::uint32_t peri_clock_hz,
                                                         std::uint32_t target_baud_hz) noexcept {
  if (peri_clock_hz == 0u || target_baud_hz == 0u) {
    return {};
  }
  // Find smallest even prescale (2..254) such that peri_clock / (prescale * 256) <= target_baud.
  auto prescale = std::uint32_t{2u};
  for (; prescale <= 254u; prescale += 2u) {
    if (peri_clock_hz <= static_cast<std::uint64_t>(prescale) * 256u * target_baud_hz) {
      break;
    }
  }
  if (prescale > 254u) {
    prescale = 254u;
  }

  auto postdiv = std::uint32_t{256u};
  for (; postdiv > 1u; --postdiv) {
    if (peri_clock_hz / (prescale * (postdiv - 1u)) > target_baud_hz) {
      break;
    }
  }
  const auto actual = peri_clock_hz / (prescale * postdiv);
  return SpiDividers{
      .prescale = static_cast<std::uint8_t>(prescale),
      .postdiv = static_cast<std::uint16_t>(postdiv),
      .actual_hz = actual,
  };
}

template <unsigned Index, typename AtomicOps = rp2040::HwAtomicOps>
class Spi {
  static_assert(Index < 2u, "RP2040 only has SPI0 and SPI1");

 public:
  using Regs = regs::svd::Spi<AtomicOps>;

  constexpr Spi() noexcept
    requires std::is_same_v<AtomicOps, rp2040::HwAtomicOps>
      : regs_(regs::svd::spi<Index>()) {}

  constexpr explicit Spi(Regs& regs) noexcept : regs_(regs) {}

  Spi(const Spi&) = delete;
  Spi& operator=(const Spi&) = delete;

  Spi(Spi&&) noexcept = default;
  Spi& operator=(Spi&&) noexcept = default;

  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init(const SpiConfig& cfg = {}) noexcept {
    if (cfg.baudrate_hz == 0u || cfg.peri_clock_hz == 0u || cfg.baudrate_hz > cfg.peri_clock_hz || cfg.data_bits < 4u ||
        cfg.data_bits > 16u) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }
    if (cfg.slave &&
        static_cast<std::uint64_t>(cfg.peri_clock_hz) < 12u * static_cast<std::uint64_t>(cfg.baudrate_hz)) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }

    const auto divs = compute_spi_dividers(cfg.peri_clock_hz, cfg.baudrate_hz);
    if (divs.actual_hz == 0u) {
      return std::unexpected(drivers::BusError::InvalidArg);
    }

    using Cr0 = typename Regs::Sspcr0;
    using Cr1 = typename Regs::Sspcr1;
    using Cpsr = typename Regs::Sspcpsr;
    using Dmacr = typename Regs::Sspdmacr;

    regs_.sspcr1.template clear<typename Cr1::Sse>();

    regs_.sspcpsr.write(Cpsr::Cpsdvsr::value(divs.prescale));

    const auto cpol = (static_cast<std::uint8_t>(cfg.mode) & 0x2u) != 0u;
    const auto cpha = (static_cast<std::uint8_t>(cfg.mode) & 0x1u) != 0u;
    regs_.sspcr0.write(Cr0::Dss::value(static_cast<std::uint32_t>(cfg.data_bits - 1u)), Cr0::Frf::value(0u),
                       Cr0::Spo::value(cpol), Cr0::Sph::value(cpha),
                       Cr0::Scr::value(static_cast<std::uint32_t>(divs.postdiv - 1u)));

    regs_.sspcr1.modify(Cr1::Ms::value(cfg.slave), Cr1::Sod::value(false));
    regs_.sspdmacr.template set<typename Dmacr::Txdmae, typename Dmacr::Rxdmae>();
    regs_.sspcr1.template set<typename Cr1::Sse>();

    return divs.actual_hz;
  }

  // PL022 slave clocking constraint: peripheral clock must be >= 12x external SCK rate.
  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init_slave(const SpiConfig& cfg = {}) noexcept {
    auto slave_cfg = cfg;
    slave_cfg.slave = true;
    return init(slave_cfg);
  }

  // Pin-aware setup. The pins are typed, so only this block's pads compile. The pad is picked by pin % 4 (0 RX, 1 CSn,
  // 2 SCK, 3 TX); SPI0 is on GP0-7 and GP16-23, SPI1 on GP8-15 and GP24-29 (RP2040 datasheet, GPIO function table).
  // "TX" and "RX" are the block's own pads: TX is MOSI and RX is MISO as a master, the other way round as a slave.
  // init(sck, tx, rx) is a master: it sets `cfg.slave` to false and leaves chip select to you (a plain GPIO).
  // The pins are muxed to the SPI function (pull settings are left as they are) after the block is configured, so
  // nothing is touched when `cfg` is invalid.
  template <unsigned SckPin, unsigned TxPin, unsigned RxPin>
    requires(pinmap::is_spi_sck(SckPin, Index) && pinmap::is_spi_tx(TxPin, Index) && pinmap::is_spi_rx(RxPin, Index))
  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init(GpioPin<SckPin, AtomicOps>& sck,
                                                                     GpioPin<TxPin, AtomicOps>& tx,
                                                                     GpioPin<RxPin, AtomicOps>& rx,
                                                                     const SpiConfig& cfg = {}) noexcept {
    auto master_cfg = cfg;
    master_cfg.slave = false;
    const auto result = init(master_cfg);
    if (result.has_value()) {
      mux_pins(sck, tx, rx);
    }
    return result;
  }

  // As a slave the hardware chip-select pad (CSn) is used too.
  template <unsigned SckPin, unsigned TxPin, unsigned RxPin, unsigned CsnPin>
    requires(pinmap::is_spi_sck(SckPin, Index) && pinmap::is_spi_tx(TxPin, Index) && pinmap::is_spi_rx(RxPin, Index) &&
             pinmap::is_spi_csn(CsnPin, Index))
  [[nodiscard]] std::expected<std::uint32_t, drivers::BusError> init_slave(GpioPin<SckPin, AtomicOps>& sck,
                                                                           GpioPin<TxPin, AtomicOps>& tx,
                                                                           GpioPin<RxPin, AtomicOps>& rx,
                                                                           GpioPin<CsnPin, AtomicOps>& csn,
                                                                           const SpiConfig& cfg = {}) noexcept {
    const auto result = init_slave(cfg);
    if (result.has_value()) {
      mux_pins(sck, tx, rx);
      csn.set_function(GpioFunction::Spi);
    }
    return result;
  }

  // The data register, as a DMA source or destination (DmaDreq::Spi0Tx/Rx, Spi1Tx/Rx). init() leaves DMA requests on.
  [[nodiscard]] std::uintptr_t data_reg_addr() const noexcept { return reinterpret_cast<std::uintptr_t>(&regs_.sspdr); }

  void deinit() noexcept { regs_.sspcr1.template clear<typename Regs::Sspcr1::Sse>(); }

  void set_loopback(bool enable) noexcept { regs_.sspcr1.modify(Regs::Sspcr1::Lbm::value(enable)); }

  [[nodiscard]] bool is_enabled() const noexcept { return regs_.sspcr1.template read<typename Regs::Sspcr1::Sse>(); }
  [[nodiscard]] bool is_busy() const noexcept { return regs_.sspsr.template read<typename Regs::Sspsr::Bsy>(); }
  [[nodiscard]] bool is_writable() const noexcept { return regs_.sspsr.template read<typename Regs::Sspsr::Tnf>(); }
  [[nodiscard]] bool is_readable() const noexcept { return regs_.sspsr.template read<typename Regs::Sspsr::Rne>(); }

  [[nodiscard]] bool try_write_byte(std::uint8_t byte) noexcept {
    if (!is_writable()) {
      return false;
    }
    regs_.sspdr.write_raw(byte);
    return true;
  }

  [[nodiscard]] std::optional<std::uint8_t> try_read_byte() noexcept {
    if (!is_readable()) {
      return std::nullopt;
    }
    const auto byte = static_cast<std::uint8_t>(regs_.sspdr.read() & 0xffu);
    if constexpr (std::is_same_v<AtomicOps, mmio::MemoryOps>) {
      using Sr = typename Regs::Sspsr;
      mmio::simulate_hw_state(regs_.sspsr, regs_.sspsr.read() & ~Sr::Rne::shifted_mask);
    }
    return byte;
  }

  std::size_t drain_rx() noexcept {
    auto drained = std::size_t{0u};
    while (try_read_byte().has_value()) {
      ++drained;
    }
    return drained;
  }

  void set_irq_enabled(std::uint32_t mask, bool enabled) noexcept {
    constexpr auto kValidMask = std::uint32_t{0x0fu};
    const auto bits = mask & kValidMask;
    if (enabled) {
      regs_.sspimsc.set_mask(bits);
    } else {
      regs_.sspimsc.clear_mask(bits);
    }
  }

  void set_irq_enabled(SpiIrq irq, bool enabled) noexcept { set_irq_enabled(static_cast<std::uint32_t>(irq), enabled); }

  [[nodiscard]] std::uint32_t masked_irq_status() const noexcept { return regs_.sspmis.read(); }

  void clear_irqs(std::uint32_t mask) noexcept {
    constexpr auto kClearableMask = std::uint32_t{0x03u};
    const auto bits = mask & kClearableMask;
    regs_.sspicr.clear_flags_mask(bits);
    if constexpr (std::is_same_v<AtomicOps, mmio::MemoryOps>) {
      mmio::simulate_hw_state(regs_.sspmis, regs_.sspmis.read() & ~bits);
      mmio::simulate_hw_state(regs_.sspris, regs_.sspris.read() & ~bits);
    }
  }

  void clear_irqs(SpiIrq irq) noexcept { clear_irqs(static_cast<std::uint32_t>(irq)); }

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
    std::size_t rx_remaining = len;
    std::size_t tx_remaining = len;

    while (rx_remaining > 0u || tx_remaining > 0u) {
      const auto sent = send_next(tx, len, tx_remaining, rx_remaining);
      const auto received = receive_next(rx, len, rx_remaining);
      if (!sent && !received) {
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
  // Without data to send the line stays high; without room for what comes in it is dropped.
  [[nodiscard]] static std::uint8_t byte_to_send(std::span<const std::byte> tx, std::size_t index) noexcept {
    return index < tx.size() ? std::to_integer<std::uint8_t>(tx[index]) : std::uint8_t{0xffu};
  }

  static void keep_received(std::span<std::byte> rx, std::size_t index, std::byte value) noexcept {
    if (index < rx.size()) {
      rx[index] = value;
    }
  }

  // Only as much is under way as the receive FIFO can hold.
  [[nodiscard]] bool send_next(std::span<const std::byte> tx, std::size_t len, std::size_t& tx_remaining,
                               std::size_t rx_remaining) noexcept {
    constexpr std::size_t kFifoDepth = 8u;
    if (tx_remaining == 0u || !is_writable() || (rx_remaining - tx_remaining) >= kFifoDepth) {
      return false;
    }
    regs_.sspdr.write_raw(byte_to_send(tx, len - tx_remaining));
    --tx_remaining;
    return true;
  }

  [[nodiscard]] bool receive_next(std::span<std::byte> rx, std::size_t len, std::size_t& rx_remaining) noexcept {
    if (rx_remaining == 0u || !is_readable()) {
      return false;
    }
    keep_received(rx, len - rx_remaining, static_cast<std::byte>(regs_.sspdr.read() & 0xffu));
    --rx_remaining;
    return true;
  }

  template <unsigned SckPin, unsigned TxPin, unsigned RxPin>
  static void mux_pins(GpioPin<SckPin, AtomicOps>& sck, GpioPin<TxPin, AtomicOps>& tx,
                       GpioPin<RxPin, AtomicOps>& rx) noexcept {
    sck.set_function(GpioFunction::Spi);
    tx.set_function(GpioFunction::Spi);
    rx.set_function(GpioFunction::Spi);
  }

  Regs& regs_;
};

static_assert(drivers::SpiBus<Spi<0>>);

}  // namespace rp2040::hal

#endif
