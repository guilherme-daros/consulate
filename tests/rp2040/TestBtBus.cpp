#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numeric>
#include <span>
#include <vector>

#include "rp2040/wifi/BtBus.hpp"

namespace {

using rp2040::wifi::BtBusError;

// The chip's address space, with a Bluetooth core that starts and wakes as asked.
struct FakeChip {
  static constexpr std::uint32_t kRamBase = 0x00069000u;

  std::map<std::uint32_t, std::uint8_t> memory;
  std::vector<std::uint32_t> host_control_writes;
  std::uint32_t delayed_ms = 0u;
  bool starts = true;
  bool bad_access = false;
  unsigned bad_index_reads = 0u;  // how many reads of the indices, or of a ring, come back corrupted
  unsigned bad_ring_reads = 0u;

  std::uint32_t read_reg(std::uint32_t address) {
    using Bus = rp2040::wifi::BtBus<FakeChip>;
    if (address == Bus::kBtControl) {
      return starts ? Bus::kFirmwareReady | Bus::kAwake : 0u;
    }
    if (address == Bus::kRamBaseRegister) {
      return kRamBase;
    }
    EXPECT_NE(address, Bus::kHostControl) << "never read back";
    return word(address);
  }
  void write_reg(std::uint32_t address, std::uint32_t value) {
    if (address == rp2040::wifi::BtBus<FakeChip>::kHostControl) {
      host_control_writes.push_back(value);
    }
    put_word(address, value);
  }
  void check(std::uint32_t address, std::size_t size) {
    bad_access |= address % 4u != 0u || size % 4u != 0u || size == 0u || size > 64u ||
                  address / 0x1000u != (address + size - 1u) / 0x1000u;
  }
  void read(std::uint32_t address, std::span<std::uint8_t> data) {
    check(address, data.size());
    for (auto& byte : data) {
      byte = memory[address++];
    }
    const auto first = address - static_cast<std::uint32_t>(data.size());
    const auto indices = kRamBase + rp2040::wifi::BtBus<FakeChip>::kIndices;
    const auto ring = kRamBase + rp2040::wifi::BtBus<FakeChip>::kToHostRing;
    auto* left = first == indices ? &bad_index_reads : first >= ring && first < indices ? &bad_ring_reads : nullptr;
    if (left != nullptr && *left != 0u) {
      --*left;
      std::ranges::fill(data, std::uint8_t{0xffu});
    }
  }
  void write(std::uint32_t address, std::span<const std::uint8_t> data) {
    check(address, data.size());
    for (const auto byte : data) {
      memory[address++] = byte;
    }
  }
  void delay_ms(std::uint32_t ms) { delayed_ms += ms; }

  std::uint32_t word(std::uint32_t address) {
    auto value = std::uint32_t{0u};
    for (auto i = 0u; i < 4u; ++i) {
      value |= std::uint32_t{memory[address + i]} << (8u * i);
    }
    return value;
  }
  void put_word(std::uint32_t address, std::uint32_t value) {
    for (auto i = 0u; i < 4u; ++i) {
      memory[address + i] = static_cast<std::uint8_t>(value >> (8u * i));
    }
  }
};

using Bus = rp2040::wifi::BtBus<FakeChip>;
using Bytes = std::vector<std::uint8_t>;

constexpr auto kIndices = FakeChip::kRamBase + Bus::kIndices;
constexpr auto kToChip = FakeChip::kRamBase + Bus::kToChipRing;
constexpr auto kToHost = FakeChip::kRamBase + Bus::kToHostRing;

void add_record(Bytes& firmware, std::uint16_t address, std::uint8_t type, const Bytes& data) {
  firmware.insert(firmware.end(), {static_cast<std::uint8_t>(data.size()), static_cast<std::uint8_t>(address >> 8u),
                                   static_cast<std::uint8_t>(address), type});
  firmware.insert(firmware.end(), data.begin(), data.end());
}

Bytes header() { return {3u, 'v', '1', 0u, 1u}; }
Bytes end(Bytes firmware) {
  add_record(firmware, 0u, 1u, {});
  return firmware;
}

class Rp2040BtBusTest : public testing::Test {
 protected:
  void start() { ASSERT_TRUE(bus.init(end(header()))); }

  void from_chip(std::uint32_t offset, std::uint8_t type, const Bytes& payload) {
    auto packet =
        Bytes{static_cast<std::uint8_t>(payload.size()), static_cast<std::uint8_t>(payload.size() >> 8u), 0u, type};
    packet.insert(packet.end(), payload.begin(), payload.end());
    packet.resize((packet.size() + 3u) / 4u * 4u);
    for (const auto byte : packet) {
      chip.memory[kToHost + offset] = byte;
      offset = (offset + 1u) % Bus::kRingSize;
    }
    chip.put_word(kIndices + 8u, offset);
  }

