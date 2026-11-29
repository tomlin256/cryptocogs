// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// The C++ block of README.md that names this file, compiled and never run (test_readme_snippets).

#include "exchange/kraken/rest_client.hpp"

void readme_kraken_rest_timeouts() {
    // README: begin
    using namespace std::chrono_literals;

    exchange::kraken::rest::KrakenRestClient client(
        "https://api.kraken.com", exchange::rest::HttpTimeouts{.connect = 5s, .total = 15s});
    // README: end
}
