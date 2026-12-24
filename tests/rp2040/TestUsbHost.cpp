#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "mmio/AtomicOps.hpp"
#include "rp2040/hal/UsbHost.hpp"
#include "rp2040/regs/types/Resets.hpp"
#include "rp2040/usb/HidProtocol.hpp"

namespace {

using HostUsbRegs = rp2040::regs::svd::Usb<mmio::SimulatedRp2040AtomicOps>;
using HostResetsRegs = rp2040::regs::svd::Resets<mmio::SimulatedRp2040AtomicOps>;
using HostSysinfoRegs = rp2040::regs::svd::Sysinfo<mmio::SimulatedRp2040AtomicOps>;
using HostController = rp2040::hal::UsbHostController<mmio::SimulatedRp2040AtomicOps>;

// Helper to write to read-only simulated registers (INTS, CHIP_ID, RESET_DONE, SOF_RD, SIE_STATUS) in host tests.
template <typename RegT>
void set_sim_reg(RegT& reg, std::uint32_t value) {
  *reinterpret_cast<volatile std::uint32_t*>(&reg) = value;
}

struct RecordedXfer {
  std::uint8_t dev_addr = 0u;
  std::uint8_t ep_addr = 0u;
  std::uint32_t bytes = 0u;
  rp2040::hal::UsbHostXferResult result = rp2040::hal::UsbHostXferResult::Success;
};

struct RecordingHostSink {
  std::vector<rp2040::hal::UsbHostSpeed> attaches;
  int removes = 0;
  int resumes = 0;
  std::vector<RecordedXfer> xfers;

  void on_device_attach(rp2040::hal::UsbHostSpeed speed) noexcept { attaches.push_back(speed); }
  void on_device_remove() noexcept { ++removes; }
  void on_xfer_complete(std::uint8_t dev_addr, std::uint8_t ep_addr, std::uint32_t bytes,
                        rp2040::hal::UsbHostXferResult result) noexcept {
    xfers.push_back(RecordedXfer{.dev_addr = dev_addr, .ep_addr = ep_addr, .bytes = bytes, .result = result});
  }
  void on_resume() noexcept { ++resumes; }
};

struct UsbHostTestFixture : ::testing::Test {
  HostUsbRegs usb_regs{};
  rp2040::hal::UsbHostDpram dpram{};
  HostResetsRegs resets_regs{};
  HostSysinfoRegs sysinfo_regs{};
  RecordingHostSink sink{};

  void SetUp() override {
    set_sim_reg(resets_regs.reset_done, rp2040::regs::kAllResetsMask);
    // Simulate RP2040 B2 silicon (revision == 2).
    set_sim_reg(sysinfo_regs.chip_id, std::uint32_t{2u} << 28u);
  }

  HostController make_controller() { return HostController(usb_regs, dpram, resets_regs, sysinfo_regs); }
};

TEST_F(UsbHostTestFixture, DpramLayoutAndSlotOffsets) {
  EXPECT_EQ(sizeof(rp2040::hal::UsbHostDpram), 4096u);
  EXPECT_EQ(offsetof(rp2040::hal::UsbHostDpram, setup_packet), 0x0000u);
  EXPECT_EQ(offsetof(rp2040::hal::UsbHostDpram, int_ep_ctrl), 0x0008u);
  EXPECT_EQ(offsetof(rp2040::hal::UsbHostDpram, epx_buf_ctrl), 0x0080u);
  EXPECT_EQ(offsetof(rp2040::hal::UsbHostDpram, int_ep_buffer_ctrl), 0x0088u);
  EXPECT_EQ(offsetof(rp2040::hal::UsbHostDpram, epx_ctrl), 0x0100u);
  EXPECT_EQ(offsetof(rp2040::hal::UsbHostDpram, epx_data), 0x0180u);

  const auto* base = reinterpret_cast<const std::uint8_t*>(&dpram);
  for (auto slot = std::size_t{0u}; slot < rp2040::hal::kUsbHostInterruptEndpoints; ++slot) {
    const auto offset = static_cast<std::size_t>(&dpram.epx_data[64u * (slot + 2u)] - base);
    EXPECT_EQ(offset & 0x3fu, 0u);
    EXPECT_EQ(offset, 0x0180u + 64u * (slot + 2u));
  }
}

TEST_F(UsbHostTestFixture, InitAndDeinitConfigureHostModeRegisters) {
  dpram.epx_data[0] = 0xAAu;
  dpram.epx_data[rp2040::hal::kUsbDpramEpxSize - 1u] = 0x55u;

  auto ctrl = make_controller();
  ctrl.init(/*enable_vbus_out=*/true);

  EXPECT_EQ(dpram.epx_data[0], 0u);
  EXPECT_EQ(dpram.epx_data[rp2040::hal::kUsbDpramEpxSize - 1u], 0u);
  EXPECT_TRUE(usb_regs.usb_muxing.read<HostUsbRegs::UsbMuxing::ToPhy>());
  EXPECT_TRUE(usb_regs.usb_muxing.read<HostUsbRegs::UsbMuxing::Softcon>());
  EXPECT_TRUE(usb_regs.usb_pwr.read<HostUsbRegs::UsbPwr::VbusDetect>());
  EXPECT_TRUE(usb_regs.usb_pwr.read<HostUsbRegs::UsbPwr::VbusDetectOverrideEn>());
  EXPECT_TRUE(usb_regs.main_ctrl.read<HostUsbRegs::MainCtrl::ControllerEn>());
  EXPECT_TRUE(usb_regs.main_ctrl.read<HostUsbRegs::MainCtrl::HostNdevice>());

  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::SofEn>());
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::KeepAliveEn>());
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::PulldownEn>());
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::Ep0Int1buf>());
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::VbusEn>());

  EXPECT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::BuffStatus>());
  EXPECT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::HostConnDis>());
  EXPECT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::HostResume>());
  EXPECT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::Stall>());
  EXPECT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::TransComplete>());
  EXPECT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::ErrorRxTimeout>());
  EXPECT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::ErrorDataSeq>());

  set_sim_reg(usb_regs.sof_rd, 0x03a5u);
  EXPECT_EQ(ctrl.frame_number(), 0x03a5u);

  ctrl.init(/*enable_vbus_out=*/false);
  EXPECT_FALSE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::VbusEn>());

  ctrl.deinit();
  EXPECT_EQ(usb_regs.sie_ctrl.read(), 0u);
  EXPECT_EQ(usb_regs.inte.read(), 0u);
  EXPECT_EQ(usb_regs.int_ep_ctrl.read(), 0u);
  EXPECT_EQ(ctrl.port_state(), rp2040::hal::UsbHostPortState::Detached);
}

