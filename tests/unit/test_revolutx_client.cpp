// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Verifies RevolutXRestClient::execute() through an injected performer (no libcurl, no network): a public request goes out
// unsigned; a private one carries the three X-Revx-* headers, and its signature verifies, with the key's public half, against
// the prehash of exactly what was sent; each kind of answer (a result, a 204, the venue's error, a failure of the transport)
// becomes the response the header promises. The last test is the exception: it points the production client at a
// SilentListener on loopback, to show that its HttpTimeouts reach the transport.

#include "exchange/revolutx/rest_client.hpp"

#include "exchange/common/base64.hpp"

#include "assert_has_value.hpp"
#include "revolutx_account_example_json.hpp"
#include "revolutx_rest_example_json.hpp"
#include "revolutx_test_keys.hpp"
#include "silent_listener.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace exchange::revolutx::rest;
using exchange::revolutx::RevolutXOrderStatus;
using exchange::Side;
namespace fx = revolutx_fixtures;

namespace {

constexpr std::string_view ERROR_JSON =
    R"({"error_id":"7d85b5e7-d0f0-4696-b7b5-a300d0d03a5e","message":"No such pair: BTC-BTC","timestamp":3318215482991})";

RevolutXCredentials test_creds() {
    return RevolutXCredentials{"my-api-key", revolutx_test::ed25519_pem_from_seed(revolutx_test::RFC8032_TEST1_SEED)};
}

std::string_view method_str(const HttpRequest::Method m) {
    switch (m) {
        case HttpRequest::Method::GET:    return "GET";
        case HttpRequest::Method::POST:   return "POST";
        case HttpRequest::Method::PUT:    return "PUT";
        case HttpRequest::Method::DELETE: return "DELETE";
    }
    throw std::logic_error("a method with no name");
}

// Whether the X-Revx-Signature of `sent` is the signature, under the test key, of timestamp + METHOD + path + query + body
// as `sent` holds them. The prehash is put together here, not by the adapter.
bool signature_verifies(const HttpRequest& sent) {
    std::string prehash = sent.headers.at("X-Revx-Timestamp");
    prehash.append(method_str(sent.method)).append(sent.path).append(sent.query).append(sent.body);
    return revolutx_test::ed25519_verifies(test_creds().private_key_pem, prehash,
                                           exchange::base64_decode(sent.headers.at("X-Revx-Signature")));
}

// A client that records the request it is asked to send and answers `status` with `body`.
RevolutXRestClient recording_client(HttpRequest& sent, const int status, const std::string_view body, int* calls = nullptr) {
    return make_revolutx_test_client([&sent, status, text = std::string(body), calls](const HttpRequest& h) {
        sent = h;
        if (calls != nullptr) ++*calls;
        return HttpResponse{status, text};
    });
}

RevolutXPlaceOrderRequest limit_order() {
    RevolutXLimitOrder limit;
    limit.price     = "50000.50";
    limit.base_size = "0.1";
    RevolutXPlaceOrderRequest req;
    req.client_order_id = "3fa85f64-5717-4562-b3fc-2c963f66afa6";
    req.symbol          = "BTC-USD";
    req.side            = Side::Sell;
    req.configuration   = limit;
    return req;
}

} // namespace

// ── Public ────────────────────────────────────────────────────────────────────

TEST(RevolutXClient, APublicRequestGoesOutWithNoHeader) {
    HttpRequest sent;
    auto client = recording_client(sent, 200, fx::PUBLIC_ORDER_BOOK_JSON);

    RevolutXPublicOrderBookRequest req;
    req.symbol = "BTC-USD";
    req.limit  = 3;
    const auto resp = client.execute(req);

    EXPECT_EQ(sent.method, HttpRequest::Method::GET);
    EXPECT_EQ(sent.path, "/api/2.0/public/order-book/BTC-USD");
    EXPECT_EQ(sent.query, "limit=3");
    EXPECT_TRUE(sent.headers.empty());  // no X-Revx-* header, and none of any other kind
    ASSERT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->asks.size(), 3U);
    EXPECT_EQ(resp.result->region, "EEA");
}

