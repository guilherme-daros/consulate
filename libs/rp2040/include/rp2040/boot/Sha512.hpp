#ifndef CONSULATE_RP2040_BOOT_SHA512_HPP
#define CONSULATE_RP2040_BOOT_SHA512_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

// SHA-512 (FIPS 180-4), streaming, no heap. Ed25519 hashes with it; the bootloader only ever feeds it 96 bytes.

namespace rp2040::boot {

class Sha512 {
 public:
  using Digest = std::array<std::uint8_t, 64>;

  constexpr void update(std::span<const std::uint8_t> data) noexcept {
    for (const auto byte : data) {
      block_[used_++] = byte;
      if (used_ == block_.size()) {
        compress();
        used_ = 0u;
      }
    }
    total_ += data.size();
  }

  [[nodiscard]] constexpr Digest finish() noexcept {
    const auto bits = static_cast<std::uint64_t>(total_) * 8u;
    const auto pad = std::uint8_t{0x80u};
    update({&pad, 1u});
    const auto zero = std::uint8_t{0u};
    while (used_ != 112u) {
      update({&zero, 1u});
    }
    auto length = std::array<std::uint8_t, 16>{};  // a 128-bit length; ours always fits in 64 bits
    for (auto i = std::size_t{0u}; i < 8u; ++i) {
      length[8u + i] = static_cast<std::uint8_t>(bits >> (56u - 8u * i));
    }
    update(length);
    auto out = Digest{};
    for (auto i = std::size_t{0u}; i < 8u; ++i) {
      for (auto j = std::size_t{0u}; j < 8u; ++j) {
        out[8u * i + j] = static_cast<std::uint8_t>(state_[i] >> (56u - 8u * j));
      }
    }
    return out;
  }

  [[nodiscard]] static constexpr Digest hash(std::span<const std::uint8_t> data) noexcept {
    auto h = Sha512{};
    h.update(data);
    return h.finish();
  }

 private:
  static constexpr std::array<std::uint64_t, 80> kRound = {
      0x428a2f98d728ae22ull, 0x7137449123ef65cdull, 0xb5c0fbcfec4d3b2full, 0xe9b5dba58189dbbcull,
      0x3956c25bf348b538ull, 0x59f111f1b605d019ull, 0x923f82a4af194f9bull, 0xab1c5ed5da6d8118ull,
      0xd807aa98a3030242ull, 0x12835b0145706fbeull, 0x243185be4ee4b28cull, 0x550c7dc3d5ffb4e2ull,
      0x72be5d74f27b896full, 0x80deb1fe3b1696b1ull, 0x9bdc06a725c71235ull, 0xc19bf174cf692694ull,
      0xe49b69c19ef14ad2ull, 0xefbe4786384f25e3ull, 0x0fc19dc68b8cd5b5ull, 0x240ca1cc77ac9c65ull,
      0x2de92c6f592b0275ull, 0x4a7484aa6ea6e483ull, 0x5cb0a9dcbd41fbd4ull, 0x76f988da831153b5ull,
      0x983e5152ee66dfabull, 0xa831c66d2db43210ull, 0xb00327c898fb213full, 0xbf597fc7beef0ee4ull,
      0xc6e00bf33da88fc2ull, 0xd5a79147930aa725ull, 0x06ca6351e003826full, 0x142929670a0e6e70ull,
      0x27b70a8546d22ffcull, 0x2e1b21385c26c926ull, 0x4d2c6dfc5ac42aedull, 0x53380d139d95b3dfull,
      0x650a73548baf63deull, 0x766a0abb3c77b2a8ull, 0x81c2c92e47edaee6ull, 0x92722c851482353bull,
      0xa2bfe8a14cf10364ull, 0xa81a664bbc423001ull, 0xc24b8b70d0f89791ull, 0xc76c51a30654be30ull,
      0xd192e819d6ef5218ull, 0xd69906245565a910ull, 0xf40e35855771202aull, 0x106aa07032bbd1b8ull,
      0x19a4c116b8d2d0c8ull, 0x1e376c085141ab53ull, 0x2748774cdf8eeb99ull, 0x34b0bcb5e19b48a8ull,
      0x391c0cb3c5c95a63ull, 0x4ed8aa4ae3418acbull, 0x5b9cca4f7763e373ull, 0x682e6ff3d6b2b8a3ull,
      0x748f82ee5defb2fcull, 0x78a5636f43172f60ull, 0x84c87814a1f0ab72ull, 0x8cc702081a6439ecull,
      0x90befffa23631e28ull, 0xa4506cebde82bde9ull, 0xbef9a3f7b2c67915ull, 0xc67178f2e372532bull,
      0xca273eceea26619cull, 0xd186b8c721c0c207ull, 0xeada7dd6cde0eb1eull, 0xf57d4f7fee6ed178ull,
      0x06f067aa72176fbaull, 0x0a637dc5a2c898a6ull, 0x113f9804bef90daeull, 0x1b710b35131c471bull,
      0x28db77f523047d84ull, 0x32caab7b40c72493ull, 0x3c9ebe0a15c9bebcull, 0x431d67c49c100d4cull,
      0x4cc5d4becb3e42b6ull, 0x597f299cfc657e2aull, 0x5fcb6fab3ad6faecull, 0x6c44198c4a475817ull};