TEST_F(UsbHostTestFixture, RootHubPortLifecycleStateMachine) {
  auto ctrl = make_controller();
  ctrl.init();

  EXPECT_EQ(ctrl.port_state(), rp2040::hal::UsbHostPortState::Detached);
  EXPECT_FALSE(ctrl.port_connected());
  EXPECT_EQ(ctrl.port_speed(), rp2040::hal::UsbHostSpeed::Disconnected);

  // 1. Full-Speed device attach (SIE_STATUS.SPEED = 2).
  set_sim_reg(usb_regs.sie_status, std::uint32_t{2u} << HostUsbRegs::SieStatus::Speed::offset);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::HostConnDis::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.attaches.size(), 1u);
  EXPECT_EQ(sink.attaches[0], rp2040::hal::UsbHostSpeed::Full);
  EXPECT_EQ(ctrl.port_state(), rp2040::hal::UsbHostPortState::Attached);
  // Latched speed survives RW1C clear of SIE_STATUS.SPEED in host RAM simulation.
  EXPECT_TRUE(ctrl.port_connected());
  EXPECT_EQ(ctrl.port_speed(), rp2040::hal::UsbHostSpeed::Full);

  // 2. Port reset (TinyUSB mode: drive_se0 = false leaves ResetBus clear).
  ctrl.port_reset_begin(/*drive_se0=*/false);
  EXPECT_EQ(ctrl.port_state(), rp2040::hal::UsbHostPortState::Resetting);
  EXPECT_FALSE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::ResetBus>());
  ctrl.port_reset_end();
  EXPECT_EQ(ctrl.port_state(), rp2040::hal::UsbHostPortState::Operational);
  EXPECT_TRUE(ctrl.port_connected());
  EXPECT_EQ(ctrl.port_speed(), rp2040::hal::UsbHostSpeed::Full);

  // 3. Explicit raw SE0 reset (drive_se0 = true sets ResetBus).
  ctrl.port_reset_begin(/*drive_se0=*/true);
  EXPECT_EQ(ctrl.port_state(), rp2040::hal::UsbHostPortState::Resetting);
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::ResetBus>());
  ctrl.port_reset_end();
  EXPECT_EQ(ctrl.port_state(), rp2040::hal::UsbHostPortState::Operational);

  // 4. Start a control SETUP transfer and verify detach aborts it cleanly.
  constexpr std::uint8_t kSetup[8] = {0x80u, 0x06u, 0x00u, 0x01u, 0x00u, 0x00u, 0x12u, 0x00u};
  ASSERT_TRUE(ctrl.send_setup(0u, kSetup));
  ASSERT_TRUE(ctrl.epx_state().active);

  set_sim_reg(usb_regs.sie_status, 0u);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::HostConnDis::shifted_mask);
  ctrl.handle_irq(sink);

  EXPECT_EQ(sink.removes, 1);
  EXPECT_EQ(ctrl.port_state(), rp2040::hal::UsbHostPortState::Detached);
  EXPECT_FALSE(ctrl.port_connected());
  EXPECT_EQ(ctrl.port_speed(), rp2040::hal::UsbHostSpeed::Disconnected);
  EXPECT_FALSE(ctrl.epx_state().active);

  // 5. Low-Speed device attach (SIE_STATUS.SPEED = 1).
  set_sim_reg(usb_regs.sie_status, std::uint32_t{1u} << HostUsbRegs::SieStatus::Speed::offset);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::HostConnDis::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.attaches.size(), 2u);
  EXPECT_EQ(sink.attaches[1], rp2040::hal::UsbHostSpeed::Low);
  EXPECT_EQ(ctrl.port_state(), rp2040::hal::UsbHostPortState::Attached);
  EXPECT_EQ(ctrl.port_speed(), rp2040::hal::UsbHostSpeed::Low);
}

