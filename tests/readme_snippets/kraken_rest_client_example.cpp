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

void readme_kraken_rest_client_example() {
    // README: begin
    curl_global_init(CURL_GLOBAL_ALL);
    exchange::kraken::rest::KrakenRestClient client;

    // Server time
    auto time_resp = client.execute(exchange::kraken::rest::GetServerTimeRequest{});
    // time_resp is RestResponse<ServerTime>
    if (time_resp.ok && time_resp.result)
        spdlog::info("unixtime={} rfc1123={}", time_resp.result->unixtime,
                     time_resp.result->rfc1123);

    // OHLC candles
    exchange::kraken::rest::GetOHLCRequest ohlc_req;
    ohlc_req.pair     = "XXBTZUSD";
    ohlc_req.interval = 60;  // 1-hour candles

    auto ohlc_resp = client.execute(ohlc_req);  // RestResponse<OHLCResult>
    if (ohlc_resp.ok && ohlc_resp.result)
        for (const auto& c : ohlc_resp.result->candles)
            spdlog::info("ts={} O={:.4f} H={:.4f} L={:.4f} C={:.4f}",
                         c.time, c.open, c.high, c.low, c.close);

    // Order book
    exchange::kraken::rest::GetOrderBookRequest depth_req;
    depth_req.pair  = "XXBTZUSD";
    depth_req.count = 10;

    auto depth_resp = client.execute(depth_req);  // RestResponse<OrderBookResult>
    if (depth_resp.ok && depth_resp.result) {
        for (const auto& ask : depth_resp.result->asks)
            spdlog::info("ask price={:.4f} vol={:.6f}", ask.price, ask.volume);
    }
    // README: end
}
