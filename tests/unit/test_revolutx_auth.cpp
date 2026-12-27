// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Verifies exchange::revolutx::rest::RevolutXAuth, RevolutXCredentials and the
// Ed25519 / prehash primitives of auth.hpp.
//
// The venue publishes a signed message but not the key that signed it, so there
// is no signature of the venue's to compare with. The proof is by construction:
//   - Ed25519 against RFC 8032's test vectors (the signature bytes are known),
//   - the prehash against the venue's example message, character for character,
//   - sign() by checking the signature it wrote, with OpenSSL's verification and
//     the key's public half, over a prehash assembled here from the request.

#include "exchange/revolutx/auth.hpp"
#include "exchange/common/base64.hpp"
#include "exchange/common/rest.hpp"

#include "revolutx_test_keys.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

#include <unistd.h>  // getpid

using namespace exchange::revolutx::rest;
using exchange::rest::HttpRequest;

namespace {

namespace fs = std::filesystem;

constexpr std::string_view TEST_API_KEY = "test-api-key";
constexpr std::int64_t     FIXED_MS     = 1765360896219;

// RFC 8032 section 7.1: the signatures of TEST 1 (an empty message) and TEST 2 (the one byte 0x72).
constexpr std::string_view RFC8032_TEST1_SIGNATURE =
    "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
    "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b";
constexpr std::string_view RFC8032_TEST2_SIGNATURE =
    "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
    "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00";

std::string test_pem() { return revolutx_test::ed25519_pem_from_seed(revolutx_test::RFC8032_TEST1_SEED); }

RevolutXAuth fixed_auth() {
    return RevolutXAuth{{std::string(TEST_API_KEY), test_pem()}, [] { return FIXED_MS; }};
}

// What a callable throws, as text; "" when it throws nothing. E is the type it must throw: another type escapes.
template<typename E, typename F>
std::string thrown_text(F&& f) {
    try {
        std::forward<F>(f)();
    } catch (const E& e) {
        return e.what();
    }
    return "";
}

// A directory of its own under the system's temporary directory, removed with the object.
class TempDir {
public:
    TempDir() {
        static std::atomic<int> counter{0};
        path_ = fs::temp_directory_path() /
                ("cryptocogs_revolutx_creds_" + std::to_string(::getpid()) + "_" + std::to_string(counter.fetch_add(1)));
        fs::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }
    TempDir(const TempDir&)            = delete;
    TempDir& operator=(const TempDir&) = delete;

    std::string     str() const { return path_.string(); }
    const fs::path& path() const { return path_; }

    void write(const std::string& name, const std::string& content) const {
        std::ofstream f(path_ / name, std::ios::binary);
        f << content;
    }

private:
    fs::path path_;
};

} // namespace

// ── Ed25519 ───────────────────────────────────────────────────────────────────

TEST(RevolutXEd25519, Rfc8032Test1) {
    const std::string pem = revolutx_test::ed25519_pem_from_seed(revolutx_test::RFC8032_TEST1_SEED);
    EXPECT_EQ(detail::ed25519_sign(pem, ""), revolutx_test::string_from_hex(RFC8032_TEST1_SIGNATURE));
    EXPECT_EQ(detail::ed25519_sign_base64(pem, ""),
              "5VZDAMNgrHKQhuLMgG6CioSHfx645dl02HPgZSJJAVVfuIIVkKM7rMYeOXAc+bRr0lv18FlbviRlUUFDjnoQCw==");
}

TEST(RevolutXEd25519, Rfc8032Test2) {
    const std::string pem = revolutx_test::ed25519_pem_from_seed(revolutx_test::RFC8032_TEST2_SEED);
    EXPECT_EQ(detail::ed25519_sign(pem, "\x72"), revolutx_test::string_from_hex(RFC8032_TEST2_SIGNATURE));
}

TEST(RevolutXEd25519, SignatureVerifiesWithThePublicKey) {
    const std::string pem       = test_pem();
    const std::string message   = "1765360896219GET/api/1.0/balances";
    const std::string signature = detail::ed25519_sign(pem, message);

    ASSERT_EQ(signature.size(), 64U);
    EXPECT_TRUE(revolutx_test::ed25519_verifies(pem, message, signature));
    EXPECT_FALSE(revolutx_test::ed25519_verifies(pem, message + "x", signature));
}

