// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/common/rest.hpp
// Exchange-agnostic REST layer types.
//
// RestResponse<T> — the response envelope (ok, result, errors, http_status,
//                   retry_after) of the Binance, Coinbase, Crypto.com and
//                   Revolut X clients; Kraken's is
//                   exchange::kraken::RestResponse<T>, with the same members.
// HttpRequest     — prepared HTTP request passed to the transport layer.
// HttpResponse    — what the transport gives back: the status, the body and
//                   the response headers.
// IRestAuth       — authentication strategy interface; implementations
//                   inject credentials/signatures into HttpRequest.
//
// No request type is declared here. Each adapter declares its own in its
// rest_api.hpp: PublicRequest and PrivateRequest, with the build() that its
// signing needs as a pure virtual, and TypedPublicRequest<R> and
// TypedPrivateRequest<R> over them, which give a request type
// `using response_type = R;`. Its client's two execute() overloads select on
// those bases, so a client takes its own venue's requests and no other's.

#include "exchange/common/cxx_standard.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace exchange::rest {

// ── Prepared HTTP request ────────────────────────────────────────────────────

struct HttpRequest {
    enum class Method : std::uint8_t { GET, POST, PUT, DELETE };
    Method      method{Method::GET};
    std::string path;
    std::string query;   // URL-encoded query string, without the '?' (GET and DELETE requests)
    std::string body;    // URL-encoded or JSON body (POST and PUT requests; a DELETE may carry one)
    std::map<std::string, std::string> headers;
};

// ── Raw HTTP reply ───────────────────────────────────────────────────────────

// The numeric status code, the response body and the response headers.
// Adapters that key error handling off the status (e.g. Binance) read it and
// the body; adapters that read errors from the JSON envelope (e.g. Kraken)
// parse the body whatever the status. A performer that a test supplies may
// leave the headers empty: HttpResponse{200, body}.
struct HttpResponse {
    // Ordered by name, and found by a std::string_view without a copy.
    using Headers = std::map<std::string, std::string, std::less<>>;

    int         status{0};
    std::string body;
    // The headers of the final response (not of a 1xx that came before it).
    // A name is in lower case, whatever case the server sent it in; a value
    // has no space around it; a header that the server sent more than once is
    // one entry, its values joined with ", " in the order they came (RFC 9110
    // §5.3; wrong for Set-Cookie, which no adapter reads). The initialiser
    // keeps HttpResponse{status, body} free of -Wmissing-field-initializers.
    Headers headers{};

    // The value of the header named `lower_case_name`, or empty if the
    // response had none. The view is into `headers`. Defined in exchange_http
    // (cryptocogs::http), which every REST client links.
    std::optional<std::string_view> header(std::string_view lower_case_name) const;
};

// The delay that the response's Retry-After header asks for, read as a whole
// number of `unit`s: the header's unit is the venue's (RFC 9110 says seconds;
// Revolut X sends milliseconds), so each adapter names its own. Empty when
// the response has no such header, and when its value is anything but the
// digits of a number that fits: an HTTP-date, a sign, a fraction, text. A
// delay is never guessed. Defined in exchange_http.
std::optional<std::chrono::milliseconds> retry_after(const HttpResponse& response, std::chrono::milliseconds unit);

// ── Authentication strategy ──────────────────────────────────────────────────

struct IRestAuth {
    virtual ~IRestAuth() = default;

    // Authenticates one prepared request, once, before it is dispatched. Who
    // calls it, and what it adds, are the exchange's:
    //   Kraken   — build(const KrakenCredentials&) puts the nonce in the body,
    //              then calls KrakenAuth::sign, which reads the nonce back and
    //              adds the API-Key and API-Sign headers.
    //   Binance  — BinanceRestClient::execute calls BinanceAuth::sign on what
    //              build() returned: it appends the timestamp (and recvWindow),
    //              then the signature, to the query, or to the body of a POST,
    //              and adds the X-MBX-APIKEY header.
    //   Coinbase — CoinbaseRestClient::execute calls CoinbaseAuth::sign on what
    //              build() returned: it adds the four CB-ACCESS-* headers, the
    //              timestamp among them.
    // Crypto.com implements no IRestAuth: its signature is a field of the JSON
    // body, which build(const CryptoComCredentials&) writes.
    virtual void sign(HttpRequest& req) const = 0;
};

// ── Response envelope ────────────────────────────────────────────────────────

template<typename T>
struct RestResponse {
    bool                     ok{false};
    std::optional<T>         result;
    std::vector<std::string> errors;
    // The status of the HTTP response that this was parsed from, a failure's
    // included. 0 when there was none: the transport threw, or the request
    // was refused before it was sent.
    int http_status{0};
    // How long the venue asked the caller to wait before the next request:
    // its Retry-After header, as it comes with a 429 (and a 418 or a 503),
    // converted from the venue's unit by its adapter. Empty when the response
    // had no such header, or one that is not a number.
    std::optional<std::chrono::milliseconds> retry_after;

    bool               has_error() const;    // defined in rest.inl
    const std::string& first_error() const;  // defined in rest.inl
};

} // namespace exchange::rest

#include "exchange/common/rest.inl"
