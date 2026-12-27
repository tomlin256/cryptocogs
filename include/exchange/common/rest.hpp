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
// RestResponse<T> — the response envelope (ok, result, errors) of the Binance,
//                   Coinbase and Crypto.com clients; Kraken's is
//                   exchange::kraken::RestResponse<T>, with the same members.
// HttpRequest     — prepared HTTP request passed to the transport layer.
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

#include <cstdint>
#include <map>
#include <optional>
#include <string>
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

    bool               has_error() const;    // defined in rest.inl
    const std::string& first_error() const;  // defined in rest.inl
};

} // namespace exchange::rest

#include "exchange/common/rest.inl"