TEST(RevolutXClient, APublicErrorCarriesTheVenuesMessage) {
    HttpRequest sent;
    auto client = recording_client(sent, 400, ERROR_JSON);

    RevolutXPublicOrderBookRequest req;
    req.symbol = "BTC-BTC";
    const auto resp = client.execute(req);

    EXPECT_FALSE(resp.ok);
    EXPECT_FALSE(resp.result.has_value());
    EXPECT_EQ(resp.first_error(), "No such pair: BTC-BTC");
}

TEST(RevolutXClient, APublicRequestThatBuildRefusesIsNotSent) {
    HttpRequest sent;
    int         calls = 0;
    auto client = recording_client(sent, 200, fx::PUBLIC_ORDER_BOOK_JSON, &calls);

    const auto resp = client.execute(RevolutXPublicOrderBookRequest{});  // no symbol

    EXPECT_EQ(calls, 0);
    EXPECT_FALSE(resp.ok);
    ASSERT_EQ(resp.errors.size(), 1U);
    EXPECT_EQ(resp.errors[0], "request failed: RevolutXPublicOrderBookRequest: symbol is required and is empty");
}

// ── Private: signing ──────────────────────────────────────────────────────────

TEST(RevolutXClient, APrivateGetCarriesTheThreeHeadersAndItsSignatureVerifies) {
    HttpRequest sent;
    auto client = recording_client(sent, 200, fx::BALANCES_JSON);

    const auto resp = client.execute(RevolutXBalancesRequest{}, test_creds());

    EXPECT_EQ(sent.path, "/api/1.0/balances");
    EXPECT_EQ(sent.headers.size(), 3U);
    EXPECT_EQ(sent.headers.at("X-Revx-API-Key"), "my-api-key");
    EXPECT_EQ(sent.headers.at("X-Revx-Timestamp").size(), 13U);  // milliseconds
    EXPECT_TRUE(signature_verifies(sent));
    ASSERT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->balances.size(), 3U);
}

TEST(RevolutXClient, TheSignatureCoversTheQueryThatIsSent) {
    HttpRequest sent;
    auto client = recording_client(sent, 200, fx::ACTIVE_ORDERS_JSON);

    RevolutXActiveOrdersRequest req;
    req.symbols      = {"BTC-USD", "ETH-USD"};
    req.order_states.push_back(RevolutXOrderStatus::New);
    const auto resp  = client.execute(req, test_creds());

    EXPECT_EQ(sent.query, "symbols=BTC-USD%2CETH-USD&order_states=new");
    EXPECT_TRUE(signature_verifies(sent));

    // The same signature is not one for the request without its query.
    HttpRequest without_query = sent;
    without_query.query.clear();
    EXPECT_FALSE(signature_verifies(without_query));
    EXPECT_TRUE(resp.ok);
}

TEST(RevolutXClient, TheSignedBodyIsTheBodySentByteForByte) {
    HttpRequest sent;
    auto client = recording_client(sent, 200, fx::PLACE_ORDER_JSON);

    const auto req  = limit_order();
    const auto resp = client.execute(req, test_creds());

    EXPECT_EQ(sent.method, HttpRequest::Method::POST);
    EXPECT_EQ(sent.path, "/api/1.0/orders");
    EXPECT_EQ(sent.body, req.build().body);  // what build() made is what goes out
    EXPECT_EQ(sent.headers.at("Content-Type"), "application/json");
    EXPECT_TRUE(signature_verifies(sent));

    // One changed byte of the body is another message.
    HttpRequest altered = sent;
    altered.body.back() = ' ';
    EXPECT_FALSE(signature_verifies(altered));

    ASSERT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->venue_order_id, "7a52e92e-8639-4fe1-abaa-68d3a2d5234b");
    EXPECT_EQ(resp.result->state, RevolutXOrderStatus::New);
}

