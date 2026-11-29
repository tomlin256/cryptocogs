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
#include "exchange/binance/ws_streams.hpp"
#include "exchange/common/ix_ws_connection.hpp"
#include <spdlog/spdlog.h>
#include <chrono>
#include <thread>
using namespace exchange::binance::ws;
// README: end

void readme_binance_ws_streams() {
    // README: begin
    auto client = exchange::ws::make_exchange_ws_client(
        std::string(STREAM_URL), binance_stream_frame_descriptor);

    BinanceAggTradeSubscribe req;
    req.stream = agg_trade_stream("BTCUSDT");
    auto [ack, handle] = client->subscribe(req, [](const BinanceAggTradeEvent& e) {
        spdlog::info("{} {} x {}", e.symbol, e.price, e.qty);  // e.agg_trade_id, e.is_buyer_maker, …
    });

    std::this_thread::sleep_for(std::chrono::seconds(10));
    handle.cancel();
    // README: end
}
