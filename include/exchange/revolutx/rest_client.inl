// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// exchange/revolutx/rest_client.inl — the templates of RevolutXRestClient.
// Included at the bottom of rest_client.hpp; do not include directly.

#pragma once

#include <exception>
#include <string>

namespace exchange::revolutx::rest {

template<typename Req, typename Enable>
exchange::rest::RestResponse<typename Req::response_type>
RevolutXRestClient::execute(const Req& req) {
    using Resp = typename Req::response_type;
    try {
        const HttpResponse r = perform_(req.build());
        return parse_revolutx_response<Resp>(r.status, r.body);
    } catch (const std::exception& e) {
        exchange::rest::RestResponse<Resp> err;
        err.errors.push_back(std::string("request failed: ") + e.what());
        return err;
    }
}

template<typename Req, typename Enable>
exchange::rest::RestResponse<typename Req::response_type>
RevolutXRestClient::execute(const Req& req, const RevolutXCredentials& creds) {
    using Resp = typename Req::response_type;
    try {
        HttpRequest http = req.build();
        RevolutXAuth(creds).sign(http);
        const HttpResponse r = perform_(http);
        return parse_revolutx_response<Resp>(r.status, r.body);
    } catch (const std::exception& e) {
        exchange::rest::RestResponse<Resp> err;
        err.errors.push_back(std::string("request failed: ") + e.what());
        return err;
    }
}

} // namespace exchange::revolutx::rest
