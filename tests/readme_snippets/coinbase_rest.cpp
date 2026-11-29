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
#include "exchange/coinbase/rest_client.hpp"
#include <spdlog/spdlog.h>
using namespace exchange::coinbase::rest;
// README: end

void readme_coinbase_rest() {
    // README: begin
    curl_global_init(CURL_GLOBAL_ALL);                 // once, before the first client
    CoinbaseRestClient client;                         // https://api.exchange.coinbase.com

    CoinbaseTickerRequest req;
    req.product_id = "BTC-USD";
    auto resp = client.execute(req);                   // RestResponse<CoinbaseTicker>
    if (resp.ok && resp.result)
        spdlog::info("price={} bid={} ask={}", resp.result->price, resp.result->bid, resp.result->ask);
    // README: end
}
