#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "mmio/AtomicOps.hpp"
#include "mmio/Register.hpp"
#include "rp2040/hal/Dma.hpp"
#include "rp2040/hal/I2c.hpp"
#include "rp2040/hal/Pio.hpp"
#include "rp2040/hal/Spi.hpp"
#include "rp2040/hal/SpinLock.hpp"
#include "rp2040/regs/svd/All.hpp"

namespace {

using SimOps = mmio::SimulatedRp2040AtomicOps;

// Test-only raw inspector for Write-Only simulated registers (keeps WO read() forbidden in normal code).
template <typename RegT>
std::uint32_t raw_storage(const RegT& reg) noexcept {
  return *reinterpret_cast<const volatile std::uint32_t*>(&reg);
}

}  // namespace

TEST(Rp2040SvdTest, AllGeneratedPeripheralLayoutsCompileAndHaveExpectedBases) {
  static_assert(rp2040::regs::svd::kSpi0Base == 0x4003c000u);
  static_assert(rp2040::regs::svd::kSpi1Base == 0x40040000u);
  static_assert(rp2040::regs::svd::kI2c0Base == 0x40044000u);
  static_assert(rp2040::regs::svd::kI2c1Base == 0x40048000u);
  static_assert(rp2040::regs::svd::kDmaBase == 0x50000000u);
  static_assert(rp2040::regs::svd::kPio0Base == 0x50200000u);
  static_assert(rp2040::regs::svd::kPio1Base == 0x50300000u);
  static_assert(rp2040::regs::svd::kRtcBase == 0x4005c000u);
  static_assert(rp2040::regs::svd::kUsbBase == 0x50110000u);
  SUCCEED();
}

TEST(Rp2040SpinLockTest, HardwareSpinLockTryLockAndMoveOnlyRaiiGuard) {
  rp2040::regs::svd::Sio<SimOps> sio{};
  rp2040::hal::SpinLock<7, SimOps> lock(sio);

  EXPECT_FALSE(lock.is_locked());
  EXPECT_TRUE(lock.try_lock());
  EXPECT_TRUE(lock.is_locked());
  EXPECT_FALSE(lock.try_lock());  // Already claimed
  lock.unlock();
  EXPECT_FALSE(lock.is_locked());

  {
    rp2040::hal::SpinLockGuard guard1(lock);
    EXPECT_TRUE(guard1.owns_lock());
    EXPECT_TRUE(lock.is_locked());

    auto guard2 = std::move(guard1);
    EXPECT_FALSE(guard1.owns_lock());
    EXPECT_TRUE(guard2.owns_lock());
    EXPECT_TRUE(lock.is_locked());
  }
  EXPECT_FALSE(lock.is_locked());
}

