#include "mmio/AtomicOps.hpp"
#include "rp2040/Uart.hpp"

// Negative compilation test harness invoked by CTest with -DTEST_FAIL_*.
void compile_fail_cases() {
  using Uart = rp2040::UartHw<mmio::SimulatedRp2040AtomicOps>;
  Uart hw{};

#ifdef TEST_FAIL_CROSS_REGISTER
  hw.lcr_h.modify(Uart::Cr::UartEn::enable());
#endif
#ifdef TEST_FAIL_WRITE_RO
  hw.fr.write(Uart::Fr::TxFe::enable());
#endif
#ifdef TEST_FAIL_READ_W1C
  (void)hw.icr.read();
#endif
#ifdef TEST_FAIL_MODIFY_W1C
  hw.icr.modify(Uart::Icr::RxIc::enable());
#endif
#ifdef TEST_FAIL_MODIFY_FIFO
  hw.dr.modify(Uart::Dr::Data::value('B'));
#endif
#ifdef TEST_FAIL_OVERLAPPING_FIELDS
  hw.lcr_h.modify(Uart::LcrH::Wlen::value(rp2040::WordLength::Bits8),
                  Uart::LcrH::Wlen::value(rp2040::WordLength::Bits7));
#endif
#ifdef TEST_FAIL_SET_MULTIBIT
  hw.lcr_h.set<Uart::LcrH::Wlen>();
#endif
}
