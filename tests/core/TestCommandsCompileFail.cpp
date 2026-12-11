#include <cstdint>
#include <optional>

#include "consulate/io/Commands.hpp"

using namespace consulate;

#if defined(TEST_FAIL_CMD_BAD_DEFAULT_SOURCE)
struct consulate::io::DefaultSource {
  using type = int;
};
#endif

int main() {
  auto commands = io::CommandTable{io::Command{"a", "", [] {}}};

#if defined(TEST_FAIL_CMD_NO_DEFAULT_SOURCE)
  (void)commands.poll();
#elif defined(TEST_FAIL_CMD_BAD_DEFAULT_SOURCE)
  (void)commands.poll();
#elif defined(TEST_FAIL_CMD_HANDLER_NOT_INVOCABLE)
  auto broken = io::CommandTable{io::Command{"a", "", 42}};
  (void)broken;
#else
#error "Define a TEST_FAIL_CMD_* macro"
#endif

  (void)commands;
  return 0;
}
