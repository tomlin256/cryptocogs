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

#include "exchange/cryptocom/auth.hpp"
#include "exchange/cryptocom/rest_api.hpp"
#include "exchange/cryptocom/rest_client.hpp"

using namespace exchange::cryptocom::rest;

void readme_cryptocom_rest_private(CryptoComRestClient& client) {
    // README: begin
    auto creds   = CryptoComCredentials::from_file("default");          // ~/.cryptocom/default
    auto balance = client.execute(CryptoComUserBalanceRequest{}, creds); // RestResponse<CryptoComUserBalanceResult>
    // README: end
}