TEST(RevolutXEd25519, TextThatIsNotAPemIsRefused) {
    const std::string what = thrown_text<std::runtime_error>([] { detail::ed25519_sign("not a key", "m"); });
    EXPECT_NE(what.find("not a PEM private key"), std::string::npos) << what;
}

TEST(RevolutXEd25519, AnRsaKeyIsRefusedByItsType) {
    const std::string pem  = revolutx_test::rsa_pem();
    const std::string what = thrown_text<std::runtime_error>([&pem] { detail::ed25519_sign(pem, "m"); });
    EXPECT_NE(what.find("of type RSA"), std::string::npos) << what;
    EXPECT_NE(what.find("Ed25519 only"), std::string::npos) << what;
}

// ── The prehash ───────────────────────────────────────────────────────────────

TEST(RevolutXPrehash, TheVenuesExampleMessage) {
    // The venue's documented example of a message to sign (a limit order).
    constexpr std::string_view body =
        R"({"client_order_id":"3b364427-1f4f-4f66-9935-86b6fb115d26","symbol":"BTC-USD","side":"BUY",)"
        R"("order_configuration":{"limit":{"base_size":"0.1","price":"90000.1"}}})";
    EXPECT_EQ(detail::revolutx_prehash("1765360896219", "POST", "/api/1.0/orders", "", body),
              R"(1765360896219POST/api/1.0/orders{"client_order_id":"3b364427-1f4f-4f66-9935-86b6fb115d26",)"
              R"("symbol":"BTC-USD","side":"BUY","order_configuration":{"limit":{"base_size":"0.1","price":"90000.1"}}})");
}

TEST(RevolutXPrehash, TheQueryFollowsThePathWithNoQuestionMark) {
    EXPECT_EQ(detail::revolutx_prehash("1", "GET", "/api/1.0/orders/active", "symbols=BTC-USD&limit=10", ""),
              "1GET/api/1.0/orders/activesymbols=BTC-USD&limit=10");
}

// ── RevolutXAuth::sign ────────────────────────────────────────────────────────

TEST(RevolutXAuth, ImplementsIRestAuth) {
    static_assert(std::is_base_of_v<exchange::rest::IRestAuth, RevolutXAuth>,
                  "RevolutXAuth must derive exchange::rest::IRestAuth");
}

TEST(RevolutXAuth, SetsTheThreeHeaders) {
    const RevolutXAuth auth = fixed_auth();

    HttpRequest req;
    req.path = "/api/1.0/balances";
    auth.sign(req);

    EXPECT_EQ(req.headers.at("X-Revx-API-Key"), TEST_API_KEY);
    EXPECT_EQ(req.headers.at("X-Revx-Timestamp"), "1765360896219");
    EXPECT_EQ(req.headers.size(), 3U);  // a GET has no body, so no Content-Type
    EXPECT_TRUE(revolutx_test::ed25519_verifies(test_pem(), "1765360896219GET/api/1.0/balances",
                                                exchange::base64_decode(req.headers.at("X-Revx-Signature"))));
}

TEST(RevolutXAuth, SignsTheQueryOfAGet) {
    const RevolutXAuth auth = fixed_auth();

    HttpRequest req;
    req.path  = "/api/1.0/orders/active";
    req.query = "symbols=BTC-USD,ETH-USD&limit=10";
    auth.sign(req);

    const std::string signature = exchange::base64_decode(req.headers.at("X-Revx-Signature"));
    EXPECT_TRUE(revolutx_test::ed25519_verifies(
        test_pem(), "1765360896219GET/api/1.0/orders/activesymbols=BTC-USD,ETH-USD&limit=10", signature));
    // The same request without its query is another message.
    EXPECT_FALSE(revolutx_test::ed25519_verifies(test_pem(), "1765360896219GET/api/1.0/orders/active", signature));
}

