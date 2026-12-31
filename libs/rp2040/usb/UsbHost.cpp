#include "rp2040/usb/UsbHost.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

extern "C" {
#include "tusb.h"
}

namespace {

constexpr auto kEventQueueCapacity = std::size_t{32u};

struct HostEventQueue {
  std::array<rp2040::usb::HidHostEvent, kEventQueueCapacity> slots{};
  std::size_t head = 0u;
  std::size_t tail = 0u;
  std::uint32_t dropped = 0u;

  void push(const rp2040::usb::HidHostEvent& ev) noexcept {
    const auto next_head = (head + 1u) % kEventQueueCapacity;
    if (next_head == tail) {
      ++dropped;
      return;
    }
    slots[head] = ev;
    head = next_head;
  }

  [[nodiscard]] std::optional<rp2040::usb::HidHostEvent> pop() noexcept {
    if (head == tail) {
      return std::nullopt;
    }
    const auto ev = slots[tail];
    tail = (tail + 1u) % kEventQueueCapacity;
    return ev;
  }
};

auto g_event_queue = HostEventQueue{};
// One byte per (device, instance): TinyUSB reads the report while the transfer runs, so a second keyboard must not
// share the first one's buffer.
auto g_led_report_buf = std::array<std::uint8_t, 16>{};

[[nodiscard]] rp2040::usb::HidHostProtocol to_hid_protocol(std::uint8_t itf_protocol) noexcept {
  switch (itf_protocol) {
    case HID_ITF_PROTOCOL_KEYBOARD:
      return rp2040::usb::HidHostProtocol::Keyboard;
    case HID_ITF_PROTOCOL_MOUSE:
      return rp2040::usb::HidHostProtocol::Mouse;
    default:
      return rp2040::usb::HidHostProtocol::None;
  }
}

}  // namespace

namespace rp2040::usb::detail {

std::optional<HidHostEvent> pop_hid_host_event() noexcept { return g_event_queue.pop(); }

std::uint32_t hid_host_dropped_events() noexcept { return g_event_queue.dropped; }

bool send_hid_keyboard_leds(std::uint8_t dev_addr, std::uint8_t instance, std::uint8_t led_flags) noexcept {
  auto& buf = g_led_report_buf[(static_cast<std::size_t>(dev_addr) * 2u + (instance & 1u)) % g_led_report_buf.size()];
  buf = led_flags;
  return tuh_hid_set_report(dev_addr, instance, 0u, HID_REPORT_TYPE_OUTPUT, &buf, 1u);
}

}  // namespace rp2040::usb::detail

namespace {

void set_keyboard_report(rp2040::usb::HidHostEvent& ev, std::span<const std::uint8_t> report) noexcept {
  ev.kind = rp2040::usb::HidHostEventKind::KeyboardReport;
  ev.keyboard.modifier = report[0];
  ev.keyboard.reserved = report[1];
  for (auto i = std::size_t{0u}; i < ev.keyboard.keycodes.size(); ++i) {
    ev.keyboard.keycodes[i] = report[2u + i];
  }
}

void set_mouse_report(rp2040::usb::HidHostEvent& ev, std::span<const std::uint8_t> report) noexcept {
  ev.kind = rp2040::usb::HidHostEventKind::MouseReport;
  ev.mouse.buttons = report[0];
  ev.mouse.dx = static_cast<std::int8_t>(report[1]);
  ev.mouse.dy = static_cast<std::int8_t>(report[2]);
  ev.mouse.wheel = (report.size() >= 4u) ? static_cast<std::int8_t>(report[3]) : std::int8_t{0};
  ev.mouse.pan = (report.size() >= 5u) ? static_cast<std::int8_t>(report[4]) : std::int8_t{0};
}

void set_raw_report(rp2040::usb::HidHostEvent& ev, std::span<const std::uint8_t> report) noexcept {
  ev.kind = rp2040::usb::HidHostEventKind::RawReport;
  const auto copy_len = (report.size() < ev.raw.size()) ? report.size() : ev.raw.size();
  for (auto i = std::size_t{0u}; i < copy_len; ++i) {
    ev.raw[i] = report[i];
  }
  ev.raw_len = static_cast<std::uint16_t>(report.size());
}

}  // namespace

extern "C" {

void tuh_mount_cb(uint8_t daddr) {
  auto vid = std::uint16_t{0u};
  auto pid = std::uint16_t{0u};
  (void)tuh_vid_pid_get(daddr, &vid, &pid);

  auto ev = rp2040::usb::HidHostEvent{};
  ev.kind = rp2040::usb::HidHostEventKind::DeviceMounted;
  ev.dev_addr = daddr;
  ev.vid = vid;
  ev.pid = pid;
  g_event_queue.push(ev);
}

void tuh_umount_cb(uint8_t daddr) {
  auto ev = rp2040::usb::HidHostEvent{};
  ev.kind = rp2040::usb::HidHostEventKind::DeviceUnmounted;
  ev.dev_addr = daddr;
  g_event_queue.push(ev);
}

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const* desc_report, uint16_t desc_len) {
  (void)desc_report;
  (void)desc_len;

  auto vid = std::uint16_t{0u};
  auto pid = std::uint16_t{0u};
  (void)tuh_vid_pid_get(dev_addr, &vid, &pid);

  const auto itf_protocol = tuh_hid_interface_protocol(dev_addr, instance);

  auto ev = rp2040::usb::HidHostEvent{};
  ev.kind = rp2040::usb::HidHostEventKind::HidMounted;
  ev.dev_addr = dev_addr;
  ev.instance = instance;
  ev.vid = vid;
  ev.pid = pid;
  ev.protocol = to_hid_protocol(itf_protocol);
  g_event_queue.push(ev);

  // Start receiving interrupt reports from this HID interface immediately.
  (void)tuh_hid_receive_report(dev_addr, instance);
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance) {
  auto ev = rp2040::usb::HidHostEvent{};
  ev.kind = rp2040::usb::HidHostEventKind::HidUnmounted;
  ev.dev_addr = dev_addr;
  ev.instance = instance;
  g_event_queue.push(ev);
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, uint8_t const* report, uint16_t len) {
  if (report != nullptr && len > 0u) {
    const auto itf_protocol = tuh_hid_interface_protocol(dev_addr, instance);
    auto ev = rp2040::usb::HidHostEvent{};
    ev.dev_addr = dev_addr;
    ev.instance = instance;
    ev.protocol = to_hid_protocol(itf_protocol);
    const auto bytes = std::span{report, len};
    if (itf_protocol == HID_ITF_PROTOCOL_KEYBOARD && len >= 8u) {
      set_keyboard_report(ev, bytes);
    } else if (itf_protocol == HID_ITF_PROTOCOL_MOUSE && len >= 3u) {
      set_mouse_report(ev, bytes);
    } else {
      set_raw_report(ev, bytes);
    }
    g_event_queue.push(ev);
  }

  // Re-arm interrupt IN transfer for the next HID report.
  (void)tuh_hid_receive_report(dev_addr, instance);
}

}  // extern "C"
