// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Verifies exchange::base64_encode and exchange::base64_decode (exchange/common/base64.hpp).
//
// A venue's signature is base64 of a MAC or of an Ed25519 signature, and Kraken's and Coinbase's key is base64_decode of the
// secret, so a wrong shift in either function changes every signature. The vectors are RFC 4648 section 10, then bytes with the
// high bit set (0x80 and up), which are the bytes the shifts must treat as unsigned. Each high-bit text was checked with the
// system `base64` and with `openssl base64`, so none leans on this library's own encoder.

#include "exchange/common/base64.hpp"

#include <gtest/gtest.h>

#include <initializer_list>
#include <string>

using exchange::base64_decode;
using exchange::base64_encode;

namespace {

// The bytes of `v` as a string, so a vector can hold 0x00 and 0xFF.
std::string raw_bytes(std::initializer_list<unsigned char> v) {
    std::string s;
    for (const unsigned char b : v)
        s.push_back(static_cast<char>(b));
    return s;
}

} // namespace

TEST(Base64Encode, Rfc4648Vectors) {
    EXPECT_EQ(base64_encode(""),       "");
    EXPECT_EQ(base64_encode("f"),      "Zg==");
    EXPECT_EQ(base64_encode("fo"),     "Zm8=");
    EXPECT_EQ(base64_encode("foo"),    "Zm9v");
    EXPECT_EQ(base64_encode("foob"),   "Zm9vYg==");
    EXPECT_EQ(base64_encode("fooba"),  "Zm9vYmE=");
    EXPECT_EQ(base64_encode("foobar"), "Zm9vYmFy");
}

TEST(Base64Decode, Rfc4648Vectors) {
    EXPECT_EQ(base64_decode(""),         "");
    EXPECT_EQ(base64_decode("Zg=="),     "f");
    EXPECT_EQ(base64_decode("Zm8="),     "fo");
    EXPECT_EQ(base64_decode("Zm9v"),     "foo");
    EXPECT_EQ(base64_decode("Zm9vYg=="), "foob");
    EXPECT_EQ(base64_decode("Zm9vYmE="), "fooba");
    EXPECT_EQ(base64_decode("Zm9vYmFy"), "foobar");
}

TEST(Base64Encode, KnownVectors) {
    EXPECT_EQ(base64_encode("Man"), "TWFu");
    EXPECT_EQ(base64_encode("Ma"),  "TWE=");
    EXPECT_EQ(base64_encode("M"),   "TQ==");
}

TEST(Base64Encode, HighBitBytes) {
    EXPECT_EQ(base64_encode(raw_bytes({0xFF})),                   "/w==");
    EXPECT_EQ(base64_encode(raw_bytes({0xFF, 0xFE})),             "//4=");
    EXPECT_EQ(base64_encode(raw_bytes({0xFF, 0xFF, 0xFF})),       "////");
    EXPECT_EQ(base64_encode(raw_bytes({0x80})),                   "gA==");
    EXPECT_EQ(base64_encode(raw_bytes({0x80, 0x80, 0x80})),       "gICA");
    EXPECT_EQ(base64_encode(raw_bytes({0x80, 0x00, 0x00})),       "gAAA");
    EXPECT_EQ(base64_encode(raw_bytes({0x00, 0xFF, 0x80})),       "AP+A");
    EXPECT_EQ(base64_encode(raw_bytes({0xFF, 0x00, 0xFF, 0x80})), "/wD/gA==");
    EXPECT_EQ(base64_encode(raw_bytes({0xFB, 0xFF, 0xFE})),       "+//+");
}

TEST(Base64Decode, HighBitBytes) {
    EXPECT_EQ(base64_decode("/w=="),     raw_bytes({0xFF}));
    EXPECT_EQ(base64_decode("//4="),     raw_bytes({0xFF, 0xFE}));
    EXPECT_EQ(base64_decode("////"),     raw_bytes({0xFF, 0xFF, 0xFF}));
    EXPECT_EQ(base64_decode("gA=="),     raw_bytes({0x80}));
    EXPECT_EQ(base64_decode("gICA"),     raw_bytes({0x80, 0x80, 0x80}));
    EXPECT_EQ(base64_decode("gAAA"),     raw_bytes({0x80, 0x00, 0x00}));
    EXPECT_EQ(base64_decode("AP+A"),     raw_bytes({0x00, 0xFF, 0x80}));
    EXPECT_EQ(base64_decode("/wD/gA=="), raw_bytes({0xFF, 0x00, 0xFF, 0x80}));
    EXPECT_EQ(base64_decode("+//+"),     raw_bytes({0xFB, 0xFF, 0xFE}));
}

TEST(Base64Decode, KnownVectorAndRoundTrip) {
    EXPECT_EQ(base64_decode("TWFu"), "Man");

    const std::string original = "the quick brown fox \x01\x02\xff";
    EXPECT_EQ(base64_decode(base64_encode(original)), original);
}

// A 64-byte, 88-character input (the shape of a real API secret) decodes to exactly the bytes it was encoded from. The vector is
// Python's base64.b64encode over bytes((i * 7 + 3) % 256 for i in range(64)), so it does not lean on this library's own encoder.
//
// Any input over five characters carries the decoder's accumulator past 31 bits. This pins the bytes, which is all an assertion
// can see: with a signed accumulator the shift is undefined behaviour that every compiler in use wraps, and only a UBSan build of
// this test reports it.
TEST(Base64Decode, LongInputDecodesToExactBytes) {
    std::string expected;
    for (int i = 0; i < 64; ++i)
        expected.push_back(static_cast<char>((i * 7 + 3) % 256));

    EXPECT_EQ(base64_decode("AwoRGB8mLTQ7QklQV15lbHN6gYiPlp2kq7K5wMfO1dzj6vH4/wYNFBsiKTA3PkVM"
                            "U1phaG92fYSLkpmgp661vA=="),
              expected);
    EXPECT_EQ(base64_encode(expected), "AwoRGB8mLTQ7QklQV15lbHN6gYiPlp2kq7K5wMfO1dzj6vH4/wYNFBsiKTA3PkVM"
                                       "U1phaG92fYSLkpmgp661vA==");
}

TEST(Base64Decode, ACharacterOutsideTheAlphabetIsSkipped) {
    EXPECT_EQ(base64_decode("Zm9v\nYmFy"), "foobar");
    EXPECT_EQ(base64_decode(" Zm9v YmFy\r\n"), "foobar");
}

TEST(Base64Decode, DecodingEndsAtTheFirstPadding) {
    EXPECT_EQ(base64_decode("Zg==Zm9v"), "f");
}

TEST(Base64Decode, LeftoverBitsThatMakeNoByteAreDropped) {
    EXPECT_EQ(base64_decode("Zm9vY"), "foo");  // one character past a group of four carries 6 bits
}
