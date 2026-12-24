#ifndef CONSULATE_RP2040_HAL_UART_HPP
#define CONSULATE_RP2040_HAL_UART_HPP

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "rp2040/PinMap.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/regs/svd/Uart.hpp"

// Higher-level RP2040 PL011 UART driver modeled after pico-sdk's
// src/rp2_common/hardware_uart/uart.c and include/hardware/uart.h.

namespace rp2040::hal {

using regs::FifoLevel;
using regs::StopBits;
using regs::WordLength;

enum class Parity {
  None,
  Odd,
  Even,
};

struct UartConfig {
  std::uint32_t baudrate = 115200;
  WordLength word_length = WordLength::Bits8;
  StopBits stop_bits = StopBits::One;
  Parity parity = Parity::None;
  bool fifo_enabled = true;
  bool enable_dma_requests = true;
  bool rx_pull_up =
      false;  // only used by init(tx, rx): an unconnected RX line then reads high (pads reset to pull-down)
};

// Decoded single RX frame from a single atomic read of UARTDR (avoids popping
// the hardware FIFO twice to inspect both data and error flags).
struct RxFrame {
  std::uint8_t data = 0;
  bool framing_error = false;
  bool parity_error = false;
  bool break_error = false;
  bool overrun_error = false;

  constexpr bool has_error() const noexcept { return framing_error || parity_error || break_error || overrun_error; }
};

// A UART platform that says which PL011 it drives (`static constexpr unsigned kInstance = 0u;` or 1) can check the pins
// handed to Uart::init(tx, rx) at compile time.
template <typename Platform>
concept UartPlatformWithInstance = requires {
  { Platform::kInstance } -> std::convertible_to<unsigned>;
};

template <typename AtomicOps, typename Platform>
class Uart {
 public:
  static constexpr std::string_view kLineEnding = "\r\n";
  using Regs = regs::svd::Uart<AtomicOps>;

  Uart(Regs& regs, Platform& platform) noexcept : regs_(regs), platform_(platform) {}

  Uart(const Uart&) = delete;
  Uart& operator=(const Uart&) = delete;

  // Mirrors pico-sdk uart_init(): reset, configure baud + format + FIFOs
  // while disabled, then enable UART TX/RX and DREQ signals.
  std::uint32_t init(const UartConfig& cfg = {}) noexcept {
    if (platform_.clock_hz() == 0) {
      return 0;
    }

    platform_.reset();
    platform_.unreset();

    const std::uint32_t actual_baud = set_baudrate(cfg.baudrate);

    regs_.lcr_h.modify(
        Regs::LcrH::Wlen::value(cfg.word_length), Regs::LcrH::Stp2::value(cfg.stop_bits),
        Regs::LcrH::Pen::value(cfg.parity != Parity::None),
        Regs::LcrH::Eps::value(cfg.parity == Parity::Even ? regs::ParitySelect::Even : regs::ParitySelect::Odd),
        Regs::LcrH::Fen::value(cfg.fifo_enabled));

    regs_.cr.write(Regs::Cr::Uarten::enable(), Regs::Cr::Txe::enable(), Regs::Cr::Rxe::enable());

    if (cfg.enable_dma_requests) {
      regs_.dmacr.write(Regs::Dmacr::Txdmae::enable(), Regs::Dmacr::Rxdmae::enable());
    }

    return actual_baud;
  }

  // Pin-aware setup: TX and RX are muxed to the UART function (before the UART is enabled, so the receiver never sees
  // an unconnected line), then init(cfg). Needs `Platform::kInstance`, and the pins must be that UART's: UART0 takes TX
  // on GP0, 12, 16, 28 and RX on GP1, 13, 17, 29; UART1 takes TX on GP4, 8, 20, 24 and RX on GP5, 9, 21, 25 (RP2040
  // datasheet, GPIO function table). Any other pin does not compile. Returns what init(cfg) returns (the actual baud
  // rate, 0 when the clock is stopped or `cfg.baudrate` is 0, in which case the pins are left alone).
  template <unsigned TxPin, unsigned RxPin>
    requires(UartPlatformWithInstance<Platform> && pinmap::is_uart_tx(TxPin, Platform::kInstance) &&
             pinmap::is_uart_rx(RxPin, Platform::kInstance))
  std::uint32_t init(GpioPin<TxPin, AtomicOps>& tx, GpioPin<RxPin, AtomicOps>& rx,
                     const UartConfig& cfg = {}) noexcept {
    if (platform_.clock_hz() == 0u || cfg.baudrate == 0u) {
      return 0u;
    }
    if (cfg.rx_pull_up) {
      rx.set_pulls(Pull::Up);
    }
    tx.set_function(GpioFunction::Uart);
    rx.set_function(GpioFunction::Uart);
    return init(cfg);
  }

  void deinit() noexcept { platform_.reset(); }

  std::uint32_t set_baudrate(std::uint32_t baudrate) noexcept {
    if (baudrate == 0) {
      return 0;
    }

    const std::uint32_t clk = platform_.clock_hz();
    const std::uint32_t baud_rate_div = (8u * clk / baudrate) + 1u;
    std::uint32_t ibrd = baud_rate_div >> 7;
    std::uint32_t fbrd = 0;

    if (ibrd == 0) {
      ibrd = 1;
    } else if (ibrd >= 65535u) {
      ibrd = 65535u;
    } else {
      fbrd = (baud_rate_div & 0x7fu) >> 1;
    }

    regs_.ibrd.write(Regs::Ibrd::BaudDivint::value(ibrd));
    regs_.fbrd.write(Regs::Fbrd::BaudDivfrac::value(fbrd));

    // PL011 requires an LCR_H write to latch updated IBRD/FBRD divisors.
    {
      LcrGuard guard(*this);
      regs_.lcr_h.write_raw(regs_.lcr_h.read());
    }

    return (4u * clk) / (64u * ibrd + fbrd);
  }