TEST_F(UsbHostTestFixture, ControlEnumerationFlowSetupMultiPacketInStatusOutAndDoubleBufferedOut) {
  auto ctrl = make_controller();
  ctrl.init();
  ASSERT_TRUE(ctrl.open_endpoint(1u, 0x00u, 64u, rp2040::hal::UsbTransferType::Control));

  // 1. SETUP stage (GET_DESCRIPTOR, 150 bytes).
  constexpr std::uint8_t kGetDesc[8] = {0x80u, 0x06u, 0x00u, 0x02u, 0x00u, 0x00u, 0x96u, 0x00u};
  ASSERT_TRUE(ctrl.send_setup(1u, kGetDesc, /*need_preamble=*/false));
  for (auto i = std::size_t{0u}; i < 8u; ++i) {
    EXPECT_EQ(dpram.setup_packet[i], kGetDesc[i]);
  }
  EXPECT_EQ(usb_regs.addr_endp.read<HostUsbRegs::AddrEndp::Address>(), 1u);
  EXPECT_EQ(usb_regs.addr_endp.read<HostUsbRegs::AddrEndp::Endpoint>(), 0u);
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::SendSetup>());
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::StartTrans>());
  EXPECT_EQ(ctrl.epx_state().next_pid, 1u);

  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::TransComplete::shifted_mask);
  ctrl.handle_irq(sink);
  ASSERT_EQ(sink.xfers.size(), 1u);
  EXPECT_EQ(sink.xfers[0].dev_addr, 1u);
  EXPECT_EQ(sink.xfers[0].ep_addr, 0x00u);
  EXPECT_EQ(sink.xfers[0].bytes, 8u);
  EXPECT_EQ(sink.xfers[0].result, rp2040::hal::UsbHostXferResult::Success);

  // 2. DATA IN stage on EP0 IN (0x80): request 150 bytes, device sends 64 + 64 + 12 (short packet = 140 bytes).
  auto rx = std::array<std::uint8_t, 150>{};
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x80u, rx.data(), static_cast<std::uint16_t>(rx.size())));

  // Host IN stays single-buffered; packet 1 must use DATA1.
  EXPECT_EQ(dpram.epx_ctrl & rp2040::hal::usb_bits::kEpCtrlDoubleBuffered, 0u);
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::ReceiveData>());
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::StartTrans>());
  EXPECT_NE(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);
  EXPECT_EQ(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlLenMask, 64u);

  // Packet 1 (64 bytes, DATA1).
  for (auto i = std::size_t{0u}; i < 64u; ++i) {
    dpram.epx_data[i] = static_cast<std::uint8_t>(i);
  }
  dpram.epx_buf_ctrl = 64u | rp2040::hal::usb_bits::kBufCtrlFull;
  set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep0In::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_EQ(sink.xfers.size(), 1u);

  // Packet 2 armed with DATA0.
  EXPECT_EQ(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);
  EXPECT_EQ(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlLenMask, 64u);
  for (auto i = std::size_t{0u}; i < 64u; ++i) {
    dpram.epx_data[i] = static_cast<std::uint8_t>(64u + i);
  }
  dpram.epx_buf_ctrl = 64u | rp2040::hal::usb_bits::kBufCtrlFull;
  set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep0In::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_EQ(sink.xfers.size(), 1u);

  // Packet 3 armed with DATA1 (22 remaining), but device responds with 12-byte short packet.
  EXPECT_NE(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);
  EXPECT_EQ(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlLenMask, 22u);
  for (auto i = std::size_t{0u}; i < 12u; ++i) {
    dpram.epx_data[i] = static_cast<std::uint8_t>(128u + i);
  }
  dpram.epx_buf_ctrl = 12u | rp2040::hal::usb_bits::kBufCtrlFull;
  set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep0In::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.xfers.size(), 2u);
  EXPECT_EQ(sink.xfers[1].dev_addr, 1u);
  EXPECT_EQ(sink.xfers[1].ep_addr, 0x80u);
  EXPECT_EQ(sink.xfers[1].bytes, 140u);
  EXPECT_EQ(sink.xfers[1].result, rp2040::hal::UsbHostXferResult::Success);
  for (auto i = std::size_t{0u}; i < 140u; ++i) {
    EXPECT_EQ(rx[i], static_cast<std::uint8_t>(i));
  }

  // 3. STATUS OUT stage (0x00, ZLP): direction flip MUST reset next_pid to DATA1 per USB 2.0 §8.5.3.
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x00u, nullptr, 0u));
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::SendData>());
  EXPECT_NE(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);
  EXPECT_NE(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlFull, 0u);
  EXPECT_NE(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlLast, 0u);
  EXPECT_EQ(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlLenMask, 0u);

  dpram.epx_buf_ctrl = 0u;
  set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep0In::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.xfers.size(), 3u);
  EXPECT_EQ(sink.xfers[2].ep_addr, 0x00u);
  EXPECT_EQ(sink.xfers[2].bytes, 0u);

  // 4. Multi-packet double-buffered EPX OUT transfer (100 bytes: 64B buf0 + 36B buf1).
  auto tx = std::array<std::uint8_t, 100>{};
  for (auto i = std::size_t{0u}; i < tx.size(); ++i) {
    tx[i] = static_cast<std::uint8_t>(0xa0u + (i & 0x3fu));
  }
  ASSERT_TRUE(ctrl.send_setup(1u, kGetDesc, /*need_preamble=*/true));
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::PreambleEn>());
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::TransComplete::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_TRUE(ctrl.start_transfer(1u, 0x00u, tx.data(), static_cast<std::uint16_t>(tx.size())));
  EXPECT_NE(dpram.epx_ctrl & rp2040::hal::usb_bits::kEpCtrlDoubleBuffered, 0u);
  EXPECT_EQ(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlLenMask, 64u);
  EXPECT_EQ((dpram.epx_buf_ctrl >> 16u) & rp2040::hal::usb_bits::kBufCtrlLenMask, 36u);
  // buf0 = DATA1, buf1 = DATA0.
  EXPECT_NE(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);
  EXPECT_EQ((dpram.epx_buf_ctrl >> 16u) & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);
  EXPECT_EQ(std::memcmp(dpram.epx_data, tx.data(), 100u), 0);

  set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep0In::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.xfers.size(), 5u);
  EXPECT_EQ(sink.xfers[4].bytes, 100u);
}

