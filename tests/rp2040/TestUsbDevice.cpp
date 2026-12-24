#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "mmio/AtomicOps.hpp"
#include "rp2040/hal/UsbDevice.hpp"
#include "rp2040/regs/types/Resets.hpp"

namespace {

using HostUsbRegs = rp2040::regs::svd::Usb<mmio::SimulatedRp2040AtomicOps>;
using HostResetsRegs = rp2040::regs::svd::Resets<mmio::SimulatedRp2040AtomicOps>;
using HostTimerRegs = rp2040::regs::svd::Timer<mmio::SimulatedRp2040AtomicOps>;
using HostSysinfoRegs = rp2040::regs::svd::Sysinfo<mmio::SimulatedRp2040AtomicOps>;
using HostUsbController = rp2040::hal::UsbDeviceController<mmio::SimulatedRp2040AtomicOps>;

// Helper to write to read-only simulated registers (INTS, CHIP_ID, RESET_DONE, TIMERAWL) in host tests.
template <typename RegT>
void set_sim_reg(RegT& reg, std::uint32_t value) {
  *reinterpret_cast<volatile std::uint32_t*>(&reg) = value;
}

struct RecordingUsbSink {
  int bus_resets = 0;
  int suspends = 0;
  int resumes = 0;
  std::vector<std::array<std::uint8_t, 8>> setups;
  std::vector<std::pair<std::uint8_t, std::uint32_t>> xfers;
  std::vector<std::uint32_t> sofs;

  void on_bus_reset() noexcept { ++bus_resets; }
  void on_setup_received(const std::uint8_t (&setup)[8]) noexcept {
    std::array<std::uint8_t, 8> copy{};
    for (std::size_t i = 0u; i < 8u; ++i) {
      copy[i] = setup[i];
    }
    setups.push_back(copy);
  }
  void on_xfer_complete(std::uint8_t ep_addr, std::uint32_t bytes) noexcept { xfers.emplace_back(ep_addr, bytes); }
  void on_sof(std::uint32_t frame) noexcept { sofs.push_back(frame); }
  void on_suspend() noexcept { ++suspends; }
  void on_resume() noexcept { ++resumes; }
};

struct UsbTestFixture : ::testing::Test {
  HostUsbRegs usb_regs{};
  rp2040::hal::UsbDpram dpram{};
  HostResetsRegs resets_regs{};
  HostTimerRegs timer_regs{};
  HostSysinfoRegs sysinfo_regs{};
  RecordingUsbSink sink{};

  void SetUp() override {
    // Mark all reset blocks done so reset_and_release<UsbCtrl>() completes immediately in host simulation.
    set_sim_reg(resets_regs.reset_done, rp2040::regs::kAllResetsMask);
    // Simulate RP2040 B2 silicon (revision == 2).
    set_sim_reg(sysinfo_regs.chip_id, std::uint32_t{2u} << 28u);
  }

  HostUsbController make_controller() {
    return HostUsbController(usb_regs, dpram, resets_regs, timer_regs, sysinfo_regs);
  }
};

TEST_F(UsbTestFixture, InitConfiguresPhyVbusEp0AndPullup) {
  // Pre-dirty DPRAM to verify init() zeroes all 4 KB.
  dpram.epx_data[0] = 0xAAu;
  dpram.epx_data[rp2040::hal::kUsbDpramEpxSize - 1u] = 0x55u;

  auto ctrl = make_controller();
  ctrl.init();

  EXPECT_EQ(dpram.epx_data[0], 0u);
  EXPECT_EQ(dpram.epx_data[rp2040::hal::kUsbDpramEpxSize - 1u], 0u);
  EXPECT_TRUE(usb_regs.usb_muxing.read<HostUsbRegs::UsbMuxing::ToPhy>());
  EXPECT_TRUE(usb_regs.usb_muxing.read<HostUsbRegs::UsbMuxing::Softcon>());
  EXPECT_TRUE(usb_regs.usb_pwr.read<HostUsbRegs::UsbPwr::VbusDetect>());
  EXPECT_TRUE(usb_regs.usb_pwr.read<HostUsbRegs::UsbPwr::VbusDetectOverrideEn>());
  EXPECT_TRUE(usb_regs.main_ctrl.read<HostUsbRegs::MainCtrl::ControllerEn>());
  EXPECT_FALSE(usb_regs.main_ctrl.read<HostUsbRegs::MainCtrl::HostNdevice>());
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::Ep0Int1buf>());
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::PullupEn>());
  EXPECT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::BuffStatus>());
  EXPECT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::BusReset>());
  EXPECT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::SetupReq>());

  // EP0 OUT and EP0 IN both point at ep0_buf_a and have nullptr endpoint_control.
  EXPECT_TRUE(ctrl.endpoint_state(0x00u).configured);
  EXPECT_TRUE(ctrl.endpoint_state(0x80u).configured);
  EXPECT_EQ(ctrl.endpoint_state(0x00u).endpoint_control, nullptr);
  EXPECT_EQ(ctrl.endpoint_state(0x80u).endpoint_control, nullptr);
  EXPECT_EQ(ctrl.endpoint_state(0x00u).hw_data_buf, dpram.ep0_buf_a);
  EXPECT_EQ(ctrl.endpoint_state(0x80u).hw_data_buf, dpram.ep0_buf_a);
}

