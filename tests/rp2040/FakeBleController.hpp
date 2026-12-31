#pragma once

// The controller, the phone and the clock that the tests of rp2040::ble play to the real BTstack. One
// .cpp of a test program includes it.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <initializer_list>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "rp2040/ble/Controller.hpp"
#include "rp2040/ble/Peripheral.hpp"

namespace {

using Bytes = std::vector<std::uint8_t>;
using rp2040::ble::HciError;
using rp2040::ble::HciPacket;
using rp2040::ble::HciReceived;
using rp2040::ble::Peripheral;
using State = Peripheral::State;

constexpr auto kHandle = std::uint16_t{0x0040u};

std::uint32_t g_now_ms = 1000u;
std::deque<std::pair<HciPacket, Bytes>> g_to_host;
std::vector<std::pair<std::uint16_t, Bytes>> g_commands;
std::vector<std::pair<std::uint16_t, Bytes>> g_all_commands;  // never cleared by a test
std::vector<Bytes> g_att_sent;
std::vector<Bytes> g_written;
int g_controller_polls = 0;
bool g_silent = false;                              // the controller answers nothing
void (*g_poll)(std::uint32_t) = &Peripheral::poll;  // of the role under test

Bytes le16(std::uint16_t value) { return {static_cast<std::uint8_t>(value), static_cast<std::uint8_t>(value >> 8u)}; }
void append(Bytes& out, const Bytes& more) { out.insert(out.end(), more.begin(), more.end()); }
void event(std::uint8_t code, const Bytes& parameters) {
  auto packet = Bytes{code, static_cast<std::uint8_t>(parameters.size())};
  append(packet, parameters);
  g_to_host.emplace_back(HciPacket::Event, packet);
}

// What a command is answered with, after its status.
Bytes answer(std::uint16_t opcode) {
  switch (opcode) {
    case 0x1001u:  // local version: Bluetooth 5.2, a Cypress chip
      return {0x0bu, 0u, 0u, 0x0bu, 0x31u, 0x01u, 0u, 0u};
    case 0x0c14u:  // local name
      return Bytes(248u);
    case 0x1002u:  // supported commands
      return Bytes(64u);
    case 0x1003u:  // features: LE, and no classic Bluetooth
      return {0u, 0u, 0u, 0u, 0x60u, 0u, 0u, 0u};
    case 0x1005u:  // buffers: 1021 bytes, 8 of them
      return {0xfdu, 0x03u, 0u, 8u, 0u, 0u, 0u};
    case 0x2002u:  // LE buffers
      return {251u, 0u, 4u};
    case 0x1009u:  // the address
      return {4u, 2u, 1u, 0xc1u, 0xcdu, 0x28u};
    case 0x2018u: {  // random numbers, which pairing makes its keys from
      static auto next = std::uint8_t{1u};
      auto random = Bytes(8u);
      for (auto& byte : random) {
        byte = next;
        next = static_cast<std::uint8_t>(next * 5u + 3u);
      }
      return random;
    }
    case 0x200fu:  // accept list size
      return {1u};
    default:
      return Bytes(16u);
  }
}

[[maybe_unused]] void connect() {
  event(0x3eu, {0x01u, 0u, 0x40u, 0x00u, 0x01u, 0x00u, 1u, 2u, 3u, 4u, 5u, 6u, 0x18u, 0u, 0u, 0u, 0x48u, 0u, 0u});
}
// The request for a key that a central sends to encrypt, with the diversifier and the number of legacy pairing.
[[maybe_unused]] void ask_for_key(std::uint16_t ediv, const Bytes& rand) {
  auto parameters = Bytes{0x05u, 0x40u, 0x00u};
  append(parameters, rand);
  append(parameters, le16(ediv));
  event(0x3eu, parameters);
}
void disconnect() { event(0x05u, {0u, 0x40u, 0x00u, 0x13u}); }

// A request from the phone, on L2CAP channel 4 (ATT) or 6 (pairing).
void request(const Bytes& pdu, std::uint16_t channel = 4u) {
  auto packet = le16(kHandle | 0x2000u);
  append(packet, le16(static_cast<std::uint16_t>(pdu.size() + 4u)));
  append(packet, le16(static_cast<std::uint16_t>(pdu.size())));
  append(packet, le16(channel));
  append(packet, pdu);
  g_to_host.emplace_back(HciPacket::Acl, packet);
}

}  // namespace

namespace {

std::expected<void, HciError> controller_send(HciPacket type, std::span<const std::uint8_t> packet) noexcept {
  if (type == HciPacket::Command) {
    const auto opcode = static_cast<std::uint16_t>(packet[0] | (packet[1] << 8u));
    g_commands.emplace_back(opcode, Bytes{packet.begin() + 3, packet.end()});
    g_all_commands.push_back(g_commands.back());
    if (opcode != 0x0c35u && !g_silent) {  // "completed packets" has no answer
      auto parameters = Bytes{1u};
      append(parameters, le16(opcode));
      parameters.push_back(0u);
      append(parameters, answer(opcode));
      event(0x0eu, parameters);
    }
  } else if (type == HciPacket::Acl) {
    g_att_sent.emplace_back(packet.begin() + 8, packet.end());
    event(0x13u, {1u, 0x40u, 0x00u, 1u, 0u});  // the controller has sent it on
  }
  return {};
}

std::expected<HciReceived, HciError> controller_receive(std::span<std::uint8_t> buffer) noexcept {
  if (g_to_host.empty()) {
    return HciReceived{};
  }
  const auto [type, packet] = g_to_host.front();
  g_to_host.pop_front();
  std::ranges::copy(packet, buffer.begin());
  return HciReceived{type, packet.size()};
}

constexpr auto kController = rp2040::ble::Controller{
    .address = []() noexcept { return rp2040::ble::Address{0x28, 0xcd, 0xc1, 0x01, 0x02, 0x04}; },
    .send = controller_send,
    .receive = controller_receive,
    .poll = []() noexcept { ++g_controller_polls; },
    .max_send_length = 259u,
    .set_address_command = 0xfc01u,
};

}  // namespace

namespace {

void run(int rounds = 200) {
  for (auto i = 0; i < rounds; ++i) {
    g_poll(++g_now_ms);
  }
}

// The one answer to a request.
Bytes ask(const Bytes& pdu) {
  g_att_sent.clear();
  request(pdu);
  run(20);
  return g_att_sent.size() == 1u ? g_att_sent.front() : Bytes{};
}

// The handle of the value with this UUID, found as a phone finds it.
[[maybe_unused]] std::uint16_t handle_of(std::uint16_t uuid) {
  auto pdu = Bytes{0x08u, 0x01u, 0x00u, 0xffu, 0xffu};
  append(pdu, le16(uuid));
  const auto response = ask(pdu);
  return response.size() >= 4u && response[0] == 0x09u ? static_cast<std::uint16_t>(response[2] | (response[3] << 8u))
                                                       : std::uint16_t{0u};
}

const Bytes* command(std::uint16_t opcode) {
  const auto found = std::ranges::find(g_commands, opcode, [](const auto& entry) { return entry.first; });
  return found == g_commands.end() ? nullptr : &found->second;
}

}  // namespace