TEST(RevolutXAuth, SignsTheBodyOfAPostAndSetsItsContentType) {
    const RevolutXAuth auth = fixed_auth();

    HttpRequest req;
    req.method = HttpRequest::Method::POST;
    req.path   = "/api/1.0/orders";
    req.body   = R"({"symbol":"BTC-USD"})";
    auth.sign(req);

    EXPECT_EQ(req.headers.at("Content-Type"), "application/json");
    EXPECT_EQ(req.body, R"({"symbol":"BTC-USD"})");  // sign() leaves what it signed as it was
    EXPECT_TRUE(revolutx_test::ed25519_verifies(test_pem(), R"(1765360896219POST/api/1.0/orders{"symbol":"BTC-USD"})",
                                                exchange::base64_decode(req.headers.at("X-Revx-Signature"))));
}

TEST(RevolutXAuth, KeepsAContentTypeTheCallerChose) {
    const RevolutXAuth auth = fixed_auth();

    HttpRequest req;
    req.method                  = HttpRequest::Method::POST;
    req.path                    = "/api/1.0/orders";
    req.body                    = "{}";
    req.headers["Content-Type"] = "application/json; charset=utf-8";
    auth.sign(req);

    EXPECT_EQ(req.headers.at("Content-Type"), "application/json; charset=utf-8");
}

TEST(RevolutXAuth, SignsTheBodyOfAPutAndSetsItsContentType) {
    const RevolutXAuth auth = fixed_auth();

    HttpRequest req;
    req.method = HttpRequest::Method::PUT;
    req.path   = "/api/1.0/orders/abc-123";
    req.body   = R"({"price":"2"})";
    auth.sign(req);

    EXPECT_EQ(req.headers.at("Content-Type"), "application/json");
    EXPECT_EQ(req.body, R"({"price":"2"})");
    const std::string signature = exchange::base64_decode(req.headers.at("X-Revx-Signature"));
    EXPECT_TRUE(revolutx_test::ed25519_verifies(test_pem(), R"(1765360896219PUT/api/1.0/orders/abc-123{"price":"2"})", signature));
    EXPECT_FALSE(revolutx_test::ed25519_verifies(test_pem(), R"(1765360896219POST/api/1.0/orders/abc-123{"price":"2"})", signature));
}

TEST(RevolutXAuth, APutWithNoBodyGetsNoContentType) {
    const RevolutXAuth auth = fixed_auth();

    HttpRequest req;
    req.method = HttpRequest::Method::PUT;
    req.path   = "/api/1.0/orders/abc-123";
    auth.sign(req);

    EXPECT_FALSE(req.headers.contains("Content-Type"));
}

TEST(RevolutXAuth, KeepsAContentTypeTheCallerChoseForAPut) {
    const RevolutXAuth auth = fixed_auth();

    HttpRequest req;
    req.method                  = HttpRequest::Method::PUT;
    req.path                    = "/api/1.0/orders/abc-123";
    req.body                    = "{}";
    req.headers["Content-Type"] = "application/json; charset=utf-8";
    auth.sign(req);

    EXPECT_EQ(req.headers.at("Content-Type"), "application/json; charset=utf-8");
}

TEST(RevolutXAuth, SignsADelete) {
    const RevolutXAuth auth = fixed_auth();

    HttpRequest req;
    req.method = HttpRequest::Method::DELETE;
    req.path   = "/api/1.0/orders/abc-123";
    auth.sign(req);

    EXPECT_FALSE(req.headers.contains("Content-Type"));
    EXPECT_TRUE(revolutx_test::ed25519_verifies(test_pem(), "1765360896219DELETE/api/1.0/orders/abc-123",
                                                exchange::base64_decode(req.headers.at("X-Revx-Signature"))));
}

TEST(RevolutXAuth, TheDefaultClockIsInMilliseconds) {
    const RevolutXAuth auth{{std::string(TEST_API_KEY), test_pem()}};

    HttpRequest req;
    req.path = "/api/1.0/balances";
    auth.sign(req);

    // 13 digits is every millisecond timestamp from 2001 to 2286; a clock in seconds has 10.
    EXPECT_EQ(req.headers.at("X-Revx-Timestamp").size(), 13U);
}

TEST(RevolutXAuth, AnEmptyApiKeyIsRefused) {
    const std::string what =
        thrown_text<std::invalid_argument>([] { const RevolutXAuth auth{{"", test_pem()}}; });
    EXPECT_NE(what.find("API key is empty"), std::string::npos) << what;
}

