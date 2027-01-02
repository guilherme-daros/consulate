#ifndef CONSULATE_TLS_TEST_SERVER_HPP
#define CONSULATE_TLS_TEST_SERVER_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// A TLS server on an mbedTLS of its own, in a library of its own: mbedTLS keeps its keys and its random numbers in
// global variables, which the client under test must not share. The results are mbedTLS's.
class [[gnu::visibility("default")]] TlsTestServer {
 public:
  struct Identity {
    std::span<const unsigned char> certificate{};
    std::span<const unsigned char> key{};
    int cipher{0};                           // 0 = the server's choice
    std::span<const unsigned char> shown{};  // instead of `certificate`, if that is one that mbedTLS cannot use
  };
  // How it sends and receives. Returns how much, or an error of mbedTLS.
  struct Wire {
    void* self{nullptr};
    int (*send)(void*, const unsigned char*, std::size_t){nullptr};
    int (*receive)(void*, unsigned char*, std::size_t){nullptr};
  };

  TlsTestServer(const Identity& identity, const Wire& wire);
  ~TlsTestServer();
  TlsTestServer(const TlsTestServer&) = delete;
  TlsTestServer& operator=(const TlsTestServer&) = delete;

  [[nodiscard]] bool ready() const;  // whether mbedTLS took everything
  int handshake();
  int read(std::span<unsigned char> out);
  int write(std::string_view data);
  int say_goodbye();
  // A record made by hand, to be sent as it is: larger than mbedTLS would make it, or one that it would not send. Needs
  // ChaCha20, and write() does not work any more afterwards.
  [[nodiscard]] std::vector<std::uint8_t> record(std::uint8_t type, std::string_view text);
  [[nodiscard]] const std::string& asked_for() const;  // the name in the client's first message

 private:
  struct State;
  std::unique_ptr<State> state_;
};

#endif
