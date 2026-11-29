// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// The C++ block of README.md that names this file, compiled and never run (test_readme_snippets). A fragment: the client
// is the one of the block above it, and so is its using-directive.

#include "exchange/binance/auth.hpp"
#include "exchange/binance/rest_api.hpp"
#include "exchange/binance/rest_client.hpp"

using namespace exchange::binance::rest;

void readme_binance_rest_private(BinanceRestClient& client) {
    // README: begin
    const BinanceAuth auth(BinanceCredentials::from_file("default"));  // ~/.binance/default
    auto account = client.execute(BinanceAccountRequest{}, auth);      // RestResponse<BinanceAccount>
    // README: end
}
