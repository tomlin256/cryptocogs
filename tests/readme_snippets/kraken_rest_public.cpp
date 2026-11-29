// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// The C++ block of README.md that names this file, compiled and never run (test_readme_snippets).

#include "exchange/kraken/rest_api.hpp"
#include "exchange/kraken/rest_client.hpp"

#include <curl/curl.h>

void readme_kraken_rest_public() {
    // README: begin
    curl_global_init(CURL_GLOBAL_ALL);  // once, before the first client
    {
        exchange::kraken::rest::KrakenRestClient client;

        exchange::kraken::rest::GetTickerRequest req;
        req.pairs = {"XXBTZUSD"};

        auto resp = client.execute(req);   // RestResponse<TickerResult>
        if (resp.ok && resp.result) {
            // use resp.result->...
        }
    }
    curl_global_cleanup();              // once, after the last client is gone
    // README: end
}
