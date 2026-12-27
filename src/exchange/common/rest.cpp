// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// Non-template definitions for the rest.hpp types. Built into exchange_http, the library that every REST client links.

#include "exchange/common/rest.hpp"

#include <optional>
#include <string_view>

namespace exchange::rest {

std::optional<std::string_view> HttpResponse::header(const std::string_view lower_case_name) const {
    const auto found = headers.find(lower_case_name);
    if (found == headers.end())
        return std::nullopt;
    return std::string_view(found->second);
}

} // namespace exchange::rest
