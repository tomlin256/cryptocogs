// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/coinbase/auth.hpp"

#include "exchange/common/base64.hpp"
#include "exchange/common/credentials_file.hpp"

#include <chrono>
#include <stdexcept>
#include <string>
#include <string_view>

// OpenSSL headers — required for HMAC-SHA256.
#include <openssl/evp.h>
#include <openssl/hmac.h>

namespace exchange::coinbase::rest {

// ── Crypto utilities ─────────────────────────────────────────────────────────

namespace detail {

std::string hmac_sha256(const std::string& key, const std::string& data) {
    unsigned char result[32];
    unsigned int  len = 32;
    if (HMAC(EVP_sha256(),
             reinterpret_cast<const unsigned char*>(key.data()), static_cast<int>(key.size()),
             reinterpret_cast<const unsigned char*>(data.data()), data.size(),
             result, &len) == nullptr)
        throw std::runtime_error("HMAC-SHA256 computation failed");
    return std::string(reinterpret_cast<char*>(result), len);
}

std::string coinbase_sign(const std::string& api_secret,
                          const std::string& timestamp,
                          const std::string& method,
                          const std::string& request_path,
                          const std::string& body) {
    const std::string decoded_secret = exchange::base64_decode(api_secret);
    const std::string prehash        = timestamp + method + request_path + body;
    const std::string mac            = hmac_sha256(decoded_secret, prehash);
    return exchange::base64_encode(mac);
}

} // namespace detail

namespace {

std::string_view method_str(exchange::rest::HttpRequest::Method m) {
    using M = exchange::rest::HttpRequest::Method;
    switch (m) {
        case M::GET:    return "GET";
        case M::POST:   return "POST";
        case M::PUT:    return "PUT";
        case M::DELETE: return "DELETE";
    }
    return "GET";  // unreachable; keeps the compiler quiet
}

} // namespace

// ── CoinbaseCredentials ──────────────────────────────────────────────────────

CoinbaseCredentials CoinbaseCredentials::from_file(const std::string& name,
                                                   const std::string& location) {
    // TOML file with top-level string keys api_key / api_secret / passphrase
    // (plan credentials-from-file).
    const auto v = exchange::rest::read_toml_credentials(
        name, ".coinbase", location, {"api_key", "api_secret", "passphrase"});
    return CoinbaseCredentials{v[0], v[1], v[2]};
}

// ── CoinbaseAuth ──────────────────────────────────────────────────────────────

CoinbaseAuth::CoinbaseAuth(CoinbaseCredentials creds, ClockFn clock)
    : creds_(std::move(creds))
    , clock_(clock ? std::move(clock) : []() -> int64_t {
        return std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
      })
{}

void CoinbaseAuth::sign(exchange::rest::HttpRequest& req) const {
    using M = exchange::rest::HttpRequest::Method;

    // requestPath includes the query string when present — Coinbase signs the
    // exact path the server receives (e.g. "/orders?status=open").
    std::string request_path = req.path;
    if (!req.query.empty())
        request_path += "?" + req.query;

    const std::string timestamp = std::to_string(clock_());
    const std::string sig       = detail::coinbase_sign(
        creds_.api_secret, timestamp, std::string(method_str(req.method)), request_path, req.body);

    req.headers["CB-ACCESS-KEY"]        = creds_.api_key;
    req.headers["CB-ACCESS-SIGN"]       = sig;
    req.headers["CB-ACCESS-TIMESTAMP"]  = timestamp;
    req.headers["CB-ACCESS-PASSPHRASE"] = creds_.passphrase;

    // Coinbase POST and PUT bodies are JSON; set the type when the caller hasn't.
    if ((req.method == M::POST || req.method == M::PUT) && !req.body.empty() &&
        req.headers.find("Content-Type") == req.headers.end())
        req.headers["Content-Type"] = "application/json";
}

} // namespace exchange::coinbase::rest