TEST_F(UsbHostTestFixture, InterruptEndpointSlotsPreambleIntervalDataAndCloseDevice) {
  auto ctrl = make_controller();
  ctrl.init();

  // Reject invalid endpoint parameters cleanly (never panic).
  EXPECT_FALSE(ctrl.open_endpoint(1u, 0x81u, 0u, rp2040::hal::UsbTransferType::Interrupt));
  EXPECT_FALSE(ctrl.open_endpoint(1u, 0x81u, 65u, rp2040::hal::UsbTransferType::Interrupt));
  EXPECT_FALSE(ctrl.open_endpoint(1u, 0x81u, 64u, rp2040::hal::UsbTransferType::Isochronous));

  // Slot 0: Device 2 (Low-Speed keyboard behind FS hub), EP1 IN, 8B, interval=10ms, preamble=true.
  ASSERT_TRUE(ctrl.open_endpoint(2u, 0x81u, 8u, rp2040::hal::UsbTransferType::Interrupt, /*interval_ms=*/10u,
                                 /*need_preamble=*/true));
  // Slot 1: Device 2, EP2 OUT, 8B, interval=1ms, preamble=false.
  ASSERT_TRUE(ctrl.open_endpoint(2u, 0x02u, 8u, rp2040::hal::UsbTransferType::Interrupt, /*interval_ms=*/1u,
                                 /*need_preamble=*/false));
  // Slot 2: Device 3 (Full-Speed mouse), EP1 IN, 8B, interval=8ms, preamble=false.
  ASSERT_TRUE(ctrl.open_endpoint(3u, 0x81u, 8u, rp2040::hal::UsbTransferType::Interrupt, /*interval_ms=*/8u,
                                 /*need_preamble=*/false));

  EXPECT_EQ(ctrl.active_interrupt_endpoint_count(), 3u);

  // Verify ADDR_ENDP1 (slot 0: IN -> INTEP_DIR=0, PREAMBLE=1) and ADDR_ENDP2 (slot 1: OUT -> INTEP_DIR=1).
  EXPECT_EQ(usb_regs.addr_endp1.read<HostUsbRegs::AddrEndp1::Address>(), 2u);
  EXPECT_EQ(usb_regs.addr_endp1.read<HostUsbRegs::AddrEndp1::Endpoint>(), 1u);
  EXPECT_FALSE(usb_regs.addr_endp1.read<HostUsbRegs::AddrEndp1::IntepDir>());
  EXPECT_TRUE(usb_regs.addr_endp1.read<HostUsbRegs::AddrEndp1::IntepPreamble>());

  EXPECT_EQ(usb_regs.addr_endp2.read<HostUsbRegs::AddrEndp2::Address>(), 2u);
  EXPECT_EQ(usb_regs.addr_endp2.read<HostUsbRegs::AddrEndp2::Endpoint>(), 2u);
  EXPECT_TRUE(usb_regs.addr_endp2.read<HostUsbRegs::AddrEndp2::IntepDir>());
  EXPECT_FALSE(usb_regs.addr_endp2.read<HostUsbRegs::AddrEndp2::IntepPreamble>());

  // Verify DPRAM int_ep_ctrl encodes ENABLE, type=Interrupt, (bInterval - 1) << 16, and 64B-aligned offset.
  const auto slot0_ctrl = dpram.int_ep_ctrl[0].ctrl;
  EXPECT_NE(slot0_ctrl & rp2040::hal::usb_bits::kEpCtrlEnable, 0u);
  EXPECT_EQ((slot0_ctrl >> rp2040::hal::usb_bits::kEpCtrlBufferTypeShift) & 0x3u,
            static_cast<std::uint32_t>(rp2040::hal::UsbTransferType::Interrupt));
  EXPECT_EQ((slot0_ctrl & rp2040::hal::usb_bits::kEpCtrlHostInterruptIntervalMask) >>
                rp2040::hal::usb_bits::kEpCtrlHostInterruptIntervalShift,
            9u);
  EXPECT_EQ(slot0_ctrl & 0xfffu, 0x0180u + 128u);

  // INT_EP_CTRL bits 1, 2, 3 enabled.
  EXPECT_EQ(usb_regs.int_ep_ctrl.read(),
            (std::uint32_t{1u} << 1u) | (std::uint32_t{1u} << 2u) | (std::uint32_t{1u} << 3u));

  // Receive two consecutive 8-byte keyboard reports on slot 0 (verify DATA0 -> DATA1 toggling).
  auto report = std::array<std::uint8_t, 8>{};
  ASSERT_TRUE(ctrl.start_transfer(2u, 0x81u, report.data(), static_cast<std::uint16_t>(report.size())));
  EXPECT_EQ(dpram.int_ep_buffer_ctrl[0].ctrl & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);

  constexpr std::uint8_t kKbdBytes[8] = {0x02u, 0x00u, 0x04u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u};
  std::memcpy(ctrl.interrupt_endpoint_state(0u).hw_data_buf, kKbdBytes, 8u);
  dpram.int_ep_buffer_ctrl[0].ctrl = 8u | rp2040::hal::usb_bits::kBufCtrlFull;
  set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep1In::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.xfers.size(), 1u);
  EXPECT_EQ(sink.xfers[0].dev_addr, 2u);
  EXPECT_EQ(sink.xfers[0].ep_addr, 0x81u);
  EXPECT_EQ(sink.xfers[0].bytes, 8u);
  EXPECT_EQ(std::memcmp(report.data(), kKbdBytes, 8u), 0);

  // Next transfer on slot 0 uses DATA1.
  ASSERT_TRUE(ctrl.start_transfer(2u, 0x81u, report.data(), static_cast<std::uint16_t>(report.size())));
  EXPECT_NE(dpram.int_ep_buffer_ctrl[0].ctrl & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);
  ASSERT_TRUE(ctrl.abort_transfer(2u, 0x81u));

  // Fill remaining 12 slots (total 15) and confirm 16th fails cleanly.
  for (auto ep = std::uint8_t{4u}; ep <= 15u; ++ep) {
    ASSERT_TRUE(ctrl.open_endpoint(4u, static_cast<std::uint8_t>(0x80u | ep), 16u, rp2040::hal::UsbTransferType::Bulk));
  }
  EXPECT_EQ(ctrl.active_interrupt_endpoint_count(), 15u);
  EXPECT_FALSE(ctrl.open_endpoint(5u, 0x81u, 16u, rp2040::hal::UsbTransferType::Interrupt));

  // Close device 2: frees slots 0 and 1, preserves device 3 (slot 2) and device 4 (slots 3..14).
  ctrl.close_device(2u);
  EXPECT_EQ(ctrl.active_interrupt_endpoint_count(), 13u);
  EXPECT_FALSE(ctrl.interrupt_endpoint_state(0u).configured);
  EXPECT_FALSE(ctrl.interrupt_endpoint_state(1u).configured);
  EXPECT_TRUE(ctrl.interrupt_endpoint_state(2u).configured);
  EXPECT_EQ(usb_regs.addr_endp1.read(), 0u);
  EXPECT_EQ(usb_regs.addr_endp2.read(), 0u);
  EXPECT_EQ(dpram.int_ep_ctrl[0].ctrl, 0u);
  EXPECT_EQ(dpram.int_ep_ctrl[1].ctrl, 0u);
  EXPECT_EQ(usb_regs.int_ep_ctrl.read() & ((std::uint32_t{1u} << 1u) | (std::uint32_t{1u} << 2u)), 0u);
  EXPECT_NE(usb_regs.int_ep_ctrl.read() & (std::uint32_t{1u} << 3u), 0u);

  // Freed slot 0 can now be reallocated cleanly.
  EXPECT_TRUE(ctrl.open_endpoint(5u, 0x81u, 16u, rp2040::hal::UsbTransferType::Interrupt));
  EXPECT_TRUE(ctrl.interrupt_endpoint_state(0u).configured);
  EXPECT_EQ(ctrl.interrupt_endpoint_state(0u).dev_addr, 5u);
}

