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
#include "exchange/cryptocom/ws.hpp"
#include "exchange/common/ix_ws_connection.hpp"
#include <spdlog/spdlog.h>
#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
using namespace exchange::cryptocom::ws;
// README: end

void readme_cryptocom_ws() {
    // README: begin
    // The Host header has no port: Crypto.com refuses the ":443" that ixwebsocket would send.
    auto conn = std::make_shared<exchange::ws::IxWsConnection>(
        std::string(MARKET_WS_URL), std::map<std::string, std::string>{{"Host", std::string(WS_HOST)}});
    auto client = make_cryptocom_market_client(conn);  // answers the heartbeats
    conn->connect();                                   // the subscribe frame waits for the socket to open

    CryptoComTickerSubscribe req;
    req.channel = ticker_channel("BTC_USD");
    auto [ack, handle] = client->subscribe(std::move(req), [](const CryptoComTickerEvent& e) {
        spdlog::info("{} last={} bid={} ask={}", e.instrument_name, e.last, e.bid, e.ask);
    });
    if (!ack.ok)
        spdlog::error("subscribe failed: {}", ack.error.value_or("unknown"));

    std::this_thread::sleep_for(std::chrono::seconds(12));
    handle.cancel();
    conn->disconnect();
    // README: end
}
