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
// TypedPublicRequest<R>  — the shape of an unauthenticated REST request, which
//                          links the request type to its response type at
//                          compile time; each adapter declares its own (below).
// TypedPrivateRequest<R> — the same for an authenticated REST request.
// RestResponse<T>        — the response envelope (ok, result, errors) of the
//                          Binance, Coinbase and Crypto.com clients; Kraken's
//                          is exchange::kraken::RestResponse<T>, with the same
//                          members.
// HttpRequest            — prepared HTTP request passed to the transport layer.
// IRestAuth              — authentication strategy interface; implementations
//                          inject credentials/signatures into HttpRequest.

#include "exchange/common/cxx_standard.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace exchange::rest {

// ── Prepared HTTP request ────────────────────────────────────────────────────

struct HttpRequest {
    enum class Method : std::uint8_t { GET, POST, DELETE };
    Method      method{Method::GET};
    std::string path;
    std::string query;   // URL-encoded query string, without the '?' (GET and DELETE requests)
    std::string body;    // URL-encoded or JSON body (POST requests)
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

// ── Typed request templates ──────────────────────────────────────────────────
//
// The shape of an exchange's request types. No adapter derives from these two
// (what becomes of them is #76): each declares its own PublicRequest and
// PrivateRequest, with the build() that its signing needs as a pure virtual,
// and TypedPublicRequest<R> and TypedPrivateRequest<R> of the same shape over
// them; its client's two execute() overloads select on those bases. A request
// type gets `using response_type = R;` from its Typed*<R> base, and defines
//   HttpRequest build() const;                      // public
// or, when it is private, one of
//   HttpRequest build() const;                      // the client signs the
//                                                   // result: Binance, Coinbase
//   HttpRequest build(const <Venue>Credentials&) const;
//                                                   // the nonce or the signature
//                                                   // is in the body: Kraken,
//                                                   // Crypto.com

template<typename R>
struct TypedPublicRequest {
    using response_type = R;
    virtual ~TypedPublicRequest() = default;
    virtual HttpRequest build() const = 0;
};

// The private template mandates no build signature, because the exchanges
// authenticate in different ways (above). The typed link response_type → R is
// the compile-time contract; each client's execute() template enforces it.
template<typename R>
struct TypedPrivateRequest {
    using response_type = R;
    virtual ~TypedPrivateRequest() = default;
};

} // namespace exchange::rest

#include "exchange/common/rest.inl"
