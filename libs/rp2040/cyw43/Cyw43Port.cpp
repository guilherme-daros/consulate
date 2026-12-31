// The RP2040 side of the upstream cyw43-driver: its bus (cyw43_internal.h, cyw43_spi.h) over hal::Gspi, and its pins
// and clock (cyw43_configport.h). libs/cyw43 has the rest. Takes the place of the driver's own cyw43_spi.c, which
// expects a full-duplex SPI and does not wait for room in the WLAN FIFO.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include "rp2040/board/PicoW.hpp"
#include "rp2040/hal/Flash.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/Gspi.hpp"
#include "rp2040/hal/Resets.hpp"
#include "rp2040/hal/Timer.hpp"
#include "rp2040/hal/TimerAlarm.hpp"
#include "rp2040/regs/types/Resets.hpp"

extern "C" {
#include "cyw43.h"
#include "cyw43_internal.h"
#include "cyw43_spi.h"
}

namespace {

using rp2040::hal::gspi_command;
using rp2040::hal::gspi_swap16;

// The board says what the chip is wired to, and which blocks of the RP2040 it may have.
using Wiring = rp2040::board::pico_w::Radio;
using Bus = rp2040::hal::Gspi<Wiring::kPio, Wiring::kStateMachine, Wiring::kDataPin, Wiring::kClockPin, Wiring::kCsPin,
                              Wiring::kDmaChannel>;
using PowerPin = rp2040::hal::GpioPin<Wiring::kPowerPin>;
constexpr auto kPioReset = Wiring::kPio == 0u ? rp2040::hal::ResetBlock::Pio0 : rp2040::hal::ResetBlock::Pio1;

struct Port {
  Bus bus{};
  PowerPin power{};
};

// Made on first use, so the pins are not claimed in a program that never starts the chip.
Port& port() noexcept {
  static auto instance = Port{};
  return instance;
}

constexpr auto kPadWords = std::size_t{CYW43_BACKPLANE_READ_PAD_LEN_BYTES / 4};
constexpr auto kMaxBytes = std::size_t{2047u};  // the size field of a command

// spid_buf must follow the header directly: a transfer runs from one into the other.
static_assert(offsetof(cyw43_int_t, spid_buf) == offsetof(cyw43_int_t, spi_header) + (kPadWords + 1u) * 4u);

[[nodiscard]] constexpr std::size_t words_for(std::size_t bytes) noexcept { return (bytes + 3u) / 4u; }

// The backplane needs time to fetch the data, which the chip fills with padding.
[[nodiscard]] constexpr std::size_t padding_for(std::uint32_t fn) noexcept {
  return fn == BACKPLANE_FUNCTION ? kPadWords : 0u;
}

[[nodiscard]] std::uint32_t read_reg(std::uint32_t fn, std::uint32_t reg, std::uint32_t size) noexcept {
  auto response = std::array<std::uint32_t, kPadWords + 1u>{};
  const auto padding = padding_for(fn);
  port().bus.read(gspi_command({.function = fn, .address = reg, .size = size}),
                  std::span{response}.first(padding + 1u));
  return response[padding];
}

int write_reg(std::uint32_t fn, std::uint32_t reg, std::uint32_t value, std::uint32_t size) noexcept {
  const auto words = std::array{gspi_command({.write = true, .function = fn, .address = reg, .size = size}), value};
  port().bus.write(words);
  return 0;
}

[[nodiscard]] bool wait_for_wlan_fifo() noexcept {
  for (auto attempt = 0; attempt < 1000; ++attempt) {
    if ((read_reg(BUS_FUNCTION, SPI_STATUS_REGISTER, 4u) & STATUS_F2_RX_READY) != 0u) {
      return true;
    }
  }
  return false;
}

}  // namespace

