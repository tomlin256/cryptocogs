// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Verifies CoinbaseRestClient::execute() end-to-end via an injected mock HTTP
// performer (no libcurl, no network): public round-trips, the four CB-ACCESS-*
// signing headers on private calls, POST-body signing, status->error mapping,
// and transport-exception folding. The exception is the last test: it makes the
// production client talk to a SilentListener on loopback, to show that its
// HttpTimeouts reach the transport (plan curl-timeouts).

#include "exchange/coinbase/rest_client.hpp"
#include "assert_has_value.hpp"
#include "coinbase_rest_example_json.hpp"
#include "coinbase_account_example_json.hpp"
#include "silent_listener.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace exchange::coinbase;        // Side, OrderType, TimeInForce
using namespace exchange::coinbase::rest;  // client + request types
namespace fx = coinbase_fixtures;

namespace {

std::string method_str(HttpRequest::Method m) {
    switch (m) {
        case HttpRequest::Method::GET:    return "GET";
        case HttpRequest::Method::POST:   return "POST";
        case HttpRequest::Method::PUT:    return "PUT";
        case HttpRequest::Method::DELETE: return "DELETE";
    }
    return "GET";
}

std::string request_path(const HttpRequest& h) {
    return h.query.empty() ? h.path : h.path + "?" + h.query;
}

CoinbaseCredentials test_creds() {
    // api_secret must be valid base64 (CoinbaseAuth base64-decodes it).
    return CoinbaseCredentials{"my-key", "dGVzdHNlY3JldGtleQ==", "my-pass"};
}

} // namespace

// ── Public ────────────────────────────────────────────────────────────────────

TEST(CoinbaseClient, PublicServerTime_RoundTripUnsigned) {
    HttpRequest captured;
    auto client = make_coinbase_test_client([&](const HttpRequest& h) {
        captured = h;
        return HttpResponse{200, std::string(fx::TIME_JSON)};
    });

    auto resp = client.execute(CoinbaseServerTimeRequest{});

    EXPECT_EQ(captured.method, HttpRequest::Method::GET);
    EXPECT_EQ(captured.path, "/time");
    // Public requests are not signed.
    EXPECT_EQ(captured.headers.find("CB-ACCESS-KEY"), captured.headers.end());
    ASSERT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_DOUBLE_EQ(resp.result->epoch, 1781887413.188);
}

// ── Private signing ────────────────────────────────────────────────────────────

TEST(CoinbaseClient, PrivateAccounts_SignsAllFourHeaders) {
    const auto creds = test_creds();
    HttpRequest captured;
    auto client = make_coinbase_test_client([&](const HttpRequest& h) {
        captured = h;
        return HttpResponse{200, std::string(fx::ACCOUNTS_JSON)};
    });

    auto resp = client.execute(CoinbaseAccountsRequest{}, creds);

    EXPECT_EQ(captured.headers.at("CB-ACCESS-KEY"), "my-key");
    EXPECT_EQ(captured.headers.at("CB-ACCESS-PASSPHRASE"), "my-pass");
    const std::string ts = captured.headers.at("CB-ACCESS-TIMESTAMP");
    EXPECT_FALSE(ts.empty());
    // CB-ACCESS-SIGN must match the prehash the client actually sent.
    EXPECT_EQ(captured.headers.at("CB-ACCESS-SIGN"),
              detail::coinbase_sign(creds.api_secret, ts, method_str(captured.method),
                                    request_path(captured), captured.body));
    ASSERT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->accounts.size(), 2u);
}

TEST(CoinbaseClient, PlaceOrder_PostBodySignedWithJsonContentType) {
    const auto creds = test_creds();
    HttpRequest captured;
    auto client = make_coinbase_test_client([&](const HttpRequest& h) {
        captured = h;
        return HttpResponse{200, std::string(fx::ORDER_OPEN_JSON)};
    });

    CoinbasePlaceOrderRequest req;
    req.product_id    = "BTC-USD";
    req.side          = Side::Buy;
    req.type          = OrderType::Limit;
    req.price         = "30000.00";
    req.size          = "0.01";
    req.time_in_force = TimeInForce::GTC;

    auto resp = client.execute(req, creds);

    EXPECT_EQ(captured.method, HttpRequest::Method::POST);
    EXPECT_EQ(captured.path, "/orders");
    EXPECT_EQ(captured.headers.at("Content-Type"), "application/json");
    EXPECT_FALSE(captured.body.empty());
    const std::string ts = captured.headers.at("CB-ACCESS-TIMESTAMP");
    EXPECT_EQ(captured.headers.at("CB-ACCESS-SIGN"),
              detail::coinbase_sign(creds.api_secret, ts, "POST", "/orders", captured.body));
    ASSERT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->id, "d0c5a4f3-0000-4000-8000-000000000010");
}

