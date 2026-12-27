// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/common/base64.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace exchange {

namespace {

constexpr std::string_view ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

} // namespace

std::string base64_encode(const std::string_view bytes) {
    const std::size_t len = bytes.size();
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    // Each byte goes through unsigned char to unsigned int before it is shifted: a
    // plain char may be negative, and a shift of a signed value is what
    // bugprone-signed-bitwise objects to.
    const auto at = [bytes](const std::size_t i) {
        return static_cast<unsigned int>(static_cast<unsigned char>(bytes[i]));
    };
    for (std::size_t i = 0; i < len; i += 3) {
        unsigned int val = at(i) << 16;
        if (i + 1 < len) val |= at(i + 1) << 8;
        if (i + 2 < len) val |= at(i + 2);
        out.push_back(ALPHABET[(val >> 18) & 63U]);
        out.push_back(ALPHABET[(val >> 12) & 63U]);
        out.push_back(i + 1 < len ? ALPHABET[(val >> 6) & 63U] : '=');
        out.push_back(i + 2 < len ? ALPHABET[val & 63U] : '=');
    }
    return out;
}

std::string base64_decode(const std::string_view text) {
    std::string out;
    out.reserve((text.size() / 4) * 3 + 2);
    // val takes every 6-bit group and is never reduced, so it must be unsigned: a
    // signed int would shift out of 31 bits after the fifth character, which is
    // undefined behaviour, and unsigned wraps. Only the low `bits + 8` bits are
    // read below (bits is 0, 2 or 4 when a byte is emitted).
    unsigned int val  = 0;
    int          bits = -8;
    for (const char c : text) {
        if (c == '=') break;
        const auto pos = ALPHABET.find(c);
        if (pos == std::string_view::npos) continue;
        val = (val << 6) + static_cast<unsigned int>(pos);
        bits += 6;
        if (bits >= 0) {
            // bits is signed only because it starts below zero; it is 0, 2 or 4 here.
            out.push_back(static_cast<char>((val >> static_cast<unsigned int>(bits)) & 0xFFU));
            bits -= 8;
        }
    }
    return out;
}

} // namespace exchange
