#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "rp2040/boot/Ed25519.hpp"
#include "rp2040/boot/Sha256.hpp"
#include "rp2040/boot/Sha512.hpp"

namespace {

using namespace rp2040::boot;

template <std::size_t N>
auto hex(const std::array<std::uint8_t, N>& bytes) {
  static constexpr auto digits = std::string_view{"0123456789abcdef"};
  auto out = std::string{};
  for (const auto byte : bytes) {
    out += digits[byte >> 4u];
    out += digits[byte & 15u];
  }
  return out;
}

auto from_hex(std::string_view text) {
  auto out = std::vector<std::uint8_t>{};
  for (auto i = std::size_t{0}; i + 1u < text.size(); i += 2u) {
    out.push_back(static_cast<std::uint8_t>(std::stoi(std::string{text.substr(i, 2u)}, nullptr, 16)));
  }
  return out;
}

auto bytes_of(std::string_view text) { return std::vector<std::uint8_t>(text.begin(), text.end()); }

TEST(Sha256, KnownVectors) {
  EXPECT_EQ(hex(Sha256::hash({})), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  EXPECT_EQ(hex(Sha256::hash(bytes_of("abc"))), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  EXPECT_EQ(hex(Sha256::hash(bytes_of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"))),
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST(Sha256, StreamingInAnyChunkingMatchesOneShot) {
  auto data = std::vector<std::uint8_t>(1000u);
  for (auto i = std::size_t{0}; i < data.size(); ++i) {
    data[i] = static_cast<std::uint8_t>(i * 7u + 3u);
  }
  const auto whole = Sha256::hash(data);
  for (const auto chunk : {1u, 3u, 55u, 56u, 63u, 64u, 65u, 256u}) {
    auto h = Sha256{};
    for (auto at = std::size_t{0}; at < data.size(); at += chunk) {
      h.update({data.data() + at, std::min<std::size_t>(chunk, data.size() - at)});
    }
    EXPECT_EQ(h.finish(), whole) << chunk;
  }
}

TEST(Sha512, KnownVectors) {
  EXPECT_EQ(hex(Sha512::hash({})),
            "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce47d0d13c5d85f2b0ff8318d2877eec2f63b931bd4"
            "7417a81a538327af927da3e");
  EXPECT_EQ(
      hex(Sha512::hash(bytes_of("abc"))),
      "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643c"
      "e80e2a9ac94fa54ca49f");
}

struct SigVector {
  std::array<std::uint8_t, 32> key;
  std::array<std::uint8_t, 32> message;
  std::array<std::uint8_t, 64> signature;
};

#include "TestSigningVectors.inc"

TEST(Ed25519, Rfc8032Vectors) {
  // Test 1 (empty message) and test 2 (one byte) of RFC 8032 section 7.1.
  const auto key1 = from_hex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
  const auto sig1 = from_hex(
      "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24"
      "6"
      "55141438e7a100b");
  EXPECT_TRUE(ed25519::verify(std::span<const std::uint8_t, 32>{key1}, {}, std::span<const std::uint8_t, 64>{sig1}));

  const auto key2 = from_hex("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c");
  const auto sig2 = from_hex(
      "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aee"
      "b00d291612bb0c00");
  const auto msg2 = std::vector<std::uint8_t>{0x72u};
  EXPECT_TRUE(ed25519::verify(std::span<const std::uint8_t, 32>{key2}, msg2, std::span<const std::uint8_t, 64>{sig2}));
  EXPECT_FALSE(ed25519::verify(std::span<const std::uint8_t, 32>{key2}, {}, std::span<const std::uint8_t, 64>{sig2}));
}

TEST(Ed25519, SignaturesFromTheScriptsVerifyAndNothingElseDoes) {
  for (const auto& v : kVectors) {
    EXPECT_TRUE(ed25519::verify(v.key, v.message, v.signature));

    for (const auto bit : {0u, 7u, 255u, 256u, 300u, 511u}) {  // R, S and the high bits
      auto bad = v.signature;
      bad[bit / 8u] ^= static_cast<std::uint8_t>(1u << (bit % 8u));
      EXPECT_FALSE(ed25519::verify(v.key, v.message, bad)) << bit;
    }
    auto msg = v.message;
    msg[5] ^= 0x10u;
    EXPECT_FALSE(ed25519::verify(v.key, msg, v.signature));
    auto key = v.key;
    key[9] ^= 0x01u;
    EXPECT_FALSE(ed25519::verify(key, v.message, v.signature));
  }
}

TEST(Ed25519, ARangeOfWrongInputsIsRefusedWithoutIncident) {
  const auto& v = kVectors[0];
  // S not below the group order (S + L), the malleable twin of a valid signature.
  auto malleable = v.signature;
  constexpr auto kL = std::array<std::uint8_t, 32>{0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7,
                                                   0xa2, 0xde, 0xf9, 0xde, 0x14, 0,    0,    0,    0,    0,    0,
                                                   0,    0,    0,    0,    0,    0,    0,    0,    0,    0x10};
  auto carry = 0u;
  for (auto i = std::size_t{0}; i < 32u; ++i) {
    const auto sum = malleable[32u + i] + kL[i] + carry;
    malleable[32u + i] = static_cast<std::uint8_t>(sum);
    carry = sum >> 8u;
  }
  EXPECT_FALSE(ed25519::verify(v.key, v.message, malleable));
  // All zero, all 0xFF and a key that is not a curve point.
  EXPECT_FALSE(ed25519::verify(std::array<std::uint8_t, 32>{}, v.message, std::array<std::uint8_t, 64>{}));
  auto ones_key = std::array<std::uint8_t, 32>{};
  ones_key.fill(0xffu);
  auto ones_sig = std::array<std::uint8_t, 64>{};
  ones_sig.fill(0xffu);
  EXPECT_FALSE(ed25519::verify(ones_key, v.message, ones_sig));
}

}  // namespace