  Bytes to_chip(std::uint32_t offset, std::size_t count) {
    auto bytes = Bytes{};
    for (auto i = std::size_t{0u}; i < count; ++i) {
      bytes.push_back(chip.memory[kToChip + (offset + i) % Bus::kRingSize]);
    }
    return bytes;
  }

  static Bytes counting(std::size_t count) {
    auto bytes = Bytes(count);
    std::iota(bytes.begin(), bytes.end(), std::uint8_t{1u});
    return bytes;
  }

  FakeChip chip{};
  Bus bus{chip};
};

}  // namespace

TEST_F(Rp2040BtBusTest, LoadsTheFirmwareAndStartsTheRings) {
  auto firmware = header();
  add_record(firmware, 0u, 4u, {0x00u, 0x21u});  // upper half of the address
  add_record(firmware, 0x0100u, 0u, counting(130u));
  add_record(firmware, 0u, 5u, {0x00u, 0x22u, 0x00u, 0x00u});
  add_record(firmware, 0x0ff0u, 0u, counting(32u));  // over a page boundary
  chip.put_word(kIndices, 0x123u);
  ASSERT_TRUE(bus.init(end(firmware)));

  EXPECT_FALSE(chip.bad_access);
  EXPECT_EQ(chip.word(Bus::kPowerUpAddress), Bus::kPowerUpValue);
  for (auto i = 0u; i < 130u; ++i) {
    ASSERT_EQ(chip.memory[0x19210100u + i], static_cast<std::uint8_t>(i + 1u)) << i;
  }
  for (auto i = 0u; i < 32u; ++i) {
    ASSERT_EQ(chip.memory[0x19220ff0u + i], static_cast<std::uint8_t>(i + 1u)) << i;
  }
  for (auto i = 0u; i < 4u; ++i) {
    EXPECT_EQ(chip.word(kIndices + 4u * i), 0u);
  }
  const auto control = chip.word(Bus::kHostControl);
  EXPECT_TRUE(control & Bus::kHostReady);
  EXPECT_TRUE(control & Bus::kDataValid);
  EXPECT_GE(chip.delayed_ms, 150u);
}

TEST_F(Rp2040BtBusTest, KeepsTheBytesAroundAnUnalignedRecord) {
  for (auto address = 0x19000100u; address < 0x19000120u; ++address) {
    chip.memory[address] = 0xeeu;
  }
  auto firmware = header();
  add_record(firmware, 0x0101u, 0u, {1u});  // within one word
  add_record(firmware, 0x0106u, 0u, {2u, 3u, 4u});
  add_record(firmware, 0x010du, 0u, {5u, 6u, 7u, 8u, 9u});
  ASSERT_TRUE(bus.init(end(firmware)));
  EXPECT_FALSE(chip.bad_access);
  auto got = Bytes{};
  for (auto address = 0x19000100u; address < 0x19000114u; ++address) {
    got.push_back(chip.memory[address]);
  }
  const auto e = std::uint8_t{0xeeu};
  EXPECT_EQ(got, (Bytes{e, 1u, e, e, e, e, 2u, 3u, 4u, e, e, e, e, 5u, 6u, 7u, 8u, 9u, e, e}));
}

TEST_F(Rp2040BtBusTest, RejectsFirmwareThatIsCutShort) {
  EXPECT_EQ(bus.init(Bytes{}).error(), BtBusError::BadFirmware);
  EXPECT_EQ(bus.init(header()).error(), BtBusError::BadFirmware);
  auto firmware = header();
  add_record(firmware, 0u, 0u, counting(8u));
  firmware.resize(firmware.size() - 1u);
  EXPECT_EQ(bus.init(firmware).error(), BtBusError::BadFirmware);
}

TEST_F(Rp2040BtBusTest, TimesOutIfTheCoreDoesNotStart) {
  chip.starts = false;
  EXPECT_EQ(bus.init(end(header())).error(), BtBusError::Timeout);
}

TEST_F(Rp2040BtBusTest, SendsAPacketWithItsHeader) {
  start();
  const auto interrupts = chip.host_control_writes.size();
  const auto packet = Bytes{0x03u, 0x0cu, 0x00u};
  ASSERT_TRUE(bus.send(1u, packet));
  EXPECT_EQ(to_chip(0u, 8u), (Bytes{3u, 0u, 0u, 1u, 0x03u, 0x0cu, 0x00u, 0u}));
  EXPECT_EQ(chip.word(kIndices), 8u);
  EXPECT_GT(chip.host_control_writes.size(), interrupts);
  EXPECT_FALSE(chip.bad_access);
}

