// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// exchange/revolutx/types.inl — the template of types.hpp. Included at the
// bottom of types.hpp; do not include directly.

#pragma once

#include <exception>
#include <string>

namespace exchange::revolutx {

template<typename T>
exchange::rest::RestResponse<T> parse_revolutx_response(const int http_status, const std::string_view body) {
    exchange::rest::RestResponse<T> resp;
    resp.http_status = http_status;
    if (http_status >= 200 && http_status < 300) {
        resp.result = body.empty() ? T{} : T::from_json(json::parse(body));
        resp.ok     = true;
    } else {
        resp.errors = detail::revolutx_error_texts(http_status, body);
    }
    return resp;
}

template<typename T>
exchange::rest::RestResponse<T> parse_revolutx_response(const exchange::rest::HttpResponse& response) {
    exchange::rest::RestResponse<T> resp;
    try {
        resp = parse_revolutx_response<T>(response.status, response.body);
    } catch (const std::exception& e) {
        resp             = {};
        resp.http_status = response.status;
        resp.errors.push_back(std::string("request failed: ") + e.what());
    }
    resp.retry_after = revolutx_retry_after(response);
    return resp;
}

} // namespace exchange::revolutx
