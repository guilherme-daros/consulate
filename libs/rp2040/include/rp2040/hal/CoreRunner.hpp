#ifndef CONSULATE_RP2040_HAL_CORERUNNER_HPP
#define CONSULATE_RP2040_HAL_CORERUNNER_HPP

#include <bit>
#include <concepts>
#include <cstddef>
#include <optional>
#include <type_traits>

#include "consulate/sync/RingBuffer.hpp"
#include "rp2040/hal/Multicore.hpp"

// Functions that one core hands to the other to run. The results come back in the same order.
//
//   hal::CoreRunner<std::uint32_t(std::uint32_t), 4> g_runner;    // up to 4 jobs under way
//
//   Core 1:  g_runner.run();                                      // or run_one() in a loop of its own
//   Core 0:  if (g_runner.try_submit(checksum_of_block, 7u)) { ... }
//            while (const auto sum = g_runner.try_take()) { ... }  // or take(), which waits
//
// One core submits and takes, from its main loop only or from one interrupt handler only; the other runs. A job is a
// plain function that returns something, and its argument, copied (a struct if there is more than one value); what an
// argument points to must stay alive until the result is taken. Depth is a power of two, at least 2.
// It uses no FIFO words, which leaves the mailbox to the rest (FifoDoorbell, CoreLockout): a core that has nothing to
// do sleeps in wfe until the other one sends an event.
//
// Resetting the running core loses the job it is at, and the results after that one would be taken for earlier ones. To
// start it again: multicore.reset_core1(); g_runner.reset(); multicore.launch_core1(...);

namespace rp2040::hal {

template <typename Signature, std::size_t Depth>
class CoreRunner;

template <typename Result, typename Argument, std::size_t Depth>
  requires(std::is_trivially_copyable_v<Result> && std::default_initializable<Result> &&
           std::is_trivially_copyable_v<Argument> && std::default_initializable<Argument>)
class CoreRunner<Result(Argument), Depth> {
 public:
  static_assert(Depth >= 2u && std::has_single_bit(Depth), "The depth of a CoreRunner is a power of two, at least 2");

  using Function = Result (*)(Argument);

  CoreRunner() noexcept = default;
  CoreRunner(const CoreRunner&) = delete;
  CoreRunner& operator=(const CoreRunner&) = delete;

  // --- The core that has the work ---

  // False if Depth jobs are under way, counting results that were not taken yet, or without a function.
  [[nodiscard]] bool try_submit(Function function, const Argument& argument) noexcept {
    if (function == nullptr || under_way_ == Depth || !jobs_.try_push(Job{function, argument})) {
      return false;
    }
    ++under_way_;
    detail::send_event();
    return true;
  }

  // The oldest result, if that job is done.
  [[nodiscard]] std::optional<Result> try_take() noexcept {
    const auto result = results_.try_pop();
    if (result.has_value()) {
      --under_way_;
    }
    return result;
  }

  // Waits for the oldest result; nothing if no job is under way.
  template <typename WaitFn>
  [[nodiscard]] std::optional<Result> take(WaitFn&& wait) noexcept {
    if (under_way_ == 0u) {
      return std::nullopt;
    }
    for (;;) {
      if (const auto result = try_take(); result.has_value()) {
        return result;
      }
      wait();
    }
  }
  [[nodiscard]] std::optional<Result> take() noexcept {
    return take([] {
      detail::wait_for_event();
    });
  }

  // Jobs submitted whose results were not taken yet.
  [[nodiscard]] std::size_t under_way() const noexcept { return under_way_; }

  // Forgets all jobs and results. Only between reset_core1() and launch_core1().
  void reset() noexcept {
    jobs_.clear();
    results_.clear();
    under_way_ = 0u;
  }

  // --- The core that runs it ---

  // Runs one job if there is one.
  bool run_one() noexcept {
    const auto job = jobs_.try_pop();
    if (!job.has_value()) {
      return false;
    }
    // There is always room: no more than Depth jobs and results exist at once.
    static_cast<void>(results_.try_push(job->function(job->argument)));
    detail::send_event();
    return true;
  }

  // Runs jobs for ever: the whole of a core 1 entry function.
  [[noreturn]] void run() noexcept {
    for (;;) {
      if (!run_one()) {
        detail::wait_for_event();
      }
    }
  }

 private:
  struct Job {
    Function function = nullptr;
    Argument argument{};
  };

  consulate::sync::RingBuffer<Job, Depth> jobs_;
  consulate::sync::RingBuffer<Result, Depth> results_;
  std::size_t under_way_ = 0u;  // only the submitting core uses it
};

}  // namespace rp2040::hal

#endif  // CONSULATE_RP2040_HAL_CORERUNNER_HPP