TEST(CoinbaseClient, CancelOrder_DeleteWithBareStringResult) {
    const auto creds = test_creds();
    HttpRequest captured;
    auto client = make_coinbase_test_client([&](const HttpRequest& h) {
        captured = h;
        return HttpResponse{200, std::string(fx::CANCEL_ONE_JSON)};
    });

    CoinbaseCancelOrderRequest req;
    req.order_id = "d0c5a4f3-0000-4000-8000-000000000010";
    auto resp = client.execute(req, creds);

    EXPECT_EQ(captured.method, HttpRequest::Method::DELETE);
    EXPECT_EQ(captured.path, "/orders/d0c5a4f3-0000-4000-8000-000000000010");
    ASSERT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->order_id, "d0c5a4f3-0000-4000-8000-000000000010");
}

// ── Error handling ─────────────────────────────────────────────────────────────

TEST(CoinbaseClient, ErrorStatus_MapsMessageToEnvelopeError) {
    const auto creds = test_creds();
    auto client = make_coinbase_test_client([&](const HttpRequest&) {
        return HttpResponse{401, std::string(R"({"message":"Invalid API Key"})")};
    });

    auto resp = client.execute(CoinbaseAccountsRequest{}, creds);

    EXPECT_FALSE(resp.ok);
    EXPECT_FALSE(resp.result.has_value());
    ASSERT_EQ(resp.errors.size(), 1u);
    EXPECT_EQ(resp.errors[0], "Invalid API Key");
}

TEST(CoinbaseClient, TransportException_FoldsIntoEnvelope) {
    auto client = make_coinbase_test_client([&](const HttpRequest&) -> HttpResponse {
        throw std::runtime_error("connection refused");
    });

    auto resp = client.execute(CoinbaseServerTimeRequest{});

    EXPECT_FALSE(resp.ok);
    ASSERT_FALSE(resp.errors.empty());
    EXPECT_NE(resp.errors[0].find("connection refused"), std::string::npos);
}

// ── The HTTP status and Retry-After ───────────────────────────────────────────
//
// The venue documents no Retry-After header, so one that arrives is read as seconds (RFC 9110).

TEST(CoinbaseClient, A429GivesItsStatusAndTheDelayInSeconds) {
    auto client = make_coinbase_test_client([](const HttpRequest&) {
        return HttpResponse{429, R"({"message":"Rate limit exceeded"})", {{"retry-after", "2"}}};
    });

    const auto resp = client.execute(CoinbaseServerTimeRequest{});

    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.http_status, 429);
    EXPECT_EQ(resp.retry_after, std::optional<std::chrono::milliseconds>{std::chrono::milliseconds{2000}});
    EXPECT_EQ(resp.first_error(), "Rate limit exceeded");
}

