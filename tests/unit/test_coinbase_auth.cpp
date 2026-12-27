// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Verifies exchange::coinbase::rest::CoinbaseAuth and its HMAC-SHA256
// primitive (base64 is the common one: test_base64).
//
// Coinbase signing scheme (per docs.cdp.coinbase.com/exchange):
//   prehash   = timestamp + method + requestPath + body  (requestPath includes
//               the query string)
//   signature = base64( HMAC-SHA256( base64_decode(secret), prehash ) )
//   headers   = CB-ACCESS-KEY / -SIGN / -TIMESTAMP / -PASSPHRASE
//
// No official Coinbase signature vector is published, so the HMAC-SHA256
// primitive is proven against the authoritative RFC 4231 test vector; sign() is
// then verified by pinning its prehash
// assembly against an independently-assembled coinbase_sign() call.

#include "exchange/coinbase/auth.hpp"
#include "exchange/common/base64.hpp"
#include "exchange/common/rest.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>

#include <unistd.h>  // getpid

using namespace exchange::coinbase::rest;
using exchange::rest::HttpRequest;

namespace {

// Lowercase-hex helper, local to the test (the adapter has no to_hex — Coinbase
// signatures are base64, not hex). Used only to compare against RFC vectors.
std::string to_hex(const std::string& bytes) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (unsigned char c : bytes)
        oss << std::setw(2) << static_cast<unsigned int>(c);
    return oss.str();
}

// A valid base64 secret (decodes to "testsecretkey"); used as an opaque
// Coinbase api_secret throughout.
constexpr std::string_view TEST_KEY        = "test-api-key";
constexpr std::string_view TEST_SECRET     = "dGVzdHNlY3JldGtleQ==";
constexpr std::string_view TEST_PASSPHRASE = "test-passphrase";

constexpr int64_t FIXED_TS = 1700000000;  // Unix epoch SECONDS

} // namespace

