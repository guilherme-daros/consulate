#include <cstdint>

#include "mmio/Access.hpp"
#include "mmio/Register.hpp"
#include "rp2040/AtomicOps.hpp"

// Negative compilation test harness invoked by CTest with -DTEST_FAIL_*.
#ifdef TEST_FAIL_RP2040_WIDE_STORAGE
struct Wide : mmio::Register<Wide, mmio::access::RW, rp2040::HwAtomicOps, std::uint64_t> {};
Wide g_wide;
#endif
