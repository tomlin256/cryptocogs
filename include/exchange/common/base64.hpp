// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/common/base64.hpp
// Standard base64 (RFC 4648 section 4: the alphabet with '+' and '/', padded
// with '='), for the adapters whose venue signs or keys in it. Bytes are held in
// a std::string, as the adapters hold a secret and a signature. Bodies are in
// src/exchange/common/base64.cpp (the exchange_common library).
//
// Namespace: exchange

#include "exchange/common/cxx_standard.hpp"

#include <string>
#include <string_view>

namespace exchange {

// The base64 text of `bytes`, padded to a multiple of four characters.
std::string base64_encode(std::string_view bytes);

// The bytes that `text` encodes. Decoding ends at the first '=' or at the end of
// the text. A character outside the alphabet (a line break in a pasted secret,
// a space) is skipped, not refused, and so are leftover bits that do not make a
// whole byte: the function never throws, and text that is not base64 at all
// decodes to whatever bytes its alphabet characters spell.
std::string base64_decode(std::string_view text);

} // namespace exchange
