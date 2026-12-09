#ifndef PICO_RP2040_UARTDRIVER_HPP
#define PICO_RP2040_UARTDRIVER_HPP

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "rp2040/Uart.hpp"

// Higher-level RP2040 PL011 UART driver modeled after pico-sdk's
// src/rp2_common/hardware_uart/uart.c and include/hardware/uart.h,
// built on top of our typed MMIO register layer.

namespace rp2040 {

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

template <typename AtomicOps, typename Platform>
class UartDriver {
 public:
  using Hw = UartHw<AtomicOps>;

  UartDriver(Hw& hw, Platform& platform) noexcept : hw_(hw), platform_(platform) {}

  UartDriver(const UartDriver&) = delete;
  UartDriver& operator=(const UartDriver&) = delete;

  // Mirrors pico-sdk uart_init(): reset, configure baud + format + FIFOs
  // while disabled, then enable UART TX/RX and DREQ signals.
  // Returns the actual achieved baudrate (or 0 if clk_peri is stopped).
  std::uint32_t init(const UartConfig& cfg = {}) noexcept {
    if (platform_.clock_hz() == 0) {
      return 0;
    }

    platform_.reset();
    platform_.unreset();

    const std::uint32_t actual_baud = set_baudrate(cfg.baudrate);

    // UART is still disabled after reset, so LCR_H can be written directly
    // without the 15-baud-period drain delay.
    hw_.lcr_h.modify(Hw::LcrH::Wlen::value(cfg.word_length), Hw::LcrH::Stp2::value(cfg.stop_bits),
                     Hw::LcrH::Pen::value(cfg.parity != Parity::None),
                     Hw::LcrH::Eps::value(cfg.parity == Parity::Even ? ParitySelect::Even : ParitySelect::Odd),
                     Hw::LcrH::Fen::value(cfg.fifo_enabled));

    // Enable UART, TX, and RX in a single store
    hw_.cr.write(Hw::Cr::UartEn::enable(), Hw::Cr::TxE::enable(), Hw::Cr::RxE::enable());

    if (cfg.enable_dma_requests) {
      hw_.dmacr.write(Hw::Dmacr::TxDmaE::enable(), Hw::Dmacr::RxDmaE::enable());
    }

    return actual_baud;
  }

  // Mirrors pico-sdk uart_deinit()
  void deinit() noexcept { platform_.reset(); }

  // Mirrors pico-sdk uart_set_baudrate(): computes 16.6 fixed-point divisors,
  // writes IBRD/FBRD, and latches them with an LCR_H write under LcrGuard.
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

    hw_.ibrd.write(Hw::Ibrd::BaudDivInt::value(ibrd));
    hw_.fbrd.write(Hw::Fbrd::BaudDivFrac::value(fbrd));

    // PL011 requires an LCR_H write to latch updated IBRD/FBRD divisors.
    {
      LcrGuard guard(*this);
      hw_.lcr_h.write_raw(hw_.lcr_h.read());
    }

    return (4u * clk) / (64u * ibrd + fbrd);
  }

  // Mirrors pico-sdk uart_set_format(): safely pauses UART if enabled,
  // updates WLEN/STP2/PEN/EPS atomically, and restores CR on scope exit.
  void set_format(WordLength word_length, StopBits stop_bits, Parity parity) noexcept {
    LcrGuard guard(*this);
    hw_.lcr_h.modify(Hw::LcrH::Wlen::value(word_length), Hw::LcrH::Stp2::value(stop_bits),
                     Hw::LcrH::Pen::value(parity != Parity::None),
                     Hw::LcrH::Eps::value(parity == Parity::Even ? ParitySelect::Even : ParitySelect::Odd));
  }

  // Mirrors pico-sdk uart_set_fifo_enabled()
  void set_fifo_enabled(bool enabled) noexcept {
    LcrGuard guard(*this);
    hw_.lcr_h.modify(Hw::LcrH::Fen::value(enabled));
  }

  // Mirrors pico-sdk uart_set_break()
  void set_break(bool enabled) noexcept {
    LcrGuard guard(*this);
    hw_.lcr_h.modify(Hw::LcrH::Brk::value(enabled));
  }