TEST(RevolutXClient, EveryCallIsSignedAfresh) {
    std::vector<HttpRequest> sent;
    auto client = make_revolutx_test_client([&sent](const HttpRequest& h) {
        sent.push_back(h);
        return HttpResponse{200, std::string(fx::BALANCES_JSON)};
    });

    EXPECT_TRUE(client.execute(RevolutXBalancesRequest{}, test_creds()).ok);
    EXPECT_TRUE(client.execute(RevolutXBalancesRequest{}, test_creds()).ok);

    ASSERT_EQ(sent.size(), 2U);
    EXPECT_TRUE(signature_verifies(sent[0]));
    EXPECT_TRUE(signature_verifies(sent[1]));
}

// ── Private: answers ──────────────────────────────────────────────────────────

TEST(RevolutXClient, ACancelAnswered204WithNoBodyIsOk) {
    HttpRequest sent;
    auto client = recording_client(sent, 204, "");

    RevolutXCancelOrderRequest req;
    req.venue_order_id = "7a52e92e-8639-4fe1-abaa-68d3a2d5234b";
    const auto resp    = client.execute(req, test_creds());

    EXPECT_EQ(sent.method, HttpRequest::Method::DELETE);
    EXPECT_EQ(sent.path, "/api/1.0/orders/7a52e92e-8639-4fe1-abaa-68d3a2d5234b");
    EXPECT_FALSE(sent.headers.contains("Content-Type"));
    EXPECT_TRUE(signature_verifies(sent));
    EXPECT_TRUE(resp.ok);
    EXPECT_TRUE(resp.errors.empty());
    EXPECT_TRUE(resp.result.has_value());
}

TEST(RevolutXClient, CancelAllIsADeleteOfOrders) {
    HttpRequest sent;
    auto client = recording_client(sent, 204, "");

    const auto resp = client.execute(RevolutXCancelAllOrdersRequest{}, test_creds());

    EXPECT_EQ(sent.method, HttpRequest::Method::DELETE);
    EXPECT_EQ(sent.path, "/api/1.0/orders");
    EXPECT_TRUE(signature_verifies(sent));
    EXPECT_TRUE(resp.ok);
}

TEST(RevolutXClient, AReplaceIsASignedPutWithAJsonBody) {
    HttpRequest sent;
    auto client = recording_client(sent, 200, fx::PLACE_ORDER_JSON);

    RevolutXReplaceOrderRequest req;
    req.venue_order_id  = "0c1d2e3f-8639-4fe1-abaa-68d3a2d5234b";
    req.client_order_id = "3fa85f64-5717-4562-b3fc-2c963f66afa6";
    req.price           = "120000.50";
    const auto resp     = client.execute(req, test_creds());

    EXPECT_EQ(sent.method, HttpRequest::Method::PUT);
    EXPECT_EQ(sent.path, "/api/1.0/orders/0c1d2e3f-8639-4fe1-abaa-68d3a2d5234b");
    EXPECT_EQ(sent.query, "");
    EXPECT_EQ(sent.body, R"({"client_order_id":"3fa85f64-5717-4562-b3fc-2c963f66afa6","price":"120000.50"})");
    EXPECT_EQ(sent.headers.at("Content-Type"), "application/json");
    EXPECT_TRUE(signature_verifies(sent));
    ASSERT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->venue_order_id, "7a52e92e-8639-4fe1-abaa-68d3a2d5234b");  // the replacement's, not the one in the path
    EXPECT_EQ(resp.result->state, RevolutXOrderStatus::New);
}

TEST(RevolutXClient, AReplaceOfAnOrderTheVenueDoesNotKnowIsNotOk) {
    HttpRequest sent;
    int         calls = 0;
    auto client = recording_client(sent, 404, ERROR_JSON, &calls);

    RevolutXReplaceOrderRequest req;
    req.venue_order_id  = "abc-123";
    req.client_order_id = "3fa85f64-5717-4562-b3fc-2c963f66afa6";
    const auto resp     = client.execute(req, test_creds());

    EXPECT_EQ(calls, 1);
    EXPECT_FALSE(resp.ok);
    EXPECT_FALSE(resp.result.has_value());
    EXPECT_EQ(resp.errors, (std::vector<std::string>{"No such pair: BTC-BTC", "HTTP 404",
                                                     "error_id 7d85b5e7-d0f0-4696-b7b5-a300d0d03a5e"}));
}