TEST_F(UsbHostTestFixture, StallPriorityErrorHandlingAbortAndClearStall) {
  auto ctrl = make_controller();
  ctrl.init();
  ASSERT_TRUE(ctrl.open_endpoint(1u, 0x00u, 64u, rp2040::hal::UsbTransferType::Control));
  ASSERT_TRUE(ctrl.open_endpoint(1u, 0x81u, 8u, rp2040::hal::UsbTransferType::Interrupt, 10u));

  // 1. STALL takes priority over simultaneous BUFF_STATUS & TRANS_COMPLETE on EPX (single event emitted).
  constexpr std::uint8_t kSetup[8] = {0x80u, 0x06u, 0x00u, 0x03u, 0x00u, 0x00u, 0x04u, 0x00u};
  ASSERT_TRUE(ctrl.send_setup(1u, kSetup));
  set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep0In::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::Stall::shifted_mask | HostUsbRegs::Ints::BuffStatus::shifted_mask |
                                 HostUsbRegs::Ints::TransComplete::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.xfers.size(), 1u);
  EXPECT_EQ(sink.xfers[0].result, rp2040::hal::UsbHostXferResult::Stalled);
  EXPECT_FALSE(ctrl.epx_state().active);

  // 2. ErrorRxTimeout aborts active EPX transfer and reports Timeout.
  auto rx = std::array<std::uint8_t, 8>{};
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x80u, rx.data(), static_cast<std::uint16_t>(rx.size())));
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::ErrorRxTimeout::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.xfers.size(), 2u);
  EXPECT_EQ(sink.xfers[1].result, rp2040::hal::UsbHostXferResult::Timeout);
  EXPECT_FALSE(ctrl.epx_state().active);

  // 3. ErrorDataSeq recovers cleanly without panicking and reports Failed.
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x80u, rx.data(), static_cast<std::uint16_t>(rx.size())));
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::ErrorDataSeq::shifted_mask);
  ctrl.handle_irq(sink);

  ASSERT_EQ(sink.xfers.size(), 3u);
  EXPECT_EQ(sink.xfers[2].result, rp2040::hal::UsbHostXferResult::Failed);
  EXPECT_FALSE(ctrl.epx_state().active);

  // 4. HostResume delivers on_resume().
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::HostResume::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_EQ(sink.resumes, 1);

  // 5. Abort EPX transfer explicitly sets StopTrans (EP_ABORT_DONE is never set in host mode: this must not wait).
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x80u, rx.data(), static_cast<std::uint16_t>(rx.size())));
  ASSERT_TRUE(ctrl.abort_transfer(1u, 0x80u));
  EXPECT_TRUE(usb_regs.sie_ctrl.read<HostUsbRegs::SieCtrl::StopTrans>());
  EXPECT_EQ(usb_regs.ep_abort.read(), 0u);  // EP_ABORT is device-mode only: never touched in host mode
  EXPECT_FALSE(ctrl.epx_state().active);
  EXPECT_FALSE(ctrl.abort_transfer(1u, 0x80u));

  // 6. Abort armed interrupt slot + clear_stall resets next_pid to DATA0 and clears STALL bit.
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x81u, rx.data(), static_cast<std::uint16_t>(rx.size())));
  EXPECT_EQ(ctrl.interrupt_endpoint_state(0u).next_pid, 1u);
  ASSERT_TRUE(ctrl.abort_transfer(1u, 0x81u));
  EXPECT_EQ(usb_regs.ep_abort.read(), 0u);
  EXPECT_NE(usb_regs.int_ep_ctrl.read() & (std::uint32_t{1u} << 1u), 0u);

  dpram.int_ep_buffer_ctrl[0].ctrl = rp2040::hal::usb_bits::kBufCtrlStall | rp2040::hal::usb_bits::kBufCtrlData1Pid;
  ASSERT_TRUE(ctrl.clear_stall(1u, 0x81u));
  EXPECT_EQ(ctrl.interrupt_endpoint_state(0u).next_pid, 0u);
  EXPECT_EQ(dpram.int_ep_buffer_ctrl[0].ctrl & rp2040::hal::usb_bits::kBufCtrlStall, 0u);
  EXPECT_EQ(dpram.int_ep_buffer_ctrl[0].ctrl & rp2040::hal::usb_bits::kBufCtrlData1Pid, 0u);
  EXPECT_NE(dpram.int_ep_buffer_ctrl[0].ctrl & rp2040::hal::usb_bits::kBufCtrlSel, 0u);

  // 7. A STALL with only an interrupt slot armed is not attributed to any endpoint (EP_STATUS_STALL_NAK is
  // device-only):
  //    nothing is reported, nothing hangs, and the flag is acknowledged.
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x81u, rx.data(), static_cast<std::uint16_t>(rx.size())));
  set_sim_reg(usb_regs.ep_status_stall_nak, HostUsbRegs::EpStatusStallNak::Ep1In::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::Stall::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_EQ(sink.xfers.size(), 3u);
  EXPECT_TRUE(ctrl.interrupt_endpoint_state(0u).active);
}

