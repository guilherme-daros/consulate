// net::TlsSocket on mbedTLS.

#include "net/Tls.hpp"

#include <algorithm>
#include <array>

#include "mbedtls/asn1.h"
#include "mbedtls/cipher.h"
#include "mbedtls/ecp.h"
#include "mbedtls/entropy.h"
#include "mbedtls/hmac_drbg.h"
#include "mbedtls/md.h"
#include "mbedtls/memory_buffer_alloc.h"
#include "mbedtls/pk.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"

// Not in mbedTLS's public headers: sends what an earlier call could not. 0 once nothing is left.
extern "C" int mbedtls_ssl_flush_output(mbedtls_ssl_context* ssl);

namespace net {

namespace {

#ifndef CONSULATE_TLS_MEMORY
#define CONSULATE_TLS_MEMORY (48u * 1024u)
#endif

// How much of a calculation on an elliptic curve is done at a time, in mbedTLS's unit.
constexpr auto kOpsPerUpdate = 400u;

constexpr auto kAlertSize = std::size_t{2u};

struct Session {
  TlsSocket* owner{nullptr};
  std::optional<std::uint64_t> time{};
  mbedtls_ssl_context ssl{};
  mbedtls_ssl_config config{};
  mbedtls_hmac_drbg_context random{};
  mbedtls_entropy_context entropy{};
  mbedtls_x509_crt roots{};
  alignas(8) std::array<unsigned char, CONSULATE_TLS_MEMORY> memory{};
};

constinit Session g_session{};

// Since 1970; what is before that is 0.
[[nodiscard]] constexpr std::uint64_t to_seconds(const mbedtls_x509_time& time) noexcept {
  if (time.year < 1970) {
    return 0u;
  }
  // Years that begin in March, so that a leap day is the last one.
  const auto is_early = time.mon <= 2;
  const auto year = static_cast<std::uint64_t>(is_early ? time.year - 1 : time.year);
  const auto month = static_cast<std::uint64_t>(is_early ? time.mon + 9 : time.mon - 3);
  const auto day = static_cast<std::uint64_t>(time.day - 1);
  const auto days = year * 365u + year / 4u - year / 100u + year / 400u + (month * 153u + 2u) / 5u + day - 719'468u;
  return days * 86'400u + static_cast<std::uint64_t>(time.hour * 3600 + time.min * 60 + time.sec);
}
static_assert(to_seconds({.year = 1970, .mon = 1, .day = 1, .hour = 0, .min = 0, .sec = 0}) == 0u);
static_assert(to_seconds({.year = 2000, .mon = 2, .day = 29, .hour = 23, .min = 59, .sec = 59}) == 951'868'799u);
static_assert(to_seconds({.year = 2000, .mon = 3, .day = 1, .hour = 0, .min = 0, .sec = 0}) == 951'868'800u);
static_assert(to_seconds({.year = 9999, .mon = 12, .day = 31, .hour = 23, .min = 59, .sec = 59}) == 253'402'300'799u);

// mbedTLS asks about each certificate of the chain, after its own checks. It has no clock to check the dates with.
int check_dates(void*, mbedtls_x509_crt* certificate, int, std::uint32_t* flags) noexcept {
  if (g_session.time) {
    if (*g_session.time < to_seconds(certificate->valid_from)) {
      *flags |= MBEDTLS_X509_BADCERT_FUTURE;
    }
    if (*g_session.time > to_seconds(certificate->valid_to)) {
      *flags |= MBEDTLS_X509_BADCERT_EXPIRED;
    }
  }
  return 0;
}

// Many errors are a sum: what was being done, and in the last seven bits why that failed.
[[nodiscard]] constexpr bool is_out_of_memory(int code) noexcept {
  const auto why = (-code) & 0x7f;
  return why == -MBEDTLS_ERR_MPI_ALLOC_FAILED || why == -MBEDTLS_ERR_ASN1_ALLOC_FAILED;
}

// A kind of signature that mbedTLS does not know, or that is not compiled in.
[[nodiscard]] constexpr bool is_unknown_signature(int code) noexcept {
  const auto what = -(-code & ~0x7f);
  return what == MBEDTLS_ERR_X509_UNKNOWN_SIG_ALG || what == MBEDTLS_ERR_X509_INVALID_ALG;
}

// What is wrong with the server's certificate.
[[nodiscard]] TlsError verify_error() noexcept {
  const auto flags = mbedtls_ssl_get_verify_result(&g_session.ssl);
  constexpr auto kDates = std::uint32_t{MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE};
  if ((flags & ~(kDates | MBEDTLS_X509_BADCERT_CN_MISMATCH)) != 0u) {
    return TlsError::Untrusted;
  }
  return (flags & MBEDTLS_X509_BADCERT_CN_MISMATCH) != 0u ? TlsError::WrongName : TlsError::WrongTime;
}

struct KnownCode {
  std::int16_t code{0};
  TlsError error{};
};

// The errors that always mean the same.
constexpr auto kKnownCodes = std::to_array<KnownCode>({
    {MBEDTLS_ERR_SSL_BAD_CERTIFICATE, TlsError::Untrusted},  // for example, one that is not for servers
    {MBEDTLS_ERR_SSL_CONN_EOF, TlsError::Cut},
    {MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY, TlsError::NoAgreement},  // during the handshake
    {MBEDTLS_ERR_SSL_HANDSHAKE_FAILURE, TlsError::NoAgreement},
    {MBEDTLS_ERR_SSL_BAD_PROTOCOL_VERSION, TlsError::NoAgreement},
    {MBEDTLS_ERR_PK_UNKNOWN_PK_ALG, TlsError::NoAgreement},
    {MBEDTLS_ERR_PK_UNKNOWN_NAMED_CURVE, TlsError::NoAgreement},
    {MBEDTLS_ERR_SSL_ALLOC_FAILED, TlsError::NoMemory},
    {MBEDTLS_ERR_X509_ALLOC_FAILED, TlsError::NoMemory},
    {MBEDTLS_ERR_ECP_ALLOC_FAILED, TlsError::NoMemory},
    {MBEDTLS_ERR_PK_ALLOC_FAILED, TlsError::NoMemory},
    {MBEDTLS_ERR_MD_ALLOC_FAILED, TlsError::NoMemory},
    {MBEDTLS_ERR_CIPHER_ALLOC_FAILED, TlsError::NoMemory},
    {MBEDTLS_ERR_HMAC_DRBG_ENTROPY_SOURCE_FAILED, TlsError::NoRandom},
});

[[nodiscard]] TlsError to_error(int code, bool was_connected) noexcept {
  if (is_out_of_memory(code)) {
    return TlsError::NoMemory;
  }
  if (is_unknown_signature(code)) {
    return TlsError::NoAgreement;
  }
  if (code == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) {
    return verify_error();
  }
  if (code == MBEDTLS_ERR_SSL_FATAL_ALERT_MESSAGE) {
    return was_connected ? TlsError::Broken : TlsError::NoAgreement;
  }
  const auto known = std::ranges::find(kKnownCodes, code, &KnownCode::code);
  return known != kKnownCodes.end() ? known->error : TlsError::Broken;
}

[[nodiscard]] constexpr bool is_unfinished(int code) noexcept {
  return code == MBEDTLS_ERR_SSL_WANT_READ || code == MBEDTLS_ERR_SSL_WANT_WRITE ||
         code == MBEDTLS_ERR_SSL_CRYPTO_IN_PROGRESS;
}

// Returns mbedTLS's error, or 0.
[[nodiscard]] int parse_roots(mbedtls_x509_crt& chain, std::span<const Certificate> roots) noexcept {
  if (roots.empty()) {
    return MBEDTLS_ERR_X509_BAD_INPUT_DATA;
  }
  for (const auto root : roots) {
    if (const auto code = mbedtls_x509_crt_parse_der_nocopy(&chain, root.data(), root.size()); code != 0) {
      return code;
    }
  }
  return 0;
}

}  // namespace

// mbedTLS's way to the TcpSocket.
struct TlsSocket::Io {
  static int send(void* self, const unsigned char* data, std::size_t size) noexcept {
    auto& tcp = static_cast<TlsSocket*>(self)->tcp_;
    if (!tcp.connected()) {
      return MBEDTLS_ERR_SSL_CONN_EOF;
    }
    const auto taken = tcp.write(std::as_bytes(std::span{data, size}));
    return taken == 0u ? MBEDTLS_ERR_SSL_WANT_WRITE : static_cast<int>(taken);
  }

