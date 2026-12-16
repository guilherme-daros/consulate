// The real bootloader engine over a pseudo-terminal, with simulated flash, so scripts/flash-uart can be tested end to
// end on the host (tests/scripts/test_flash_uart_e2e.py). Prints the terminal's path on the first line.
//   SIGUSR1: power cycle (a new engine reads the slot table again and boots what it says)
//   Boot / auto-boot decisions are reported on stdout as "BOOT 0x..." / "AUTOBOOT 0x...".
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

#include <cstdio>
#include <memory>

#include "rp2040/boot/UartBootProtocol.hpp"

namespace {

using namespace rp2040::boot;
using SimFlash = rp2040::hal::SimulatedFlash<2u * 1024u * 1024u>;

int g_fd = -1;
volatile sig_atomic_t g_power_cycle = 0;

struct Transport {
  void write_bytes(std::span<const std::uint8_t> data) { (void)!::write(g_fd, data.data(), data.size()); }
  void flush() {}
};

struct Actions {
  void boot_app(std::uintptr_t base) {
    std::printf("BOOT 0x%08lx\n", static_cast<unsigned long>(base));
    std::fflush(stdout);
  }
  void enter_bootsel() {}
};

}  // namespace

int main() {
  g_fd = ::posix_openpt(O_RDWR | O_NOCTTY);
  if (g_fd < 0 || grantpt(g_fd) != 0 || unlockpt(g_fd) != 0) {
    return 1;
  }
  termios tio{};
  tcgetattr(g_fd, &tio);
  cfmakeraw(&tio);
  tcsetattr(g_fd, TCSANOW, &tio);
  std::printf("%s\n", ptsname(g_fd));
  std::fflush(stdout);
  signal(SIGUSR1, [](int) { g_power_cycle = 1; });

  auto flash = std::make_unique<SimFlash>();
  auto transport = Transport{};
  auto actions = Actions{};
  while (true) {
    auto store = SlotTableStore<SimFlash>{*flash};
    if (!store.load_or_format(kDefaultSlots)) {
      return 2;
    }
    auto engine = UartBootloaderEngine{transport, *flash, actions, store, false};
    std::printf("POWERUP auto_boot=%d target=0x%08lx\n", engine.auto_boot_ready(),
                static_cast<unsigned long>(engine.target_base()));
    if (engine.auto_boot_ready()) {
      std::printf("AUTOBOOT 0x%08lx\n", static_cast<unsigned long>(engine.commit_auto_boot()));
    }
    std::fflush(stdout);
    g_power_cycle = 0;
    while (g_power_cycle == 0) {
      auto fds = pollfd{g_fd, POLLIN, 0};
      if (poll(&fds, 1, 50) > 0 && (fds.revents & POLLIN) != 0) {
        std::uint8_t buffer[512];
        const auto count = ::read(g_fd, buffer, sizeof buffer);
        for (auto i = ssize_t{0}; i < count; ++i) {
          engine.feed_byte(buffer[i]);
        }
      }
    }
  }
}
