// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// The C++ block of README.md that names this file, compiled and never run (test_readme_snippets).

// README: begin
#include "exchange/binance/rest_client.hpp"
#include "exchange/binance/rest_api.hpp"
using namespace exchange::binance::rest;
// README: end

void readme_binance_rest() {
    // README: begin
    curl_global_init(CURL_GLOBAL_ALL);
    BinanceRestClient client;                          // https://api.binance.com
    auto resp = client.execute(BinanceServerTimeRequest{});
    if (resp.ok) { /* resp.result->server_time */ }
    // README: end
}
