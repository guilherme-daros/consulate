#ifndef CONSULATE_TESTS_MMIO_EXPECT_TRAP_HPP
#define CONSULATE_TESTS_MMIO_EXPECT_TRAP_HPP

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <csignal>

// How a process that hit __builtin_trap() ends: SIGILL on x86, SIGTRAP on 64-bit ARM.
inline bool trapped(int status) {
  return WIFSIGNALED(status) && (WTERMSIG(status) == SIGILL || WTERMSIG(status) == SIGTRAP);
}

// The statement stops on a value that does not fit its field (mmio/Trap.hpp).
#define EXPECT_TRAP(statement) EXPECT_EXIT(statement, trapped, "")

#endif
