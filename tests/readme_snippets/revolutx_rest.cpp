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
#include "exchange/revolutx/rest_client.hpp"
#include <spdlog/spdlog.h>
using namespace exchange::revolutx::rest;
// README: end

void readme_revolutx_rest() {
    // README: begin
    curl_global_init(CURL_GLOBAL_ALL);                 // once, before the first client
    RevolutXRestClient client;                         // https://revx.revolut.com

    RevolutXPublicOrderBookRequest req;
    req.symbol = "BTC-USD";                            // a request says BTC-USD; a response says BTC/USD
    req.limit  = 10;
    auto resp = client.execute(req);                   // RestResponse<RevolutXPublicOrderBook>
    if (!resp.ok)
        spdlog::error("{}", resp.first_error());       // the venue's message first: "No such pair: BTC-BTC"
    else if (resp.result && !resp.result->bids.empty())
        spdlog::info("best bid {} x {}", resp.result->bids[0].price, resp.result->bids[0].quantity);
    // README: end
}