  static int receive(void* self, unsigned char* data, std::size_t size) noexcept {
    auto& tcp = static_cast<TlsSocket*>(self)->tcp_;
    if (const auto taken = tcp.read(std::as_writable_bytes(std::span{data, size})); taken != 0u) {
      return static_cast<int>(taken);
    }
    return tcp.finished() ? MBEDTLS_ERR_SSL_CONN_EOF : MBEDTLS_ERR_SSL_WANT_READ;
  }

  // Returns mbedTLS's error, or 0.
  [[nodiscard]] static int configure(TlsSocket& socket, const char* host) noexcept {
    auto& session = g_session;
    if (const auto code = mbedtls_hmac_drbg_seed(&session.random, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
                                                 mbedtls_entropy_func, &session.entropy, nullptr, 0u);
        code != 0) {
      return code;
    }
    if (const auto code = mbedtls_ssl_config_defaults(&session.config, MBEDTLS_SSL_IS_CLIENT,
                                                      MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
        code != 0) {
      return code;
    }
    mbedtls_ssl_conf_authmode(&session.config, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&session.config, &session.roots, nullptr);
    mbedtls_ssl_conf_verify(&session.config, check_dates, nullptr);
    mbedtls_ssl_conf_rng(&session.config, mbedtls_hmac_drbg_random, &session.random);
    mbedtls_ssl_set_bio(&session.ssl, &socket, send, receive, nullptr);
    if (const auto code = mbedtls_ssl_setup(&session.ssl, &session.config); code != 0) {
      return code;
    }
    return mbedtls_ssl_set_hostname(&session.ssl, host);
  }
};

std::expected<void, NetError> TlsSocket::connect(Ipv4Address address, std::uint16_t port,
                                                 const TlsPeer& peer) noexcept {
  auto host = std::array<char, 254>{};  // a name has 253 characters at most
  auto name = peer.host;
  if (name.ends_with('.')) {
    name.remove_suffix(1u);  // the same name, which certificates have without it
  }
  if (name.empty() || name.size() >= host.size() || std::ranges::contains(name, '\0')) {
    return std::unexpected(NetError::InvalidArg);
  }
  if (g_session.owner != nullptr) {
    return std::unexpected(NetError::Busy);
  }
  if (const auto connecting = tcp_.connect(address, port); !connecting) {
    return connecting;
  }
  std::ranges::copy(name, host.begin());
  error_.reset();
  state_ = State::Connecting;

  auto& session = g_session;
  session.owner = this;
  session.time = peer.time;
  mbedtls_memory_buffer_alloc_init(session.memory.data(), session.memory.size());
  mbedtls_ssl_init(&session.ssl);
  mbedtls_ssl_config_init(&session.config);
  mbedtls_hmac_drbg_init(&session.random);
  mbedtls_entropy_init(&session.entropy);
  mbedtls_x509_crt_init(&session.roots);
  mbedtls_ecp_set_max_ops(kOpsPerUpdate);

  if (const auto bad_roots = parse_roots(session.roots, peer.roots); bad_roots != 0) {
    const auto error = to_error(bad_roots, false) == TlsError::NoMemory ? TlsError::NoMemory : TlsError::BadRoots;
    abort();
    error_ = error;
    return {};
  }
  const auto code = Io::configure(*this, host.data());
  if (code != 0) {
    fail(code);
  }
  return {};
}

void TlsSocket::update() noexcept {
  if (state_ == State::Connected) {
    static_cast<void>(mbedtls_ssl_flush_output(&g_session.ssl));  // read() sees it if that fails
    tcp_.flush();
    return;
  }
  if (state_ != State::Connecting || tcp_.state() == State::Connecting) {
    return;
  }
  const auto code = tcp_.connected() ? mbedtls_ssl_handshake(&g_session.ssl) : MBEDTLS_ERR_SSL_CONN_EOF;
  tcp_.flush();
  if (code == 0) {
    state_ = State::Connected;
  } else if (!is_unfinished(code)) {
    fail(code);
  }
}

std::size_t TlsSocket::write(std::span<const std::byte> data) noexcept {
  auto taken = std::size_t{0u};
  while (state_ == State::Connected && taken < data.size() && mbedtls_ssl_flush_output(&g_session.ssl) == 0) {
    // Only what TCP takes at once, with the goodbye after it: close() could not wait for the rest.
    const auto extra = static_cast<std::size_t>(mbedtls_ssl_get_record_expansion(&g_session.ssl));
    const auto reserved = extra + extra + kAlertSize;
    const auto room = tcp_.room();
    if (room <= reserved) {
      break;
    }
    const auto most = static_cast<std::size_t>(mbedtls_ssl_get_max_out_record_payload(&g_session.ssl));
    const auto part = data.subspan(taken, std::min({most, room - reserved, data.size() - taken}));
    const auto code =
        mbedtls_ssl_write(&g_session.ssl, reinterpret_cast<const unsigned char*>(part.data()), part.size());
    // With WANT_WRITE, lwIP had no memory: it is encrypted and kept, and goes out later.
    if (code < 0 && code != MBEDTLS_ERR_SSL_WANT_WRITE) {
      fail(code);
      break;
    }
    taken += part.size();
  }
  return taken;
}

std::size_t TlsSocket::read(std::span<std::byte> out) noexcept {
  if (state_ != State::Connected || out.empty()) {
    return 0u;
  }
  const auto code = mbedtls_ssl_read(&g_session.ssl, reinterpret_cast<unsigned char*>(out.data()), out.size());
  if (code > 0) {
    return static_cast<std::size_t>(code);
  }
  if (code == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
    const auto is_all_sent = mbedtls_ssl_flush_output(&g_session.ssl) == 0;
    close();
    if (is_all_sent) {
      error_.reset();  // the server does not wait for our goodbye
    }
  } else if (code == 0 && tcp_.finished()) {  // also 0 after two empty records, though more may come
    fail(MBEDTLS_ERR_SSL_CONN_EOF);
  } else if (code != 0 && !is_unfinished(code)) {
    fail(code);
  }
  return 0u;
}

void TlsSocket::close() noexcept {
  if (state_ == State::Connected) {
    // Nobody misses the goodbye if the other side is gone.
    if (mbedtls_ssl_flush_output(&g_session.ssl) != 0 ||
        (tcp_.connected() && mbedtls_ssl_close_notify(&g_session.ssl) != 0)) {
      error_ = TlsError::Cut;
    }
  }
  end();
  release();
}

void TlsSocket::abort() noexcept {
  tcp_.abort();
  release();
}

void TlsSocket::fail(int code) noexcept {
  const auto error = code == MBEDTLS_ERR_SSL_CONN_EOF && tcp_.error() ? TlsError::Network : to_error(code, connected());
  end();  // after the alert that mbedTLS may have sent
  release();
  error_ = error;
}

// TcpSocket::close() drops what is queued if there is something to read.
void TlsSocket::end() noexcept {
  auto rest = std::array<std::byte, 64>{};
  while (tcp_.read(rest) != 0u) {
  }
  tcp_.close();
}

void TlsSocket::release() noexcept {
  state_ = State::Closed;
  if (g_session.owner != this) {
    return;
  }
  g_session.owner = nullptr;
  mbedtls_ssl_free(&g_session.ssl);
  mbedtls_ssl_config_free(&g_session.config);
  mbedtls_hmac_drbg_free(&g_session.random);
  mbedtls_entropy_free(&g_session.entropy);
  mbedtls_x509_crt_free(&g_session.roots);
  mbedtls_memory_buffer_alloc_free();
  mbedtls_platform_zeroize(g_session.memory.data(), g_session.memory.size());
}

}  // namespace net
