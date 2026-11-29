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
#include "exchange/cryptocom/rest_client.hpp"
#include <spdlog/spdlog.h>
using namespace exchange::cryptocom::rest;
// README: end

void readme_cryptocom_rest() {
    // README: begin
    curl_global_init(CURL_GLOBAL_ALL);                 // once, before the first client
    CryptoComRestClient client;                        // https://api.crypto.com

    CryptoComTickersRequest req;
    req.instrument_name = "BTC_USD";                   // leave it out for every instrument
    auto resp = client.execute(req);                   // RestResponse<CryptoComTickersResult>
    if (resp.ok && resp.result)
        for (const auto& t : resp.result->tickers)
            spdlog::info("{} last={} bid={} ask={}", t.instrument_name, t.last, t.bid, t.ask);
    // README: end
}
