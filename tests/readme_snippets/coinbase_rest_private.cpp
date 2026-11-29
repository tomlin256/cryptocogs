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

#include "exchange/coinbase/auth.hpp"
#include "exchange/coinbase/rest_api.hpp"
#include "exchange/coinbase/rest_client.hpp"

using namespace exchange::coinbase::rest;

void readme_coinbase_rest_private(CoinbaseRestClient& client) {
    // README: begin
    auto creds    = CoinbaseCredentials::from_file("default");         // ~/.coinbase/default
    auto accounts = client.execute(CoinbaseAccountsRequest{}, creds);  // RestResponse<CoinbaseAccountsResult>
    // README: end
}
