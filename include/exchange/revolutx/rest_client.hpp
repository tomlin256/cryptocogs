// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/revolutx/rest_client.hpp
// Type-safe HTTP executor for the Revolut X REST API. The libcurl transport is
// the shared exchange::rest::CurlHttpClient; this class binds the venue's
// response shapes (parse_revolutx_response) and its signing (RevolutXAuth).
//
// execute() never throws for a request it could build and send: a transport
// failure, a timeout, a body that is not the JSON the result type expects and a
// request whose build() refuses it all come back as a response with ok == false
// and "request failed: <why>" in errors. A response the venue refused carries
// the venue's message first (types.hpp says what follows it).
//
// A private request is signed after build() and before the send, over the path,
// query and body that are sent. The signature holds the time of the call, and
// the venue refuses one that is too old, so a request is signed for each
// execute() and never kept.
//
// Namespace: exchange::revolutx::rest

#include "exchange/revolutx/auth.hpp"
#include "exchange/revolutx/rest_api.hpp"
#include "exchange/common/http_client.hpp"

#include <functional>
#include <memory>
#include <string>
#include <type_traits>

namespace exchange::revolutx::rest {

using exchange::rest::CurlHttpClient;
using exchange::rest::HttpResponse;
using exchange::rest::HttpTimeouts;

class RevolutXRestClient {
public:
    using Performer = std::function<HttpResponse(const HttpRequest&)>;

    // Production constructor: the shared libcurl transport. `timeouts` bound every call (HttpTimeouts): a call that exceeds them
    // comes back with ok == false and "request failed: curl_easy_perform failed: Timeout was reached …" in errors, and that text
    // says whether the request was sent. Throws std::invalid_argument if a limit is not positive.
    explicit RevolutXRestClient(std::string base_url = "https://revx.revolut.com", HttpTimeouts timeouts = {});

    RevolutXRestClient(const RevolutXRestClient&)            = delete;
    RevolutXRestClient& operator=(const RevolutXRestClient&) = delete;
    RevolutXRestClient(RevolutXRestClient&&)                 = default;
    RevolutXRestClient& operator=(RevolutXRestClient&&)      = default;
    ~RevolutXRestClient()                                    = default;

    // Execute a public request: no header is added. Defined in rest_client.inl.
    template<typename Req,
             typename = std::enable_if_t<std::is_base_of_v<PublicRequest, Req>>>
    exchange::rest::RestResponse<typename Req::response_type>
    execute(const Req& req);

    // Execute a private request: RevolutXAuth adds the three X-Revx-* headers. Credentials that RevolutXAuth refuses (an empty
    // API key, a key that is not an Ed25519 PEM) come back as a response that is not ok, and nothing is sent. Defined in
    // rest_client.inl.
    template<typename Req,
             typename = std::enable_if_t<std::is_base_of_v<PrivateRequest, Req>>>
    exchange::rest::RestResponse<typename Req::response_type>
    execute(const Req& req, const RevolutXCredentials& creds);

private:
    // Test constructor: an injected performer, and no transport.
    explicit RevolutXRestClient(Performer performer);

    friend RevolutXRestClient make_revolutx_test_client(Performer fn);

    std::shared_ptr<CurlHttpClient> transport_;  // null in tests
    Performer                       perform_;
};

// A client whose requests go to `fn` instead of the network, for unit tests. Defined in src/revolutx/rest_client.cpp.
RevolutXRestClient make_revolutx_test_client(RevolutXRestClient::Performer fn);

} // namespace exchange::revolutx::rest

#include "exchange/revolutx/rest_client.inl"
