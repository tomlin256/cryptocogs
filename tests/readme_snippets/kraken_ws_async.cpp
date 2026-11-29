// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// The C++ block of README.md that names this file, compiled and never run (test_readme_snippets). A fragment: the client,
// the subscribe request and its callback are the ones of the block above it.

#include "exchange/kraken/ws_api.hpp"
#include "exchange/kraken/ws_client.hpp"

#include <functional>
#include <memory>

void readme_kraken_ws_async(const std::shared_ptr<exchange::kraken::ws::KrakenWsClient>& client,
                            const exchange::kraken::ws::BookSubscribeRequest& sub,
                            const std::function<void(exchange::kraken::ws::BookMessage)>& callback) {
    // README: begin
    // Returns at once, with a std::future of the response
    auto fut  = client->execute_async(exchange::kraken::ws::PingRequest{});
    auto pong = fut.get();  // WsResponse<PongMessage>, once it has come

    auto sub_fut = client->subscribe_async(sub, callback);  // a std::future of the (ack, handle) pair
    auto [ack, handle] = sub_fut.get();
    // README: end
}
