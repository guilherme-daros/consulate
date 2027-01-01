#ifndef CONSULATE_RP2040_HAL_I2CSLAVEMEMENGINE_HPP
#define CONSULATE_RP2040_HAL_I2CSLAVEMEMENGINE_HPP

#include <array>
#include <boost/sml.hpp>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rp2040/hal/I2c.hpp"

// I2C addressable memory/EEPROM slave engine backed by a boost::sml state machine.
// Mirrors pico-examples/i2c/slave_mem_i2c: the first received byte in a write transaction
// latches the register address pointer, subsequent write bytes store into memory with
// modular auto-increment, and master read requests stream bytes from the current pointer.

namespace rp2040::hal {

template <std::size_t MemSize = 256u>
class I2cSlaveMemEngine {
  static_assert(MemSize > 0u && MemSize <= 256u,
                "I2cSlaveMemEngine uses 8-bit register addressing; MemSize must be in [1, 256]");

 public:
  static constexpr std::size_t kMemSize = MemSize;

  struct Idle {};
  struct Writing {};
  struct Reading {
  };  // a read was requested, or a repeated START followed a write (a read is expected; the pointer is untouched)

  struct RxData {
    std::uint8_t byte = 0u;
    bool first_data_byte = false;
  };
  struct TxReq {};
  struct BusRestart {};
  struct BusStop {};

  I2cSlaveMemEngine() noexcept : sm_(ctx_) {}

  I2cSlaveMemEngine(const I2cSlaveMemEngine&) = delete;
  I2cSlaveMemEngine& operator=(const I2cSlaveMemEngine&) = delete;
  I2cSlaveMemEngine(I2cSlaveMemEngine&&) = delete;
  I2cSlaveMemEngine& operator=(I2cSlaveMemEngine&&) = delete;

  void on_rx_byte(std::uint8_t byte, bool first_byte) noexcept {
    sm_.process_event(RxData{.byte = byte, .first_data_byte = first_byte});
  }

  [[nodiscard]] std::uint8_t on_tx_req() noexcept {
    sm_.process_event(TxReq{});
    return ctx_.tx_byte;
  }

  void on_restart() noexcept { sm_.process_event(BusRestart{}); }

  void on_stop() noexcept { sm_.process_event(BusStop{}); }

  template <typename I2cT>
  void service_irq(I2cT& slave) noexcept {
    using Intr = typename I2cT::Regs::IcIntrStat;
    const auto intr = slave.read_intr_stat();

    if ((intr & Intr::RTxAbrt::shifted_mask) != 0u) {
      slave.clear_tx_abrt();
    }

    if ((intr & Intr::RRxFull::shifted_mask) != 0u || slave.is_readable()) {
      constexpr auto kMaxRxBurst = std::size_t{16u};
      for (auto count = std::size_t{0u}; count < kMaxRxBurst && slave.is_readable(); ++count) {
        const auto rx = slave.slave_read_byte();
        on_rx_byte(rx.data, rx.first_data_byte);
      }
    }

    if ((intr & Intr::RRestartDet::shifted_mask) != 0u) {
      slave.clear_restart_det();
      on_restart();
    }

    if ((intr & Intr::RRdReq::shifted_mask) != 0u) {
      // The byte goes into the TX FIFO before the request is cleared: the controller holds SCL until the interrupt is
      // serviced, so clearing first could release the clock with nothing queued (pico-sdk's i2c_slave does the same).
      slave.slave_write_byte(on_tx_req());
      slave.clear_rd_req();
    }

    if ((intr & Intr::RStopDet::shifted_mask) != 0u) {
      slave.clear_stop_det();
      on_stop();
    }
  }

  [[nodiscard]] std::span<std::uint8_t, MemSize> memory() noexcept { return ctx_.mem; }
  [[nodiscard]] std::span<const std::uint8_t, MemSize> memory() const noexcept { return ctx_.mem; }
  [[nodiscard]] std::size_t reg_addr() const noexcept { return ctx_.reg_addr; }
  [[nodiscard]] std::uint32_t write_count() const noexcept { return ctx_.write_count; }
  [[nodiscard]] std::uint32_t read_count() const noexcept { return ctx_.read_count; }

  [[nodiscard]] bool is_idle() const noexcept { return sm_.is(boost::sml::state<Idle>); }
  [[nodiscard]] bool is_writing() const noexcept { return sm_.is(boost::sml::state<Writing>); }
  [[nodiscard]] bool is_reading() const noexcept { return sm_.is(boost::sml::state<Reading>); }

 private:
  struct Context {
    std::array<std::uint8_t, MemSize> mem{};
    std::size_t reg_addr = 0u;
    std::uint8_t tx_byte = 0u;
    std::uint32_t write_count = 0u;
    std::uint32_t read_count = 0u;
  };

  struct TransitionTable {
    auto operator()() const noexcept {
      using namespace boost::sml;

      constexpr auto idle = state<Idle>;
      constexpr auto writing = state<Writing>;
      constexpr auto reading = state<Reading>;

      constexpr auto is_first_byte = [](const RxData& ev) noexcept {
        return ev.first_data_byte;
      };

      constexpr auto latch_addr = [](Context& ctx, const RxData& ev) noexcept {
        ctx.reg_addr = static_cast<std::size_t>(ev.byte) % MemSize;
      };
      constexpr auto store_byte = [](Context& ctx, const RxData& ev) noexcept {
        ctx.mem[ctx.reg_addr] = ev.byte;
        ctx.reg_addr = (ctx.reg_addr + 1u) % MemSize;
        ++ctx.write_count;
      };
      constexpr auto load_tx_byte = [](Context& ctx) noexcept {
        ctx.tx_byte = ctx.mem[ctx.reg_addr];
        ctx.reg_addr = (ctx.reg_addr + 1u) % MemSize;
        ++ctx.read_count;
      };

      // clang-format off
      return make_transition_table(
          *idle    + event<RxData>     [is_first_byte]   / latch_addr   = writing,
           idle    + event<RxData>     [!is_first_byte]  / store_byte   = writing,
           idle    + event<TxReq>                        / load_tx_byte = reading,
           idle    + event<BusRestart>                                  = idle,
           idle    + event<BusStop>                                     = idle,

           writing + event<RxData>     [is_first_byte]   / latch_addr   = writing,
           writing + event<RxData>     [!is_first_byte]  / store_byte   = writing,
           writing + event<TxReq>                        / load_tx_byte = reading,
           writing + event<BusRestart>                                  = reading,
           writing + event<BusStop>                                     = idle,

           reading + event<TxReq>                        / load_tx_byte = reading,
           reading + event<RxData>     [is_first_byte]   / latch_addr   = writing,
           reading + event<RxData>     [!is_first_byte]  / store_byte   = writing,
           reading + event<BusRestart>                                  = reading,
           reading + event<BusStop>                                     = idle
      );
      // clang-format on
    }
  };

  Context ctx_{};
  boost::sml::sm<TransitionTable> sm_;
};

}  // namespace rp2040::hal

#endif
