#ifndef CONSULATE_RP2040_BOOT_ED25519_HPP
#define CONSULATE_RP2040_BOOT_ED25519_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rp2040/boot/Sha512.hpp"

// Ed25519 signature verification (RFC 8032), no heap, no libc.
//
// The field arithmetic is the compact 16 x 16-bit limb scheme of TweetNaCl (public domain, D. J. Bernstein et al.),
// which needs only 64-bit multiplies the compiler turns into __aeabi_lmul on the Cortex-M0+. It is verify-only (the
// public data is not secret, so nothing here needs to be constant time) and about 2 KB of code. A verification takes
// two 256-bit scalar multiplications: expect on the order of a second at 125 MHz.
//
//   verify(public_key, message, signature)
//
// accepts only canonical signatures: S must be below the group order (no malleability) and R must re-encode to
// exactly the bytes in the signature.

namespace rp2040::boot::ed25519 {

namespace detail {

using Fe = std::array<std::int64_t, 16>;
using Point = std::array<Fe, 4>;  // extended coordinates X, Y, Z, T

inline constexpr auto kD = Fe{0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
                              0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
inline constexpr auto kD2 = Fe{0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
                               0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
inline constexpr auto kBaseX = Fe{0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
                                  0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
inline constexpr auto kBaseY = Fe{0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
                                  0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
inline constexpr auto kSqrtMinusOne = Fe{0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
                                         0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};
inline constexpr auto kOne = Fe{1};
inline constexpr auto kZero = Fe{};

// The group order L, little-endian bytes.
inline constexpr std::array<std::int64_t, 32> kOrder = {
    0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0x10};

inline void carry(Fe& o) noexcept {
  for (auto i = std::size_t{0}; i < 16u; ++i) {
    o[i] += (std::int64_t{1} << 16);
    const auto c = o[i] >> 16;
    o[(i + 1u) * (i < 15u ? 1u : 0u)] += c - 1 + 37 * (c - 1) * (i == 15u ? 1 : 0);
    o[i] -= c << 16;
  }
}

inline void select(Fe& p, Fe& q, std::int64_t b) noexcept {
  const auto c = ~(b - 1);
  for (auto i = std::size_t{0}; i < 16u; ++i) {
    const auto t = c & (p[i] ^ q[i]);
    p[i] ^= t;
    q[i] ^= t;
  }
}

inline void pack(std::array<std::uint8_t, 32>& out, const Fe& n) noexcept {
  auto t = n;
  auto m = Fe{};
  carry(t);
  carry(t);
  carry(t);
  for (auto j = 0; j < 2; ++j) {
    m[0] = t[0] - 0xffed;
    for (auto i = std::size_t{1}; i < 15u; ++i) {
      m[i] = t[i] - 0xffff - ((m[i - 1u] >> 16) & 1);
      m[i - 1u] &= 0xffff;
    }
    m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
    const auto b = (m[15] >> 16) & 1;
    m[14] &= 0xffff;
    select(t, m, 1 - b);
  }
  for (auto i = std::size_t{0}; i < 16u; ++i) {
    out[2u * i] = static_cast<std::uint8_t>(t[i] & 0xff);
    out[2u * i + 1u] = static_cast<std::uint8_t>(t[i] >> 8);
  }
}

inline void unpack(Fe& o, std::span<const std::uint8_t, 32> n) noexcept {
  for (auto i = std::size_t{0}; i < 16u; ++i) {
    o[i] = n[2u * i] + (static_cast<std::int64_t>(n[2u * i + 1u]) << 8);
  }
  o[15] &= 0x7fff;
}

[[nodiscard]] inline bool differ(const Fe& a, const Fe& b) noexcept {
  auto x = std::array<std::uint8_t, 32>{};
  auto y = std::array<std::uint8_t, 32>{};
  pack(x, a);
  pack(y, b);
  auto bits = std::uint8_t{0};
  for (auto i = std::size_t{0}; i < 32u; ++i) {
    bits |= static_cast<std::uint8_t>(x[i] ^ y[i]);
  }
  return bits != 0u;
}

[[nodiscard]] inline int parity(const Fe& a) noexcept {
  auto d = std::array<std::uint8_t, 32>{};
  pack(d, a);
  return d[0] & 1;
}

inline void add(Fe& o, const Fe& a, const Fe& b) noexcept {
  for (auto i = std::size_t{0}; i < 16u; ++i) {
    o[i] = a[i] + b[i];
  }
}

inline void sub(Fe& o, const Fe& a, const Fe& b) noexcept {
  for (auto i = std::size_t{0}; i < 16u; ++i) {
    o[i] = a[i] - b[i];
  }
}

inline void mul(Fe& o, const Fe& a, const Fe& b) noexcept {
  auto t = std::array<std::int64_t, 31>{};
  for (auto i = std::size_t{0}; i < 16u; ++i) {
    for (auto j = std::size_t{0}; j < 16u; ++j) {
      t[i + j] += a[i] * b[j];
    }
  }
  for (auto i = std::size_t{0}; i < 15u; ++i) {
    t[i] += 38 * t[i + 16u];
  }
  for (auto i = std::size_t{0}; i < 16u; ++i) {
    o[i] = t[i];
  }
  carry(o);
  carry(o);
}

inline void square(Fe& o, const Fe& a) noexcept { mul(o, a, a); }

// o = i^((p - 5) / 8)
inline void pow2523(Fe& o, const Fe& i) noexcept {
  auto c = i;
  for (auto a = 250; a >= 0; --a) {
    square(c, c);
    if (a != 1) {
      mul(c, c, i);
    }
  }
  o = c;
}

inline void swap(Point& p, Point& q, std::int64_t b) noexcept {
  for (auto i = std::size_t{0}; i < 4u; ++i) {
    select(p[i], q[i], b);
  }
}

// p += q
inline void point_add(Point& p, const Point& q) noexcept {
  auto a = Fe{};
  auto b = Fe{};
  auto c = Fe{};
  auto d = Fe{};
  auto t = Fe{};
  auto e = Fe{};
  auto f = Fe{};
  auto g = Fe{};
  auto h = Fe{};
  sub(a, p[1], p[0]);
  sub(t, q[1], q[0]);
  mul(a, a, t);
  add(b, p[0], p[1]);
  add(t, q[0], q[1]);
  mul(b, b, t);
  mul(c, p[3], q[3]);
  mul(c, c, kD2);
  mul(d, p[2], q[2]);
  add(d, d, d);
  sub(e, b, a);
  sub(f, d, c);
  add(g, d, c);
  add(h, b, a);
  mul(p[0], e, f);
  mul(p[1], h, g);
  mul(p[2], g, f);
  mul(p[3], e, h);
}

// p = s * q (s: 32 little-endian bytes)
inline void scalar_mul(Point& p, Point& q, std::span<const std::uint8_t, 32> s) noexcept {
  p[0] = kZero;
  p[1] = kOne;
  p[2] = kOne;
  p[3] = kZero;
  for (auto i = 255; i >= 0; --i) {
    const auto b = static_cast<std::int64_t>((s[static_cast<std::size_t>(i / 8)] >> (i & 7)) & 1);
    swap(p, q, b);
    point_add(q, p);
    point_add(p, p);
    swap(p, q, b);
  }
}

inline void scalar_base(Point& p, std::span<const std::uint8_t, 32> s) noexcept {
  auto q = Point{};
  q[0] = kBaseX;
  q[1] = kBaseY;
  q[2] = kOne;
  mul(q[3], kBaseX, kBaseY);
  scalar_mul(p, q, s);
}

inline void pack_point(std::array<std::uint8_t, 32>& r, Point& p) noexcept {
  auto tx = Fe{};
  auto ty = Fe{};
  auto zi = Fe{};
  // zi = 1 / Z = Z^(p - 2)
  zi = p[2];
  for (auto a = 253; a >= 0; --a) {
    square(zi, zi);
    if (a != 2 && a != 4) {
      mul(zi, zi, p[2]);
    }
  }
  mul(tx, p[0], zi);
  mul(ty, p[1], zi);
  pack(r, ty);
  r[31] ^= static_cast<std::uint8_t>(parity(tx) << 7);
}

// q = -A for the encoded public key; false if the encoding is not a curve point.
[[nodiscard]] inline bool unpack_negated(Point& r, std::span<const std::uint8_t, 32> p) noexcept {
  auto t = Fe{};
  auto chk = Fe{};
  auto num = Fe{};
  auto den = Fe{};
  auto den2 = Fe{};
  auto den4 = Fe{};
  auto den6 = Fe{};
  r[2] = kOne;
  unpack(r[1], p);
  square(num, r[1]);
  mul(den, num, kD);
  sub(num, num, r[2]);
  add(den, r[2], den);
  square(den2, den);
  square(den4, den2);
  mul(den6, den4, den2);
  mul(t, den6, num);
  mul(t, t, den);
  pow2523(t, t);
  mul(t, t, num);
  mul(t, t, den);
  mul(t, t, den);
  mul(r[0], t, den);
  square(chk, r[0]);
  mul(chk, chk, den);
  if (differ(chk, num)) {
    mul(r[0], r[0], kSqrtMinusOne);
  }
  square(chk, r[0]);
  mul(chk, chk, den);
  if (differ(chk, num)) {
    return false;
  }
  if (parity(r[0]) == (p[31] >> 7)) {
    sub(r[0], kZero, r[0]);
  }
  mul(r[3], r[0], r[1]);
  return true;
}

// x[0..63] reduced modulo L into r[0..31]
inline void reduce_mod_l(std::array<std::uint8_t, 32>& r, std::array<std::int64_t, 64>& x) noexcept {
  auto j = std::size_t{0};
  for (auto i = std::size_t{63}; i >= 32u; --i) {
    auto c = std::int64_t{0};
    for (j = i - 32u; j < i - 12u; ++j) {
      x[j] += c - 16 * x[i] * kOrder[j - (i - 32u)];
      c = (x[j] + 128) >> 8;
      x[j] -= c << 8;
    }
    x[j] += c;
    x[i] = 0;
  }
  auto c = std::int64_t{0};
  for (j = 0; j < 32u; ++j) {
    x[j] += c - (x[31] >> 4) * kOrder[j];
    c = x[j] >> 8;
    x[j] &= 255;
  }
  for (j = 0; j < 32u; ++j) {
    x[j] -= c * kOrder[j];
  }
  for (auto i = std::size_t{0}; i < 32u; ++i) {
    x[i + 1u] += x[i] >> 8;
    r[i] = static_cast<std::uint8_t>(x[i] & 255);
  }
}

// Whether the 32 little-endian bytes are below the group order.
[[nodiscard]] inline bool below_order(std::span<const std::uint8_t, 32> s) noexcept {
  for (auto i = std::size_t{32}; i-- > 0u;) {
    const auto limit = static_cast<std::uint8_t>(kOrder[i]);
    if (s[i] != limit) {
      return s[i] < limit;
    }
  }
  return false;  // equal to L
}

}  // namespace detail

inline constexpr std::size_t kPublicKeyBytes = 32u;
inline constexpr std::size_t kSignatureBytes = 64u;

// Whether `signature` is a valid Ed25519 signature of `message` under `public_key`.
[[nodiscard]] inline bool verify(std::span<const std::uint8_t, kPublicKeyBytes> public_key,
                                 std::span<const std::uint8_t> message,
                                 std::span<const std::uint8_t, kSignatureBytes> signature) noexcept {
  using namespace detail;
  const auto r_bytes = signature.first<32>();
  const auto s_bytes = signature.last<32>();
  if (!below_order(s_bytes)) {
    return false;
  }
  auto neg_a = Point{};
  if (!unpack_negated(neg_a, public_key)) {
    return false;
  }

  auto hasher = Sha512{};
  hasher.update(r_bytes);
  hasher.update(public_key);
  hasher.update(message);
  const auto digest = hasher.finish();
  auto wide = std::array<std::int64_t, 64>{};
  for (auto i = std::size_t{0}; i < 64u; ++i) {
    wide[i] = digest[i];
  }
  auto k = std::array<std::uint8_t, 32>{};
  reduce_mod_l(k, wide);

  auto p = Point{};
  auto q = Point{};
  scalar_mul(p, neg_a, k);  // p = -k * A
  scalar_base(q, s_bytes);  // q = S * B
  point_add(p, q);          // p = S * B - k * A, which must be R
  auto packed = std::array<std::uint8_t, 32>{};
  pack_point(packed, p);
  auto diff = std::uint8_t{0};
  for (auto i = std::size_t{0}; i < 32u; ++i) {
    diff |= static_cast<std::uint8_t>(packed[i] ^ r_bytes[i]);
  }
  return diff == 0u;
}

}  // namespace rp2040::boot::ed25519

#endif