TEST(CoinbaseClient, A429WithoutTheHeaderGivesNoDelay) {
    auto client = make_coinbase_test_client([](const HttpRequest&) { return HttpResponse{429, R"({"message":"Rate limit exceeded"})"}; });

    const auto resp = client.execute(CoinbaseServerTimeRequest{});

    EXPECT_EQ(resp.http_status, 429);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

TEST(CoinbaseClient, ASuccessGivesItsStatusAndNoDelay) {
    auto client = make_coinbase_test_client([](const HttpRequest&) { return HttpResponse{200, std::string(fx::TIME_JSON)}; });

    const auto resp = client.execute(CoinbaseServerTimeRequest{});

    EXPECT_TRUE(resp.ok);
    EXPECT_EQ(resp.http_status, 200);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

TEST(CoinbaseClient, ARetryAfterThatIsNotANumberGivesNoDelay) {
    for (const std::string_view value : {"abc", "-1", "1.5", "Sun, 27 Dec 2026 12:00:00 GMT", "123456789012345678901234567890"}) {
        auto client = make_coinbase_test_client([value](const HttpRequest&) {
            return HttpResponse{429, R"({"message":"Rate limit exceeded"})", {{"retry-after", std::string(value)}}};
        });
        EXPECT_EQ(client.execute(CoinbaseServerTimeRequest{}).retry_after, std::nullopt) << "'" << value << "'";
    }
}

// A proxy's page is not JSON: the request failure it was, with the status and the delay that the transport delivered.
TEST(CoinbaseClient, AProxysPageGivesItsStatusAndItsDelay) {
    auto client = make_coinbase_test_client([](const HttpRequest&) {
        return HttpResponse{502, "<html>Bad Gateway</html>", {{"retry-after", "3"}}};
    });

    const auto resp = client.execute(CoinbaseServerTimeRequest{});

    EXPECT_FALSE(resp.ok);
    EXPECT_FALSE(resp.result.has_value());
    EXPECT_EQ(resp.http_status, 502);
    EXPECT_EQ(resp.retry_after, std::optional<std::chrono::milliseconds>{std::chrono::milliseconds{3000}});
    ASSERT_EQ(resp.errors.size(), 1u);
    EXPECT_EQ(resp.errors[0].rfind("request failed: ", 0), 0u) << resp.errors[0];
}

TEST(CoinbaseClient, ATransportThatThrowsGivesNoStatus) {
    auto client = make_coinbase_test_client([](const HttpRequest&) -> HttpResponse { throw std::runtime_error("connection refused"); });

    const auto resp = client.execute(CoinbaseServerTimeRequest{});

    EXPECT_EQ(resp.http_status, 0);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

// The parser that is given a status and a parsed body sets the status, and has no headers to read.
TEST(CoinbaseClient, TheStatusAndBodyParserSetsTheStatus) {
    const auto resp = parse_coinbase_response<CoinbaseServerTime>(429, json::parse(R"({"message":"Rate limit exceeded"})"));
    EXPECT_EQ(resp.http_status, 429);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

// ── User-Agent (Coinbase rejects requests without one) ───────────────────────

TEST(CoinbaseClient, PublicRequest_SetsDefaultUserAgent) {
    HttpRequest captured;
    auto client = make_coinbase_test_client([&](const HttpRequest& h) {
        captured = h;
        return HttpResponse{200, std::string(fx::TIME_JSON)};
    });

    client.execute(CoinbaseServerTimeRequest{});
    EXPECT_EQ(captured.headers.at("User-Agent"), "cryptocogs");
}

TEST(CoinbaseClient, PrivateRequest_SetsDefaultUserAgent) {
    HttpRequest captured;
    auto client = make_coinbase_test_client([&](const HttpRequest& h) {
        captured = h;
        return HttpResponse{200, std::string(fx::ACCOUNTS_JSON)};
    });

    client.execute(CoinbaseAccountsRequest{}, test_creds());
    EXPECT_EQ(captured.headers.at("User-Agent"), "cryptocogs");
}

// The production constructor hands its HttpTimeouts to the transport. The
// server accepts the connection and never answers; one limit is an hour, so
// only the total limit can end the call. A client that dropped its timeouts
// would wait the default 30 s and name that limit instead (plan curl-timeouts, #56).
TEST(CoinbaseClient, ProductionClientHandsItsTimeoutsToTheTransport) {
    const CurlGlobal curl;
    ASSERT_TRUE(curl.ok());
    const SilentListener silent;
    ASSERT_TRUE(silent.listening());
    const HttpTimeouts timeouts{.connect = std::chrono::hours(1), .total = std::chrono::milliseconds(1)};
    CoinbaseRestClient client(silent.url("http"), timeouts);

    const auto resp = client.execute(CoinbaseServerTimeRequest{});
    EXPECT_FALSE(resp.ok);
    ASSERT_EQ(resp.errors.size(), 1u);
    EXPECT_NE(resp.errors[0].find("request failed: curl_easy_perform failed: Timeout was reached"), std::string::npos)
        << resp.errors[0];
    EXPECT_NE(resp.errors[0].find("total limit 1 ms"), std::string::npos) << resp.errors[0];
}