  void set_format(WordLength word_length, StopBits stop_bits, Parity parity) noexcept {
    LcrGuard guard(*this);
    regs_.lcr_h.modify(
        Regs::LcrH::Wlen::value(word_length), Regs::LcrH::Stp2::value(stop_bits),
        Regs::LcrH::Pen::value(parity != Parity::None),
        Regs::LcrH::Eps::value(parity == Parity::Even ? regs::ParitySelect::Even : regs::ParitySelect::Odd));
  }

  void set_fifo_enabled(bool enabled) noexcept {
    LcrGuard guard(*this);
    regs_.lcr_h.modify(Regs::LcrH::Fen::value(enabled));
  }

  void set_break(bool enabled) noexcept {
    LcrGuard guard(*this);
    regs_.lcr_h.modify(Regs::LcrH::Brk::value(enabled));
  }

  void set_hw_flow(bool cts, bool rts) noexcept {
    regs_.cr.modify(Regs::Cr::Ctsen::value(cts), Regs::Cr::Rtsen::value(rts));
  }

  void set_loopback(bool enabled) noexcept {
    if (enabled) {
      regs_.cr.template set<typename Regs::Cr::Lbe>();
    } else {
      regs_.cr.template clear<typename Regs::Cr::Lbe>();
    }
  }

  void set_irqs_enabled(bool rx_has_data, bool tx_needs_data) noexcept {
    regs_.imsc.write(Regs::Imsc::Txim::value(tx_needs_data), Regs::Imsc::Rxim::value(rx_has_data),
                     Regs::Imsc::Rtim::value(rx_has_data));

    if (rx_has_data) {
      regs_.ifls.modify(Regs::Ifls::Rxiflsel::value(FifoLevel::Eighth));
    }
    if (tx_needs_data) {
      regs_.ifls.modify(Regs::Ifls::Txiflsel::value(FifoLevel::Eighth));
    }
  }

  template <typename... IcrFlags>
  void clear_irqs() noexcept {
    regs_.icr.template clear_flags<IcrFlags...>();
  }

  bool is_enabled() const noexcept { return regs_.cr.template read<typename Regs::Cr::Uarten>(); }
  bool is_writable() const noexcept { return !regs_.fr.template read<typename Regs::Fr::Txff>(); }
  bool is_readable() const noexcept { return !regs_.fr.template read<typename Regs::Fr::Rxfe>(); }
  bool is_busy() const noexcept { return regs_.fr.template read<typename Regs::Fr::Busy>(); }

  void tx_wait_blocking() const noexcept {
    while (is_busy()) {
      platform_.tight_loop();
    }
  }

  void putc_raw(std::uint8_t byte) noexcept {
    while (!is_writable()) {
      platform_.tight_loop();
    }
    regs_.dr.write(Regs::Dr::Data::value(byte));
  }

  void write_blocking(const std::uint8_t* src, std::size_t len) noexcept {
    for (std::size_t i = 0; i < len; ++i) {
      putc_raw(src[i]);
    }
  }

  void puts(std::string_view text) noexcept {
    for (char c : text) {
      putc_raw(static_cast<std::uint8_t>(c));
    }
  }

  RxFrame read_frame_blocking() noexcept {
    while (!is_readable()) {
      platform_.tight_loop();
    }
    const std::uint32_t raw = regs_.dr.read();
    return RxFrame{
        static_cast<std::uint8_t>(Regs::Dr::Data::extract(raw)),
        Regs::Dr::Fe::extract(raw),
        Regs::Dr::Pe::extract(raw),
        Regs::Dr::Be::extract(raw),
        Regs::Dr::Oe::extract(raw),
    };
  }

  Regs& regs() noexcept { return regs_; }
  const Regs& regs() const noexcept { return regs_; }

 private:
  // RAII equivalent of pico-sdk's uart_disable_before_lcr_write().
  class LcrGuard {
   public:
    explicit LcrGuard(Uart& drv) noexcept : drv_(drv), cr_save_(drv.regs_.cr.read()) {
      if (Regs::Cr::Uarten::extract(cr_save_)) {
        drv_.regs_.cr.template clear<typename Regs::Cr::Uarten, typename Regs::Cr::Txe, typename Regs::Cr::Rxe>();

        const std::uint32_t cur_ibrd = drv_.regs_.ibrd.template read<typename Regs::Ibrd::BaudDivint>();
        const std::uint32_t cur_fbrd = drv_.regs_.fbrd.template read<typename Regs::Fbrd::BaudDivfrac>();

        const std::uint32_t brdiv_ratio = (64u * cur_ibrd + cur_fbrd) << 10;
        const std::uint32_t scaled_freq = drv_.platform_.clock_hz() / 3662u;
        if (scaled_freq != 0) {
          drv_.platform_.busy_wait_us(brdiv_ratio / scaled_freq);
        }
      }
    }

    ~LcrGuard() noexcept { drv_.regs_.cr.write_raw(cr_save_); }

    LcrGuard(const LcrGuard&) = delete;
    LcrGuard& operator=(const LcrGuard&) = delete;

   private:
    Uart& drv_;
    std::uint32_t cr_save_;
  };

  Regs& regs_;
  Platform& platform_;
};

}  // namespace rp2040::hal

#endif