  // Mirrors pico-sdk uart_set_hw_flow()
  void set_hw_flow(bool cts, bool rts) noexcept { hw_.cr.modify(Hw::Cr::CtsEn::value(cts), Hw::Cr::RtsEn::value(rts)); }

  // Mirrors pico-sdk uart_set_irqs_enabled(): enables RX+RT and/or TX IRQs
  // and sets minimum FIFO thresholds just like pico-sdk.
  void set_irqs_enabled(bool rx_has_data, bool tx_needs_data) noexcept {
    hw_.imsc.write(Hw::Imsc::TxIm::value(tx_needs_data), Hw::Imsc::RxIm::value(rx_has_data),
                   Hw::Imsc::RtIm::value(rx_has_data));

    if (rx_has_data) {
      hw_.ifls.modify(Hw::Ifls::RxIflSel::value(FifoLevel::Eighth));
    }
    if (tx_needs_data) {
      hw_.ifls.modify(Hw::Ifls::TxIflSel::value(FifoLevel::Eighth));
    }
  }

  // Write-1-to-Clear interrupt flags safely via UARTICR
  template <typename... IcrFlags>
  void clear_irqs() noexcept {
    hw_.icr.template clear_flags<IcrFlags...>();
  }

  // Status helpers mirroring hardware/uart.h
  bool is_enabled() const noexcept { return hw_.cr.template read<typename Hw::Cr::UartEn>(); }
  bool is_writable() const noexcept { return !hw_.fr.template read<typename Hw::Fr::TxFf>(); }
  bool is_readable() const noexcept { return !hw_.fr.template read<typename Hw::Fr::RxFe>(); }
  bool is_busy() const noexcept { return hw_.fr.template read<typename Hw::Fr::Busy>(); }

  void tx_wait_blocking() const noexcept {
    while (is_busy()) {
      platform_.tight_loop();
    }
  }

  void putc_raw(std::uint8_t byte) noexcept {
    while (!is_writable()) {
      platform_.tight_loop();
    }
    hw_.dr.write(Hw::Dr::Data::value(byte));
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
    // Single hardware read pops FIFO once and captures all error bits
    const std::uint32_t raw = hw_.dr.read();
    return RxFrame{
        static_cast<std::uint8_t>(Hw::Dr::Data::extract(raw)),
        Hw::Dr::Fe::extract(raw),
        Hw::Dr::Pe::extract(raw),
        Hw::Dr::Be::extract(raw),
        Hw::Dr::Oe::extract(raw),
    };
  }

  Hw& hw() noexcept { return hw_; }
  const Hw& hw() const noexcept { return hw_; }

 private:
  // RAII equivalent of pico-sdk's uart_disable_before_lcr_write():
  // PL011 requires disabling the UART and waiting ~15 baud periods for any
  // in-flight TX/RX character to drain before touching UARTLCR_H.
  class LcrGuard {
   public:
    explicit LcrGuard(UartDriver& drv) noexcept : drv_(drv), cr_save_(drv.hw_.cr.read()) {
      if (Hw::Cr::UartEn::extract(cr_save_)) {
        drv_.hw_.cr.template clear<typename Hw::Cr::UartEn, typename Hw::Cr::TxE, typename Hw::Cr::RxE>();

        const std::uint32_t cur_ibrd = drv_.hw_.ibrd.template read<typename Hw::Ibrd::BaudDivInt>();
        const std::uint32_t cur_fbrd = drv_.hw_.fbrd.template read<typename Hw::Fbrd::BaudDivFrac>();

        // Exact pico-sdk 16.6 fixed-point 15-baud-period delay math
        const std::uint32_t brdiv_ratio = (64u * cur_ibrd + cur_fbrd) << 10;
        const std::uint32_t scaled_freq = drv_.platform_.clock_hz() / 3662u;
        if (scaled_freq != 0) {
          drv_.platform_.busy_wait_us(brdiv_ratio / scaled_freq);
        }
      }
    }

    ~LcrGuard() noexcept { drv_.hw_.cr.write_raw(cr_save_); }

    LcrGuard(const LcrGuard&) = delete;
    LcrGuard& operator=(const LcrGuard&) = delete;

   private:
    UartDriver& drv_;
    std::uint32_t cr_save_;
  };

  Hw& hw_;
  Platform& platform_;
};

}  // namespace rp2040

#endif
