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
  auto commands = shell::TupleRegistry{shell::Command{"a", "", "", 0, 0, [] {
                                                        return std::string{};
                                                      }}};
  (void)commands;
#elif defined(TEST_FAIL_SHELL_TEMPORARY_REGISTRY)
  auto sh = shell::Shell{shell::TupleRegistry{shell::Command{"a", "", "", 0, 0, [] {}}}};
  (void)sh;
#elif defined(TEST_FAIL_SHELL_TEMPORARY_REGISTRY_MIXED)
  auto named = shell::TupleRegistry{shell::Command{"a", "", "", 0, 0, [] {}}};
  auto sh = shell::Shell{named, shell::TupleRegistry{shell::Command{"b", "", "", 0, 0, [] {}}}};
  (void)sh;
#elif defined(TEST_FAIL_SHELL_TEMPORARY_REGISTRY_MAKE)
  auto sh = shell::make_shell<shell::Config{}>(shell::TupleRegistry{shell::Command{"a", "", "", 0, 0, [] {}}});
  (void)sh;
#elif defined(TEST_FAIL_SHELL_BOOL_HANDLER)
  auto commands = shell::TupleRegistry{shell::Command{"a", "", "", 0, 0, [] {
                                                        return true;
                                                      }}};
  (void)commands;
#elif defined(TEST_FAIL_SHELL_CONFIG_NO_ARGS)
  auto sh = shell::make_shell<shell::Config{.max_args = 0}>();
  (void)sh;
#elif defined(TEST_FAIL_SHELL_CONFIG_SMALL_SCRATCH)
  auto sh = shell::make_shell<shell::Config{.line_bytes = 64, .scratch_bytes = 32}>();
  (void)sh;
#elif defined(TEST_FAIL_SHELL_NOT_A_REGISTRY)
  auto not_a_registry = 42;
  auto sh = shell::Shell{not_a_registry};
  (void)sh;
#else
#error "Define a TEST_FAIL_SHELL_* macro"
#endif
  return 0;
}
