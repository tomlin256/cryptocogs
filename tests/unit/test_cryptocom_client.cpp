// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Verifies CryptoComRestClient::execute() end-to-end via an injected mock HTTP
// performer (no libcurl, no network): public round-trips, the signed envelope on
// private calls (api_key/nonce/sig in the body, sig recomputed), code->error
// mapping, transport-exception folding, and unique correlation ids. The
// exception is the last test: it makes the production client talk to a
// SilentListener on loopback, to show that its HttpTimeouts reach the
// transport (plan curl-timeouts).

#include "exchange/cryptocom/rest_client.hpp"

#include "assert_has_value.hpp"
#include "cryptocom_account_example_json.hpp"
#include "cryptocom_rest_example_json.hpp"
#include "silent_listener.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace exchange::cryptocom;
using namespace exchange::cryptocom::rest;
using json = nlohmann::json;
namespace fx = cryptocom_fixtures;

namespace {
// A function-local static, built on first use: a namespace-scope const would allocate in its static initialiser, which can throw
// (bugprone-throwing-static-initialization).
const CryptoComCredentials& creds() {
    static const CryptoComCredentials c{"my-key", "my-secret"};
    return c;
}

// Recompute the body's sig from its own id/params/nonce — pins client signing.
void expect_sig_matches(const json& body, const std::string& method) {
    ASSERT_TRUE(body.contains("sig"));
    EXPECT_EQ(body.at("sig"),
              creds().sign(method, body.at("id").get<int64_t>(),
                           body.at("params"), body.at("nonce").get<int64_t>()));
}
} // namespace

// ── Public ────────────────────────────────────────────────────────────────────

TEST(CryptoComClient, PublicTickers_RoundTripUnsigned) {
    HttpRequest captured;
    auto client = make_cryptocom_test_client([&](const HttpRequest& h) {
        captured = h;
        return HttpResponse{200, std::string(fx::TICKERS)};
    });

    CryptoComTickersRequest req;
    req.instrument_name = "BTC_USD";
    auto resp = client.execute(req);

    EXPECT_EQ(captured.method, HttpRequest::Method::GET);
    EXPECT_EQ(captured.path, "/exchange/v1/public/get-tickers");
    EXPECT_EQ(captured.query, "instrument_name=BTC_USD");
    EXPECT_TRUE(captured.body.empty());  // public requests are unsigned
    ASSERT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    ASSERT_EQ(resp.result->tickers.size(), 1u);
    EXPECT_EQ(resp.result->tickers[0].instrument_name, "BTC_USD");
}

// ── Private signing ────────────────────────────────────────────────────────────

TEST(CryptoComClient, PrivateUserBalance_SignsEnvelope) {
    HttpRequest captured;
    auto client = make_cryptocom_test_client([&](const HttpRequest& h) {
        captured = h;
        return HttpResponse{200, std::string(fx::USER_BALANCE)};
    });

    auto resp = client.execute(CryptoComUserBalanceRequest{}, creds());

    EXPECT_EQ(captured.method, HttpRequest::Method::POST);
    EXPECT_EQ(captured.path, "/exchange/v1/private/user-balance");
    auto body = json::parse(captured.body);
    EXPECT_EQ(body.at("api_key"), "my-key");
    EXPECT_EQ(body.at("method"), "private/user-balance");
    expect_sig_matches(body, "private/user-balance");
    ASSERT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    ASSERT_EQ(resp.result->data.size(), 1u);
    EXPECT_EQ(resp.result->data[0].instrument_name, "USD");
}

