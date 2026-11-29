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

void readme_kraken_public_rest() {
    // README: begin
    curl_global_init(CURL_GLOBAL_ALL);
    exchange::kraken::rest::KrakenRestClient client;

    exchange::kraken::rest::GetRecentTradesRequest req;
    req.pair = "XXBTZEUR";

    auto resp = client.execute(req);  // RestResponse<RecentTradesResult>
    if (resp.ok && resp.result) {
        for (const auto& t : resp.result->trades)
            spdlog::info("price={} volume={} side={}", t.price, t.volume,
                         t.side == exchange::kraken::Side::Buy ? "buy" : "sell");
    }
    // README: end
}
