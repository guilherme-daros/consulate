// The real OTA receiver and updater (what demo/ota runs) over a pseudo-terminal, with simulated flash, so
// scripts/ota-push can be tested end to end on the host (tests/scripts/test_ota_push_e2e.py). Prints the terminal's
// path on the first line. The device "runs" slot A (confirmed, with an image of its own) and trusts the public key in
// OTA_SIM_KEY (64 hex digits).
//   SIGUSR1: print the slot table as lines "TABLE <slot> <state> <crc> <size> active|-" followed by "END"
// An installed update is reported as "INSTALLED" (the real device resets then; here the table can be inspected).
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <termios.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>

#include "rp2040/boot/OtaReceiver.hpp"

namespace {

using namespace rp2040::boot;
using SimFlash = rp2040::hal::SimulatedFlash<2u * 1024u * 1024u>;
using Updater = OtaUpdater<SimFlash>;
using Receiver = OtaReceiver<Updater, 4096u>;

volatile sig_atomic_t g_dump = 0;

const char* state_name(SlotState state) {
  switch (state) {
    case SlotState::Empty:
      return "empty";
    case SlotState::Written:
      return "written";
    case SlotState::Trial:
      return "trial";
    case SlotState::Confirmed:
      return "confirmed";
    case SlotState::Bad:
      return "bad";
  }
  return "?";
}

}  // namespace

int main() {
  prctl(PR_SET_PDEATHSIG, SIGKILL);  // never outlive the test that started it
  const auto* text = std::getenv("OTA_SIM_KEY");
  if (text == nullptr || std::strlen(text) != 64u) {
    return 3;
  }
  auto key = std::array<std::uint8_t, 32>{};
  for (auto i = std::size_t{0}; i < key.size(); ++i) {
    const char pair[3] = {text[2u * i], text[2u * i + 1u], '\0'};
    key[i] = static_cast<std::uint8_t>(std::strtoul(pair, nullptr, 16));
  }

  const auto fd = ::posix_openpt(O_RDWR | O_NOCTTY);
  if (fd < 0 || grantpt(fd) != 0 || unlockpt(fd) != 0) {
    return 1;
  }
  auto tio = termios{};
  tcgetattr(fd, &tio);
  cfmakeraw(&tio);
  tcsetattr(fd, TCSANOW, &tio);
  const auto slave = ::open(ptsname(fd), O_RDWR | O_NOCTTY);  // kept open so the master never sees a hangup
  (void)slave;
  std::printf("%s\n", ptsname(fd));
  std::fflush(stdout);
  signal(SIGUSR1, [](int) { g_dump = 1; });

  auto flash = SimFlash{};
  auto store = SlotTableStore<SimFlash>{flash};
  if (!store.load_or_format(kDefaultSlots)) {
    return 2;
  }
  auto table = store.record();
  if (mark_written(table, 0u, 1000u, 0x1234u) != TableError::None || activate(table, 0u, false) != TableError::None ||
      !store.commit(table)) {
    return 2;
  }
  const auto running = static_cast<std::uint32_t>(rp2040::hal::kFlashXipBase) + kDefaultSlots[0].offset + 0x100u;
  auto updater = Updater{flash, key, running};
  auto receiver = Receiver{updater};

  auto last_byte = std::chrono::steady_clock::now();
  auto announced = false;
  while (true) {
    auto fds = pollfd{fd, POLLIN, 0};
    if (poll(&fds, 1, 50) > 0 && (fds.revents & POLLIN) != 0) {
      auto buffer = std::array<std::uint8_t, 512>{};
      const auto count = ::read(fd, buffer.data(), buffer.size());
      for (auto i = ssize_t{0}; i < count; ++i) {
        last_byte = std::chrono::steady_clock::now();
        if (const auto reply = receiver.feed(buffer[static_cast<std::size_t>(i)])) {
          (void)!::write(fd, &*reply, 1);
          if (receiver.installed() && !announced) {
            announced = true;
            std::printf("INSTALLED\n");
            std::fflush(stdout);
          }
        }
      }
    }
    if (receiver.in_frame() && std::chrono::steady_clock::now() - last_byte > std::chrono::milliseconds(200)) {
      receiver.reset();  // what the device does for a frame that stops half way
    }
    if (g_dump != 0) {
      g_dump = 0;
      auto reader = SlotTableStore<SimFlash>{flash};
      if (reader.load()) {
        const auto& rec = reader.record();
        for (auto i = std::uint8_t{0}; i < rec.slot_count; ++i) {
          std::printf("TABLE %c %s 0x%08x %u %s\n", 'A' + i, state_name(rec.slots[i].state), rec.slots[i].image_crc,
                      rec.slots[i].image_size, rec.active == i ? "active" : "-");
        }
      }
      std::printf("END\n");
      std::fflush(stdout);
    }
  }
}
