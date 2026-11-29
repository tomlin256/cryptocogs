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

#include <spdlog/spdlog.h>

void readme_kraken_rest_add_order(exchange::kraken::rest::KrakenRestClient& client,
                                  const exchange::kraken::rest::KrakenCredentials& creds) {
    // README: begin
    exchange::kraken::rest::AddOrderRequest req;
    req.pair            = "XBTUSD";
    req.order.ordertype = exchange::kraken::OrderType::Limit;
    req.order.type      = exchange::kraken::Side::Buy;
    req.order.volume    = exchange::TickPrice::from(0.001, 8);                // exact decimals: 8 places
    req.order.price     = exchange::kraken::rest::RestPrice::absolute(
        exchange::TickPrice::from(26500.0, 1));                            // and 1

    auto resp = client.execute(req, creds);  // RestResponse<AddOrderResult>
    if (resp.ok && resp.result)
        spdlog::info("txid: {}", resp.result->txids[0]);
    // README: end
}