extern "C" {

// --- Bus: cyw43_spi.h ---

// The driver calls this first at every start, also after a stop.
int cyw43_spi_init(cyw43_int_t* self) {
  rp2040::hal::Resets{}.unreset_block_blocking<kPioReset, rp2040::hal::ResetBlock::Dma>();
  self->bus_data = &port();
  return port().bus.init().has_value() ? 0 : -CYW43_EIO;
}

void cyw43_spi_deinit(cyw43_int_t* self) { self->bus_data = nullptr; }

void cyw43_spi_gpio_setup(void) { port().bus.hold_data_low(); }

void cyw43_spi_reset(void) {
  port().power.set_low();
  cyw43_delay_ms(20);
  port().power.set_high();
  cyw43_delay_ms(250);
  port().bus.release_data();
}

std::uint32_t read_reg_u32_swap(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg) {
  auto response = std::array<std::uint32_t, 1>{};
  port().bus.read(gspi_swap16(gspi_command({.function = fn, .address = reg, .size = 4u})), response);
  return gspi_swap16(response[0]);
}

int write_reg_u32_swap(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg, std::uint32_t val) {
  const auto words = std::array{gspi_swap16(gspi_command({.write = true, .function = fn, .address = reg, .size = 4u})),
                                gspi_swap16(val)};
  port().bus.write(words);
  return 0;
}

// --- Bus: cyw43_internal.h ---

int cyw43_read_reg_u8(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg) {
  return static_cast<int>(read_reg(fn, reg, 1u) & 0xffu);
}
int cyw43_read_reg_u16(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg) {
  return static_cast<int>(read_reg(fn, reg, 2u) & 0xffffu);
}
std::uint32_t cyw43_read_reg_u32(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg) { return read_reg(fn, reg, 4u); }

int cyw43_write_reg_u8(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg, std::uint32_t val) {
  return write_reg(fn, reg, val, 1u);
}
int cyw43_write_reg_u16(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg, std::uint16_t val) {
  return write_reg(fn, reg, val, 2u);
}
int cyw43_write_reg_u32(cyw43_int_t*, std::uint32_t fn, std::uint32_t reg, std::uint32_t val) {
  return write_reg(fn, reg, val, 4u);
}

int cyw43_read_bytes(cyw43_int_t* self, std::uint32_t fn, std::uint32_t addr, std::size_t len, std::uint8_t* buf) {
  if (len == 0u || len > kMaxBytes) {
    return -CYW43_EINVAL;
  }
  // The padding goes into the header, so the data always starts at spid_buf.
  const auto padding = padding_for(fn);
  auto* first = &self->spi_header[0] + (kPadWords + 1u - padding);
  port().bus.read(gspi_command({.function = fn, .address = addr, .size = static_cast<std::uint32_t>(len)}),
                  std::span{first, padding + words_for(len)});
  if (buf != self->spid_buf) {
    std::memmove(buf, self->spid_buf, len);
  }
  return 0;
}

int cyw43_write_bytes(cyw43_int_t* self, std::uint32_t fn, std::uint32_t addr, std::size_t len,
                      const std::uint8_t* src) {
  if (len == 0u || len > kMaxBytes) {
    return -CYW43_EINVAL;
  }
  if (fn == WLAN_FUNCTION && !wait_for_wlan_fifo()) {
    return -CYW43_EIO;
  }
  if (src != self->spid_buf) {
    std::memmove(self->spid_buf, src, len);
  }
  auto* command = &self->spi_header[0] + kPadWords;  // the word before spid_buf
  *command = gspi_command({.write = true, .function = fn, .address = addr, .size = static_cast<std::uint32_t>(len)});
  port().bus.write(std::span<const std::uint32_t>{command, 1u + words_for(len)});
  return 0;
}

// --- Host: cyw43_configport.h ---

void cyw43_hal_pin_config(cyw43_hal_pin_obj_t pin, std::uint32_t, std::uint32_t, std::uint32_t) {
  if (pin == CYW43_PIN_WL_REG_ON) {
    port().power.init_output(false);
  } else {
    port().bus.release_data();
  }
}

int cyw43_hal_pin_read(cyw43_hal_pin_obj_t) { return port().bus.irq_line() ? 1 : 0; }
void cyw43_hal_pin_low(cyw43_hal_pin_obj_t) { port().power.set_low(); }
void cyw43_hal_pin_high(cyw43_hal_pin_obj_t) { port().power.set_high(); }

void cyw43_hal_wait_host_wake(std::uint32_t max_us) {
  auto timer = rp2040::hal::Timer{};
  auto alarm = rp2040::hal::TimerAlarm<Wiring::kAlarm>{timer};
  port().bus.wait_irq(alarm, rp2040::hal::Nvic{}, max_us);
}

std::uint32_t cyw43_hal_ticks_us(void) { return rp2040::hal::Timer{}.now_us_32(); }
std::uint32_t cyw43_hal_ticks_ms(void) { return static_cast<std::uint32_t>(rp2040::hal::Timer{}.now_us() / 1000u); }
void cyw43_delay_us(std::uint32_t us) { rp2040::hal::Timer{}.busy_wait_us(us); }
void cyw43_delay_ms(std::uint32_t ms) { rp2040::hal::Timer{}.busy_wait_us(std::uint64_t{ms} * 1000u); }

// For a chip without an address of its own: a locally administered one from the board's flash ID.
void cyw43_hal_generate_laa_mac(int, std::uint8_t buf[6]) {
  const auto id = rp2040::hal::Flash{}.read_unique_id().value_or(rp2040::hal::FlashUniqueId{});
  std::memcpy(buf, id.data() + 2u, 6u);
  buf[0] = static_cast<std::uint8_t>((buf[0] & ~0x01u) | 0x02u);
}

}  // extern "C"
