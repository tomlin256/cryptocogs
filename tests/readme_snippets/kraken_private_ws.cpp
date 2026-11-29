// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// The C++ block of README.md that names this file, compiled and never run (test_readme_snippets). A fragment: the REST
// client and credentials, the socket and the message that came in are the parameters.

#include "exchange/kraken/rest_api.hpp"
#include "exchange/kraken/rest_client.hpp"
#include "exchange/kraken/ws_api.hpp"

#include <ixwebsocket/IXWebSocket.h>
#include <nlohmann/json.hpp>

#include <string>

void readme_kraken_private_ws(exchange::kraken::rest::KrakenRestClient& client,
                              const exchange::kraken::rest::KrakenCredentials& creds, ix::WebSocket& webSocket,
                              const nlohmann::json& j) {
    // README: begin
    // 1. Get token via REST
    auto resp = client.execute(exchange::kraken::rest::GetWebSocketsTokenRequest{}, creds);
    if (!resp.ok || !resp.result)
        return;  // resp.errors says why
    const std::string token = resp.result->token;

    // 2. Subscribe to private channel
    exchange::kraken::ws::SubscribeRequest req;
    req.channel = exchange::kraken::ws::SubscribeChannel::Balances;
    req.token   = token;
    webSocket.send(req.to_json().dump());

    // 3. Dispatch inbound messages
    switch (exchange::kraken::ws::identify_message(j)) {
        case exchange::kraken::ws::MessageKind::Balances: {
            auto m = exchange::kraken::ws::BalancesMessage::from_json(j);
            // m.data contains balance updates per asset
            break;
        }
        default: break;
    }
    // README: end
}
