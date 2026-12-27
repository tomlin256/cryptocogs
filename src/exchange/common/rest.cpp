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

#include <charconv>
#include <chrono>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>
#include <system_error>

namespace exchange::rest {

std::optional<std::string_view> HttpResponse::header(const std::string_view lower_case_name) const {
    const auto found = headers.find(lower_case_name);
    if (found == headers.end())
        return std::nullopt;
    return std::string_view(found->second);
}

std::optional<std::chrono::milliseconds> retry_after(const HttpResponse& response, const std::chrono::milliseconds unit) {
    const std::optional<std::string_view> text = response.header("retry-after");
    if (!text || text->empty())
        return std::nullopt;
    // from_chars takes digits alone for an unsigned type (no sign, no space), and the whole value has to be the number.
    std::uint64_t count = 0;
    const auto    read  = std::from_chars(text->data(), text->data() + text->size(), count);
    if (read.ec != std::errc{} || read.ptr != text->data() + text->size())
        return std::nullopt;
    using Rep = std::chrono::milliseconds::rep;
    if (unit.count() <= 0)
        return std::nullopt;
    const auto most = static_cast<std::uint64_t>(std::numeric_limits<Rep>::max() / unit.count());
    if (count > most)
        return std::nullopt;
    return std::chrono::milliseconds{static_cast<Rep>(count) * unit.count()};
}

} // namespace exchange::rest
