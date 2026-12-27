// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/revolutx/rest_client.hpp"

#include <memory>
#include <string>
#include <utility>

namespace exchange::revolutx::rest {

RevolutXRestClient::RevolutXRestClient(std::string base_url, const HttpTimeouts timeouts)
    : transport_(std::make_shared<CurlHttpClient>(std::move(base_url), timeouts))
    , perform_([t = transport_](const HttpRequest& h) { return t->perform(h); })
{}

RevolutXRestClient::RevolutXRestClient(Performer performer)
    : perform_(std::move(performer))
{}

RevolutXRestClient make_revolutx_test_client(RevolutXRestClient::Performer fn) {
    return RevolutXRestClient(std::move(fn));
}

} // namespace exchange::revolutx::rest
