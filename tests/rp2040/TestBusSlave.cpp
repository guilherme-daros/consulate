#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "mmio/Ops.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Gpio.hpp"
#include "rp2040/hal/I2c.hpp"
#include "rp2040/hal/I2cSlaveMemEngine.hpp"
#include "rp2040/hal/Spi.hpp"
#include "support/PinBoard.hpp"
#include "support/SimulatedBoard.hpp"

namespace {

using SimOps = mmio::MemoryOps;

// Custom AtomicOps harness for I2c master transactions: records every write to IC_DATA_CMD,
// returns scripted RX bytes on IC_DATA_CMD reads, and optionally injects per-target NACKs.
struct ScriptedI2cBus {
  std::uintptr_t data_cmd_addr = 0u;
  std::uintptr_t tar_addr = 0u;
  std::uintptr_t abrt_addr = 0u;
  std::uintptr_t clr_abrt_addr = 0u;

  std::vector<std::uint32_t> cmd_writes{};
  std::vector<std::uint8_t> rx_script{};
  std::size_t rx_pos = 0u;
  std::array<bool, 128> ack_table{};
  bool use_ack_table = false;
  std::uint8_t current_tar = 0u;
};

ScriptedI2cBus* g_bus = nullptr;

struct RecordingI2cOps : mmio::MemoryOps {
  template <typename T>
  static T raw_read(const volatile T* addr) noexcept {
    const auto p = reinterpret_cast<std::uintptr_t>(addr);
    if (g_bus != nullptr) {
      if (p == g_bus->data_cmd_addr && g_bus->rx_pos < g_bus->rx_script.size()) {
        return static_cast<T>(g_bus->rx_script[g_bus->rx_pos++]);
      }
      if (p == g_bus->clr_abrt_addr && g_bus->abrt_addr != 0u) {
        *reinterpret_cast<volatile std::uint32_t*>(g_bus->abrt_addr) = 0u;
      }
    }
    return *addr;
  }

  template <typename T>
  static void raw_write(volatile T* addr, T val) noexcept {
    const auto p = reinterpret_cast<std::uintptr_t>(addr);
    *addr = val;
    if (g_bus != nullptr) {
      if (p == g_bus->tar_addr) {
        g_bus->current_tar = static_cast<std::uint8_t>(val & 0x7fu);
      } else if (p == g_bus->data_cmd_addr) {
        g_bus->cmd_writes.push_back(static_cast<std::uint32_t>(val));
        if (g_bus->use_ack_table && g_bus->abrt_addr != 0u && !g_bus->ack_table[g_bus->current_tar]) {
          using Abrt = rp2040::regs::svd::I2c<RecordingI2cOps>::IcTxAbrtSource;
          *reinterpret_cast<volatile std::uint32_t*>(g_bus->abrt_addr) = Abrt::Abrt7bAddrNoack::shifted_mask;
        }
      }
    }
  }

  template <typename T>
  static void atomic_xor(volatile T* addr, T mask) noexcept {
    const auto cur = *addr;
    *addr = static_cast<T>(cur ^ mask);
  }

  template <typename T>
  static void atomic_set(volatile T* addr, T mask) noexcept {
    const auto cur = *addr;
    *addr = static_cast<T>(cur | mask);
  }

  template <typename T>
  static void atomic_clr(volatile T* addr, T mask) noexcept {
    const auto cur = *addr;
    *addr = static_cast<T>(cur & ~mask);
  }

  template <typename T>
  static void write_masked(volatile T* addr, T values, T mask) noexcept {
    atomic_xor(addr, static_cast<T>((raw_read(addr) ^ values) & mask));
  }
};

struct ScopedBusHook {
  explicit ScopedBusHook(ScriptedI2cBus& bus) noexcept { g_bus = &bus; }
  ~ScopedBusHook() noexcept { g_bus = nullptr; }
};

}  // namespace