  [[nodiscard]] static constexpr std::uint64_t rotr(std::uint64_t x, unsigned n) noexcept {
    return (x >> n) | (x << (64u - n));
  }

  constexpr void compress() noexcept {
    auto w = std::array<std::uint64_t, 80>{};
    for (auto i = std::size_t{0u}; i < 16u; ++i) {
      for (auto j = std::size_t{0u}; j < 8u; ++j) {
        w[i] = (w[i] << 8u) | block_[8u * i + j];
      }
    }
    for (auto i = std::size_t{16u}; i < 80u; ++i) {
      const auto s0 = rotr(w[i - 15u], 1u) ^ rotr(w[i - 15u], 8u) ^ (w[i - 15u] >> 7u);
      const auto s1 = rotr(w[i - 2u], 19u) ^ rotr(w[i - 2u], 61u) ^ (w[i - 2u] >> 6u);
      w[i] = w[i - 16u] + s0 + w[i - 7u] + s1;
    }
    auto v = state_;
    for (auto i = std::size_t{0u}; i < 80u; ++i) {
      const auto s1 = rotr(v[4], 14u) ^ rotr(v[4], 18u) ^ rotr(v[4], 41u);
      const auto ch = (v[4] & v[5]) ^ (~v[4] & v[6]);
      const auto t1 = v[7] + s1 + ch + kRound[i] + w[i];
      const auto s0 = rotr(v[0], 28u) ^ rotr(v[0], 34u) ^ rotr(v[0], 39u);
      const auto maj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
      const auto t2 = s0 + maj;
      v[7] = v[6];
      v[6] = v[5];
      v[5] = v[4];
      v[4] = v[3] + t1;
      v[3] = v[2];
      v[2] = v[1];
      v[1] = v[0];
      v[0] = t1 + t2;
    }
    for (auto i = std::size_t{0u}; i < 8u; ++i) {
      state_[i] += v[i];
    }
  }

  std::array<std::uint64_t, 8> state_ = {0x6a09e667f3bcc908ull, 0xbb67ae8584caa73bull, 0x3c6ef372fe94f82bull,
                                         0xa54ff53a5f1d36f1ull, 0x510e527fade682d1ull, 0x9b05688c2b3e6c1full,
                                         0x1f83d9abfb41bd6bull, 0x5be0cd19137e2179ull};
  std::array<std::uint8_t, 128> block_{};
  std::size_t used_ = 0u;
  std::size_t total_ = 0u;
};

}  // namespace rp2040::boot

#endif