TEST(RevolutXClient, A400WithTheErrorObjectIsNotOkAndCarriesItsMessage) {
    HttpRequest sent;
    auto client = recording_client(sent, 400, ERROR_JSON);

    const auto resp = client.execute(limit_order(), test_creds());

    EXPECT_FALSE(resp.ok);
    EXPECT_FALSE(resp.result.has_value());
    EXPECT_EQ(resp.errors, (std::vector<std::string>{"No such pair: BTC-BTC", "HTTP 400",
                                                     "error_id 7d85b5e7-d0f0-4696-b7b5-a300d0d03a5e"}));
}

TEST(RevolutXClient, A409IsATimestampOutOfRange) {
    HttpRequest sent;
    auto client = recording_client(
        sent, 409, R"({"error_id":"e","message":"Request timestamp is in the future","timestamp":1})");

    const auto resp = client.execute(RevolutXBalancesRequest{}, test_creds());

    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.first_error(), "Request timestamp is in the future");
    EXPECT_EQ(resp.errors.at(1), "HTTP 409");
}

TEST(RevolutXClient, A429IsReportedAndNotRetried) {
    HttpRequest sent;
    int         calls = 0;
    auto client = recording_client(sent, 429, R"({"error_id":"e","message":"Too many requests","timestamp":1})", &calls);

    const auto resp = client.execute(RevolutXBalancesRequest{}, test_creds());

    EXPECT_EQ(calls, 1);
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.first_error(), "Too many requests");
    EXPECT_EQ(resp.errors.at(1), "HTTP 429");
}

// The venue's 429 carries Retry-After in milliseconds. The caller reads the status and the delay as fields, and the errors
// are the texts they were.
TEST(RevolutXClient, A429GivesItsStatusAndTheDelayTheVenueAskedFor) {
    auto client = make_revolutx_test_client([](const HttpRequest&) {
        return HttpResponse{429, R"({"error_id":"e","message":"Too many requests","timestamp":1})", {{"retry-after", "1500"}}};
    });

    const auto resp = client.execute(RevolutXBalancesRequest{}, test_creds());

    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.http_status, 429);
    EXPECT_EQ(resp.retry_after, std::optional<std::chrono::milliseconds>{std::chrono::milliseconds{1500}});
    EXPECT_EQ(resp.errors, (std::vector<std::string>{"Too many requests", "HTTP 429", "error_id e"}));
}

TEST(RevolutXClient, A429WithoutTheHeaderGivesNoDelay) {
    HttpRequest sent;
    auto client = recording_client(sent, 429, R"({"error_id":"e","message":"Too many requests","timestamp":1})");

    const auto resp = client.execute(RevolutXBalancesRequest{}, test_creds());

    EXPECT_EQ(resp.http_status, 429);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

TEST(RevolutXClient, ASuccessGivesItsStatusAndNoDelay) {
    HttpRequest sent;
    auto client = recording_client(sent, 200, fx::BALANCES_JSON);

    const auto resp = client.execute(RevolutXBalancesRequest{}, test_creds());

    EXPECT_TRUE(resp.ok);
    EXPECT_EQ(resp.http_status, 200);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

// A proxy's page is not the venue's JSON: the status and the delay are still the caller's to read.
TEST(RevolutXClient, AProxysPageGivesItsStatusAndItsDelay) {
    auto client = make_revolutx_test_client([](const HttpRequest&) {
        return HttpResponse{502, "<html>Bad Gateway</html>", {{"retry-after", "250"}}};
    });

    const auto resp = client.execute(RevolutXBalancesRequest{}, test_creds());

    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.http_status, 502);
    EXPECT_EQ(resp.retry_after, std::optional<std::chrono::milliseconds>{std::chrono::milliseconds{250}});
    EXPECT_EQ(resp.errors, (std::vector<std::string>{"HTTP 502: <html>Bad Gateway</html>"}));
}

TEST(RevolutXClient, A500ThatIsNotJsonIsReportedAsItsText) {
    HttpRequest sent;
    auto client = recording_client(sent, 500, "Something went wrong!");

    const auto resp = client.execute(RevolutXBalancesRequest{}, test_creds());

    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.errors, (std::vector<std::string>{"HTTP 500: Something went wrong!"}));
}