TEST_F(Rp2040BtBusTest, WrapsAroundTheEndOfTheRing) {
  start();
  chip.put_word(kIndices, Bus::kRingSize - 8u);
  chip.put_word(kIndices + 4u, Bus::kRingSize - 8u);
  const auto packet = counting(100u);
  ASSERT_TRUE(bus.send(2u, packet));
  const auto sent = to_chip(Bus::kRingSize - 8u, 104u);
  EXPECT_TRUE(std::equal(packet.begin(), packet.end(), sent.begin() + 4));
  EXPECT_EQ(chip.word(kIndices), 96u);
  EXPECT_FALSE(chip.bad_access);
}

TEST_F(Rp2040BtBusTest, WaitsForRoomAndRefusesWhatNeverFits) {
  start();
  chip.put_word(kIndices + 4u, 12u);  // the chip is behind: 8 bytes free
  EXPECT_EQ(bus.send(1u, counting(8u)).error(), BtBusError::QueueFull);
  EXPECT_TRUE(bus.send(1u, counting(4u)));
  EXPECT_EQ(bus.send(1u, counting(Bus::kRingSize)).error(), BtBusError::TooLong);
}

TEST_F(Rp2040BtBusTest, ReceivesPacketsInTurnAcrossTheEnd) {
  start();
  auto buffer = std::array<std::uint8_t, 256>{};
  ASSERT_TRUE(bus.receive(buffer));
  EXPECT_EQ(bus.receive(buffer)->length, 0u);

  chip.put_word(kIndices + 12u, Bus::kRingSize - 12u);
  const auto payload = counting(150u);
  from_chip(Bus::kRingSize - 12u, 4u, payload);
  const auto packet = bus.receive(buffer);
  ASSERT_TRUE(packet);
  EXPECT_EQ(packet->type, 4u);
  ASSERT_EQ(packet->length, payload.size());
  EXPECT_TRUE(std::equal(payload.begin(), payload.end(), buffer.begin()));
  EXPECT_EQ(chip.word(kIndices + 12u), chip.word(kIndices + 8u));
  EXPECT_FALSE(chip.bad_access);
}

TEST_F(Rp2040BtBusTest, DropsAPacketThatDoesNotFit) {
  start();
  from_chip(0u, 4u, counting(20u));
  auto small = std::array<std::uint8_t, 8>{};
  EXPECT_EQ(bus.receive(small).error(), BtBusError::TooLong);
  EXPECT_EQ(bus.receive(small)->length, 0u);
}

TEST_F(Rp2040BtBusTest, NoticesNonsenseInTheRing) {
  start();
  from_chip(0u, 4u, counting(8u));
  chip.memory[kToHost] = 0xffu;  // longer than what is there
  chip.memory[kToHost + 2u] = 0xffu;
  auto buffer = std::array<std::uint8_t, 64>{};
  EXPECT_EQ(bus.receive(buffer).error(), BtBusError::Corrupt);
  EXPECT_EQ(bus.receive(buffer)->length, 0u);
  chip.put_word(kIndices + 8u, Bus::kRingSize);
  EXPECT_EQ(bus.receive(buffer).error(), BtBusError::Corrupt);
}

TEST_F(Rp2040BtBusTest, ReadsAgainWhatCameBackCorrupted) {
  start();
  chip.bad_index_reads = Bus::kReadTries - 1u;
  EXPECT_TRUE(bus.send(1u, counting(4u)));
  EXPECT_EQ(chip.word(kIndices), 8u);

  auto buffer = std::array<std::uint8_t, 64>{};
  const auto payload = counting(8u);
  from_chip(0u, 4u, payload);
  chip.bad_index_reads = 1u;
  chip.bad_ring_reads = Bus::kReadTries - 1u;
  const auto packet = bus.receive(buffer);
  ASSERT_TRUE(packet);
  ASSERT_EQ(packet->length, payload.size());
  EXPECT_TRUE(std::equal(payload.begin(), payload.end(), buffer.begin()));
  EXPECT_EQ(chip.bad_ring_reads, 0u);
}

TEST_F(Rp2040BtBusTest, GivesUpOnIndicesThatStayCorrupted) {
  start();
  chip.bad_index_reads = Bus::kReadTries;
  EXPECT_EQ(bus.send(1u, counting(4u)).error(), BtBusError::Corrupt);
  EXPECT_EQ(chip.word(kIndices), 0u);
  EXPECT_TRUE(bus.send(1u, counting(4u)));
}