TEST(RevolutXAuth, AKeyThatIsNotAPemIsRefusedAtConstruction) {
    const std::string what = thrown_text<std::runtime_error>(
        [] { const RevolutXAuth auth{{std::string(TEST_API_KEY), "garbage"}}; });
    EXPECT_NE(what.find("not a PEM private key"), std::string::npos) << what;
}

TEST(RevolutXAuth, AnRsaKeyIsRefusedAtConstruction) {
    const std::string pem  = revolutx_test::rsa_pem();
    const std::string what = thrown_text<std::runtime_error>(
        [&pem] { const RevolutXAuth auth{{std::string(TEST_API_KEY), pem}}; });
    EXPECT_NE(what.find("of type RSA"), std::string::npos) << what;
}

// ── RevolutXCredentials::from_file ────────────────────────────────────────────

TEST(RevolutXCredentialsFromFile, ReadsTheApiKeyAndThePemItNames) {
    const TempDir     dir;
    const std::string pem = test_pem();
    dir.write("key.pem", pem);
    dir.write("default", "api_key          = \"RX_KEY\"\n"
                         "private_key_file = \"" + (dir.path() / "key.pem").string() + "\"\n");

    const auto creds = RevolutXCredentials::from_file("default", dir.str());
    EXPECT_EQ(creds.api_key, "RX_KEY");
    EXPECT_EQ(creds.private_key_pem, pem);
}

TEST(RevolutXCredentialsFromFile, ARelativePemPathIsTakenFromTheCredentialsDirectory) {
    const TempDir     dir;
    const std::string pem = test_pem();
    dir.write("key.pem", pem);
    dir.write("default", "api_key = \"RX_KEY\"\nprivate_key_file = \"key.pem\"\n");

    EXPECT_EQ(RevolutXCredentials::from_file("default", dir.str()).private_key_pem, pem);
}

TEST(RevolutXCredentialsFromFile, NamesAMissingKey) {
    const TempDir dir;
    dir.write("default", "api_key = \"RX_KEY\"\n");  // no private_key_file

    const std::string what =
        thrown_text<std::runtime_error>([&dir] { RevolutXCredentials::from_file("default", dir.str()); });
    EXPECT_NE(what.find("private_key_file"), std::string::npos) << what;
}

TEST(RevolutXCredentialsFromFile, NamesAPemFileItCannotOpen) {
    const TempDir dir;
    dir.write("default", "api_key = \"RX_KEY\"\nprivate_key_file = \"absent.pem\"\n");

    const std::string what =
        thrown_text<std::runtime_error>([&dir] { RevolutXCredentials::from_file("default", dir.str()); });
    EXPECT_NE(what.find("cannot open the private key file"), std::string::npos) << what;
    EXPECT_NE(what.find((dir.path() / "absent.pem").string()), std::string::npos) << what;
}

TEST(RevolutXCredentialsFromFile, NamesAPemFileThatHoldsNoKey) {
    const TempDir dir;
    dir.write("key.pem", "this is not a key\n");
    dir.write("default", "api_key = \"RX_KEY\"\nprivate_key_file = \"key.pem\"\n");

    const std::string what =
        thrown_text<std::runtime_error>([&dir] { RevolutXCredentials::from_file("default", dir.str()); });
    EXPECT_NE(what.find("not a PEM private key"), std::string::npos) << what;
    EXPECT_NE(what.find((dir.path() / "key.pem").string()), std::string::npos) << what;
}

TEST(RevolutXCredentialsFromFile, NamesAPemFileThatHoldsAnRsaKeyAndItsType) {
    const TempDir dir;
    dir.write("key.pem", revolutx_test::rsa_pem());
    dir.write("default", "api_key = \"RX_KEY\"\nprivate_key_file = \"key.pem\"\n");

    const std::string what =
        thrown_text<std::runtime_error>([&dir] { RevolutXCredentials::from_file("default", dir.str()); });
    EXPECT_NE(what.find("of type RSA"), std::string::npos) << what;
    EXPECT_NE(what.find((dir.path() / "key.pem").string()), std::string::npos) << what;
}