// ── HMAC-SHA256 primitive — RFC 4231 Test Case 2 ─────────────────────────────
//
// key  = "Jefe"
// data = "what do ya want for nothing?"
// HMAC-SHA256 = 5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843
TEST(CoinbaseCrypto, HmacSha256_MatchesRfc4231Vector) {
    const std::string mac = detail::hmac_sha256("Jefe", "what do ya want for nothing?");
    EXPECT_EQ(to_hex(mac),
              "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
}

TEST(CoinbaseCrypto, HmacSha256_EmptyData_DoesNotCrash) {
    const std::string mac = detail::hmac_sha256("key", "");
    EXPECT_EQ(mac.size(), 32u);  // SHA-256 digest is always 32 bytes
}

// ── coinbase_sign — known answers ────────────────────────────────────────────
//
// base64(HMAC-SHA256(base64_decode(secret), timestamp + method + path + body)), computed with `openssl dgst` and the
// system `base64`, not with this library, so these pin the whole path (both base64 helpers included) to an outside
// answer. The first two use TEST_SECRET (a 13-byte key of ASCII bytes); the last two use an 88-character secret that
// decodes to 64 bytes, many of them above 0x7F, the shape of a real one.
TEST(CoinbaseCrypto, CoinbaseSign_KnownAnswers) {
    EXPECT_EQ(detail::coinbase_sign(std::string(TEST_SECRET), "1700000000", "GET", "/accounts", ""),
              "tVu+MWNCUI5m8r+Gibb2PVUOtCZ9NLxFLyd2Lao7f4E=");
    EXPECT_EQ(detail::coinbase_sign(std::string(TEST_SECRET), "1700000000", "POST", "/orders",
                                    R"({"type":"limit","side":"buy","product_id":"BTC-USD"})"),
              "nQY4QMutc29SjtT0quXw0/MuJxl4MdzKVArmJn4TTD8=");

    constexpr std::string_view long_secret =
        "kQH5HW/8p1uGOVjbgWA7FunAmGO8lsSUXNsu3eow76sz84Q18fWxnyRzBHCd3pd5"
        "nE9qa99HAZtuZuj6F1huXg==";
    EXPECT_EQ(detail::coinbase_sign(std::string(long_secret), "1700000000", "GET", "/accounts", ""),
              "o/cMCtzJhrVLMZB7mSvfTQT1yS5rZYn1A7SctbbyVJM=");
    EXPECT_EQ(detail::coinbase_sign(std::string(long_secret), "1700000000", "POST", "/orders",
                                    R"({"side":"buy","size":"0.001"})"),
              "qBlWMi57VL+oZzQKf3jIZYgVRYZ++BQXEj6Iq76Wvrc=");
}

// ── coinbase_sign — composition ──────────────────────────────────────────────

// coinbase_sign must equal base64(HMAC-SHA256(base64_decode(secret), prehash)).
TEST(CoinbaseCrypto, CoinbaseSign_ComposesBase64HmacOfPrehash) {
    const std::string ts   = "1700000000";
    const std::string sig  = detail::coinbase_sign(std::string(TEST_SECRET), ts, "GET", "/accounts", "");

    const std::string prehash = ts + "GET" + "/accounts" + "";
    const std::string mac     = detail::hmac_sha256(exchange::base64_decode(TEST_SECRET), prehash);
    const std::string expect  = exchange::base64_encode(mac);

    EXPECT_EQ(sig, expect);
}

// ── CoinbaseAuth::sign() — header injection + prehash assembly ───────────────

TEST(CoinbaseAuth, GetRequest_SetsAllFourHeaders) {
    CoinbaseAuth auth{{std::string(TEST_KEY), std::string(TEST_SECRET), std::string(TEST_PASSPHRASE)}, [] { return FIXED_TS; }};

    HttpRequest req;
    req.method = HttpRequest::Method::GET;
    req.path   = "/accounts";

    auth.sign(req);

    EXPECT_EQ(req.headers.at("CB-ACCESS-KEY"),        TEST_KEY);
    EXPECT_EQ(req.headers.at("CB-ACCESS-PASSPHRASE"), TEST_PASSPHRASE);
    EXPECT_EQ(req.headers.at("CB-ACCESS-TIMESTAMP"),  std::to_string(FIXED_TS));
    // CB-ACCESS-SIGN matches the documented prehash (ts + METHOD + path + body).
    EXPECT_EQ(req.headers.at("CB-ACCESS-SIGN"),
              detail::coinbase_sign(std::string(TEST_SECRET), std::to_string(FIXED_TS),
                                    "GET", "/accounts", ""));
}

// The query string is part of the signed requestPath.
TEST(CoinbaseAuth, GetRequest_WithQuery_SignsRequestPathIncludingQuery) {
    CoinbaseAuth auth{{std::string(TEST_KEY), std::string(TEST_SECRET), std::string(TEST_PASSPHRASE)}, [] { return FIXED_TS; }};

    HttpRequest req;
    req.method = HttpRequest::Method::GET;
    req.path   = "/orders";
    req.query  = "status=open&product_id=BTC-USD";

    auth.sign(req);

    const std::string ts = std::to_string(FIXED_TS);
    EXPECT_EQ(req.headers.at("CB-ACCESS-SIGN"),
              detail::coinbase_sign(std::string(TEST_SECRET), ts, "GET",
                                    "/orders?status=open&product_id=BTC-USD", ""));
    // Including the query must actually change the signature.
    EXPECT_NE(req.headers.at("CB-ACCESS-SIGN"),
              detail::coinbase_sign(std::string(TEST_SECRET), ts, "GET", "/orders", ""));
}

// POST signs the JSON body and sets Content-Type when the caller did not.
TEST(CoinbaseAuth, PostRequest_SignsBodyAndSetsJsonContentType) {
    CoinbaseAuth auth{{std::string(TEST_KEY), std::string(TEST_SECRET), std::string(TEST_PASSPHRASE)}, [] { return FIXED_TS; }};

    HttpRequest req;
    req.method = HttpRequest::Method::POST;
    req.path   = "/orders";
    req.body   = R"({"type":"limit","side":"buy","product_id":"BTC-USD"})";

    auth.sign(req);

    EXPECT_EQ(req.headers.at("Content-Type"), "application/json");
    EXPECT_EQ(req.headers.at("CB-ACCESS-SIGN"),
              detail::coinbase_sign(std::string(TEST_SECRET), std::to_string(FIXED_TS),
                                    "POST", "/orders", req.body));
}

TEST(CoinbaseAuth, PostRequest_PreservesExistingContentType) {
    CoinbaseAuth auth{{std::string(TEST_KEY), std::string(TEST_SECRET), std::string(TEST_PASSPHRASE)}, [] { return FIXED_TS; }};

    HttpRequest req;
    req.method = HttpRequest::Method::POST;
    req.path   = "/orders";
    req.body   = "{}";
    req.headers["Content-Type"] = "application/json; charset=utf-8";

    auth.sign(req);

    EXPECT_EQ(req.headers.at("Content-Type"), "application/json; charset=utf-8");
}

// DELETE (order cancel) signs with the DELETE method token.
TEST(CoinbaseAuth, DeleteRequest_SignsWithDeleteMethod) {
    CoinbaseAuth auth{{std::string(TEST_KEY), std::string(TEST_SECRET), std::string(TEST_PASSPHRASE)}, [] { return FIXED_TS; }};

    HttpRequest req;
    req.method = HttpRequest::Method::DELETE;
    req.path   = "/orders/abc-123";

    auth.sign(req);

    EXPECT_EQ(req.headers.at("CB-ACCESS-SIGN"),
              detail::coinbase_sign(std::string(TEST_SECRET), std::to_string(FIXED_TS),
                                    "DELETE", "/orders/abc-123", ""));
}

// A PUT signs with the PUT method token, and its JSON body gets the Content-Type a POST's does.
TEST(CoinbaseAuth, PutRequest_SignsWithPutMethodAndSetsContentType) {
    CoinbaseAuth auth{{std::string(TEST_KEY), std::string(TEST_SECRET), std::string(TEST_PASSPHRASE)}, [] { return FIXED_TS; }};

    HttpRequest req;
    req.method = HttpRequest::Method::PUT;
    req.path   = "/things/abc-123";
    req.body   = R"({"name":"x"})";

    auth.sign(req);

    EXPECT_EQ(req.headers.at("CB-ACCESS-SIGN"),
              detail::coinbase_sign(std::string(TEST_SECRET), std::to_string(FIXED_TS),
                                    "PUT", "/things/abc-123", R"({"name":"x"})"));
    EXPECT_EQ(req.headers.at("Content-Type"), "application/json");
}

// ── IRestAuth conformance ─────────────────────────────────────────────────────

TEST(CoinbaseAuth, ImplementsIRestAuth) {
    static_assert(std::is_base_of_v<exchange::rest::IRestAuth, CoinbaseAuth>,
                  "CoinbaseAuth must derive exchange::rest::IRestAuth");
}

// ── CoinbaseCredentials::from_file — TOML loader (plan credentials-from-file) ───

TEST(CoinbaseCredentialsFromFile, LoadsAllThreeFields) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() /
                         ("cryptocogs_coinbase_creds_" + std::to_string(::getpid()));
    fs::create_directories(dir);
    {
        std::ofstream f(dir / "default");
        f << "api_key    = \"CB_KEY\"\n"
             "api_secret = \"CB_SECRET\"\n"
             "passphrase = \"CB_PASS\"\n";
    }

    const auto creds = CoinbaseCredentials::from_file("default", dir.string());
    EXPECT_EQ(creds.api_key, "CB_KEY");
    EXPECT_EQ(creds.api_secret, "CB_SECRET");
    EXPECT_EQ(creds.passphrase, "CB_PASS");

    std::error_code ec;
    fs::remove_all(dir, ec);
}

TEST(CoinbaseCredentialsFromFile, ThrowsWhenPassphraseMissing) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() /
                         ("cryptocogs_coinbase_creds_missing_" + std::to_string(::getpid()));
    fs::create_directories(dir);
    {
        std::ofstream f(dir / "default");
        f << "api_key    = \"CB_KEY\"\n"
             "api_secret = \"CB_SECRET\"\n";  // no passphrase
    }

    EXPECT_THROW(CoinbaseCredentials::from_file("default", dir.string()),
                 std::runtime_error);

    std::error_code ec;
    fs::remove_all(dir, ec);
}
