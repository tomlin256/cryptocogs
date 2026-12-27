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
#include "exchange/revolutx/ws.hpp"
#include "exchange/common/ix_ws_connection.hpp"
#include <spdlog/spdlog.h>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <utility>
using namespace exchange::revolutx::ws;
// README: end

void readme_revolutx_ws() {
    // README: begin
    auto creds = RevolutXCredentials::from_file("default");  // the venue signs every connection, market data too
    auto conn  = std::make_shared<exchange::ws::IxWsConnection>(std::string(WS_URL));
    conn->set_header_provider([creds] { return revolutx_ws_headers(creds); });  // signed afresh for each handshake
    conn->set_ping_interval(WS_PING_INTERVAL);               // the venue closes a connection silent for 20 s
    auto client = make_revolutx_ws_client(conn, [](const RevolutXWsError& e) {  // every error frame of the venue
        spdlog::error("venue error {}: {}", e.code, e.message);
    });
    conn->connect();                                         // the subscribe frame waits for the socket to open

    RevolutXOrderBookSubscribe req;
    req.symbol = "BTC-USD";
    req.limit  = 10;                                         // levels a side, 1 to 50
    auto [ack, handle] = client->subscribe(std::move(req), [](const RevolutXOrderBookEvent& e) {
        if (e.kind == RevolutXWsEventKind::Resync)
            return;                                          // apply no delta until the next snapshot
        spdlog::info("{} {} seq={} bids={} asks={}", e.symbol, to_string(e.kind), e.seq.value_or(0), e.bids.size(),
                     e.asks.size());
    });
    if (!ack.ok)
        spdlog::error("subscribe failed: {}", ack.error.value_or("unknown"));

    std::this_thread::sleep_for(std::chrono::seconds(12));
    handle.cancel();
    conn->disconnect();
    // README: end
}
