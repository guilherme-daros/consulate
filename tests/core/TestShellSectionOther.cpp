#include "consulate/shell/Section.hpp"

// Second translation unit contributing to the same `consulate_cmds` section; see TestShellSection.cpp.

namespace {

int section_ping(consulate::shell::Args, consulate::io::OutputStream out) {
  out.write("pong\r\n");
  return consulate::shell::kOk;
}

[[gnu::used, gnu::section("consulate_cmds"), gnu::aligned(alignof(consulate::shell::Node))]]
constexpr consulate::shell::Node ping_node{
    "ping", "send a pong", "", 0, 0, &consulate::shell::invoke_function<section_ping>, nullptr, nullptr, 0u};

}  // namespace