TEST(CryptoComClient, PrivateCreateOrder_SignsAndParses) {
    HttpRequest captured;
    auto client = make_cryptocom_test_client([&](const HttpRequest& h) {
        captured = h;
        return HttpResponse{200, std::string(fx::CREATE_ORDER)};
    });

    CryptoComCreateOrderRequest req;
    req.instrument_name = "BTC_USD";
    req.side            = Side::Buy;
    req.type            = OrderType::Limit;
    req.price           = "63000.00";
    req.quantity        = "0.001";
    req.time_in_force   = TimeInForce::GTC;

    auto resp = client.execute(req, creds());

    auto body = json::parse(captured.body);
    EXPECT_EQ(body.at("method"), "private/create-order");
    EXPECT_EQ(body.at("params").at("instrument_name"), "BTC_USD");
    expect_sig_matches(body, "private/create-order");
    ASSERT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->order_id, "18342311");
}

// ── Error handling ─────────────────────────────────────────────────────────────

TEST(CryptoComClient, AppErrorCode_MapsToEnvelopeError) {
    auto client = make_cryptocom_test_client([&](const HttpRequest&) {
        return HttpResponse{200, std::string(
            R"({"id":1,"method":"private/create-order","code":10004,"message":"Bad request"})")};
    });

    CryptoComCreateOrderRequest req;
    req.instrument_name = "BTC_USD";
    req.price           = "1";
    req.quantity        = "1";
    auto resp = client.execute(req, creds());

    EXPECT_FALSE(resp.ok);
    EXPECT_FALSE(resp.result.has_value());
    ASSERT_EQ(resp.errors.size(), 1u);
    EXPECT_NE(resp.errors[0].find("10004"), std::string::npos);
}

TEST(CryptoComClient, TransportException_FoldsIntoEnvelope) {
    auto client = make_cryptocom_test_client([&](const HttpRequest&) -> HttpResponse {
        throw std::runtime_error("connection refused");
    });

    auto resp = client.execute(CryptoComInstrumentsRequest{});

    EXPECT_FALSE(resp.ok);
    ASSERT_FALSE(resp.errors.empty());
    EXPECT_NE(resp.errors[0].find("connection refused"), std::string::npos);
}

// ── The HTTP status and Retry-After ───────────────────────────────────────────
//
// The venue documents no Retry-After header, so one that arrives is read as seconds (RFC 9110).

TEST(CryptoComClient, A429GivesItsStatusAndTheDelayInSeconds) {
    auto client = make_cryptocom_test_client([](const HttpRequest&) {
        return HttpResponse{429, R"({"id":1,"method":"public/get-instruments","code":42901,"message":"RATE_LIMIT_REACHED"})", {{"retry-after", "2"}}};
    });

    const auto resp = client.execute(CryptoComInstrumentsRequest{});

    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.http_status, 429);
    EXPECT_EQ(resp.retry_after, std::optional<std::chrono::milliseconds>{std::chrono::milliseconds{2000}});
    EXPECT_EQ(resp.first_error(), "code 42901: RATE_LIMIT_REACHED");
}