TEST(Rp2040SpiTest, InitDividersTransferAndErrorChecking) {
  constexpr auto divs_1m = rp2040::hal::compute_spi_dividers(125'000'000u, 1'000'000u);
  static_assert(divs_1m.prescale >= 2u && (divs_1m.prescale % 2u) == 0u);
  static_assert(divs_1m.actual_hz <= 1'000'000u && divs_1m.actual_hz >= 990'000u);

  rp2040::regs::svd::Spi<SimOps> regs{};
  rp2040::hal::Spi<0, SimOps> spi(regs);

  const std::array<std::byte, 3> tx{std::byte{0x11}, std::byte{0x22}, std::byte{0x33}};
  std::array<std::byte, 3> rx{};

  // Calling transfer before init must return NotEnabled.
  const auto uninit_res = spi.transfer(tx, rx);
  ASSERT_FALSE(uninit_res.has_value());
  EXPECT_EQ(uninit_res.error(), drivers::BusError::NotEnabled);

  const auto baud = spi.init({.baudrate_hz = 1'000'000u, .mode = rp2040::hal::SpiMode::Mode3});
  ASSERT_TRUE(baud.has_value());
  EXPECT_EQ(*baud, divs_1m.actual_hz);
  EXPECT_TRUE(spi.is_enabled());
  EXPECT_TRUE(regs.sspcr0.read<rp2040::regs::svd::Spi<SimOps>::Sspcr0::Spo>());
  EXPECT_TRUE(regs.sspcr0.read<rp2040::regs::svd::Spi<SimOps>::Sspcr0::Sph>());

  // Mismatched non-empty tx/rx lengths must return InvalidArg.
  std::array<std::byte, 2> short_rx{};
  const auto bad_len = spi.transfer(tx, short_rx);
  ASSERT_FALSE(bad_len.has_value());
  EXPECT_EQ(bad_len.error(), drivers::BusError::InvalidArg);

  // Simulate loopback FIFO: TNF=1, RNE=1 (each write to SSPDR is read back).
  using Sr = rp2040::regs::svd::Spi<SimOps>::Sspsr;
  mmio::simulate_hw_state(regs.sspsr, Sr::Tnf::shifted_mask | Sr::Rne::shifted_mask);
  const auto xfer = spi.transfer(tx, rx);
  ASSERT_TRUE(xfer.has_value());
  EXPECT_EQ(*xfer, 3u);
  EXPECT_EQ(rx, tx);
}

TEST(Rp2040I2cTest, TimingCalculationWriteReadAndAbortMapping) {
  constexpr auto fast = rp2040::hal::compute_i2c_timing(125'000'000u, 400'000u);
  static_assert(fast.actual_hz >= 395'000u && fast.actual_hz <= 405'000u);
  static_assert(fast.lcnt > fast.hcnt);

  rp2040::regs::svd::I2c<SimOps> regs{};
  rp2040::hal::I2c<0, SimOps> i2c(regs);

  const auto actual = i2c.init({.baudrate_hz = 400'000u});
  ASSERT_TRUE(actual.has_value());
  EXPECT_EQ(*actual, fast.actual_hz);
  EXPECT_TRUE(i2c.is_enabled());

  using Status = rp2040::regs::svd::I2c<SimOps>::IcStatus;
  using RawIntr = rp2040::regs::svd::I2c<SimOps>::IcRawIntrStat;
  mmio::simulate_hw_state(regs.ic_status, Status::Tfnf::shifted_mask | Status::Rfne::shifted_mask);
  mmio::simulate_hw_state(regs.ic_raw_intr_stat, RawIntr::TxEmpty::shifted_mask);

  const std::array<std::byte, 2> payload{std::byte{0xaa}, std::byte{0x55}};
  const auto wr = i2c.write(0x3cu, payload);
  ASSERT_TRUE(wr.has_value());
  EXPECT_EQ(*wr, 2u);
  EXPECT_EQ(regs.ic_tar.read<rp2040::regs::svd::I2c<SimOps>::IcTar::IcTarField>(), 0x3cu);

  // Simulate NACK on 7-bit address.
  using Abrt = rp2040::regs::svd::I2c<SimOps>::IcTxAbrtSource;
  mmio::simulate_hw_state(regs.ic_tx_abrt_source, Abrt::Abrt7bAddrNoack::shifted_mask);
  const auto nack = i2c.write(0x77u, payload);
  ASSERT_FALSE(nack.has_value());
  EXPECT_EQ(nack.error(), drivers::BusError::NackAddress);
}

TEST(Rp2040DmaTest, MoveOnlyRaiiChannelStartAndAbortOnDestruction) {
  rp2040::regs::svd::Dma<SimOps> regs{};

  {
    rp2040::hal::DmaChannel<3, SimOps> ch1(regs);
    auto cfg = rp2040::hal::DmaChannel<3, SimOps>::default_config();
    cfg.dreq = rp2040::hal::DmaDreq::Spi0Tx;
    ch1.start_transfer(0x20001000u, 0x4003c008u, 64u, cfg);

    EXPECT_EQ(regs.ch3_read_addr.read(), 0x20001000u);
    EXPECT_EQ(regs.ch3_write_addr.read(), 0x4003c008u);
    EXPECT_EQ(regs.ch3_trans_count.read(), 64u);
    EXPECT_TRUE(regs.ch3_ctrl_trig.read<rp2040::regs::svd::Dma<SimOps>::Ch3CtrlTrig::En>());

    // Mark channel busy, then move ownership to ch2:
    // ch1's move must NOT trigger abort(), while ch2's scope exit MUST write (1 << 3) to CHAN_ABORT.
    regs.ch3_ctrl_trig.set<rp2040::regs::svd::Dma<SimOps>::Ch3CtrlTrig::Busy>();
    auto ch2 = std::move(ch1);
    EXPECT_FALSE(ch1.owns_channel());
    EXPECT_TRUE(ch2.owns_channel());
    EXPECT_EQ(regs.chan_abort.read(), 0u);
  }

  // Once ch2 leaves scope while still busy, destructor aborts channel 3 automatically.
  EXPECT_EQ(regs.chan_abort.read(), 1u << 3u);
}

TEST(Rp2040PioTest, ProgramLoadAndMoveOnlyRaiiStateMachine) {
  rp2040::regs::svd::Pio<SimOps> regs{};
  rp2040::hal::PioBlock<0, SimOps> pio(regs);

  constexpr std::array<std::uint16_t, 2> kBlinkProg{0xe001u, 0xe000u};
  const auto off = pio.load_program({.instructions = kBlinkProg, .wrap_target = 0, .wrap = 1}, 4u);
  ASSERT_TRUE(off.has_value());
  EXPECT_EQ(*off, 4u);
  EXPECT_EQ(raw_storage(regs.instr_mem4), 0xe001u);
  EXPECT_EQ(raw_storage(regs.instr_mem5), 0xe000u);

  {
    rp2040::hal::PioStateMachine<0, 2, SimOps> sm1(regs);
    sm1.configure({.clkdiv_int = 125u, .wrap_bottom = 4u, .wrap_top = 5u, .set_base = 25u, .set_count = 1u}, 4u);
    sm1.set_enabled(true);
    EXPECT_TRUE(sm1.is_enabled());
    EXPECT_EQ(regs.sm2_clkdiv.read<rp2040::regs::svd::Pio<SimOps>::Sm2Clkdiv::Int_>(), 125u);

    EXPECT_TRUE(sm1.try_put(0xdeadbeefu));
    EXPECT_EQ(raw_storage(regs.txf2), 0xdeadbeefu);

    auto sm2 = std::move(sm1);
    EXPECT_FALSE(sm1.owns_sm());
    EXPECT_TRUE(sm2.is_enabled());
  }

  // Destructor cleanly disabled SM2.
  EXPECT_EQ(regs.ctrl.read() & (1u << 2u), 0u);
}
