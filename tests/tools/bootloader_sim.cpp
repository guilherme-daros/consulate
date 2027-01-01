// The real bootloader engine over a pseudo-terminal, with simulated flash, so scripts/flash can be tested end to
// end on the host (tests/scripts/test_flash_bootloader_e2e.py). Prints the terminal's path on the first line.
//   SIGUSR1: power cycle (a new engine reads the slot table again and boots what it says)
//   Boot / auto-boot decisions are reported on stdout as "BOOT 0x..." / "AUTOBOOT 0x...".
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <termios.h>
#include <unistd.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>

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

// BOOTLOADER_SIM_KEY: 64 hex digits, the public key signed images are checked against;
// BOOTLOADER_SIM_REQUIRE_SIGNED=1: refuse to install anything else.
auto signing_key_from_environment() -> std::optional<std::array<std::uint8_t, 32>> {
  const auto* text = std::getenv("BOOTLOADER_SIM_KEY");
  if (text == nullptr || std::strlen(text) != 64u) {
    return std::nullopt;
  }
  auto key = std::array<std::uint8_t, 32>{};
  for (auto i = std::size_t{0}; i < key.size(); ++i) {
    const char pair[3] = {text[2u * i], text[2u * i + 1u], '\0'};
    key[i] = static_cast<std::uint8_t>(std::strtoul(pair, nullptr, 16));
  }
  return key;
}

}  // namespace

int main() {
  prctl(PR_SET_PDEATHSIG, SIGKILL);  // never outlive the test that started it
  g_fd = ::posix_openpt(O_RDWR | O_NOCTTY);
  if (g_fd < 0 || grantpt(g_fd) != 0 || unlockpt(g_fd) != 0) {
    return 1;
  }
  auto tio = termios{};
  tcgetattr(g_fd, &tio);
  cfmakeraw(&tio);
  tcsetattr(g_fd, TCSANOW, &tio);
  // Keep a slave open so the master never sees a hangup between host-tool runs (poll would spin).
  const auto slave = ::open(ptsname(g_fd), O_RDWR | O_NOCTTY);
  (void)slave;
  std::printf("%s\n", ptsname(g_fd));
  std::fflush(stdout);
  signal(SIGUSR1, [](int) {
    g_power_cycle = 1;
  });

  auto flash = std::make_unique<SimFlash>();
  auto transport = Transport{};
  auto actions = Actions{};
  while (true) {
    auto store = SlotTableStore<SimFlash>{*flash};
    if (!store.load_or_format(kDefaultSlots)) {
      return 2;
    }
    auto engine = UartBootloaderEngine{transport, *flash, actions, store, false};
    if (const auto key = signing_key_from_environment(); key.has_value()) {
      const auto* require = std::getenv("BOOTLOADER_SIM_REQUIRE_SIGNED");
      engine.set_signing_key(*key, require != nullptr && require[0] == '1');
    }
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
        auto buffer = std::array<std::uint8_t, 512>{};
        const auto count = ::read(g_fd, buffer.data(), buffer.size());
        for (auto i = ssize_t{0}; i < count; ++i) {
          engine.feed_byte(buffer[i]);
        }
      }
    }
  }
}
