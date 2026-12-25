#ifndef CONSULATE_TESTS_SUPPORT_EXPECT_TRAP_HPP
#define CONSULATE_TESTS_SUPPORT_EXPECT_TRAP_HPP

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <csignal>

// How a process that hit __builtin_trap() ends: SIGILL on x86, SIGTRAP on 64-bit ARM.
inline bool trapped(int status) {
  return WIFSIGNALED(status) && (WTERMSIG(status) == SIGILL || WTERMSIG(status) == SIGTRAP);
}

// The statement stops the program through __builtin_trap(): a value that does not fit its field (mmio/Ops.hpp), or the
// host CPU port's halt().
#define EXPECT_TRAP(statement) EXPECT_EXIT(statement, trapped, "")

#endif
