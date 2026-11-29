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
#include "exchange/kraken/ws_client.hpp"
#include "exchange/common/ix_ws_connection.hpp"
#include <spdlog/spdlog.h>
#include <utility>
// README: end

void readme_kraken_ws_client() {
    // README: begin
    // Connect
    auto client = exchange::ws::make_exchange_ws_client(std::string(exchange::kraken::ws::PUBLIC_WS_URL), exchange::kraken::ws::kraken_frame_descriptor);

    // Ping (single request → single response)
    auto pong = client->execute(exchange::kraken::ws::PingRequest{});  // WsResponse<PongMessage>

    // Subscribe (request → ack + continuous push)
    exchange::kraken::ws::BookSubscribeRequest sub;
    sub.symbols = {"BTC/USD"};
    sub.depth   = 10;

    auto [ack, handle] = client->subscribe(
        std::move(sub),
        [](const exchange::kraken::ws::BookMessage& msg) {
            // called for every book update
            spdlog::info("{} bids={} asks={}", msg.data[0].symbol, msg.data[0].bids.size(), msg.data[0].asks.size());
        }
    );

    handle.cancel();  // stop receiving updates
    // README: end
}