TEST_F(UsbHostTestFixture, UnplugWithAnArmedBufferNeverWaitsForAHardwareHandshake) {
  auto ctrl = make_controller();
  ctrl.init();
  ASSERT_TRUE(ctrl.open_endpoint(1u, 0x00u, 64u, rp2040::hal::UsbTransferType::Control));
  ASSERT_TRUE(ctrl.open_endpoint(1u, 0x81u, 8u, rp2040::hal::UsbTransferType::Interrupt, 10u));
  auto report = std::array<std::uint8_t, 8>{};
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x81u, report.data(), static_cast<std::uint16_t>(report.size())));
  ASSERT_NE(dpram.int_ep_buffer_ctrl[0].ctrl & rp2040::hal::usb_bits::kBufCtrlAvail, 0u);

  // EP_ABORT_DONE stays 0 for the whole test (hardware never sets it in host mode): the old code spun here forever.
  ctrl.close_device(1u);
  EXPECT_FALSE(ctrl.interrupt_endpoint_state(0u).configured);
  EXPECT_EQ(dpram.int_ep_buffer_ctrl[0].ctrl, 0u);
  EXPECT_EQ(usb_regs.ep_abort.read(), 0u);

  // The same for a device unplugged while a DATA stage is armed on EPX.
  ASSERT_TRUE(ctrl.open_endpoint(2u, 0x00u, 64u, rp2040::hal::UsbTransferType::Control));
  constexpr std::uint8_t kSetup[8] = {0x80u, 0x06u, 0x00u, 0x01u, 0x00u, 0x00u, 0x12u, 0x00u};
  ASSERT_TRUE(ctrl.send_setup(2u, kSetup));
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::TransComplete::shifted_mask);
  ctrl.handle_irq(sink);  // the SETUP packet is done
  set_sim_reg(usb_regs.sie_status, std::uint32_t{2u} << HostUsbRegs::SieStatus::Speed::offset);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::HostConnDis::shifted_mask);
  ctrl.handle_irq(sink);  // attach
  auto data = std::array<std::uint8_t, 18>{};
  ASSERT_TRUE(ctrl.start_transfer(2u, 0x80u, data.data(), static_cast<std::uint16_t>(data.size())));
  ASSERT_NE(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlAvail, 0u);
  set_sim_reg(usb_regs.sie_status, 0u);  // SPEED = 0: disconnected
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::HostConnDis::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_EQ(sink.removes, 1);
  EXPECT_FALSE(ctrl.epx_state().active);
  EXPECT_EQ(dpram.epx_buf_ctrl & rp2040::hal::usb_bits::kBufCtrlAvail, 0u);
}

