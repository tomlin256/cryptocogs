// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/revolutx/auth.hpp
// Revolut X authentication: RevolutXCredentials, RevolutXAuth (IRestAuth
// implementor) and the Ed25519 / base64 primitives under detail::.
// All bodies are defined in src/revolutx/auth.cpp.
//
// Revolut X signs every private request with three headers:
//   X-Revx-API-Key   — the API key the venue issued for the uploaded public key
//   X-Revx-Timestamp — Unix epoch MILLISECONDS
//   X-Revx-Signature — base64(Ed25519(private key, prehash))
// where prehash = timestamp + METHOD + path + query + body, with no separators:
//   path  starts at "/api" (e.g. "/api/1.0/orders"),
//   query is the query string without its '?', exactly as sent,
//   body  is the JSON text exactly as sent ("" when there is none).
// The venue's example of a prehash:
//   1765360896219POST/api/1.0/orders{"client_order_id":"3b364427-...", ...}
// Ed25519 is used pure (no digest is taken first), as RFC 8032 defines it.
//
// The key pair is the caller's: `openssl genpkey -algorithm ed25519 -out key.pem`
// makes the private key (PKCS#8 PEM), and its public key is uploaded in the
// venue's web app, which then shows the API key.
//
// Namespace: exchange::revolutx::rest

#include "exchange/common/rest.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace exchange::revolutx::rest {

// ── Crypto utilities (defined in src/revolutx/auth.cpp) ──────────────────────

namespace detail {

// Standard base64 (RFC 4648, with padding) of `bytes`.
std::string base64_encode(std::string_view bytes);

// timestamp + method + path + query + body, with no separators. `method` is the
// upper-case verb ("GET"), `query` has no '?'.
std::string revolutx_prehash(std::string_view timestamp,
                             std::string_view method,
                             std::string_view path,
                             std::string_view query,
                             std::string_view body);

// The 64 raw bytes of the Ed25519 signature of `message`, made with the private
// key in `private_key_pem` (PKCS#8 PEM text). Throws std::runtime_error when the
// text is not a PEM private key, or when the key is of another type (the message
// names the type found, e.g. "RSA").
std::string ed25519_sign(std::string_view private_key_pem, std::string_view message);

// base64_encode(ed25519_sign(private_key_pem, message)).
std::string ed25519_sign_base64(std::string_view private_key_pem, std::string_view message);

} // namespace detail

// ── Credential bundle ────────────────────────────────────────────────────────
//
// A plain struct: set the two fields directly, or load them with from_file.

struct RevolutXCredentials {
    std::string api_key;
    std::string private_key_pem;  // PKCS#8 PEM text of the Ed25519 private key

    // Load from a TOML file with two top-level string keys:
    //   api_key          = "..."
    //   private_key_file = "/path/to/key.pem"
    // The TOML file is location.empty() ? $HOME/.revolutx/<name> : <location>/<name>.
    // private_key_file names the PEM file; a relative path is taken from the
    // directory that holds the TOML file. The PEM is read and checked here.
    // Throws std::runtime_error if the TOML file is missing or malformed, a key is
    // absent, not a string or empty, the PEM file cannot be read, or it does not
    // hold an Ed25519 private key (the message names the PEM file).
    static RevolutXCredentials from_file(const std::string& name,
                                         const std::string& location = "");
};

// ── IRestAuth implementor ─────────────────────────────────────────────────────
//
// sign() takes the request as it will be sent, signs its path, query and body,
// and adds the three X-Revx-* headers. A POST with a body also gets
// Content-Type: application/json when the caller has not chosen one. Nothing
// that was signed may change between sign() and the send.
//
// The constructor throws std::invalid_argument for an empty API key, and
// std::runtime_error for a private key that ed25519_sign would refuse.
//
// ClockFn returns Unix epoch MILLISECONDS; a test fixes it.
struct RevolutXAuth : exchange::rest::IRestAuth {
    using ClockFn = std::function<std::int64_t()>;

    explicit RevolutXAuth(RevolutXCredentials creds, ClockFn clock = {});

    void sign(exchange::rest::HttpRequest& req) const override;

private:
    RevolutXCredentials creds_;
    ClockFn             clock_;
};

} // namespace exchange::revolutx::rest
