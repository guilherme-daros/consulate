#include <cstdint>
#include <optional>
#include <string>

#include "consulate/shell/Section.hpp"
#include "consulate/shell/Shell.hpp"

using namespace consulate;

#if defined(TEST_FAIL_SHELL_BAD_DEFAULT_SOURCE)
struct consulate::io::DefaultSource {
  using type = int;
};
struct consulate::io::DefaultSink {
  using type = int;
};
#endif

int main() {
#if defined(TEST_FAIL_SHELL_NO_DEFAULT_SOURCE)
  auto sh = shell::Shell{};
  (void)sh.poll();
#elif defined(TEST_FAIL_SHELL_BAD_DEFAULT_SOURCE)
  auto sh = shell::Shell{};
  (void)sh.poll();
#elif defined(TEST_FAIL_SHELL_HANDLER_NOT_INVOCABLE)
  auto commands = shell::TupleRegistry{shell::Command{"a", "", "", 0, 0, 42}};
  (void)commands;
#elif defined(TEST_FAIL_SHELL_HANDLER_WRONG_SIGNATURE)
  auto commands = shell::TupleRegistry{shell::Command{"a", "", "", 0, 0, [](int) {}}};
  (void)commands;
#elif defined(TEST_FAIL_SHELL_HANDLER_BAD_RETURN)
  auto commands = shell::TupleRegistry{shell::Command{"a", "", "", 0, 0, [] { return std::string{}; }}};
  (void)commands;
#elif defined(TEST_FAIL_SHELL_NOT_A_REGISTRY)
  auto not_a_registry = 42;
  auto sh = shell::Shell{not_a_registry};
  (void)sh;
#else
#error "Define a TEST_FAIL_SHELL_* macro"
#endif
  return 0;
}