TEST_F(UsbTestFixture, OpenEndpointsAllocatesDpramAndBusResetReclaimsIt) {
  auto ctrl = make_controller();
  ctrl.init();

  // CDC-ACM endpoints: EP1 IN (Interrupt 8B -> 64B), EP2 OUT (Bulk 64B -> 128B), EP2 IN (Bulk 64B -> 128B).
  EXPECT_TRUE(ctrl.open_endpoint(0x81u, 8u, rp2040::hal::UsbTransferType::Interrupt));
  EXPECT_TRUE(ctrl.open_endpoint(0x02u, 64u, rp2040::hal::UsbTransferType::Bulk));
  EXPECT_TRUE(ctrl.open_endpoint(0x82u, 64u, rp2040::hal::UsbTransferType::Bulk));

  EXPECT_EQ(ctrl.dpram_allocated_bytes(), 64u + 128u + 128u);

  // Verify EP_CTRL registers encode ENABLE, transfer type, and DPRAM offset.
  const std::uint32_t ep1_in_ctrl = dpram.ep_ctrl[0].in;
  EXPECT_NE(ep1_in_ctrl & rp2040::hal::usb_bits::kEpCtrlEnable, 0u);
  EXPECT_EQ((ep1_in_ctrl >> rp2040::hal::usb_bits::kEpCtrlBufferTypeShift) & 0x3u,
            static_cast<std::uint32_t>(rp2040::hal::UsbTransferType::Interrupt));
  EXPECT_EQ(ep1_in_ctrl & 0xfffu, rp2040::hal::kUsbDpramEpxOffset);

  const std::uint32_t ep2_out_ctrl = dpram.ep_ctrl[1].out;
  EXPECT_NE(ep2_out_ctrl & rp2040::hal::usb_bits::kEpCtrlEnable, 0u);
  EXPECT_EQ((ep2_out_ctrl >> rp2040::hal::usb_bits::kEpCtrlBufferTypeShift) & 0x3u,
            static_cast<std::uint32_t>(rp2040::hal::UsbTransferType::Bulk));
  EXPECT_EQ(ep2_out_ctrl & 0xfffu, rp2040::hal::kUsbDpramEpxOffset + 64u);

  // Simulate USB bus reset IRQ.
  ctrl.apply_device_address(7u);
  EXPECT_EQ(usb_regs.addr_endp.read<HostUsbRegs::AddrEndp::Address>(), 7u);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BusReset::shifted_mask);
  ctrl.handle_irq(sink);

  EXPECT_EQ(sink.bus_resets, 1);
  EXPECT_EQ(usb_regs.addr_endp.read(), 0u);
  EXPECT_EQ(ctrl.dpram_allocated_bytes(), 0u);
  EXPECT_EQ(dpram.ep_ctrl[0].in, 0u);
  EXPECT_EQ(dpram.ep_ctrl[1].out, 0u);
}