TEST(RevolutXClient, A200ThatIsNotTheExpectedJsonIsARequestFailure) {
    HttpRequest sent;
    auto client = recording_client(sent, 200, "<html>");

    const auto resp = client.execute(RevolutXBalancesRequest{}, test_creds());

    EXPECT_FALSE(resp.ok);
    EXPECT_FALSE(resp.result.has_value());
    ASSERT_EQ(resp.errors.size(), 1U);
    EXPECT_EQ(resp.errors[0].rfind("request failed: ", 0), 0U) << resp.errors[0];
    EXPECT_EQ(resp.http_status, 200) << "the transport did answer";
}

TEST(RevolutXClient, AFailureOfTheTransportIsARequestFailure) {
    auto client = make_revolutx_test_client([](const HttpRequest&) -> HttpResponse {
        throw std::runtime_error("curl_easy_perform failed: Couldn't connect to server");
    });

    const auto resp = client.execute(RevolutXBalancesRequest{}, test_creds());

    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.errors, (std::vector<std::string>{"request failed: curl_easy_perform failed: Couldn't connect to server"}));
    EXPECT_EQ(resp.http_status, 0) << "no HTTP response came";
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

// ── Private: what is refused before anything is sent ──────────────────────────

TEST(RevolutXClient, CredentialsThatAreRefusedSendNothing) {
    HttpRequest sent;
    int         calls = 0;
    auto client = recording_client(sent, 200, fx::BALANCES_JSON, &calls);

    const auto no_key = client.execute(RevolutXBalancesRequest{}, RevolutXCredentials{"", test_creds().private_key_pem});
    EXPECT_FALSE(no_key.ok);
    ASSERT_EQ(no_key.errors.size(), 1U);
    EXPECT_NE(no_key.errors[0].find("API key is empty"), std::string::npos) << no_key.errors[0];

    const auto bad_pem = client.execute(RevolutXBalancesRequest{}, RevolutXCredentials{"my-api-key", "not a key"});
    EXPECT_FALSE(bad_pem.ok);
    ASSERT_EQ(bad_pem.errors.size(), 1U);
    EXPECT_NE(bad_pem.errors[0].find("not a PEM private key"), std::string::npos) << bad_pem.errors[0];

    EXPECT_EQ(calls, 0);
}

TEST(RevolutXClient, AnOrderThatBuildRefusesIsNotSent) {
    HttpRequest sent;
    int         calls = 0;
    auto client = recording_client(sent, 200, fx::PLACE_ORDER_JSON, &calls);

    auto req = limit_order();
    req.client_order_id.clear();
    const auto resp = client.execute(req, test_creds());

    EXPECT_EQ(calls, 0);
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.errors,
              (std::vector<std::string>{"request failed: RevolutXPlaceOrderRequest: client_order_id is required and is empty"}));
}

// ── Timeouts ──────────────────────────────────────────────────────────────────

// The production client's limits reach its transport: a total of 1 ms ends a call to a server that never answers, and the error
// names that limit. A client that dropped them would wait the default 30 s and name that limit instead.
TEST(RevolutXClient, ProductionClientHandsItsTimeoutsToTheTransport) {
    const CurlGlobal curl;
    ASSERT_TRUE(curl.ok());
    const SilentListener silent;
    ASSERT_TRUE(silent.listening());
    const HttpTimeouts timeouts{.connect = std::chrono::hours(1), .total = std::chrono::milliseconds(1)};
    RevolutXRestClient client(silent.url("http"), timeouts);

    const auto resp = client.execute(RevolutXPublicTickersRequest{});
    EXPECT_FALSE(resp.ok);
    ASSERT_EQ(resp.errors.size(), 1U);
    EXPECT_NE(resp.errors[0].find("request failed: curl_easy_perform failed: Timeout was reached"), std::string::npos)
        << resp.errors[0];
    EXPECT_NE(resp.errors[0].find("total limit 1 ms"), std::string::npos) << resp.errors[0];
}