TEST(Rp2040I2cMasterTest, WriteReadIssuesRepeatedStartAndStopBitsCorrectly) {
  auto regs = rp2040::regs::svd::I2c<RecordingI2cOps>{};
  auto bus = ScriptedI2cBus{
      .data_cmd_addr = reinterpret_cast<std::uintptr_t>(&regs.ic_data_cmd),
      .tar_addr = reinterpret_cast<std::uintptr_t>(&regs.ic_tar),
      .abrt_addr = reinterpret_cast<std::uintptr_t>(&regs.ic_tx_abrt_source),
      .clr_abrt_addr = reinterpret_cast<std::uintptr_t>(&regs.ic_clr_tx_abrt),
      .rx_script = {0xdeu, 0xadu, 0xbeu},
  };
  const auto hook = ScopedBusHook{bus};

  auto i2c = rp2040::hal::I2c<0, RecordingI2cOps>{regs};
  ASSERT_TRUE(i2c.init({.baudrate_hz = 400'000u}).has_value());

  using Status = rp2040::regs::svd::I2c<RecordingI2cOps>::IcStatus;
  using Cmd = rp2040::regs::svd::I2c<RecordingI2cOps>::IcDataCmd;
  mmio::simulate_hw_state(regs.ic_status, Status::Tfnf::shifted_mask | Status::Rfne::shifted_mask);

  const auto tx = std::array<std::byte, 2>{std::byte{0x10}, std::byte{0x01}};
  auto rx = std::array<std::byte, 3>{};
  const auto res = i2c.write_read(0x42u, tx, rx);
  ASSERT_TRUE(res.has_value());
  EXPECT_EQ(*res, 3u);
  EXPECT_EQ(regs.ic_tar.read<rp2040::regs::svd::I2c<RecordingI2cOps>::IcTar::IcTarField>(), 0x42u);

  // Expected IC_DATA_CMD sequence: 2 write commands (no stop, no restart) + 3 read commands
  // with Restart on first read and Stop on final read.
  ASSERT_EQ(bus.cmd_writes.size(), 5u);

  EXPECT_EQ(Cmd::Dat::extract(bus.cmd_writes[0]), 0x10u);
  EXPECT_FALSE(Cmd::Cmd::extract(bus.cmd_writes[0]));
  EXPECT_FALSE(Cmd::Restart::extract(bus.cmd_writes[0]));
  EXPECT_FALSE(Cmd::Stop::extract(bus.cmd_writes[0]));

  EXPECT_EQ(Cmd::Dat::extract(bus.cmd_writes[1]), 0x01u);
  EXPECT_FALSE(Cmd::Cmd::extract(bus.cmd_writes[1]));
  EXPECT_FALSE(Cmd::Restart::extract(bus.cmd_writes[1]));
  EXPECT_FALSE(Cmd::Stop::extract(bus.cmd_writes[1]));

  EXPECT_TRUE(Cmd::Cmd::extract(bus.cmd_writes[2]));
  EXPECT_TRUE(Cmd::Restart::extract(bus.cmd_writes[2]));
  EXPECT_FALSE(Cmd::Stop::extract(bus.cmd_writes[2]));

  EXPECT_TRUE(Cmd::Cmd::extract(bus.cmd_writes[3]));
  EXPECT_FALSE(Cmd::Restart::extract(bus.cmd_writes[3]));
  EXPECT_FALSE(Cmd::Stop::extract(bus.cmd_writes[3]));

  EXPECT_TRUE(Cmd::Cmd::extract(bus.cmd_writes[4]));
  EXPECT_FALSE(Cmd::Restart::extract(bus.cmd_writes[4]));
  EXPECT_TRUE(Cmd::Stop::extract(bus.cmd_writes[4]));

  EXPECT_EQ(rx[0], std::byte{0xde});
  EXPECT_EQ(rx[1], std::byte{0xad});
  EXPECT_EQ(rx[2], std::byte{0xbe});

  // Single-byte read must set both Restart and Stop on the single read command.
  bus.cmd_writes.clear();
  bus.rx_script = {0x55u};
  bus.rx_pos = 0u;
  const auto reg = std::array<std::byte, 1>{std::byte{0x04}};
  auto one = std::array<std::byte, 1>{};
  ASSERT_TRUE(i2c.write_read(0x42u, reg, one).has_value());
  ASSERT_EQ(bus.cmd_writes.size(), 2u);
  EXPECT_TRUE(Cmd::Cmd::extract(bus.cmd_writes[1]));
  EXPECT_TRUE(Cmd::Restart::extract(bus.cmd_writes[1]));
  EXPECT_TRUE(Cmd::Stop::extract(bus.cmd_writes[1]));
  EXPECT_EQ(one[0], std::byte{0x55});
}

TEST(Rp2040I2cMasterTest, WriteReadValidatesArgumentsAbortAndTimeout) {
  auto regs = rp2040::regs::svd::I2c<SimOps>{};
  auto i2c = rp2040::hal::I2c<0, SimOps>{regs};

  const auto tx = std::array<std::byte, 1>{std::byte{0x00}};
  auto rx = std::array<std::byte, 1>{};

  // Disabled bus -> NotEnabled.
  const auto uninit = i2c.write_read(0x42u, tx, rx);
  ASSERT_FALSE(uninit.has_value());
  EXPECT_EQ(uninit.error(), drivers::BusError::NotEnabled);

  ASSERT_TRUE(i2c.init().has_value());

  // Invalid args: 7-bit address >= 0x80, empty tx, empty rx.
  EXPECT_EQ(i2c.write_read(0x80u, tx, rx).error(), drivers::BusError::InvalidArg);
  EXPECT_EQ(i2c.write_read(0x42u, std::span<const std::byte>{}, rx).error(), drivers::BusError::InvalidArg);
  EXPECT_EQ(i2c.write_read(0x42u, tx, std::span<std::byte>{}).error(), drivers::BusError::InvalidArg);

  // NACK during write_read.
  using Status = rp2040::regs::svd::I2c<SimOps>::IcStatus;
  using Abrt = rp2040::regs::svd::I2c<SimOps>::IcTxAbrtSource;
  mmio::simulate_hw_state(regs.ic_status, Status::Tfnf::shifted_mask | Status::Rfne::shifted_mask);
  mmio::simulate_hw_state(regs.ic_tx_abrt_source, Abrt::Abrt7bAddrNoack::shifted_mask);
  const auto nack = i2c.write_read(0x42u, tx, rx);
  ASSERT_FALSE(nack.has_value());
  EXPECT_EQ(nack.error(), drivers::BusError::NackAddress);

  // Timeout when on_wait predicate returns false while waiting for RFNE.
  mmio::simulate_hw_state(regs.ic_status, Status::Tfnf::shifted_mask);
  auto polls = 0u;
  const auto timed_out = i2c.write_read(0x42u, tx, rx, [&] {
    return ++polls < 3u;
  });
  ASSERT_FALSE(timed_out.has_value());
  EXPECT_EQ(timed_out.error(), drivers::BusError::Timeout);
  EXPECT_EQ(polls, 3u);
}

TEST(Rp2040I2cMasterTest, ReservedAddressesProbeAndScanBus) {
  static_assert(rp2040::hal::I2c<0, SimOps>::is_reserved_addr(0x00u));
  static_assert(rp2040::hal::I2c<0, SimOps>::is_reserved_addr(0x07u));
  static_assert(!rp2040::hal::I2c<0, SimOps>::is_reserved_addr(0x08u));
  static_assert(!rp2040::hal::I2c<0, SimOps>::is_reserved_addr(0x42u));
  static_assert(!rp2040::hal::I2c<0, SimOps>::is_reserved_addr(0x77u));
  static_assert(rp2040::hal::I2c<0, SimOps>::is_reserved_addr(0x78u));
  static_assert(rp2040::hal::I2c<0, SimOps>::is_reserved_addr(0x7fu));

  auto regs = rp2040::regs::svd::I2c<SimOps>{};
  auto i2c = rp2040::hal::I2c<0, SimOps>{regs};

  EXPECT_EQ(i2c.probe(0x80u).error(), drivers::BusError::InvalidArg);
  EXPECT_EQ(i2c.probe(0x42u).error(), drivers::BusError::NotEnabled);

  ASSERT_TRUE(i2c.init().has_value());

  // Reserved addresses return false immediately without touching status/FIFO.
  const auto res_lo = i2c.probe(0x00u);
  ASSERT_TRUE(res_lo.has_value());
  EXPECT_FALSE(*res_lo);
  const auto res_hi = i2c.probe(0x78u);
  ASSERT_TRUE(res_hi.has_value());
  EXPECT_FALSE(*res_hi);

  using Status = rp2040::regs::svd::I2c<SimOps>::IcStatus;
  using Abrt = rp2040::regs::svd::I2c<SimOps>::IcTxAbrtSource;
  mmio::simulate_hw_state(regs.ic_status, Status::Tfnf::shifted_mask | Status::Rfne::shifted_mask);

  // ACK -> true.
  const auto ack = i2c.probe(0x42u);
  ASSERT_TRUE(ack.has_value());
  EXPECT_TRUE(*ack);

  // NackAddress -> false (not an error).
  mmio::simulate_hw_state(regs.ic_tx_abrt_source, Abrt::Abrt7bAddrNoack::shifted_mask);
  const auto nack = i2c.probe(0x43u);
  ASSERT_TRUE(nack.has_value());
  EXPECT_FALSE(*nack);

  // ArbitrationLost -> propagates error.
  mmio::simulate_hw_state(regs.ic_tx_abrt_source, Abrt::ArbLost::shifted_mask);
  const auto arb = i2c.probe(0x44u);
  ASSERT_FALSE(arb.has_value());
  EXPECT_EQ(arb.error(), drivers::BusError::ArbitrationLost);

  // Full bus scan over scripted bus with devices at 0x24, 0x42, and 0x50.
  auto scan_regs = rp2040::regs::svd::I2c<RecordingI2cOps>{};
  auto bus = ScriptedI2cBus{
      .data_cmd_addr = reinterpret_cast<std::uintptr_t>(&scan_regs.ic_data_cmd),
      .tar_addr = reinterpret_cast<std::uintptr_t>(&scan_regs.ic_tar),
      .abrt_addr = reinterpret_cast<std::uintptr_t>(&scan_regs.ic_tx_abrt_source),
      .clr_abrt_addr = reinterpret_cast<std::uintptr_t>(&scan_regs.ic_clr_tx_abrt),
      .use_ack_table = true,
  };
  bus.ack_table[0x24u] = true;
  bus.ack_table[0x42u] = true;
  bus.ack_table[0x50u] = true;
  const auto hook = ScopedBusHook{bus};

  auto scan_i2c = rp2040::hal::I2c<0, RecordingI2cOps>{scan_regs};
  ASSERT_TRUE(scan_i2c.init().has_value());
  using RecStatus = rp2040::regs::svd::I2c<RecordingI2cOps>::IcStatus;
  mmio::simulate_hw_state(scan_regs.ic_status, RecStatus::Tfnf::shifted_mask | RecStatus::Rfne::shifted_mask);

  auto found = std::vector<std::uint8_t>{};
  const auto count = scan_i2c.scan_bus([&](std::uint8_t addr) {
    found.push_back(addr);
  });
  ASSERT_TRUE(count.has_value());
  EXPECT_EQ(*count, 3u);
  EXPECT_EQ(found, (std::vector<std::uint8_t>{0x24u, 0x42u, 0x50u}));
}

TEST(Rp2040I2cSlaveTest, InitSlaveConfiguresRegistersAndRejectsReservedAddresses) {
  auto regs = rp2040::regs::svd::I2c<SimOps>{};
  auto slave = rp2040::hal::I2c<1, SimOps>{regs};

  // Reject reserved & out-of-range addresses, and invalid timing.
  EXPECT_EQ(slave.init_slave(0x00u).error(), drivers::BusError::InvalidArg);
  EXPECT_EQ(slave.init_slave(0x07u).error(), drivers::BusError::InvalidArg);
  EXPECT_EQ(slave.init_slave(0x78u).error(), drivers::BusError::InvalidArg);
  EXPECT_EQ(slave.init_slave(0x7fu).error(), drivers::BusError::InvalidArg);
  EXPECT_EQ(slave.init_slave(0x80u).error(), drivers::BusError::InvalidArg);
  EXPECT_EQ(slave.init_slave(0x42u, {.baudrate_hz = 0u}).error(), drivers::BusError::InvalidArg);
  EXPECT_FALSE(slave.is_enabled());

  // Pre-set general call ACK bit to confirm init_slave() explicitly disables it.
  using AckGc = rp2040::regs::svd::I2c<SimOps>::IcAckGeneralCall;
  regs.ic_ack_general_call.write(AckGc::AckGenCall::value(true));

  ASSERT_TRUE(slave.init_slave(0x42u, {.baudrate_hz = 400'000u}).has_value());
  EXPECT_TRUE(slave.is_enabled());

  using Con = rp2040::regs::svd::I2c<SimOps>::IcCon;
  using Sar = rp2040::regs::svd::I2c<SimOps>::IcSar;
  using Mask = rp2040::regs::svd::I2c<SimOps>::IcIntrMask;

  EXPECT_EQ(regs.ic_sar.read<Sar::IcSarField>(), 0x42u);
  EXPECT_FALSE(regs.ic_con.read<Con::MasterMode>());
  EXPECT_EQ(regs.ic_con.read<Con::Speed>(), rp2040::regs::svd::I2cIcConSpeed::Fast);
  EXPECT_FALSE(regs.ic_con.read<Con::Ic10bitaddrSlave>());
  EXPECT_FALSE(regs.ic_con.read<Con::IcSlaveDisable>());
  EXPECT_TRUE(regs.ic_con.read<Con::RxFifoFullHldCtrl>());
  EXPECT_TRUE(regs.ic_con.read<Con::StopDetIfaddressed>());
  EXPECT_FALSE(regs.ic_ack_general_call.read<AckGc::AckGenCall>());
  EXPECT_EQ(regs.ic_rx_tl.read(), 0u);

  EXPECT_TRUE(regs.ic_intr_mask.read<Mask::MRxFull>());
  EXPECT_TRUE(regs.ic_intr_mask.read<Mask::MRdReq>());
  EXPECT_TRUE(regs.ic_intr_mask.read<Mask::MTxAbrt>());
  EXPECT_TRUE(regs.ic_intr_mask.read<Mask::MStopDet>());
  EXPECT_TRUE(regs.ic_intr_mask.read<Mask::MRestartDet>());

  // Switching back to master mode with init() must clear IC_INTR_MASK to 0.
  ASSERT_TRUE(slave.init({.baudrate_hz = 400'000u}).has_value());
  EXPECT_EQ(regs.ic_intr_mask.read(), 0u);
}

TEST(Rp2040I2cMasterTest, PrepareTargetPollsEnableStatusAndWaitsForMstActivity) {
  auto regs = rp2040::regs::svd::I2c<SimOps>{};
  auto i2c = rp2040::hal::I2c<0, SimOps>{regs};
  ASSERT_TRUE(i2c.init().has_value());

  using EnStat = rp2040::regs::svd::I2c<SimOps>::IcEnableStatus;
  using Status = rp2040::regs::svd::I2c<SimOps>::IcStatus;
  using RawIntr = rp2040::regs::svd::I2c<SimOps>::IcRawIntrStat;

  const auto tx = std::array<std::byte, 1>{std::byte{0x12}};
  auto rx = std::array<std::byte, 1>{};

  // 1. Stuck IC_ENABLE_STATUS.IC_EN times out during prepare_target.
  mmio::simulate_hw_state(regs.ic_enable_status, EnStat::IcEn::shifted_mask);
  mmio::simulate_hw_state(regs.ic_status, Status::Tfnf::shifted_mask | Status::Rfne::shifted_mask);
  mmio::simulate_hw_state(regs.ic_raw_intr_stat, RawIntr::TxEmpty::shifted_mask);
  auto en_polls = 0u;
  const auto en_timeout = i2c.write(0x42u, tx, [&] {
    return ++en_polls < 3u;
  });
  ASSERT_FALSE(en_timeout.has_value());
  EXPECT_EQ(en_timeout.error(), drivers::BusError::Timeout);
  EXPECT_EQ(en_polls, 3u);

  // 2. IC_EN clearing in on_wait allows prepare_target to proceed, and MST_ACTIVITY clearing completes transfer.
  ASSERT_TRUE(i2c.init().has_value());
  mmio::simulate_hw_state(regs.ic_enable_status, EnStat::IcEn::shifted_mask);
  mmio::simulate_hw_state(regs.ic_status,
                          Status::Tfnf::shifted_mask | Status::Rfne::shifted_mask | Status::MstActivity::shifted_mask);
  auto polls = 0u;
  const auto wr_ok = i2c.write(0x42u, tx, [&] {
    ++polls;
    if (polls == 2u) {
      mmio::simulate_hw_state(regs.ic_enable_status, 0u);
    } else if (polls == 4u) {
      mmio::simulate_hw_state(regs.ic_status, Status::Tfnf::shifted_mask | Status::Rfne::shifted_mask);
    }
    return polls < 10u;
  });
  ASSERT_TRUE(wr_ok.has_value());
  EXPECT_EQ(*wr_ok, 1u);
  EXPECT_EQ(polls, 4u);

  // 3. Stuck MST_ACTIVITY times out on write(), read(), and write_read().
  mmio::simulate_hw_state(regs.ic_enable_status, 0u);
  mmio::simulate_hw_state(regs.ic_status,
                          Status::Tfnf::shifted_mask | Status::Rfne::shifted_mask | Status::MstActivity::shifted_mask);

  auto mst_polls = 0u;
  EXPECT_EQ(i2c.write(0x42u, tx,
                      [&] {
                        return ++mst_polls < 2u;
                      })
                .error(),
            drivers::BusError::Timeout);
  EXPECT_EQ(mst_polls, 2u);
  // Giving up asks the controller to abort, so a half-sent transfer does not leave SCL held.
  EXPECT_NE(regs.ic_enable.read() & rp2040::regs::svd::I2c<SimOps>::IcEnable::Abort::shifted_mask, 0u);

  mst_polls = 0u;
  EXPECT_EQ(i2c.read(0x42u, rx,
                     [&] {
                       return ++mst_polls < 2u;
                     })
                .error(),
            drivers::BusError::Timeout);
  EXPECT_EQ(mst_polls, 2u);

  mst_polls = 0u;
  EXPECT_EQ(i2c.write_read(0x42u, tx, rx,
                           [&] {
                             return ++mst_polls < 2u;
                           })
                .error(),
            drivers::BusError::Timeout);
  EXPECT_EQ(mst_polls, 2u);
}

TEST(Rp2040I2cSlaveTest, SlaveMemEngineWriteRestartReadWraparoundAndPureRead) {
  auto engine = rp2040::hal::I2cSlaveMemEngine<256>{};
  EXPECT_TRUE(engine.is_idle());
  EXPECT_EQ(engine.reg_addr(), 0u);

  // 1. Multi-byte write: [0x10, 0xAA, 0xBB, 0xCC] + Stop.
  engine.on_rx_byte(0x10u, true);
  EXPECT_TRUE(engine.is_writing());
  EXPECT_EQ(engine.reg_addr(), 0x10u);

  engine.on_rx_byte(0xaau, false);
  engine.on_rx_byte(0xbbu, false);
  engine.on_rx_byte(0xccu, false);
  EXPECT_EQ(engine.reg_addr(), 0x13u);
  EXPECT_EQ(engine.write_count(), 3u);

  engine.on_stop();
  EXPECT_TRUE(engine.is_idle());
  EXPECT_EQ(engine.memory()[0x10u], 0xaau);
  EXPECT_EQ(engine.memory()[0x11u], 0xbbu);
  EXPECT_EQ(engine.memory()[0x12u], 0xccu);

  // 2. Set pointer [0x10] + Restart + 3-byte read + Stop.
  engine.on_rx_byte(0x10u, true);
  EXPECT_TRUE(engine.is_writing());
  engine.on_restart();
  EXPECT_TRUE(engine.is_reading());

  EXPECT_EQ(engine.on_tx_req(), 0xaau);
  EXPECT_EQ(engine.on_tx_req(), 0xbbu);
  EXPECT_EQ(engine.on_tx_req(), 0xccu);
  EXPECT_EQ(engine.reg_addr(), 0x13u);
  EXPECT_EQ(engine.read_count(), 3u);

  engine.on_stop();
  EXPECT_TRUE(engine.is_idle());

  // 3. Wraparound across MemSize - 1 -> 0.
  engine.on_rx_byte(0xfeu, true);
  engine.on_rx_byte(0x11u, false);
  engine.on_rx_byte(0x22u, false);
  engine.on_rx_byte(0x33u, false);
  engine.on_rx_byte(0x44u, false);
  engine.on_stop();

  EXPECT_EQ(engine.memory()[0xfeu], 0x11u);
  EXPECT_EQ(engine.memory()[0xffu], 0x22u);
  EXPECT_EQ(engine.memory()[0x00u], 0x33u);
  EXPECT_EQ(engine.memory()[0x01u], 0x44u);
  EXPECT_EQ(engine.reg_addr(), 0x02u);

  // Read back across wraparound boundary.
  engine.on_rx_byte(0xfeu, true);
  engine.on_restart();
  EXPECT_EQ(engine.on_tx_req(), 0x11u);
  EXPECT_EQ(engine.on_tx_req(), 0x22u);
  EXPECT_EQ(engine.on_tx_req(), 0x33u);
  EXPECT_EQ(engine.on_tx_req(), 0x44u);
  engine.on_stop();
  EXPECT_TRUE(engine.is_idle());

  // 4. Pure read from current pointer (0x02) without prior write.
  engine.memory()[0x02u] = 0x77u;
  engine.memory()[0x03u] = 0x88u;
  EXPECT_EQ(engine.reg_addr(), 0x02u);
  EXPECT_EQ(engine.on_tx_req(), 0x77u);
  EXPECT_TRUE(engine.is_reading());
  EXPECT_EQ(engine.on_tx_req(), 0x88u);
  EXPECT_EQ(engine.reg_addr(), 0x04u);
  engine.on_stop();
  EXPECT_TRUE(engine.is_idle());

  // 5. Re-latch address on first_data_byte == true while already in Writing.
  engine.on_rx_byte(0x20u, true);
  engine.on_rx_byte(0x50u, true);
  engine.on_rx_byte(0x99u, false);
  engine.on_stop();
  EXPECT_EQ(engine.memory()[0x50u], 0x99u);
  EXPECT_EQ(engine.memory()[0x20u], 0x00u);
}

TEST(Rp2040I2cSlaveTest, ServiceIrqDrivesSimulatedI2cSlaveRegisters) {
  auto regs = rp2040::regs::svd::I2c<SimOps>{};
  auto slave = rp2040::hal::I2c<1, SimOps>{regs};
  ASSERT_TRUE(slave.init_slave(0x42u).has_value());

  auto engine = rp2040::hal::I2cSlaveMemEngine<256>{};

  using Intr = rp2040::regs::svd::I2c<SimOps>::IcIntrStat;
  using Status = rp2040::regs::svd::I2c<SimOps>::IcStatus;
  using Cmd = rp2040::regs::svd::I2c<SimOps>::IcDataCmd;

  // IRQ 1: First data byte (register address 0x20).
  regs.ic_data_cmd.write(Cmd::Dat::value(0x20u), Cmd::FirstDataByte::value(true));
  mmio::simulate_hw_state(regs.ic_status, Status::Rfne::shifted_mask);
  mmio::simulate_hw_state(regs.ic_intr_stat, Intr::RRxFull::shifted_mask);
  engine.service_irq(slave);
  EXPECT_TRUE(engine.is_writing());
  EXPECT_EQ(engine.reg_addr(), 0x20u);
  EXPECT_FALSE(slave.is_readable());

  // IRQ 2: Data byte 0x5A written to 0x20.
  regs.ic_data_cmd.write(Cmd::Dat::value(0x5au), Cmd::FirstDataByte::value(false));
  mmio::simulate_hw_state(regs.ic_status, Status::Rfne::shifted_mask);
  mmio::simulate_hw_state(regs.ic_intr_stat, Intr::RRxFull::shifted_mask);
  engine.service_irq(slave);
  EXPECT_EQ(engine.memory()[0x20u], 0x5au);
  EXPECT_EQ(engine.reg_addr(), 0x21u);

  // IRQ 3: STOP_DET returns engine to Idle and clears STOP_DET.
  mmio::simulate_hw_state(regs.ic_intr_stat, Intr::RStopDet::shifted_mask);
  engine.service_irq(slave);
  EXPECT_TRUE(engine.is_idle());
  EXPECT_EQ(slave.read_intr_stat(), 0u);

  // IRQ 4: Combined write_read sequence arriving together: RX_FULL(0x20, first) + RESTART_DET + RD_REQ.
  regs.ic_data_cmd.write(Cmd::Dat::value(0x20u), Cmd::FirstDataByte::value(true));
  mmio::simulate_hw_state(regs.ic_status, Status::Rfne::shifted_mask | Status::Tfnf::shifted_mask);
  mmio::simulate_hw_state(regs.ic_intr_stat,
                          Intr::RRxFull::shifted_mask | Intr::RRestartDet::shifted_mask | Intr::RRdReq::shifted_mask);
  engine.service_irq(slave);
  EXPECT_TRUE(engine.is_reading());
  EXPECT_EQ(regs.ic_data_cmd.read() & 0xffu, 0x5au);
  EXPECT_EQ(engine.reg_addr(), 0x21u);
  EXPECT_EQ(slave.read_intr_stat() & (Intr::RRestartDet::shifted_mask | Intr::RRdReq::shifted_mask), 0u);

  // IRQ 5: TX_ABRT + STOP_DET at end of master read clears both and returns to Idle.
  mmio::simulate_hw_state(regs.ic_intr_stat, Intr::RTxAbrt::shifted_mask | Intr::RStopDet::shifted_mask);
  engine.service_irq(slave);
  EXPECT_TRUE(engine.is_idle());
  EXPECT_EQ(slave.read_intr_stat(), 0u);

  // IRQ 6: Coalesced RRxFull(0x30, first) | RRestartDet (Write -> Repeated START -> Write) followed by payload byte
  // (first=false) must NOT overwrite reg_addr; payload must be stored at 0x30.
  regs.ic_data_cmd.write(Cmd::Dat::value(0x30u), Cmd::FirstDataByte::value(true));
  mmio::simulate_hw_state(regs.ic_status, Status::Rfne::shifted_mask);
  mmio::simulate_hw_state(regs.ic_intr_stat, Intr::RRxFull::shifted_mask | Intr::RRestartDet::shifted_mask);
  engine.service_irq(slave);
  EXPECT_TRUE(engine.is_reading());  // a repeated START after a write: a read is expected (the pointer is unaffected)
  EXPECT_EQ(engine.reg_addr(), 0x30u);

  regs.ic_data_cmd.write(Cmd::Dat::value(0x7eu), Cmd::FirstDataByte::value(false));
  mmio::simulate_hw_state(regs.ic_status, Status::Rfne::shifted_mask);
  mmio::simulate_hw_state(regs.ic_intr_stat, Intr::RRxFull::shifted_mask);
  engine.service_irq(slave);
  EXPECT_TRUE(engine.is_writing());
  EXPECT_EQ(engine.memory()[0x30u], 0x7eu);
  EXPECT_EQ(engine.reg_addr(), 0x31u);

  // IRQ 7: Coalesced RRxFull(0x40, first) | RStopDet (stale STOP_DET from prior txn) followed by payload byte
  // (first=false) must store into 0x40 instead of overwriting reg_addr.
  regs.ic_data_cmd.write(Cmd::Dat::value(0x40u), Cmd::FirstDataByte::value(true));
  mmio::simulate_hw_state(regs.ic_status, Status::Rfne::shifted_mask);
  mmio::simulate_hw_state(regs.ic_intr_stat, Intr::RRxFull::shifted_mask | Intr::RStopDet::shifted_mask);
  engine.service_irq(slave);
  EXPECT_TRUE(engine.is_idle());
  EXPECT_EQ(engine.reg_addr(), 0x40u);

  regs.ic_data_cmd.write(Cmd::Dat::value(0x9cu), Cmd::FirstDataByte::value(false));
  mmio::simulate_hw_state(regs.ic_status, Status::Rfne::shifted_mask);
  mmio::simulate_hw_state(regs.ic_intr_stat, Intr::RRxFull::shifted_mask);
  engine.service_irq(slave);
  EXPECT_TRUE(engine.is_writing());
  EXPECT_EQ(engine.memory()[0x40u], 0x9cu);
  EXPECT_EQ(engine.reg_addr(), 0x41u);
}

TEST(Rp2040SpiSlaveTest, DividerCalculationAccuracyAndPostdiv256NoOverflow) {
  // 125 MHz / 200 kHz: prescale=2 gives min 244 kHz (>200 kHz), so prescale=4 must be selected.
  constexpr auto divs_200k = rp2040::hal::compute_spi_dividers(125'000'000u, 200'000u);
  static_assert(divs_200k.prescale == 4u);
  static_assert(divs_200k.actual_hz <= 200'000u);
  EXPECT_EQ(divs_200k.prescale, 4u);
  EXPECT_LE(divs_200k.actual_hz, 200'000u);
  EXPECT_GE(divs_200k.actual_hz, 198'000u);

  // Very low baud rate requiring postdiv=256 must not wrap uint8_t to 0.
  constexpr auto divs_low = rp2040::hal::compute_spi_dividers(125'000'000u, 1'000u);
  static_assert(divs_low.prescale == 254u);
  static_assert(divs_low.postdiv == 256u);
  static_assert(divs_low.actual_hz > 0u);
  EXPECT_EQ(divs_low.postdiv, 256u);
}

TEST(Rp2040SpiSlaveTest, InitSlaveClockRuleFifoAndIrqHelpers) {
  auto regs = rp2040::regs::svd::Spi<SimOps>{};
  auto spi = rp2040::hal::Spi<0, SimOps>{regs};

  // PL022 slave clocking constraint: peri_clock_hz >= 12 * baudrate_hz (enforced by both init() and init_slave()).
  const auto too_fast = spi.init_slave({.baudrate_hz = 11'000'000u, .peri_clock_hz = 125'000'000u});
  ASSERT_FALSE(too_fast.has_value());
  EXPECT_EQ(too_fast.error(), drivers::BusError::InvalidArg);
  EXPECT_FALSE(spi.is_enabled());

  const auto direct_slave_too_fast =
      spi.init({.baudrate_hz = 11'000'000u, .peri_clock_hz = 125'000'000u, .slave = true});
  ASSERT_FALSE(direct_slave_too_fast.has_value());
  EXPECT_EQ(direct_slave_too_fast.error(), drivers::BusError::InvalidArg);

  const auto baud_gt_peri = spi.init({.baudrate_hz = 126'000'000u, .peri_clock_hz = 125'000'000u});
  ASSERT_FALSE(baud_gt_peri.has_value());
  EXPECT_EQ(baud_gt_peri.error(), drivers::BusError::InvalidArg);

  const auto zero_baud = spi.init_slave({.baudrate_hz = 0u, .peri_clock_hz = 125'000'000u});
  ASSERT_FALSE(zero_baud.has_value());
  EXPECT_EQ(zero_baud.error(), drivers::BusError::InvalidArg);

  // Pre-set SOD (slave output disable) to verify init_slave clears it.
  using Cr1 = rp2040::regs::svd::Spi<SimOps>::Sspcr1;
  regs.sspcr1.set<Cr1::Sod>();

  // Valid slave config (12 * 10 MHz = 120 MHz <= 125 MHz).
  const auto ok = spi.init_slave({
      .baudrate_hz = 10'000'000u,
      .peri_clock_hz = 125'000'000u,
      .mode = rp2040::hal::SpiMode::Mode1,
      .data_bits = 8u,
  });
  ASSERT_TRUE(ok.has_value());
  EXPECT_TRUE(spi.is_enabled());
  EXPECT_TRUE(regs.sspcr1.read<Cr1::Ms>());
  EXPECT_FALSE(regs.sspcr1.read<Cr1::Sod>());
  EXPECT_FALSE(regs.sspcr0.read<rp2040::regs::svd::Spi<SimOps>::Sspcr0::Spo>());
  EXPECT_TRUE(regs.sspcr0.read<rp2040::regs::svd::Spi<SimOps>::Sspcr0::Sph>());

  // Non-blocking FIFO helpers.
  using Sr = rp2040::regs::svd::Spi<SimOps>::Sspsr;
  mmio::simulate_hw_state(regs.sspsr, 0u);
  EXPECT_FALSE(spi.try_write_byte(0x42u));
  EXPECT_FALSE(spi.try_read_byte().has_value());
  EXPECT_EQ(spi.drain_rx(), 0u);

  mmio::simulate_hw_state(regs.sspsr, Sr::Tnf::shifted_mask);
  EXPECT_TRUE(spi.try_write_byte(0x42u));
  EXPECT_EQ(regs.sspdr.read() & 0xffu, 0x42u);

  regs.sspdr.write_raw(0xabu);
  mmio::simulate_hw_state(regs.sspsr, Sr::Rne::shifted_mask);
  const auto byte = spi.try_read_byte();
  ASSERT_TRUE(byte.has_value());
  EXPECT_EQ(*byte, 0xabu);
  EXPECT_FALSE(spi.try_read_byte().has_value());

  regs.sspdr.write_raw(0xcdu);
  mmio::simulate_hw_state(regs.sspsr, Sr::Rne::shifted_mask);
  EXPECT_EQ(spi.drain_rx(), 1u);
  EXPECT_FALSE(spi.is_readable());

  // PL022 IRQ mask / status / clear helpers.
  using rp2040::hal::SpiIrq;
  spi.set_irq_enabled(SpiIrq::RxOverrun | SpiIrq::RxHalfFull, true);
  EXPECT_EQ(regs.sspimsc.read(),
            static_cast<std::uint32_t>(SpiIrq::RxOverrun) | static_cast<std::uint32_t>(SpiIrq::RxHalfFull));

  spi.set_irq_enabled(SpiIrq::RxOverrun, false);
  EXPECT_EQ(regs.sspimsc.read(), static_cast<std::uint32_t>(SpiIrq::RxHalfFull));

  const auto mis_val = SpiIrq::RxOverrun | SpiIrq::RxTimeout | SpiIrq::RxHalfFull;
  mmio::simulate_hw_state(regs.sspmis, mis_val);
  EXPECT_EQ(spi.masked_irq_status(), mis_val);

  spi.clear_irqs(SpiIrq::RxOverrun | SpiIrq::RxTimeout);
  EXPECT_EQ(regs.sspicr.read(), 0x03u);
  EXPECT_EQ(spi.masked_irq_status(), static_cast<std::uint32_t>(SpiIrq::RxHalfFull));
}

// --- Pin-aware I2c init: the pins are muxed by the driver, and only a pair that is this block's compiles ---

namespace {

using test_support::PinBoard;

template <unsigned Index, unsigned Sda, unsigned Scl>
concept CanInitMasterOn = requires(rp2040::hal::I2c<Index, SimOps>& i2c, rp2040::hal::GpioPin<Sda, SimOps>& sda,
                                   rp2040::hal::GpioPin<Scl, SimOps>& scl) { i2c.init(sda, scl); };

template <unsigned Index, unsigned Sda, unsigned Scl>
concept CanInitSlaveOn = requires(rp2040::hal::I2c<Index, SimOps>& i2c, rp2040::hal::GpioPin<Sda, SimOps>& sda,
                                  rp2040::hal::GpioPin<Scl, SimOps>& scl) { i2c.init_slave(0x42u, sda, scl); };

}  // namespace

TEST(I2cPins, OnlyAPairThatIsThisBlocksSdaAndSclIsAccepted) {
  // I2C0: even pairs GP0/1, 4/5, 8/9, ..., 28/29. I2C1: GP2/3, 6/7, ..., 26/27. SDA is the even pin, SCL the odd one.
  static_assert(CanInitMasterOn<0, 0, 1> && CanInitMasterOn<0, 4, 5> && CanInitMasterOn<0, 28, 29>);
  static_assert(CanInitMasterOn<1, 2, 3> && CanInitMasterOn<1, 6, 7> && CanInitMasterOn<1, 26, 27>);
  static_assert(CanInitSlaveOn<0, 8, 9> && CanInitSlaveOn<1, 10, 11>);

  static_assert(!CanInitMasterOn<0, 6, 7>, "GP6/GP7 are I2C1's");
  static_assert(!CanInitMasterOn<1, 4, 5>, "GP4/GP5 are I2C0's");
  static_assert(!CanInitMasterOn<0, 5, 4>, "SDA and SCL swapped");
  static_assert(!CanInitMasterOn<0, 4, 7>, "SDA of one block with SCL of the other");
  static_assert(!CanInitMasterOn<0, 5, 5>, "an SCL pin as SDA");
  static_assert(!CanInitSlaveOn<0, 6, 7> && !CanInitSlaveOn<1, 4, 5> && !CanInitSlaveOn<0, 9, 8>);
  SUCCEED();
}

TEST(I2cPins, InitMuxesBothPinsWithPullUpsThenEnablesTheBlock) {
  auto board = PinBoard{};
  auto sda = board.pin<4>();
  auto scl = board.pin<5>();
  auto regs = rp2040::regs::svd::I2c<SimOps>{};
  auto i2c = rp2040::hal::I2c<0, SimOps>{regs};

  const auto hz = i2c.init(sda, scl, {.baudrate_hz = 400'000u});
  ASSERT_TRUE(hz.has_value());
  EXPECT_GT(*hz, 300'000u);
  EXPECT_TRUE(i2c.is_enabled());
  EXPECT_EQ(sda.function(), rp2040::hal::GpioFunction::I2c);
  EXPECT_EQ(scl.function(), rp2040::hal::GpioFunction::I2c);
  EXPECT_EQ(sda.pull(), rp2040::hal::Pull::Up);
  EXPECT_EQ(scl.pull(), rp2040::hal::Pull::Up);
}

TEST(I2cPins, InternalPullUpsCanBeLeftOffForBoardsWithTheirOwn) {
  auto board = PinBoard{};
  auto sda = board.pin<2>();
  auto scl = board.pin<3>();
  auto regs = rp2040::regs::svd::I2c<SimOps>{};
  auto i2c = rp2040::hal::I2c<1, SimOps>{regs};

  ASSERT_TRUE(i2c.init(sda, scl, {.internal_pull_ups = false}).has_value());
  EXPECT_EQ(sda.function(), rp2040::hal::GpioFunction::I2c);
  EXPECT_EQ(sda.pull(), rp2040::hal::Pull::None);
  EXPECT_EQ(scl.pull(), rp2040::hal::Pull::None);
}

TEST(I2cPins, SlaveInitMuxesThePinsToo) {
  auto board = PinBoard{};
  auto sda = board.pin<6>();
  auto scl = board.pin<7>();
  auto regs = rp2040::regs::svd::I2c<SimOps>{};
  auto i2c = rp2040::hal::I2c<1, SimOps>{regs};

  ASSERT_TRUE(i2c.init_slave(0x42u, sda, scl).has_value());
  EXPECT_TRUE(i2c.is_enabled());
  EXPECT_EQ(sda.function(), rp2040::hal::GpioFunction::I2c);
  EXPECT_EQ(scl.function(), rp2040::hal::GpioFunction::I2c);
  EXPECT_EQ(sda.pull(), rp2040::hal::Pull::Up);
}

TEST(I2cPins, AnInvalidConfigLeavesThePinsAndTheBlockAlone) {
  auto board = PinBoard{};
  auto sda = board.pin<4>();
  auto scl = board.pin<5>();
  auto regs = rp2040::regs::svd::I2c<SimOps>{};
  auto i2c = rp2040::hal::I2c<0, SimOps>{regs};
  const auto before = sda.function();

  const auto bad_rate = i2c.init(sda, scl, {.baudrate_hz = 0u});
  ASSERT_FALSE(bad_rate.has_value());
  EXPECT_EQ(bad_rate.error(), drivers::BusError::InvalidArg);
  const auto reserved = i2c.init_slave(0x00u, sda, scl);
  ASSERT_FALSE(reserved.has_value());
  EXPECT_EQ(reserved.error(), drivers::BusError::InvalidArg);

  EXPECT_EQ(sda.function(), before);
  EXPECT_EQ(scl.function(), before);
  EXPECT_NE(sda.function(), rp2040::hal::GpioFunction::I2c);
  EXPECT_FALSE(i2c.is_enabled());
}

// --- Pin-aware Spi init ---

namespace {

template <unsigned Index, unsigned Sck, unsigned Tx, unsigned Rx>
concept CanInitSpiMasterOn =
    requires(rp2040::hal::Spi<Index, SimOps>& spi, rp2040::hal::GpioPin<Sck, SimOps>& sck,
             rp2040::hal::GpioPin<Tx, SimOps>& tx, rp2040::hal::GpioPin<Rx, SimOps>& rx) { spi.init(sck, tx, rx); };

template <unsigned Index, unsigned Sck, unsigned Tx, unsigned Rx, unsigned Csn>
concept CanInitSpiSlaveOn = requires(rp2040::hal::Spi<Index, SimOps>& spi, rp2040::hal::GpioPin<Sck, SimOps>& sck,
                                     rp2040::hal::GpioPin<Tx, SimOps>& tx, rp2040::hal::GpioPin<Rx, SimOps>& rx,
                                     rp2040::hal::GpioPin<Csn, SimOps>& csn) { spi.init_slave(sck, tx, rx, csn); };

}  // namespace

TEST(SpiPins, OnlyThePadsOfThisBlockAreAccepted) {
  // RX = pin % 4 == 0, CSn 1, SCK 2, TX 3; SPI0 on GP0-7 and GP16-23, SPI1 on GP8-15 and GP24-29.
  static_assert(CanInitSpiMasterOn<0, 2, 3, 0> && CanInitSpiMasterOn<0, 18, 19, 16> && CanInitSpiMasterOn<0, 6, 7, 4>);
  static_assert(CanInitSpiMasterOn<1, 10, 11, 8> && CanInitSpiMasterOn<1, 26, 27, 24>);
  static_assert(CanInitSpiSlaveOn<0, 2, 3, 0, 1> && CanInitSpiSlaveOn<1, 10, 11, 8, 9>);
  // Each pad is muxed on its own, so pads from different groups of the same block are fine.
  static_assert(CanInitSpiMasterOn<0, 2, 3, 4> && CanInitSpiSlaveOn<0, 2, 3, 4, 5>);

  static_assert(!CanInitSpiMasterOn<1, 2, 3, 0>, "GP0-GP3 are SPI0's");
  static_assert(!CanInitSpiMasterOn<0, 10, 11, 8>, "GP8-GP11 are SPI1's");
  static_assert(!CanInitSpiMasterOn<0, 3, 2, 0>, "SCK and TX swapped");
  static_assert(!CanInitSpiMasterOn<0, 2, 3, 8>, "RX from the other block");
  static_assert(!CanInitSpiSlaveOn<0, 2, 3, 0, 6>, "GP6 is an SCK pad, not a CSn pad");
  static_assert(!CanInitSpiSlaveOn<0, 2, 3, 0, 9>, "CSn from the other block");
  SUCCEED();
}

TEST(SpiPins, MasterInitMuxesSckTxAndRxAndLeavesChipSelectAlone) {
  auto board = PinBoard{};
  auto sck = board.pin<18>();
  auto tx = board.pin<19>();
  auto rx = board.pin<16>();
  auto csn = board.pin<17>();
  auto regs = rp2040::regs::svd::Spi<SimOps>{};
  auto spi = rp2040::hal::Spi<0, SimOps>{regs};
  const auto csn_before = csn.function();

  const auto hz = spi.init(sck, tx, rx, {.baudrate_hz = 1'000'000u});
  ASSERT_TRUE(hz.has_value());
  EXPECT_EQ(sck.function(), rp2040::hal::GpioFunction::Spi);
  EXPECT_EQ(tx.function(), rp2040::hal::GpioFunction::Spi);
  EXPECT_EQ(rx.function(), rp2040::hal::GpioFunction::Spi);
  EXPECT_EQ(csn.function(), csn_before);
  EXPECT_FALSE(regs.sspcr1.read<rp2040::regs::svd::Spi<SimOps>::Sspcr1::Ms>());  // master
}

TEST(SpiPins, TheMasterOverloadIsAlwaysAMasterEvenIfTheConfigSaysSlave) {
  auto board = PinBoard{};
  auto sck = board.pin<2>();
  auto tx = board.pin<3>();
  auto rx = board.pin<0>();
  auto regs = rp2040::regs::svd::Spi<SimOps>{};
  auto spi = rp2040::hal::Spi<0, SimOps>{regs};

  ASSERT_TRUE(spi.init(sck, tx, rx, {.baudrate_hz = 1'000'000u, .slave = true}).has_value());
  EXPECT_FALSE(regs.sspcr1.read<rp2040::regs::svd::Spi<SimOps>::Sspcr1::Ms>());
}

TEST(SpiPins, SlaveInitMuxesChipSelectToo) {
  auto board = PinBoard{};
  auto sck = board.pin<10>();
  auto tx = board.pin<11>();
  auto rx = board.pin<8>();
  auto csn = board.pin<9>();
  auto regs = rp2040::regs::svd::Spi<SimOps>{};
  auto spi = rp2040::hal::Spi<1, SimOps>{regs};

  ASSERT_TRUE(spi.init_slave(sck, tx, rx, csn, {.baudrate_hz = 1'000'000u}).has_value());
  EXPECT_EQ(csn.function(), rp2040::hal::GpioFunction::Spi);
  EXPECT_EQ(sck.function(), rp2040::hal::GpioFunction::Spi);
  EXPECT_TRUE(regs.sspcr1.read<rp2040::regs::svd::Spi<SimOps>::Sspcr1::Ms>());  // slave
}

TEST(SpiPins, AnInvalidConfigLeavesThePinsAlone) {
  auto board = PinBoard{};
  auto sck = board.pin<2>();
  auto tx = board.pin<3>();
  auto rx = board.pin<0>();
  auto csn = board.pin<1>();
  auto regs = rp2040::regs::svd::Spi<SimOps>{};
  auto spi = rp2040::hal::Spi<0, SimOps>{regs};
  const auto before = sck.function();

  const auto bad = spi.init(sck, tx, rx, {.baudrate_hz = 0u});
  ASSERT_FALSE(bad.has_value());
  EXPECT_EQ(bad.error(), drivers::BusError::InvalidArg);
  // PL022 slave clocking rule: the peripheral clock must be at least 12x the baud rate.
  const auto too_fast = spi.init_slave(sck, tx, rx, csn, {.baudrate_hz = 20'000'000u});
  ASSERT_FALSE(too_fast.has_value());
  EXPECT_EQ(too_fast.error(), drivers::BusError::InvalidArg);

  EXPECT_EQ(sck.function(), before);
  EXPECT_EQ(tx.function(), before);
  EXPECT_EQ(csn.function(), before);
}

// --- Native types: the pins are in the type, the simulated board builds the same ones as the Pico board ---

TEST(NativeI2c, InitMuxesTheBoardsDefaultPinsWithPullUps) {
  auto board = test_support::SimulatedBoard{};
  auto i2c = board.i2c0();
  using namespace rp2040::hal;

  ASSERT_TRUE(i2c.init({.baudrate_hz = 100'000u}).has_value());

  EXPECT_EQ(i2c.sda().function(), GpioFunction::I2c);
  EXPECT_EQ(i2c.scl().function(), GpioFunction::I2c);
  EXPECT_EQ(i2c.sda().pull(), Pull::Up);
  EXPECT_TRUE(i2c.is_enabled());
}

TEST(NativeI2c, ItIsAnI2cSoFunctionsTakingTheBlockStillAcceptIt) {
  auto board = test_support::SimulatedBoard{};
  auto i2c = board.i2c0();
  auto& as_block = static_cast<rp2040::hal::I2c<0, SimOps>&>(i2c);
  ASSERT_TRUE(as_block.init({.baudrate_hz = 100'000u}).has_value());  // the pin-less form, as timeout recovery uses
  static_assert(std::is_default_constructible_v<rp2040::board::pico::I2c0>);
}

TEST(NativeSpi, MasterInitMuxesTheBoardsDefaultPins) {
  auto board = test_support::SimulatedBoard{};
  auto spi = board.spi0();
  using namespace rp2040::hal;

  ASSERT_TRUE(spi.init({.baudrate_hz = 1'000'000u}).has_value());

  EXPECT_EQ(board.pins.pin<rp2040::board::pico::kDefaultSpi0SckPin>().function(), GpioFunction::Spi);
  EXPECT_EQ(board.pins.pin<rp2040::board::pico::kDefaultSpi0TxPin>().function(), GpioFunction::Spi);
  EXPECT_EQ(board.pins.pin<rp2040::board::pico::kDefaultSpi0RxPin>().function(), GpioFunction::Spi);
  EXPECT_NE(board.pins.pin<rp2040::board::pico::kDefaultSpi0CsnPin>().function(), GpioFunction::Spi);
}

TEST(NativeSpiSlave, InitMuxesChipSelectToo) {
  auto board = test_support::SimulatedBoard{};
  auto spi = board.spi0_slave();

  ASSERT_TRUE(spi.init_slave({.baudrate_hz = 1'000'000u}).has_value());

  EXPECT_EQ(board.pins.pin<rp2040::board::pico::kDefaultSpi0CsnPin>().function(), rp2040::hal::GpioFunction::Spi);
}

TEST(NativeI2c, ASlaveBlockOwnsItsPinsToo) {
  auto board = test_support::SimulatedBoard{};
  auto regs = rp2040::regs::svd::I2c<SimOps>{};
  auto slave = rp2040::hal::NativeI2c<1, 6, 7, SimOps>{regs, board.pins.pin<6>(), board.pins.pin<7>()};

  ASSERT_TRUE(slave.init_slave(0x42u, {.baudrate_hz = 100'000u}).has_value());

  EXPECT_EQ(slave.sda().function(), rp2040::hal::GpioFunction::I2c);
  EXPECT_EQ(slave.scl().function(), rp2040::hal::GpioFunction::I2c);
}

TEST(BoardPico, EveryDefaultPortAliasNamesPinsItsBlockCanUse) {
  // An alias alone does not instantiate the class, so its static_asserts only run when the type is completed.
  namespace pico = rp2040::board::pico;
  static_assert(sizeof(pico::Uart0) > 0u && sizeof(pico::Uart1) > 0u);
  static_assert(sizeof(pico::I2c0) > 0u && sizeof(pico::I2c1) > 0u);
  static_assert(sizeof(pico::Spi0) > 0u && sizeof(pico::Spi1) > 0u);
  static_assert(sizeof(pico::Spi0Slave) > 0u && sizeof(pico::Spi1Slave) > 0u);
  SUCCEED();
}