TEST(CryptoComClient, A429WithoutTheHeaderGivesNoDelay) {
    auto client = make_cryptocom_test_client([](const HttpRequest&) { return HttpResponse{429, R"({"id":1,"method":"public/get-instruments","code":42901,"message":"RATE_LIMIT_REACHED"})"}; });

    const auto resp = client.execute(CryptoComInstrumentsRequest{});

    EXPECT_EQ(resp.http_status, 429);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

TEST(CryptoComClient, ASuccessGivesItsStatusAndNoDelay) {
    auto client = make_cryptocom_test_client([](const HttpRequest&) { return HttpResponse{200, std::string(fx::INSTRUMENTS)}; });

    const auto resp = client.execute(CryptoComInstrumentsRequest{});

    EXPECT_TRUE(resp.ok);
    EXPECT_EQ(resp.http_status, 200);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

TEST(CryptoComClient, ARetryAfterThatIsNotANumberGivesNoDelay) {
    for (const std::string_view value : {"abc", "-1", "1.5", "Sun, 27 Dec 2026 12:00:00 GMT", "123456789012345678901234567890"}) {
        auto client = make_cryptocom_test_client([value](const HttpRequest&) {
            return HttpResponse{429, R"({"id":1,"method":"public/get-instruments","code":42901,"message":"RATE_LIMIT_REACHED"})", {{"retry-after", std::string(value)}}};
        });
        EXPECT_EQ(client.execute(CryptoComInstrumentsRequest{}).retry_after, std::nullopt) << "'" << value << "'";
    }
}

// A proxy's page is not JSON: the request failure it was, with the status and the delay that the transport delivered.
TEST(CryptoComClient, AProxysPageGivesItsStatusAndItsDelay) {
    auto client = make_cryptocom_test_client([](const HttpRequest&) {
        return HttpResponse{502, "<html>Bad Gateway</html>", {{"retry-after", "3"}}};
    });

    const auto resp = client.execute(CryptoComInstrumentsRequest{});

    EXPECT_FALSE(resp.ok);
    EXPECT_FALSE(resp.result.has_value());
    EXPECT_EQ(resp.http_status, 502);
    EXPECT_EQ(resp.retry_after, std::optional<std::chrono::milliseconds>{std::chrono::milliseconds{3000}});
    ASSERT_EQ(resp.errors.size(), 1u);
    EXPECT_EQ(resp.errors[0].rfind("request failed: ", 0), 0u) << resp.errors[0];
}

TEST(CryptoComClient, ATransportThatThrowsGivesNoStatus) {
    auto client = make_cryptocom_test_client([](const HttpRequest&) -> HttpResponse { throw std::runtime_error("connection refused"); });

    const auto resp = client.execute(CryptoComInstrumentsRequest{});

    EXPECT_EQ(resp.http_status, 0);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

// The parser that is given a status and a parsed body sets the status, and has no headers to read.
TEST(CryptoComClient, TheStatusAndBodyParserSetsTheStatus) {
    const auto resp = parse_cryptocom_response<CryptoComInstrumentsResult>(429, json::parse(R"({"id":1,"method":"public/get-instruments","code":42901,"message":"RATE_LIMIT_REACHED"})"));
    EXPECT_EQ(resp.http_status, 429);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

TEST(CryptoComClient, AssignsUniqueCorrelationIds) {
    std::vector<int64_t> ids;
    auto client = make_cryptocom_test_client([&](const HttpRequest& h) {
        ids.push_back(json::parse(h.body).at("id").get<int64_t>());
        return HttpResponse{200, std::string(fx::USER_BALANCE)};
    });

    client.execute(CryptoComUserBalanceRequest{}, creds());
    client.execute(CryptoComUserBalanceRequest{}, creds());

    ASSERT_EQ(ids.size(), 2u);
    EXPECT_NE(ids[0], ids[1]);
}

// The production constructor hands its HttpTimeouts to the transport. The
// server accepts the connection and never answers; one limit is an hour, so
// only the total limit can end the call. A client that dropped its timeouts
// would wait the default 30 s and name that limit instead (plan curl-timeouts, #56).
TEST(CryptoComClient, ProductionClientHandsItsTimeoutsToTheTransport) {
    const CurlGlobal curl;
    ASSERT_TRUE(curl.ok());
    const SilentListener silent;
    ASSERT_TRUE(silent.listening());
    const HttpTimeouts timeouts{.connect = std::chrono::hours(1), .total = std::chrono::milliseconds(1)};
    CryptoComRestClient client(silent.url("http"), timeouts);

    const auto resp = client.execute(CryptoComInstrumentsRequest{});
    EXPECT_FALSE(resp.ok);
    ASSERT_EQ(resp.errors.size(), 1u);
    EXPECT_NE(resp.errors[0].find("request failed: curl_easy_perform failed: Timeout was reached"), std::string::npos)
        << resp.errors[0];
    EXPECT_NE(resp.errors[0].find("total limit 1 ms"), std::string::npos) << resp.errors[0];
}
