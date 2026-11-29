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
#include "exchange/coinbase/ws_streams.hpp"
#include "exchange/common/ix_ws_connection.hpp"
#include <spdlog/spdlog.h>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
using namespace exchange::coinbase::ws;
// README: end

void readme_coinbase_ws() {
    // README: begin
    auto client = make_coinbase_stream_client(
        std::make_shared<exchange::ws::IxWsConnection>(std::string(STREAM_URL)));
    client->set_on_error([](const CoinbaseErrorEvent& e) { spdlog::error("{}", e.message); });

    auto handle = client->subscribe_ticker({"BTC-USD"}, [](const CoinbaseTickerEvent& e) {
        spdlog::info("{} price={} bid={} ask={}", e.product_id, e.price, e.best_bid, e.best_ask);
    });
    client->connect();  // the subscribe frame waits for the socket to open

    std::this_thread::sleep_for(std::chrono::seconds(10));
    handle.cancel();
    client->disconnect();
    // README: end
}
