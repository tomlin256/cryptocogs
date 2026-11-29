// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// The C++ block of README.md that names this file, compiled and never run (test_readme_snippets). A fragment: resp is the
// response of the block above it.

#include "exchange/kraken/rest_api.hpp"

#include <spdlog/spdlog.h>

void readme_kraken_rest_errors(
    const exchange::kraken::RestResponse<exchange::kraken::rest::AccountBalanceResult>& resp) {
    // README: begin
    if (resp.ok && resp.result) {
        // safe to use resp.result->...
    } else {
        for (const auto& e : resp.errors)
            spdlog::error("{}", e);
    }
    // README: end
}