TEST_F(UsbTestFixture, SetupPacketAndSetAddressFlow) {
  auto ctrl = make_controller();
  ctrl.init();

  // Stage a SET_ADDRESS(5) SETUP packet in DPRAM.
  constexpr std::uint8_t kSetAddrSetup[8] = {0x00u, 0x05u, 0x05u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u};
  for (std::size_t i = 0u; i < 8u; ++i) {
    dpram.setup_packet[i] = kSetAddrSetup[i];
  }

  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::SetupReq::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.setups.size(), 1u);
  for (std::size_t i = 0u; i < 8u; ++i) {
    EXPECT_EQ(sink.setups[0][i], kSetAddrSetup[i]);
  }
  // Both EP0 OUT & IN next_pid must be DATA1 after SETUP.
  EXPECT_EQ(ctrl.endpoint_state(0x00u).next_pid, 1u);
  EXPECT_EQ(ctrl.endpoint_state(0x80u).next_pid, 1u);

  // TinyUSB calls set_address() -> queues ZLP on EP0 IN with DATA1 + FULL + LAST + AVAIL.
  ctrl.set_address();
  const std::uint32_t ep0_in_buf = dpram.ep_buf_ctrl[0].in;
  EXPECT_EQ(ep0_in_buf & rp2040::hal::usb_bits::kBufCtrlLenMask, 0u);
  EXPECT_NE(ep0_in_buf & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);
  EXPECT_NE(ep0_in_buf & rp2040::hal::usb_bits::kBufCtrlFull, 0u);
  EXPECT_NE(ep0_in_buf & rp2040::hal::usb_bits::kBufCtrlAvail, 0u);

  // Complete EP0 IN status stage and apply address 5.
  dpram.ep_buf_ctrl[0].in &= ~rp2040::hal::usb_bits::kBufCtrlFull;
  set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep0In::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.xfers.size(), 1u);
  EXPECT_EQ(sink.xfers[0].first, 0x80u);
  EXPECT_EQ(sink.xfers[0].second, 0u);

  ctrl.apply_device_address(5u);
  EXPECT_EQ(usb_regs.addr_endp.read<HostUsbRegs::AddrEndp::Address>(), 5u);
}

TEST_F(UsbTestFixture, BulkInDoubleBufferedAndBulkOutShortPacket) {
  auto ctrl = make_controller();
  ctrl.init();
  ASSERT_TRUE(ctrl.open_endpoint(0x82u, 64u, rp2040::hal::UsbTransferType::Bulk));
  ASSERT_TRUE(ctrl.open_endpoint(0x02u, 64u, rp2040::hal::UsbTransferType::Bulk));

  // 1. Send 100 bytes over Bulk IN (EP2 IN) -> double-buffered (64B in buf0, 36B in buf1).
  std::array<std::uint8_t, 100> tx{};
  for (std::size_t i = 0u; i < tx.size(); ++i) {
    tx[i] = static_cast<std::uint8_t>(i + 1u);
  }
  ASSERT_TRUE(ctrl.start_transfer(0x82u, tx.data(), static_cast<std::uint16_t>(tx.size())));

  // Endpoint control should be in double-buffered mode.
  EXPECT_NE(dpram.ep_ctrl[1].in & rp2040::hal::usb_bits::kEpCtrlDoubleBuffered, 0u);
  const std::uint32_t bc = dpram.ep_buf_ctrl[2].in;
  EXPECT_EQ(bc & rp2040::hal::usb_bits::kBufCtrlLenMask, 64u);
  EXPECT_EQ((bc >> 16u) & rp2040::hal::usb_bits::kBufCtrlLenMask, 36u);
  // buf0 = DATA0, buf1 = DATA1.
  EXPECT_EQ(bc & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);
  EXPECT_NE((bc >> 16u) & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);

  // Verify payload copied into DPRAM.
  const std::uint8_t* hw_in_buf = ctrl.endpoint_state(0x82u).hw_data_buf;
  EXPECT_EQ(hw_in_buf[0], 1u);
  EXPECT_EQ(hw_in_buf[63], 64u);
  EXPECT_EQ(hw_in_buf[64], 65u);
  EXPECT_EQ(hw_in_buf[99], 100u);

  // Simulate hardware completing both buffers.
  set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep2In::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.xfers.size(), 1u);
  EXPECT_EQ(sink.xfers[0].first, 0x82u);
  EXPECT_EQ(sink.xfers[0].second, 100u);

  // 2. Receive a short 12-byte packet into a 64-byte Bulk OUT transfer on EP2 OUT.
  std::array<std::uint8_t, 64> rx{};
  ASSERT_TRUE(ctrl.start_transfer(0x02u, rx.data(), static_cast<std::uint16_t>(rx.size())));
  // OUT stays single-buffered.
  EXPECT_EQ(dpram.ep_ctrl[1].out & rp2040::hal::usb_bits::kEpCtrlDoubleBuffered, 0u);

  std::uint8_t* hw_out_buf = ctrl.endpoint_state(0x02u).hw_data_buf;
  const char msg[] = "Hello RP2040";
  std::memcpy(hw_out_buf, msg, 12u);
  dpram.ep_buf_ctrl[2].out = 12u | rp2040::hal::usb_bits::kBufCtrlFull;

  set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep2Out::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.xfers.size(), 2u);
  EXPECT_EQ(sink.xfers[1].first, 0x02u);
  EXPECT_EQ(sink.xfers[1].second, 12u);
  EXPECT_EQ(std::memcmp(rx.data(), msg, 12u), 0);
}

