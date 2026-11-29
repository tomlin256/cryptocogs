// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// The C++ block of README.md that names this file, compiled and never run (test_readme_snippets). The two parameters are
// what the block's two callbacks have: the socket that opened, and the message that came in.

// README: begin
#include "exchange/kraken/ws_api.hpp"
#include <ixwebsocket/IXWebSocket.h>
#include <spdlog/spdlog.h>
// README: end

void readme_kraken_public_ws(ix::WebSocket& webSocket, const ix::WebSocketMessagePtr& msg) {
    // README: begin
    // On WebSocket open:
    exchange::kraken::ws::SubscribeRequest req;
    req.channel = exchange::kraken::ws::SubscribeChannel::Ticker;
    req.symbols = {"BTC/USD"};
    webSocket.send(req.to_json().dump());

    // On each inbound message:
    auto j = nlohmann::json::parse(msg->str);
    switch (exchange::kraken::ws::identify_message(j)) {
        case exchange::kraken::ws::MessageKind::Ticker: {
            auto m = exchange::kraken::ws::TickerMessage::from_json(j);
            spdlog::info("{} last={}", m.data[0].symbol, m.data[0].last);
            break;
        }
        default: break;
    }
    // README: end
}
