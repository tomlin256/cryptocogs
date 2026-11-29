// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// The C++ block of README.md that names this file, compiled and never run (test_readme_snippets).

#include "exchange/kraken/auth.hpp"

void readme_kraken_credentials() {
    // README: begin
    // From ~/.kraken/default, a TOML file: api_key = "..." and api_secret = "..." (base64)
    auto creds = exchange::kraken::rest::KrakenCredentials::from_file("default");

    // Inline
    const exchange::kraken::rest::KrakenCredentials inline_creds{ .api_key = "...", .api_secret = "..." };
    // README: end
}
