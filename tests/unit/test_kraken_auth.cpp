// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Proves that KrakenAuth::sign() (exchange/kraken/auth.hpp) produces byte-identical
// API-Sign and API-Key headers to the pre-refactor direct KrakenCredentials::sign() path
// for the same path/body inputs — both form-encoded and JSON bodies.
//
// This is the "new path matches the trusted reference" regression net described
// in Step 3 of docs/plans/multi-exchange-abstraction.md.

#include "exchange/kraken/auth.hpp"
#include "exchange/common/rest.hpp"

#include <gtest/gtest.h>
#include <string>
#include <string_view>

using namespace exchange::kraken::rest;
using exchange::rest::HttpRequest;

constexpr std::string_view TEST_KEY    = "my-api-key";
constexpr std::string_view TEST_SECRET =
    "kQH5HW/8p1uGOVjbgWA7FunAmGO8lsSUXNsu3eow76sz84Q18fWxnyRzBHCd3pd5"
    "nE9qa99HAZtuZuj6F1huXg==";

static KrakenCredentials make_creds() {
    return KrakenCredentials{std::string(TEST_KEY), std::string(TEST_SECRET)};
}

// Build a form-encoded HttpRequest with the given path/body, call KrakenAuth::sign,
// and return the injected API-Sign value so tests can compare it to the direct path.
static std::string kraken_auth_sign_form(const std::string& path,
                                          const std::string& body) {
    KrakenCredentials creds = make_creds();
    HttpRequest req;
    req.method = HttpRequest::Method::POST;
    req.path   = path;
    req.body   = body;
    req.headers["Content-Type"] = "application/x-www-form-urlencoded";
    KrakenAuth{creds}.sign(req);
    return req.headers.at("API-Sign");
}

static std::string kraken_auth_sign_json(const std::string& path,
                                          const std::string& body) {
    KrakenCredentials creds = make_creds();
    HttpRequest req;
    req.method = HttpRequest::Method::POST;
    req.path   = path;
    req.body   = body;
    req.headers["Content-Type"] = "application/json";
    KrakenAuth{creds}.sign(req);
    return req.headers.at("API-Sign");
}

// ── Form-encoded body tests ───────────────────────────────────────────────────

TEST(KrakenAuth, FormEncoded_Balance_MatchesDirectSign) {
    KrakenCredentials creds = make_creds();
    const std::string path  = "/0/private/Balance";
    const std::string nonce = "1616492376594";
    const std::string body  = "nonce=" + nonce;

    EXPECT_EQ(kraken_auth_sign_form(path, body),
              creds.sign(path, nonce, body));
}

TEST(KrakenAuth, FormEncoded_WithExtraParams_MatchesDirectSign) {
    KrakenCredentials creds = make_creds();
    const std::string path  = "/0/private/AddOrder";
    const std::string nonce = "1616492376594";
    const std::string body  = "nonce=" + nonce
                            + "&ordertype=limit&pair=XBTUSD&price=30000&type=buy&volume=1.25";

    EXPECT_EQ(kraken_auth_sign_form(path, body),
              creds.sign(path, nonce, body));
}

TEST(KrakenAuth, FormEncoded_GetWebSocketsToken_MatchesDirectSign) {
    KrakenCredentials creds = make_creds();
    const std::string path  = "/0/private/GetWebSocketsToken";
    const std::string nonce = "9999999999999";
    const std::string body  = "nonce=" + nonce;

    EXPECT_EQ(kraken_auth_sign_form(path, body),
              creds.sign(path, nonce, body));
}

// ── JSON body tests ───────────────────────────────────────────────────────────

TEST(KrakenAuth, JsonBody_MatchesDirectSign) {
    KrakenCredentials creds = make_creds();
    const std::string path  = "/0/private/AddOrderBatch";
    const std::string nonce = "1616492376594";
    // Body as produced by nlohmann/json with std::map (keys sorted alphabetically).
    const std::string body  = R"({"nonce":"1616492376594","orders":[],"pair":"XBTUSD"})";

    EXPECT_EQ(kraken_auth_sign_json(path, body),
              creds.sign(path, nonce, body));
}