TEST_F(UsbHostTestFixture, ATimeoutWhileAnInterruptSlotIsPollingStartsADeadlineInsteadOfFailingTheControlTransfer) {
  auto ctrl = make_controller();
  ctrl.init();
  ASSERT_TRUE(ctrl.open_endpoint(1u, 0x00u, 8u, rp2040::hal::UsbTransferType::Control));
  ASSERT_TRUE(ctrl.open_endpoint(1u, 0x81u, 8u, rp2040::hal::UsbTransferType::Interrupt, 10u));
  auto report = std::array<std::uint8_t, 8>{};
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x81u, report.data(), static_cast<std::uint16_t>(report.size())));
  auto rx = std::array<std::uint8_t, 8>{};
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x80u, rx.data(), static_cast<std::uint16_t>(rx.size())));

  // The SIE flags do not say whose transaction timed out, and an EPX error may never repeat: the first error starts a
  // deadline of 50 frames instead of failing the control transfer at once or waiting for more errors.
  set_sim_reg(usb_regs.sof_rd, 100u);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::ErrorRxTimeout::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_TRUE(sink.xfers.empty());
  EXPECT_TRUE(ctrl.epx_state().active);
  EXPECT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::HostSof>());  // the SOF interrupt drives the deadline

  set_sim_reg(usb_regs.sof_rd, 149u);  // 49 frames later
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::HostSof::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_TRUE(sink.xfers.empty());

  set_sim_reg(usb_regs.sof_rd, 150u);  // 50 frames: EPX never got an answer
  ctrl.handle_irq(sink);
  ASSERT_EQ(sink.xfers.size(), 1u);
  EXPECT_EQ(sink.xfers[0].result, rp2040::hal::UsbHostXferResult::Timeout);
  EXPECT_FALSE(ctrl.epx_state().active);
  EXPECT_TRUE(ctrl.interrupt_endpoint_state(0u).active);  // the polling slot is left alone
  EXPECT_FALSE(usb_regs.inte.read<HostUsbRegs::Inte::HostSof>());

  // The frame counter wraps at 2048.
  auto big = std::array<std::uint8_t, 16>{};
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x80u, big.data(), static_cast<std::uint16_t>(big.size())));
  set_sim_reg(usb_regs.sof_rd, 2040u);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::ErrorRxTimeout::shifted_mask);
  ctrl.handle_irq(sink);
  set_sim_reg(usb_regs.sof_rd, 41u);  // 49 frames later across the wrap
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::HostSof::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_EQ(sink.xfers.size(), 1u);

  // Progress on EPX cancels the deadline: a first 8-byte buffer of a 16-byte read completes, the transfer goes on.
  dpram.epx_buf_ctrl = 8u | rp2040::hal::usb_bits::kBufCtrlFull;
  set_sim_reg(usb_regs.buff_status, HostUsbRegs::BuffStatus::Ep0In::shifted_mask);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::BuffStatus::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_TRUE(ctrl.epx_state().active);
  EXPECT_FALSE(usb_regs.inte.read<HostUsbRegs::Inte::HostSof>());
  set_sim_reg(usb_regs.sof_rd, 500u);  // long after the old deadline
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::HostSof::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_EQ(sink.xfers.size(), 1u);
  EXPECT_TRUE(ctrl.epx_state().active);
}