TEST_F(UsbTestFixture, StallAndClearStallBehavior) {
  auto ctrl = make_controller();
  ctrl.init();
  ASSERT_TRUE(ctrl.open_endpoint(0x82u, 64u, rp2040::hal::UsbTransferType::Bulk));

  // Stalling EP0 IN arms EP_STALL_ARM.EP0_IN.
  ctrl.stall_endpoint(0x80u);
  EXPECT_TRUE(usb_regs.ep_stall_arm.read<HostUsbRegs::EpStallArm::Ep0In>());
  EXPECT_NE(dpram.ep_buf_ctrl[0].in & rp2040::hal::usb_bits::kBufCtrlStall, 0u);

  // Stalling and clearing stall on EP2 IN sets/clears STALL bit, preserves BUF_CTRL_SEL, and resets toggle to DATA0.
  ctrl.stall_endpoint(0x82u);
  EXPECT_NE(dpram.ep_buf_ctrl[2].in & rp2040::hal::usb_bits::kBufCtrlStall, 0u);
  EXPECT_NE(dpram.ep_buf_ctrl[2].in & rp2040::hal::usb_bits::kBufCtrlSel, 0u);
  EXPECT_FALSE(ctrl.endpoint_state(0x82u).active);
  ctrl.clear_stall(0x82u);
  EXPECT_EQ(dpram.ep_buf_ctrl[2].in & rp2040::hal::usb_bits::kBufCtrlStall, 0u);
  EXPECT_NE(dpram.ep_buf_ctrl[2].in & rp2040::hal::usb_bits::kBufCtrlSel, 0u);
  EXPECT_EQ(ctrl.endpoint_state(0x82u).next_pid, 0u);
}

TEST_F(UsbTestFixture, StallArmedBulkEndpointAbortsHardwareAndClearsBuffStatus) {
  auto ctrl = make_controller();
  ctrl.init();
  ASSERT_TRUE(ctrl.open_endpoint(0x83u, 64u, rp2040::hal::UsbTransferType::Bulk));

  // Arm a Bulk IN transfer on EP3 IN (sets AVAIL in DPRAM and active = true).
  auto payload = std::array<std::uint8_t, 64>{};
  ASSERT_TRUE(ctrl.start_transfer(0x83u, payload.data(), static_cast<std::uint16_t>(payload.size())));
  ASSERT_TRUE(ctrl.endpoint_state(0x83u).active);
  ASSERT_NE(dpram.ep_buf_ctrl[3].in & rp2040::hal::usb_bits::kBufCtrlAvail, 0u);

  // Pre-seed EP_ABORT_DONE and a stale BUFF_STATUS bit for EP3 IN (bit 6) on B2 silicon.
  constexpr auto kEp3InMask = HostUsbRegs::EpAbort::Ep3In::shifted_mask;
  // A different bit is set as well: a write-one-to-clear access shows up in the simulation as the register becoming
  // exactly the written mask, which pre-seeded values alone could never produce.
  constexpr auto kOtherBit = std::uint32_t{1u};
  set_sim_reg(usb_regs.ep_abort_done, kEp3InMask | kOtherBit);
  set_sim_reg(usb_regs.buff_status, kEp3InMask | kOtherBit);

  ctrl.stall_endpoint(0x83u);

  // EP_ABORT handshake completed and was cleared; BUFF_STATUS clear was written (RW1C).
  EXPECT_EQ(usb_regs.ep_abort.read() & kEp3InMask, 0u);
  EXPECT_EQ(usb_regs.ep_abort_done.read(), kEp3InMask);  // acknowledged with a write of exactly this bit
  EXPECT_EQ(usb_regs.buff_status.read(), kEp3InMask);    // stale status cleared the same way
  EXPECT_FALSE(ctrl.endpoint_state(0x83u).active);
  EXPECT_EQ(dpram.ep_buf_ctrl[3].in, rp2040::hal::usb_bits::kBufCtrlStall | rp2040::hal::usb_bits::kBufCtrlSel);
  EXPECT_EQ(dpram.ep_buf_ctrl[3].in & rp2040::hal::usb_bits::kBufCtrlAvail, 0u);

  // Also test clear_stall on B1 silicon (revision == 1) with a stale DATA1 bit.
  set_sim_reg(sysinfo_regs.chip_id, std::uint32_t{1u} << 28u);
  dpram.ep_buf_ctrl[3].in = rp2040::hal::usb_bits::kBufCtrlStall | rp2040::hal::usb_bits::kBufCtrlData1Pid;
  ctrl.clear_stall(0x83u);
  EXPECT_EQ(dpram.ep_buf_ctrl[3].in & rp2040::hal::usb_bits::kBufCtrlStall, 0u);
  EXPECT_EQ(dpram.ep_buf_ctrl[3].in & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);
  EXPECT_NE(dpram.ep_buf_ctrl[3].in & rp2040::hal::usb_bits::kBufCtrlSel, 0u);
  EXPECT_EQ(ctrl.endpoint_state(0x83u).next_pid, 0u);
}

