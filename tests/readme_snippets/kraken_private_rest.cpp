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
#include "exchange/kraken/rest_client.hpp"
#include "exchange/kraken/rest_api.hpp"
#include <spdlog/spdlog.h>
// README: end

void readme_kraken_private_rest() {
    // README: begin
    exchange::kraken::rest::KrakenRestClient client;
    auto creds = exchange::kraken::rest::KrakenCredentials::from_file("default");

    auto resp = client.execute(exchange::kraken::rest::GetWebSocketsTokenRequest{}, creds);
    if (resp.ok && resp.result)
        spdlog::info("token={} expires={}", resp.result->token, resp.result->expires);
    // README: end
}
