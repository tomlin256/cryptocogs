// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// The C++ block of README.md that names this file, compiled and never run (test_readme_snippets). A fragment: the client
// and the credentials are the ones of the blocks above it.

#include "exchange/kraken/rest_api.hpp"
#include "exchange/kraken/rest_client.hpp"

void readme_kraken_rest_private(exchange::kraken::rest::KrakenRestClient& client,
                                const exchange::kraken::rest::KrakenCredentials& creds) {
    // README: begin
    auto resp = client.execute(exchange::kraken::rest::GetAccountBalanceRequest{}, creds);
    // resp is RestResponse<AccountBalanceResult>
    // README: end
}