TEST_F(UsbTestFixture, MultiRound512ByteMscBulkInAndBulkOutTransfers) {
  auto ctrl = make_controller();
  ctrl.init();
  ASSERT_TRUE(ctrl.open_endpoint(0x83u, 64u, rp2040::hal::UsbTransferType::Bulk));
  ASSERT_TRUE(ctrl.open_endpoint(0x03u, 64u, rp2040::hal::UsbTransferType::Bulk));

  // 1. 512-byte Bulk IN (MSC sector read): 4 double-buffered rounds of 2 x 64B = 128B each.
  auto tx = std::array<std::uint8_t, 512>{};
  for (auto i = std::size_t{0u}; i < tx.size(); ++i) {
    tx[i] = static_cast<std::uint8_t>(i ^ 0x5au);
  }
  ASSERT_TRUE(ctrl.start_transfer(0x83u, tx.data(), static_cast<std::uint16_t>(tx.size())));

  auto captured_in = std::array<std::uint8_t, 512>{};
  const auto* hw_in = ctrl.endpoint_state(0x83u).hw_data_buf;
  for (auto round = std::size_t{0u}; round < 4u; ++round) {
    ASSERT_NE(dpram.ep_ctrl[2].in & rp2040::hal::usb_bits::kEpCtrlDoubleBuffered, 0u);
    std::memcpy(captured_in.data() + round * 128u, hw_in, 128u);

    set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep3In::shifted_mask);
    set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
    ctrl.handle_irq(sink);
    if (round < 3u) {
      EXPECT_TRUE(sink.xfers.empty());
    }
  }

  ASSERT_EQ(sink.xfers.size(), 1u);
  EXPECT_EQ(sink.xfers[0].first, 0x83u);
  EXPECT_EQ(sink.xfers[0].second, 512u);
  EXPECT_EQ(captured_in, tx);

  // 2. 512-byte Bulk OUT (MSC sector write): 8 single-buffered 64B packets.
  auto rx = std::array<std::uint8_t, 512>{};
  ASSERT_TRUE(ctrl.start_transfer(0x03u, rx.data(), static_cast<std::uint16_t>(rx.size())));
  auto* hw_out = ctrl.endpoint_state(0x03u).hw_data_buf;

  for (auto pkt = std::size_t{0u}; pkt < 8u; ++pkt) {
    ASSERT_EQ(dpram.ep_ctrl[2].out & rp2040::hal::usb_bits::kEpCtrlDoubleBuffered, 0u);
    std::memcpy(hw_out, tx.data() + pkt * 64u, 64u);
    dpram.ep_buf_ctrl[3].out = 64u | rp2040::hal::usb_bits::kBufCtrlFull;

    set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep3Out::shifted_mask);
    set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
    ctrl.handle_irq(sink);
    if (pkt < 7u) {
      EXPECT_EQ(sink.xfers.size(), 1u);
    }
  }

  ASSERT_EQ(sink.xfers.size(), 2u);
  EXPECT_EQ(sink.xfers[1].first, 0x03u);
  EXPECT_EQ(sink.xfers[1].second, 512u);
  EXPECT_EQ(rx, tx);
}

}  // namespace
