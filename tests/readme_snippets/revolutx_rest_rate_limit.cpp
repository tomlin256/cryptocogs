// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// The C++ block of README.md that names this file, compiled and never run (test_readme_snippets). A fragment: the client
// and the credentials are those of the blocks above it, and so is the using-directive.

#include "exchange/revolutx/auth.hpp"
#include "exchange/revolutx/rest_api.hpp"
#include "exchange/revolutx/rest_client.hpp"

#include <spdlog/spdlog.h>

#include <chrono>

using namespace exchange::revolutx::rest;

std::chrono::milliseconds readme_revolutx_rest_rate_limit(RevolutXRestClient& client, const RevolutXCredentials& creds) {
    // README: begin
    auto resp = client.execute(RevolutXBalancesRequest{}, creds);
    std::chrono::milliseconds wait{0};
    if (resp.http_status == 429) {                                  // refused for the rate limit: 0 means no HTTP response came
        wait = resp.retry_after.value_or(std::chrono::seconds{1});  // the venue's Retry-After, when it sent one
        spdlog::warn("rate limited, next request in {} ms", wait.count());
    }
    // README: end
    return wait;
}
