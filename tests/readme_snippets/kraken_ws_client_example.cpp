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
#include "exchange/common/ix_ws_connection.hpp"  // real ixwebsocket transport
#include <spdlog/spdlog.h>
#include <chrono>
#include <thread>
#include <utility>
// README: end

void readme_kraken_ws_client_example() {
    // README: begin
    auto client = exchange::ws::make_exchange_ws_client(std::string(exchange::kraken::ws::PUBLIC_WS_URL), exchange::kraken::ws::kraken_frame_descriptor);

    exchange::kraken::ws::TickerSubscribeRequest req;
    req.symbols = {"BTC/USD"};

    auto [ack, handle] = client->subscribe(
        std::move(req),
        [](const exchange::kraken::ws::TickerMessage& msg) {
            spdlog::info("{} last={}", msg.data[0].symbol, msg.data[0].last);
        }
    );

    if (!ack.ok)
        spdlog::error("subscribe failed: {}", ack.error.value_or("unknown"));

    std::this_thread::sleep_for(std::chrono::seconds(10));
    handle.cancel();  // unsubscribe; safe to call from any thread
    // README: end
}
