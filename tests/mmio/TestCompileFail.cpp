#include <cstddef>
#include <cstdint>

#include "mmio/Access.hpp"
#include "mmio/Field.hpp"
#include "mmio/Ops.hpp"
#include "mmio/Register.hpp"

// Negative compilation test harness invoked by CTest with -DTEST_FAIL_*.
namespace {

enum class Length : std::uint32_t { Seven = 2u, Eight = 3u };

struct Config : mmio::Register<Config, mmio::access::RW, mmio::MemoryOps> {
  using Len = mmio::EnumField<Config, 5, 2, Length>;
};
struct Control : mmio::Register<Control, mmio::access::RW, mmio::MemoryOps> {
  using Enable = mmio::FlagField<Control, 0>;
};
struct Status : mmio::Register<Status, mmio::access::RO, mmio::MemoryOps> {
  using Empty = mmio::FlagField<Status, 7>;
};
struct Data : mmio::Register<Data, mmio::access::Fifo, mmio::MemoryOps> {
  using Byte = mmio::Field<Data, 0, 8>;
};
struct Clear : mmio::Register<Clear, mmio::access::W1C, mmio::MemoryOps> {
  using Rx = mmio::FlagField<Clear, 4>;
};

#ifdef TEST_FAIL_WIDE_STORAGE
struct Wide : mmio::Register<Wide, mmio::access::RW, mmio::MemoryOps, std::uint64_t> {};
Wide g_wide;
#endif
#ifdef TEST_FAIL_WIDE_ENUM
enum class WideEnum : std::uint64_t { One = 1u };
struct Narrow : mmio::Register<Narrow, mmio::access::RW, mmio::MemoryOps> {
  using Mode = mmio::EnumField<Narrow, 0, 2, WideEnum>;
};
constexpr auto kWideEnumMask = Narrow::Mode::raw_mask;
#endif
#ifdef TEST_FAIL_INCOMPLETE_OPS
struct NoOps {
  static constexpr std::size_t kMaxAccessBytes = 4u;
};
struct Unreachable : mmio::Register<Unreachable, mmio::access::RW, NoOps> {};
Unreachable g_unreachable;
#endif

}  // namespace

void compile_fail_cases() {
  [[maybe_unused]] Config config{};
  [[maybe_unused]] Status status{};
  [[maybe_unused]] Data data{};
  [[maybe_unused]] Clear clear{};

#ifdef TEST_FAIL_CROSS_REGISTER
  config.modify(Control::Enable::enable());
#endif
#ifdef TEST_FAIL_WRITE_RO
  status.write(Status::Empty::enable());
#endif
#ifdef TEST_FAIL_READ_W1C
  (void)clear.read();
#endif
#ifdef TEST_FAIL_MODIFY_W1C
  clear.modify(Clear::Rx::enable());
#endif
#ifdef TEST_FAIL_MODIFY_FIFO
  data.modify(Data::Byte::value('B'));
#endif
#ifdef TEST_FAIL_OVERLAPPING_FIELDS
  config.modify(Config::Len::value(Length::Eight), Config::Len::value(Length::Seven));
#endif
#ifdef TEST_FAIL_SET_MULTIBIT
  config.set<Config::Len>();
#endif
}
