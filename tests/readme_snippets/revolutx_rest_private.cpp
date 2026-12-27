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

#include "exchange/revolutx/auth.hpp"
#include "exchange/revolutx/rest_api.hpp"
#include "exchange/revolutx/rest_client.hpp"

using namespace exchange::revolutx::rest;

void readme_revolutx_rest_private(RevolutXRestClient& client) {
    // README: begin
    auto creds    = RevolutXCredentials::from_file("default");        // ~/.revolutx/default
    auto balances = client.execute(RevolutXBalancesRequest{}, creds); // RestResponse<RevolutXBalances>
    // README: end
}
