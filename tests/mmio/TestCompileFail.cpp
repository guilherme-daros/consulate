#include "mmio/AtomicOps.hpp"
#include "rp2040/regs/svd/Uart.hpp"

// Negative compilation test harness invoked by CTest with -DTEST_FAIL_*.
#ifdef TEST_FAIL_WIDE_STORAGE
struct Wide : mmio::Register<Wide, mmio::access::RW, mmio::SimulatedRp2040AtomicOps, std::uint64_t> {};
Wide g_wide;
#endif
#ifdef TEST_FAIL_WIDE_ENUM
enum class WideEnum : std::uint64_t { One = 1u };
struct Narrow : mmio::Register<Narrow, mmio::access::RW, mmio::SimulatedRp2040AtomicOps> {
  using Mode = mmio::EnumField<Narrow, 0, 2, WideEnum>;
};
constexpr auto kWideEnumMask = Narrow::Mode::raw_mask;
#endif

void compile_fail_cases() {
  using UartRegs = rp2040::regs::svd::Uart<mmio::SimulatedRp2040AtomicOps>;
  UartRegs regs{};

#ifdef TEST_FAIL_CROSS_REGISTER
  regs.lcr_h.modify(UartRegs::Cr::Uarten::enable());
#endif
#ifdef TEST_FAIL_WRITE_RO
  regs.fr.write(UartRegs::Fr::Txfe::enable());
#endif
#ifdef TEST_FAIL_READ_W1C
  (void)regs.icr.read();
#endif
#ifdef TEST_FAIL_MODIFY_W1C
  regs.icr.modify(UartRegs::Icr::Rxic::enable());
#endif
#ifdef TEST_FAIL_MODIFY_FIFO
  regs.dr.modify(UartRegs::Dr::Data::value('B'));
#endif
#ifdef TEST_FAIL_OVERLAPPING_FIELDS
  regs.lcr_h.modify(UartRegs::LcrH::Wlen::value(rp2040::regs::WordLength::Bits8),
                    UartRegs::LcrH::Wlen::value(rp2040::regs::WordLength::Bits7));
#endif
#ifdef TEST_FAIL_SET_MULTIBIT
  regs.lcr_h.set<UartRegs::LcrH::Wlen>();
#endif
}
