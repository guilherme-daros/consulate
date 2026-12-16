#ifndef CONSULATE_RP2040_BOOT_SHA256_HPP
#define CONSULATE_RP2040_BOOT_SHA256_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

// SHA-256 (FIPS 180-4), streaming, no heap. About 100 bytes of state; the bootloader feeds it the pages of an image as
// they arrive.

namespace rp2040::boot {

class Sha256 {
 public:
  using Digest = std::array<std::uint8_t, 32>;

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
    while (used_ != 56u) {
      update({&zero, 1u});
    }
    auto length = std::array<std::uint8_t, 8>{};
    for (auto i = std::size_t{0u}; i < 8u; ++i) {
      length[i] = static_cast<std::uint8_t>(bits >> (56u - 8u * i));
    }
    update(length);
    auto out = Digest{};
    for (auto i = std::size_t{0u}; i < 8u; ++i) {
      for (auto j = std::size_t{0u}; j < 4u; ++j) {
        out[4u * i + j] = static_cast<std::uint8_t>(state_[i] >> (24u - 8u * j));
      }
    }
    return out;
  }

  [[nodiscard]] static constexpr Digest hash(std::span<const std::uint8_t> data) noexcept {
    auto h = Sha256{};
    h.update(data);
    return h.finish();
  }

 private:
  static constexpr std::array<std::uint32_t, 64> kRound = {
      0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
      0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
      0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
      0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
      0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
      0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
      0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
      0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

  [[nodiscard]] static constexpr std::uint32_t rotr(std::uint32_t x, unsigned n) noexcept {
    return (x >> n) | (x << (32u - n));
  }

  constexpr void compress() noexcept {
    auto w = std::array<std::uint32_t, 64>{};
    for (auto i = std::size_t{0u}; i < 16u; ++i) {
      w[i] = (std::uint32_t{block_[4u * i]} << 24u) | (std::uint32_t{block_[4u * i + 1u]} << 16u) |
             (std::uint32_t{block_[4u * i + 2u]} << 8u) | std::uint32_t{block_[4u * i + 3u]};
    }
    for (auto i = std::size_t{16u}; i < 64u; ++i) {
      const auto s0 = rotr(w[i - 15u], 7u) ^ rotr(w[i - 15u], 18u) ^ (w[i - 15u] >> 3u);
      const auto s1 = rotr(w[i - 2u], 17u) ^ rotr(w[i - 2u], 19u) ^ (w[i - 2u] >> 10u);
      w[i] = w[i - 16u] + s0 + w[i - 7u] + s1;
    }
    auto v = state_;
    for (auto i = std::size_t{0u}; i < 64u; ++i) {
      const auto s1 = rotr(v[4], 6u) ^ rotr(v[4], 11u) ^ rotr(v[4], 25u);
      const auto ch = (v[4] & v[5]) ^ (~v[4] & v[6]);
      const auto t1 = v[7] + s1 + ch + kRound[i] + w[i];
      const auto s0 = rotr(v[0], 2u) ^ rotr(v[0], 13u) ^ rotr(v[0], 22u);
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

  std::array<std::uint32_t, 8> state_ = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                         0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
  std::array<std::uint8_t, 64> block_{};
  std::size_t used_ = 0u;
  std::size_t total_ = 0u;
};

}  // namespace rp2040::boot

#endif
