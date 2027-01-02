#include "TlsTestServer.hpp"

#include <algorithm>
#include <array>
#include <random>

#include "mbedtls/memory_buffer_alloc.h"
#include "mbedtls/pk.h"
#include "mbedtls/platform.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "psa/crypto.h"

namespace {

// For all servers, for as long as the program runs.
bool start() {
  alignas(8) static auto memory = std::array<unsigned char, 1u << 20u>{};
  mbedtls_memory_buffer_alloc_init(memory.data(), memory.size());
  return psa_crypto_init() == PSA_SUCCESS;
}

}  // namespace

struct TlsTestServer::State {
  mbedtls_ssl_context ssl{};
  mbedtls_ssl_config config{};
  mbedtls_x509_crt certificate{};
  mbedtls_x509_buf own_raw{};
  mbedtls_pk_context key{};
  std::array<int, 2> ciphers{};
  std::array<std::uint8_t, 88> keys{};  // of ChaCha20: the client's and the server's key, then their nonces
  std::uint8_t sequence{0u};
  std::string asked_for{};
  bool ready{true};
};

TlsTestServer::TlsTestServer(const Identity& identity, const Wire& wire) : state_{std::make_unique<State>()} {
  static const auto is_started = start();
  auto& state = *state_;
  const auto expect = [&](int code) {
    state.ready = state.ready && code == 0;
  };
  state.ready = is_started;
  mbedtls_ssl_init(&state.ssl);
  mbedtls_ssl_config_init(&state.config);
  mbedtls_x509_crt_init(&state.certificate);
  mbedtls_pk_init(&state.key);
  expect(mbedtls_x509_crt_parse_der(&state.certificate, identity.certificate.data(), identity.certificate.size()));
  expect(mbedtls_pk_parse_key(&state.key, identity.key.data(), identity.key.size(), nullptr, 0u));
  expect(mbedtls_ssl_config_defaults(&state.config, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM,
                                     MBEDTLS_SSL_PRESET_DEFAULT));
  state.ciphers[0] = identity.cipher;
  if (identity.cipher != 0) {
    mbedtls_ssl_conf_ciphersuites(&state.config, state.ciphers.data());
  }
  expect(mbedtls_ssl_conf_own_cert(&state.config, &state.certificate, &state.key));
  state.own_raw = state.certificate.raw;
  if (!identity.shown.empty()) {
    state.certificate.raw.p = const_cast<unsigned char*>(identity.shown.data());
    state.certificate.raw.len = identity.shown.size();
  }
  mbedtls_ssl_conf_sni(
      &state.config,
      [](void* self, mbedtls_ssl_context*, const unsigned char* name, std::size_t size) {
        static_cast<State*>(self)->asked_for.assign(reinterpret_cast<const char*>(name), size);
        return 0;
      },
      &state);
  expect(mbedtls_ssl_setup(&state.ssl, &state.config));
  mbedtls_ssl_set_export_keys_cb(
      &state.ssl,
      [](void* self, mbedtls_ssl_key_export_type, const unsigned char* secret, std::size_t size,
         const unsigned char* client_random, const unsigned char* server_random, mbedtls_tls_prf_types prf) {
        auto random = std::array<unsigned char, 64>{};
        std::copy_n(server_random, 32, random.begin());
        std::copy_n(client_random, 32, random.begin() + 32);
        auto& exported = *static_cast<State*>(self);
        const auto code = mbedtls_ssl_tls_prf(prf, secret, size, "key expansion", random.data(), random.size(),
                                              exported.keys.data(), exported.keys.size());
        exported.ready = exported.ready && code == 0;
      },
      &state);
  mbedtls_ssl_set_bio(&state.ssl, wire.self, wire.send, wire.receive, nullptr);
}

TlsTestServer::~TlsTestServer() {
  state_->certificate.raw = state_->own_raw;
  mbedtls_ssl_free(&state_->ssl);
  mbedtls_ssl_config_free(&state_->config);
  mbedtls_x509_crt_free(&state_->certificate);
  mbedtls_pk_free(&state_->key);
}

bool TlsTestServer::ready() const { return state_->ready; }

int TlsTestServer::handshake() { return mbedtls_ssl_handshake(&state_->ssl); }

int TlsTestServer::read(std::span<unsigned char> out) { return mbedtls_ssl_read(&state_->ssl, out.data(), out.size()); }

int TlsTestServer::write(std::string_view data) {
  return mbedtls_ssl_write(&state_->ssl, reinterpret_cast<const unsigned char*>(data.data()), data.size());
}

int TlsTestServer::say_goodbye() { return mbedtls_ssl_close_notify(&state_->ssl); }

std::vector<std::uint8_t> TlsTestServer::record(std::uint8_t type, std::string_view text) {
  auto& state = *state_;
  auto head = std::array<std::uint8_t, 13>{};  // what is signed too: a number, the type, the version and the size
  head[7] = ++state.sequence;                  // 0 was the end of the handshake
  head[8] = type;
  head[9] = 3u;
  head[10] = 3u;
  head[11] = static_cast<std::uint8_t>(text.size() >> 8u);
  head[12] = static_cast<std::uint8_t>(text.size());
  auto nonce = std::array<std::uint8_t, 12>{};
  std::copy_n(state.keys.begin() + 76, 12, nonce.begin());
  nonce[11] ^= state.sequence;
  const auto size = text.size() + 16u;
  auto record =
      std::vector<std::uint8_t>{type, 3u, 3u, static_cast<std::uint8_t>(size >> 8u), static_cast<std::uint8_t>(size)};
  record.resize(5u + size);

  auto attributes = psa_key_attributes_t{};
  psa_set_key_type(&attributes, PSA_KEY_TYPE_CHACHA20);
  psa_set_key_algorithm(&attributes, PSA_ALG_CHACHA20_POLY1305);
  psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_ENCRYPT);
  auto key = mbedtls_svc_key_id_t{};
  auto written = std::size_t{0u};
  state.ready = state.ready && psa_import_key(&attributes, state.keys.data() + 32, 32u, &key) == PSA_SUCCESS &&
                psa_aead_encrypt(key, PSA_ALG_CHACHA20_POLY1305, nonce.data(), nonce.size(), head.data(), head.size(),
                                 reinterpret_cast<const unsigned char*>(text.data()), text.size(), record.data() + 5u,
                                 size, &written) == PSA_SUCCESS &&
                psa_destroy_key(key) == PSA_SUCCESS && written == size;
  return record;
}

const std::string& TlsTestServer::asked_for() const { return state_->asked_for; }

// Only for this library's mbedTLS: the client has its own, in TestTls.cpp.
extern "C" int mbedtls_platform_get_entropy(psa_driver_get_entropy_flags_t, std::size_t* estimate_bits,
                                            unsigned char* out, std::size_t size) {
  static auto device = std::random_device{};
  std::generate_n(out, size, [] {
    return static_cast<unsigned char>(device());
  });
  *estimate_bits = size * 8u;
  return 0;
}