TEST_F(UsbHostTestFixture, TheDeadlineAndItsSofInterruptEndWhenTheControlTransferEndsAnyOtherWay) {
  auto ctrl = make_controller();
  ctrl.init();
  ASSERT_TRUE(ctrl.open_endpoint(1u, 0x00u, 8u, rp2040::hal::UsbTransferType::Control));
  ASSERT_TRUE(ctrl.open_endpoint(1u, 0x81u, 8u, rp2040::hal::UsbTransferType::Interrupt, 10u));
  auto report = std::array<std::uint8_t, 8>{};
  ASSERT_TRUE(ctrl.start_transfer(1u, 0x81u, report.data(), static_cast<std::uint16_t>(report.size())));
  constexpr std::uint8_t kSetup[8] = {0x80u, 0x06u, 0x00u, 0x01u, 0x00u, 0x00u, 0x12u, 0x00u};

  // An error during a SETUP stage starts the deadline; the SETUP then completes.
  ASSERT_TRUE(ctrl.send_setup(1u, kSetup));
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::ErrorRxTimeout::shifted_mask);
  ctrl.handle_irq(sink);
  ASSERT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::HostSof>());
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::TransComplete::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_FALSE(ctrl.epx_state().active);
  EXPECT_FALSE(usb_regs.inte.read<HostUsbRegs::Inte::HostSof>());  // nothing is left to acknowledge SOF

  // The same when a STALL ends the transfer.
  ASSERT_TRUE(ctrl.send_setup(1u, kSetup));
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::ErrorRxTimeout::shifted_mask);
  ctrl.handle_irq(sink);
  ASSERT_TRUE(usb_regs.inte.read<HostUsbRegs::Inte::HostSof>());
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::Stall::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_FALSE(usb_regs.inte.read<HostUsbRegs::Inte::HostSof>());

  // A SOF interrupt that fires with no deadline pending (a stale one) is acknowledged and switched off, not left to
  // re-enter the handler.
  usb_regs.inte.set<HostUsbRegs::Inte::HostSof>();
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::HostSof::shifted_mask);
  ctrl.handle_irq(sink);
  EXPECT_FALSE(usb_regs.inte.read<HostUsbRegs::Inte::HostSof>());
}

TEST_F(UsbHostTestFixture, EachDeviceKeepsItsOwnControlPacketSizeAndOpeningEp0DoesNotDisturbATransfer) {
  auto ctrl = make_controller();
  ctrl.init();
  ASSERT_TRUE(ctrl.open_endpoint(1u, 0x00u, 64u, rp2040::hal::UsbTransferType::Control));  // a hub
  ASSERT_TRUE(ctrl.open_endpoint(2u, 0x00u, 32u, rp2040::hal::UsbTransferType::Control));  // another device
  constexpr std::uint8_t kSetup[8] = {0x80u, 0x06u, 0x00u, 0x02u, 0x00u, 0x00u, 0x22u, 0x00u};

  ASSERT_TRUE(ctrl.send_setup(1u, kSetup));
  EXPECT_EQ(ctrl.epx_state().max_packet_size, 64u);
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::TransComplete::shifted_mask);
  ctrl.handle_irq(sink);  // SETUP done

  ASSERT_TRUE(ctrl.send_setup(2u, kSetup));
  EXPECT_EQ(ctrl.epx_state().max_packet_size, 32u);  // not the hub's 64
  EXPECT_EQ(ctrl.epx_state().dev_addr, 2u);

  // Opening EP0 of a third device while device 2's SETUP is in flight leaves the transfer alone.
  ASSERT_TRUE(ctrl.epx_state().active);
  ASSERT_TRUE(ctrl.open_endpoint(3u, 0x00u, 16u, rp2040::hal::UsbTransferType::Control));
  EXPECT_TRUE(ctrl.epx_state().active);
  EXPECT_EQ(ctrl.epx_state().dev_addr, 2u);

  ctrl.close_device(2u);  // its address may go to another device: the size is forgotten
  set_sim_reg(usb_regs.ints, HostUsbRegs::Ints::TransComplete::shifted_mask);
  ctrl.handle_irq(sink);
  ASSERT_TRUE(ctrl.send_setup(2u, kSetup));
  EXPECT_EQ(ctrl.epx_state().max_packet_size, 8u);  // default until its descriptor is read
}

TEST(HidProtocolHostDecodeTest, KeycodeToAsciiRoundTripsAllPrintableAsciiAndSpecials) {
  // Printable US-ANSI ASCII 0x20 (' ') .. 0x7e ('~') plus '\b', '\t', '\n'.
  for (auto code = 0x20; code <= 0x7e; ++code) {
    const auto ch = static_cast<char>(code);
    const auto stroke = rp2040::usb::ascii_to_hid(ch);
    ASSERT_TRUE(stroke.has_value()) << "Missing ascii_to_hid for code " << code;
    EXPECT_EQ(rp2040::usb::hid_keycode_to_ascii(stroke->keycode, stroke->modifier), ch);
  }

  for (const auto control_ch : {'\b', '\t', '\n'}) {
    const auto stroke = rp2040::usb::ascii_to_hid(control_ch);
    ASSERT_TRUE(stroke.has_value());
    EXPECT_EQ(rp2040::usb::hid_keycode_to_ascii(stroke->keycode, stroke->modifier), control_ch);
  }

  // RightShift behaves identically to LeftShift.
  EXPECT_EQ(rp2040::usb::hid_keycode_to_ascii(rp2040::usb::HidKey::A, rp2040::usb::HidModifier::RightShift), 'A');
  EXPECT_EQ(rp2040::usb::hid_keycode_to_ascii(rp2040::usb::HidKey::Num1, rp2040::usb::HidModifier::RightShift), '!');

  // Non-printable / special keys map to '\0'.
  EXPECT_EQ(rp2040::usb::hid_keycode_to_ascii(rp2040::usb::HidKey::None, 0u), '\0');
  EXPECT_EQ(rp2040::usb::hid_keycode_to_ascii(rp2040::usb::HidKey::Escape, 0u), '\0');
  EXPECT_EQ(rp2040::usb::hid_keycode_to_ascii(rp2040::usb::HidKey::ArrowUp, 0u), '\0');
  EXPECT_EQ(rp2040::usb::hid_keycode_to_ascii(rp2040::usb::HidKey::F1, 0u), '\0');
}

}  // namespace