TEST(KrakenAuth, JsonBody_CancelBatch_MatchesDirectSign) {
    KrakenCredentials creds = make_creds();
    const std::string path  = "/0/private/CancelOrderBatch";
    const std::string nonce = "9876543210000";
    const std::string body  = R"({"nonce":"9876543210000","orders":["TXN1","TXN2"]})";

    EXPECT_EQ(kraken_auth_sign_json(path, body),
              creds.sign(path, nonce, body));
}

// ── Header injection tests ────────────────────────────────────────────────────

TEST(KrakenAuth, InjectsApiKeyHeader) {
    HttpRequest req;
    req.method = HttpRequest::Method::POST;
    req.path   = "/0/private/Balance";
    req.body   = "nonce=1234567890000";
    req.headers["Content-Type"] = "application/x-www-form-urlencoded";
    KrakenAuth{make_creds()}.sign(req);
    EXPECT_EQ(req.headers.at("API-Key"), std::string(TEST_KEY));
}

TEST(KrakenAuth, InjectsNonEmptyApiSignHeader) {
    HttpRequest req;
    req.method = HttpRequest::Method::POST;
    req.path   = "/0/private/Balance";
    req.body   = "nonce=1234567890000";
    req.headers["Content-Type"] = "application/x-www-form-urlencoded";
    KrakenAuth{make_creds()}.sign(req);
    EXPECT_FALSE(req.headers.at("API-Sign").empty());
}

// ── IRestAuth interface conformance ──────────────────────────────────────────

TEST(KrakenAuth, ImplementsIRestAuth) {
    static_assert(std::is_base_of_v<exchange::rest::IRestAuth, KrakenAuth>,
                  "KrakenAuth must derive exchange::rest::IRestAuth");
}

// ── sign() — known answers ───────────────────────────────────────────────────
//
// API-Sign = base64(HMAC-SHA512(base64_decode(secret), uri_path + SHA256(nonce + post_body))). These values were computed
// with `openssl dgst` and the system `base64`, not with this library, so they pin the whole path (both base64 helpers
// included) to an outside answer. TEST_SECRET decodes to bytes above 0x7F, and so do the HMACs.
TEST(KrakenAuth, Sign_KnownAnswers) {
    const KrakenCredentials creds = make_creds();

    EXPECT_EQ(creds.sign("/0/private/Balance", "1616492376594", "nonce=1616492376594"),
              "1nH4vwR+8FHiYh1QT649xXkGd3JR3x0DWkgv3u9Ed/Qqv6KPtgQpEU4m+Emb/VgpEji3j1XNwI+HCbfXxmrTOg==");

    EXPECT_EQ(creds.sign("/0/private/AddOrder", "1616492376594",
                         "nonce=1616492376594&ordertype=limit&pair=XBTUSD&price=30000&type=buy&volume=1.25"),
              "PpisNDhZ/IDRMvc96GT6oFk7JD6ZHvn4JM5i17ILN6SUlSr8KYY+issX7+dmLDblVP+yaDZzcg21+AOliLeuIg==");

    EXPECT_EQ(creds.sign("/0/private/AddOrderBatch", "1616492376594",
                         R"({"nonce":"1616492376594","orders":[],"pair":"XBTUSD"})"),
              "dzZMVrzboYrTwmL07EwOkWy24cLDsc6KcQn/Izkj7pITZe1S9ozik9KgMXFfIaPJ3mmD3Igj6LcBps22ZfXVsQ==");
}

// A request with a query (an account_id) is signed over the path and its query, as Kraken's Go SDK signs
// URL.RequestURI(). The answer was computed with `openssl dgst` and the system `base64`, as above, over
// "/0/private/Balance?account_id=AA00-TEST" and SHA256("1616492376594" + "nonce=1616492376594").
TEST(KrakenAuth, Sign_PathWithQuery_KnownAnswer) {
    HttpRequest req;
    req.method = HttpRequest::Method::POST;
    req.path   = "/0/private/Balance";
    req.query  = "account_id=AA00-TEST";
    req.body   = "nonce=1616492376594";
    req.headers["Content-Type"] = "application/x-www-form-urlencoded";
    KrakenAuth{make_creds()}.sign(req);
    EXPECT_EQ(req.headers.at("API-Sign"),
              "waKZYdAfKGFINuBEaZyS03FnwX1LZUXcuGs5ZRPye+/ovew5gLs9QngfqB9HHmAQatJKSu9JzCiY+j38aMNKDA==");
    EXPECT_EQ(req.path, "/0/private/Balance");   // the path is unchanged; the transport joins it to the query
}
