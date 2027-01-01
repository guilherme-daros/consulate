// The real OTA receiver and updater (what demo/ota runs) over a pseudo-terminal, with simulated flash, so
// scripts/flash can be tested end to end on the host (tests/scripts/test_flash_ota_e2e.py). Prints the terminal's
// path on the first line. The device "runs" slot A (confirmed, with an image of its own) and trusts the public key in
// OTA_SIM_KEY (64 hex digits).
// With OTA_SIM_TCP set, what demo/ota_wifi runs instead: the same behind demo::OtaServer, on a free port of 127.0.0.1,
// which is then the first line. Its value is how many ms of silence the server allows.
// With OTA_SIM_FETCH set, what demo/ota_wifi also runs: boot::OtaFetcher with net::HttpGet, from this address. The
// first line is that address, and then there is one for each thing it says: "EVENT <name> <why>". Waits are 100 times
// shorter.
//   SIGUSR1: print the slot table as lines "TABLE <slot> <state> <crc> <size> active|-" followed by "END"
// An installed update is reported as "INSTALLED" (the real device resets then; here the table can be inspected).
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <span>
#include <utility>

#include "../../demo/ota_wifi/OtaServer.hpp"
#include "net/HttpGet.hpp"
#include "rp2040/boot/OtaFetcher.hpp"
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

// net::TcpSocket and net::TcpListener on this PC's sockets: what OtaServer uses of them.
class PcSocket {
 public:
  void adopt(int fd) { fd_ = fd; }
  // Waits, which no harm comes from here: the server is on this PC.
  std::expected<void, net::NetError> connect(net::Ipv4Address to, std::uint16_t port) {
    fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    auto address = sockaddr_in{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    std::memcpy(&address.sin_addr, to.octets.data(), to.octets.size());
    if (::connect(fd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
      close();
      return std::unexpected(net::NetError::Refused);
    }
    return {};
  }
  [[nodiscard]] bool connected() const { return fd_ >= 0; }
  [[nodiscard]] std::optional<net::NetError> error() const { return std::nullopt; }
  std::size_t write(std::span<const std::byte> data) {
    const auto sent = ::send(fd_, data.data(), data.size(), MSG_NOSIGNAL);
    return sent > 0 ? static_cast<std::size_t>(sent) : 0u;
  }
  void flush() {}
  std::size_t read(std::span<std::byte> out) {
    const auto got = ::recv(fd_, out.data(), out.size(), MSG_DONTWAIT);
    return got > 0 ? static_cast<std::size_t>(got) : 0u;
  }
  [[nodiscard]] bool finished() const {
    auto next = std::byte{};
    const auto got = ::recv(fd_, &next, 1u, MSG_DONTWAIT | MSG_PEEK);
    return got == 0 || (got < 0 && errno != EAGAIN);
  }
  void close() {
    if (fd_ >= 0) {
      ::close(std::exchange(fd_, -1));
    }
  }
  void abort() {
    if (fd_ < 0) {
      return;
    }
    const auto at_once = linger{.l_onoff = 1, .l_linger = 0};  // a reset, as lwIP's
    ::setsockopt(fd_, SOL_SOCKET, SO_LINGER, &at_once, sizeof(at_once));
    close();
  }

 private:
  int fd_{-1};
};

struct PcStack {
  using Socket = PcSocket;
  static std::expected<void, net::NetError> start_lookup(std::string_view) { return {}; }
  static std::optional<std::expected<net::Ipv4Address, net::NetError>> lookup_result() {
    return net::Ipv4Address{{127u, 0u, 0u, 1u}};
  }
};

class PcListener {
 public:
  bool listen(std::uint16_t) {
    fd_ = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    auto address = sockaddr_in{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    auto size = socklen_t{sizeof(address)};
    if (::bind(fd_, reinterpret_cast<sockaddr*>(&address), size) != 0 || ::listen(fd_, 2) != 0 ||
        ::getsockname(fd_, reinterpret_cast<sockaddr*>(&address), &size) != 0) {
      return false;
    }
    std::printf("127.0.0.1:%u\n", static_cast<unsigned>(ntohs(address.sin_port)));
    std::fflush(stdout);
    return true;
  }
  [[nodiscard]] bool listening() const { return fd_ >= 0; }
  bool accept(PcSocket& socket) {
    const auto fd = ::accept(fd_, nullptr, nullptr);
    if (fd >= 0) {
      socket.adopt(fd);
    }
    return fd >= 0;
  }

 private:
  int fd_{-1};
};

void dump_table(SimFlash& flash) {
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

int serve_tcp(Receiver& receiver, SimFlash& flash, std::uint64_t silence_ms) {
  using Server = demo::OtaServer<Receiver, PcListener, PcSocket>;
  auto server = Server{receiver};
  if (!server.start()) {
    return 1;
  }
  const auto started = std::chrono::steady_clock::now();
  auto announced = false;
  while (true) {
    const auto elapsed = std::chrono::steady_clock::now() - started;
    const auto now_us = std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count();
    // The clock runs faster instead of the limit being shorter.
    server.update(static_cast<std::uint64_t>(now_us) * (Server::kSilenceUs / 1000u) / silence_ms);
    if (receiver.installed() && !announced) {
      announced = true;
      std::printf("INSTALLED\n");
      std::fflush(stdout);
    }
    if (g_dump != 0) {
      g_dump = 0;
      dump_table(flash);
    }
    ::usleep(100);
  }
}

const char* event_name(FetchEvent event) {
  switch (event) {
    case FetchEvent::None:
      return "none";
    case FetchEvent::UpToDate:
      return "up-to-date";
    case FetchEvent::FailedBefore:
      return "failed-before";
    case FetchEvent::Changed:
      return "changed";
    case FetchEvent::ChangedAgain:
      return "changed-again";
    case FetchEvent::Retrying:
      return "retrying";
    case FetchEvent::GaveUp:
      return "gave-up";
    case FetchEvent::Refused:
      return "refused";
    case FetchEvent::Overtaken:
      return "overtaken";
    case FetchEvent::Installed:
      return "installed";
  }
  return "?";
}

int fetch(Updater& updater, SimFlash& flash, const char* url) {
  auto http = net::HttpGet<PcStack>{};
  if (!http.set_url(url)) {
    return 1;
  }
  std::printf("%s\n", url);
  std::fflush(stdout);
  static auto fetcher = OtaFetcher<Updater, net::HttpGet<PcStack>, 4096u>{updater, http};
  const auto started = std::chrono::steady_clock::now();
  while (true) {
    const auto elapsed = std::chrono::steady_clock::now() - started;
    const auto now_us = std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count();
    const auto event = fetcher.update(static_cast<std::uint64_t>(now_us) * 100u);
    if (event != FetchEvent::None) {
      const auto* why = event == FetchEvent::Refused ? name(fetcher.status()) : "";
      if (event == FetchEvent::Retrying || event == FetchEvent::GaveUp) {
        why = http.error() ? net::name(*http.error()) : "?";
      }
      std::printf("EVENT %s %s\n", event_name(event), why);
      std::fflush(stdout);
    }
    if (g_dump != 0) {
      g_dump = 0;
      dump_table(flash);
    }
    ::usleep(20);
  }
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

  signal(SIGUSR1, [](int) {
    g_dump = 1;
  });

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
  if (const auto* const url = std::getenv("OTA_SIM_FETCH")) {
    return fetch(updater, flash, url);
  }
  if (const auto* const silence_ms = std::getenv("OTA_SIM_TCP")) {
    return serve_tcp(receiver, flash, std::strtoull(silence_ms, nullptr, 10));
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
      dump_table(flash);
    }
  }
}
