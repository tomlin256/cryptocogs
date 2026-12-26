// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// exchange::kraken::ws::WireNumber: the text of a number as the venue printed it, and the digits that the venue's book
// checksum is made of.

#include "exchange/kraken/ws_api.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <string_view>

namespace {

using exchange::kraken::ws::WireNumber;

// One byte a character and one for the length: a level that holds two of them grows by 64 bytes.
static_assert(sizeof(WireNumber) == 32);
static_assert(WireNumber::kMaxSize == 31);

std::string digits_of(const std::string_view text) {
    std::string out;
    WireNumber(text).append_digits(out);
    return out;
}

TEST(WireNumber, IsEmptyByDefault) {
    const WireNumber n;
    EXPECT_TRUE(n.empty());
    EXPECT_EQ(n.text(), "");
}

TEST(WireNumber, TextIsWhatWasGiven) {
    const WireNumber n("36430436.79559571");
    EXPECT_FALSE(n.empty());
    EXPECT_EQ(n.text(), "36430436.79559571");
    EXPECT_EQ(WireNumber("0.05006000").text(), "0.05006000");
}

TEST(WireNumber, DigitsDropThePointAndTheLeadingZeros) {
    EXPECT_EQ(digits_of("36430436.79559571"), "3643043679559571");
    EXPECT_EQ(digits_of("0.05006000"), "5006000");
    EXPECT_EQ(digits_of("48429.0"), "484290");
    EXPECT_EQ(digits_of("5"), "5");
}

// A zero quantity is a removal and is never a level of a book, so its digits are never part of a checksum.
TEST(WireNumber, AZeroHasNoDigits) {
    EXPECT_EQ(digits_of("0.00000000"), "");
}

TEST(WireNumber, AnEmptyNumberAppendsNothing) {
    std::string out = "12";
    WireNumber().append_digits(out);
    EXPECT_EQ(out, "12");
}

TEST(WireNumber, DigitsAreAppendedToWhatIsThere) {
    std::string out = "12";
    WireNumber("0.340").append_digits(out);
    EXPECT_EQ(out, "12340");
}

TEST(WireNumber, HoldsThirtyOneCharacters) {
    const std::string text = "1234567890123456789012.12345678";
    ASSERT_EQ(text.size(), 31U);
    EXPECT_EQ(WireNumber(text).text(), text);
}

TEST(WireNumber, RefusesThirtyTwoCharactersNamingTheText) {
    const std::string text = "12345678901234567890123.12345678";
    ASSERT_EQ(text.size(), 32U);
    try {
        const WireNumber n(text);
        FAIL() << "a number of 32 characters was accepted: " << n.text();
    } catch (const std::length_error& e) {
        EXPECT_NE(std::string_view(e.what()).find(text), std::string_view::npos) << e.what();
    }
}

} // namespace

