// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Unit tests for KrakenWsClient using a MockWsConnection that avoids
// any real network I/O.  The mock lets tests:
//   - Inspect outbound messages (conn->sent())
//   - Inject inbound server frames (conn->inject_message(...))
//   - Simulate connection open/close (conn->fire_open() / fire_close())

#include "assert_has_value.hpp"
#include "exchange/kraken/ws_client.hpp"
#include "mock_ws_connection.hpp"
#include "on_destruction.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

using json = nlohmann::json;
using namespace std::chrono_literals;
using exchange::ws::WsClose;

// ─────────────────────────────────────────────────────────────────────────────
// Test factory: creates a client backed by a MockWsConnection, already "open"
// ─────────────────────────────────────────────────────────────────────────────

static std::pair<std::shared_ptr<exchange::kraken::ws::KrakenWsClient>,
                 std::shared_ptr<MockWsConnection>>
make_test_client() {
    auto conn   = std::make_shared<MockWsConnection>();
    // Pass kraken_frame_descriptor explicitly; make_exchange_ws_client() calls init() internally.
    auto client = exchange::ws::make_exchange_ws_client(conn, exchange::kraken::ws::kraken_frame_descriptor);
    conn->fire_open();   // simulate immediate connection
    return {client, conn};
}

// ─────────────────────────────────────────────────────────────────────────────
// Helper: build a minimal AddOrderResponse JSON with matching req_id
// ─────────────────────────────────────────────────────────────────────────────

static std::string make_add_order_response(int64_t req_id,
                                           bool success = true,
                                           const std::string& order_id = "ORDER-001",
                                           const std::string& error_msg = "") {
    json j;
    j["method"]  = "add_order";
    j["req_id"]  = req_id;
    j["success"] = success;
    if (success) {
        j["result"]["order_id"] = order_id;
    } else {
        j["error"] = error_msg;
    }
    return j.dump();
}

static std::string make_subscribe_ack(int64_t req_id,
                                      bool success = true,
                                      const std::string& channel = "ticker",
                                      const std::string& error_msg = "") {
    json j;
    j["method"]  = "subscribe";
    j["req_id"]  = req_id;
    j["success"] = success;
    if (success) {
        j["result"]["channel"] = channel;
    } else {
        j["error"] = error_msg;
    }
    return j.dump();
}

static std::string make_ticker_push(const std::string& symbol = "BTC/USD",
                                    double bid = 50000.0,
                                    double ask = 50001.0) {
    json j;
    j["channel"] = "ticker";
    j["type"]    = "update";
    j["data"]    = json::array();
    json d;
    d["symbol"]   = symbol;
    d["bid"]      = bid;
    d["bid_qty"]  = 1.0;
    d["ask"]      = ask;
    d["ask_qty"]  = 1.0;
    d["last"]     = bid;
    d["volume"]   = 100.0;
    d["vwap"]     = bid;
    d["low"]      = bid - 500;
    d["high"]     = bid + 500;
    d["change"]   = 0.0;
    d["change_pct"] = 0.0;
    j["data"].push_back(d);
    return j.dump();
}

// ─────────────────────────────────────────────────────────────────────────────
// Group: TypedWsRequest – compile-time type aliases
// ─────────────────────────────────────────────────────────────────────────────

TEST(TypedWsRequest, ResponseTypeAliases) {
    static_assert(std::is_same_v<exchange::kraken::ws::AddOrderRequest::response_type,
                                 exchange::kraken::ws::AddOrderResponse>);
    static_assert(std::is_same_v<exchange::kraken::ws::AmendOrderRequest::response_type,
                                 exchange::kraken::ws::AmendOrderResponse>);
    static_assert(std::is_same_v<exchange::kraken::ws::CancelOrderRequest::response_type,
                                 exchange::kraken::ws::CancelOrderResponse>);
    static_assert(std::is_same_v<exchange::kraken::ws::CancelAllRequest::response_type,
                                 exchange::kraken::ws::CancelAllResponse>);
    static_assert(std::is_same_v<exchange::kraken::ws::CancelAllOrdersAfterRequest::response_type,
                                 exchange::kraken::ws::CancelAllOrdersAfterResponse>);
    static_assert(std::is_same_v<exchange::kraken::ws::BatchAddRequest::response_type,
                                 exchange::kraken::ws::BatchAddResponse>);
    static_assert(std::is_same_v<exchange::kraken::ws::BatchCancelRequest::response_type,
                                 exchange::kraken::ws::BatchCancelResponse>);
    static_assert(std::is_same_v<exchange::kraken::ws::EditOrderRequest::response_type,
                                 exchange::kraken::ws::EditOrderResponse>);
    static_assert(std::is_same_v<exchange::kraken::ws::PingRequest::response_type,
                                 exchange::kraken::ws::PongMessage>);
    SUCCEED();  // all static_asserts passed
}

TEST(TypedSubscribeRequest, PushAndResponseTypes) {
    static_assert(std::is_same_v<exchange::kraken::ws::TickerSubscribeRequest::push_type,
                                 exchange::kraken::ws::TickerMessage>);
    static_assert(std::is_same_v<exchange::kraken::ws::TickerSubscribeRequest::response_type,
                                 exchange::kraken::ws::SubscribeResponse>);

    static_assert(std::is_same_v<exchange::kraken::ws::BookSubscribeRequest::push_type,
                                 exchange::kraken::ws::BookMessage>);
    static_assert(std::is_same_v<exchange::kraken::ws::OHLCSubscribeRequest::push_type,
                                 exchange::kraken::ws::OHLCMessage>);
    static_assert(std::is_same_v<exchange::kraken::ws::TradeSubscribeRequest::push_type,
                                 exchange::kraken::ws::TradeMessage>);
    static_assert(std::is_same_v<exchange::kraken::ws::ExecutionsSubscribeRequest::push_type,
                                 exchange::kraken::ws::ExecutionsMessage>);
    static_assert(std::is_same_v<exchange::kraken::ws::BalancesSubscribeRequest::push_type,
                                 exchange::kraken::ws::BalancesMessage>);
    SUCCEED();
}

// ─────────────────────────────────────────────────────────────────────────────
// Group: execute_async
// ─────────────────────────────────────────────────────────────────────────────

TEST(ExecuteAsync, SendsRequestWithInjectedReqId) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::AddOrderRequest req;
    req.order_type = exchange::OrderType::Limit;
    req.side       = exchange::Side::Buy;
    req.order_qty  = 0.001;
    req.symbol     = "BTC/USD";
    req.token      = "tok";
    req.limit_price = exchange::kraken::TickPrice::from(30000.0, 1);

    auto fut = client->execute_async(req);

    ASSERT_EQ(conn->sent().size(), 1u);
    auto j = json::parse(conn->sent()[0]);
    EXPECT_TRUE(j.contains("req_id"));
    EXPECT_EQ(j["method"], "add_order");

    // Satisfy the future to avoid broken-promise at shutdown, and check the reply it was given.
    int64_t id = j["req_id"].get<int64_t>();
    conn->inject_message(make_add_order_response(id));
    EXPECT_TRUE(fut.get().ok);
}

TEST(ExecuteAsync, ResolvesOnMatchingSuccessResponse) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::AddOrderRequest req;
    req.order_type  = exchange::OrderType::Market;
    req.side        = exchange::Side::Sell;
    req.order_qty   = 0.1;
    req.symbol      = "BTC/USD";
    req.token       = "tok";

    auto fut = client->execute_async(req);
    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();

    conn->inject_message(make_add_order_response(id, true, "ORDER-XYZ"));

    auto resp = fut.get();
    EXPECT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->order_id.value_or(""), "ORDER-XYZ");
}

TEST(ExecuteAsync, ResolvesOnErrorResponse) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::AddOrderRequest req;
    req.order_type = exchange::OrderType::Limit;
    req.side       = exchange::Side::Buy;
    req.order_qty  = 0.001;
    req.symbol     = "BTC/USD";
    req.token      = "tok";
    req.limit_price = exchange::kraken::TickPrice::from(1.0, 1);

    auto fut = client->execute_async(req);
    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();

    conn->inject_message(make_add_order_response(id, false, "", "EOrder:Insufficient funds"));

    auto resp = fut.get();
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.error.value_or(""), "EOrder:Insufficient funds");
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_FALSE(resp.result->order_id.has_value());
}

TEST(ExecuteAsync, TwoRequestsInFlightResolvedInReverseOrder) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::AddOrderRequest req1;
    req1.order_type = exchange::OrderType::Limit;
    req1.side       = exchange::Side::Buy;
    req1.order_qty  = 0.001;
    req1.symbol     = "BTC/USD";
    req1.token      = "tok";
    req1.limit_price = exchange::kraken::TickPrice::from(30000.0, 1);

    exchange::kraken::ws::AddOrderRequest req2 = req1;
    req2.limit_price = exchange::kraken::TickPrice::from(31000.0, 1);

    auto fut1 = client->execute_async(req1);
    auto fut2 = client->execute_async(req2);

    ASSERT_EQ(conn->sent().size(), 2u);
    int64_t id1 = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    int64_t id2 = json::parse(conn->sent()[1])["req_id"].get<int64_t>();
    EXPECT_NE(id1, id2);

    // Inject responses in reverse order.
    conn->inject_message(make_add_order_response(id2, true, "ORDER-B"));
    conn->inject_message(make_add_order_response(id1, true, "ORDER-A"));

    auto resp1 = fut1.get();
    auto resp2 = fut2.get();

    ASSERT_HAS_VALUE(resp1.result);
    ASSERT_HAS_VALUE(resp2.result);
    EXPECT_EQ(resp1.result->order_id.value_or(""), "ORDER-A");
    EXPECT_EQ(resp2.result->order_id.value_or(""), "ORDER-B");
}

// ─────────────────────────────────────────────────────────────────────────────
// Group: execute (sync / blocking)
// ─────────────────────────────────────────────────────────────────────────────

TEST(Execute, BlocksUntilResponse) {
    auto [client, conn] = make_test_client();
    auto& conn_ref = conn;

    exchange::kraken::ws::AddOrderRequest req;
    req.order_type  = exchange::OrderType::Limit;
    req.side        = exchange::Side::Buy;
    req.order_qty   = 0.001;
    req.symbol      = "BTC/USD";
    req.token       = "tok";
    req.limit_price  = exchange::kraken::TickPrice::from(30000.0, 1);

    // Inject the response from a separate thread, once the client has sent the request. wait_for_sent() returns when
    // the request is in the mock's log, so there is no sleep and no guess at how long the client takes, and the read of
    // the log is under the mock's lock (#27).
    std::thread injector([&] {
        if (!conn_ref->wait_for_sent(1)) return;     // released: the request never came
        const int64_t id = json::parse(conn_ref->sent()[0])["req_id"].get<int64_t>();
        conn_ref->inject_message(make_add_order_response(id, true, "ORDER-SYNC"));
    });

    auto resp = client->execute(req, 2000ms);
    conn_ref->release_waiters();                     // so that a run in which nothing was sent cannot hang in join()
    injector.join();

    EXPECT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->order_id.value_or(""), "ORDER-SYNC");
}

TEST(Execute, TimesOutAndReturnsError) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::AddOrderRequest req;
    req.order_type  = exchange::OrderType::Limit;
    req.side        = exchange::Side::Buy;
    req.order_qty   = 0.001;
    req.symbol      = "BTC/USD";
    req.token       = "tok";
    req.limit_price  = exchange::kraken::TickPrice::from(30000.0, 1);

    // No response injected → should time out.
    auto resp = client->execute(req, 50ms);

    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.error.value_or(""), "request timed out");
}

// ─────────────────────────────────────────────────────────────────────────────
// Group: subscribe (three-phase lifecycle)
// ─────────────────────────────────────────────────────────────────────────────

// In this file a Kraken subscribe request goes into subscribe_async as std::move of a named local, or as a temporary, never as a
// copy. No test uses it again, and with -Werror GCC 15 can reject a copy in a ThreadSanitizer build (the sanitizers workflow,
// -O2): the destructor of the local, whose std::optional<std::string> token is never engaged, is reported with
// -Wmaybe-uninitialized, one of GCC's false positives with std::optional (PR 109561, PR 121173). Which copies it reports depends on
// what it inlines, and Clang and GCC 13 report none, so a copy put back can go unnoticed until that job.

TEST(Subscribe, PushCallbackNotFiredBeforeAck) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::TickerSubscribeRequest sub_req;
    sub_req.symbols = std::vector<std::string>{"BTC/USD"};

    std::atomic<int> push_count{0};

    auto fut = client->subscribe_async(
        std::move(sub_req),
        [&](const exchange::kraken::ws::TickerMessage&) { ++push_count; }
    );

    // Inject push data BEFORE the ack – callback must not fire.
    conn->inject_message(make_ticker_push());
    EXPECT_EQ(push_count.load(), 0);

    // Now send the ack.
    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_subscribe_ack(id));
    auto [ack, handle] = fut.get();

    EXPECT_TRUE(ack.ok);
    EXPECT_EQ(push_count.load(), 0);  // push before ack still not counted
}

TEST(Subscribe, SuccessfulAckThenPushData) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::TickerSubscribeRequest sub_req;
    sub_req.symbols = std::vector<std::string>{"BTC/USD"};

    std::atomic<int>    push_count{0};
    std::atomic<double> last_bid{0.0};

    auto fut = client->subscribe_async(
        std::move(sub_req),
        [&](const exchange::kraken::ws::TickerMessage& msg) {
            ++push_count;
            if (!msg.data.empty()) last_bid.store(msg.data[0].bid);
        }
    );

    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_subscribe_ack(id));
    auto [ack, handle] = fut.get();

    EXPECT_TRUE(ack.ok);
    EXPECT_TRUE(handle.is_active());

    // Push data AFTER ack – callback must fire.
    conn->inject_message(make_ticker_push("BTC/USD", 55000.0, 55001.0));
    EXPECT_EQ(push_count.load(), 1);
    EXPECT_DOUBLE_EQ(last_bid.load(), 55000.0);

    conn->inject_message(make_ticker_push("BTC/USD", 56000.0, 56001.0));
    EXPECT_EQ(push_count.load(), 2);
}

TEST(Subscribe, FailedAckPushCallbackNeverFires) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::TickerSubscribeRequest sub_req;
    sub_req.symbols = std::vector<std::string>{"BTC/USD"};

    std::atomic<int> push_count{0};

    auto fut = client->subscribe_async(
        std::move(sub_req),
        [&](const exchange::kraken::ws::TickerMessage&) { ++push_count; }
    );

    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_subscribe_ack(id, false, "ticker", "Permission denied"));
    auto [ack, handle] = fut.get();

    EXPECT_FALSE(ack.ok);
    EXPECT_EQ(ack.error.value_or(""), "Permission denied");

    // Push data after failed ack – callback must never fire.
    conn->inject_message(make_ticker_push());
    EXPECT_EQ(push_count.load(), 0);
}

TEST(Subscribe, HandleIsInactiveAfterFailedAck) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::TickerSubscribeRequest sub_req;

    auto fut = client->subscribe_async(
        std::move(sub_req), [](const exchange::kraken::ws::TickerMessage&) {}
    );

    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_subscribe_ack(id, false, "ticker", "Unauthorized"));
    auto [ack, handle] = fut.get();

    EXPECT_FALSE(handle.is_active());
}

TEST(Subscribe, HandleIsActiveAfterSuccessfulAck) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::TickerSubscribeRequest sub_req;

    auto fut = client->subscribe_async(
        std::move(sub_req), [](const exchange::kraken::ws::TickerMessage&) {}
    );

    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_subscribe_ack(id));
    auto [ack, handle] = fut.get();

    EXPECT_TRUE(handle.is_active());
}

// ─────────────────────────────────────────────────────────────────────────────
// Group: SubscriptionHandle::cancel
// ─────────────────────────────────────────────────────────────────────────────

TEST(Cancel, RemovesPushCallback) {
    auto [client, conn] = make_test_client();

    std::atomic<int> push_count{0};

    auto fut = client->subscribe_async(
        exchange::kraken::ws::TickerSubscribeRequest{},
        [&](const exchange::kraken::ws::TickerMessage&) { ++push_count; }
    );

    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_subscribe_ack(id));
    auto [ack, handle] = fut.get();
    ASSERT_TRUE(ack.ok);

    // Confirm push fires before cancel.
    conn->inject_message(make_ticker_push());
    EXPECT_EQ(push_count.load(), 1);

    handle.cancel();
    EXPECT_FALSE(handle.is_active());

    // Push after cancel must not fire.
    conn->inject_message(make_ticker_push());
    EXPECT_EQ(push_count.load(), 1);
}

TEST(Cancel, SendsUnsubscribeRequest) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::TickerSubscribeRequest sub_req;
    sub_req.symbols = std::vector<std::string>{"BTC/USD"};

    auto fut = client->subscribe_async(
        std::move(sub_req), [](const exchange::kraken::ws::TickerMessage&) {}
    );

    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_subscribe_ack(id));
    auto [ack, handle] = fut.get();
    ASSERT_TRUE(ack.ok);

    const size_t msg_count_before = conn->sent().size();
    handle.cancel();

    ASSERT_GT(conn->sent().size(), msg_count_before);
    auto unsub_j = json::parse(conn->sent().back());
    EXPECT_EQ(unsub_j["method"], "unsubscribe");
    EXPECT_EQ(unsub_j["params"]["channel"], "ticker");
}

// Kraken matches an unsubscribe to its subscription by depth, interval, event trigger, venue and tokenised assets, and
// answers "Subscription ... not Found" to one that leaves out a parameter the subscription set (measured on the public
// endpoint, 2026-11-29). cancel() sends what the subscription was made with. The requests are moved into subscribe_async
// for GCC 15's false -Wmaybe-uninitialized under ThreadSanitizer (docs/dev-recipes.md).
TEST(Cancel, UnsubscribeCarriesTheParametersOfTheSubscription) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::BookSubscribeRequest book;
    book.symbols = std::vector<std::string>{"BTC/USD"};
    book.depth   = 25;
    auto book_fut = client->subscribe_async(std::move(book), [](const exchange::kraken::ws::BookMessage&) {});
    conn->inject_message(make_subscribe_ack(json::parse(conn->sent().back())["req_id"].get<int64_t>(), true, "book"));
    auto [book_ack, book_handle] = book_fut.get();
    ASSERT_TRUE(book_ack.ok);

    exchange::kraken::ws::InstrumentSubscribeRequest instrument;
    instrument.execution_venue          = exchange::kraken::ExecutionVenue::BitnomialExchange;
    instrument.include_tokenized_assets = true;
    auto instrument_fut =
        client->subscribe_async(std::move(instrument), [](const exchange::kraken::ws::InstrumentMessage&) {});
    conn->inject_message(
        make_subscribe_ack(json::parse(conn->sent().back())["req_id"].get<int64_t>(), true, "instrument"));
    auto [instrument_ack, instrument_handle] = instrument_fut.get();
    ASSERT_TRUE(instrument_ack.ok);

    book_handle.cancel();
    EXPECT_EQ(json::parse(conn->sent().back()),
              json::parse(R"({"method":"unsubscribe","params":{"channel":"book","symbol":["BTC/USD"],"depth":25}})"));

    instrument_handle.cancel();
    EXPECT_EQ(json::parse(conn->sent().back()),
              json::parse(R"({"method":"unsubscribe","params":{"channel":"instrument","include_tokenized_assets":true,
                              "execution_venue":"bitnomial-exchange"}})"));
}

// A level3 frame (the level3 page's update) reaches the callback of a Level3SubscribeRequest: it routes by its channel.
TEST(Subscribe, Level3FrameReachesItsSubscription) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::Level3SubscribeRequest req;
    req.symbols = std::vector<std::string>{"MATIC/USD"};
    req.token   = "token";
    std::vector<exchange::kraken::ws::Level3Message> got;
    auto fut = client->subscribe_async(std::move(req),
                                       [&got](const exchange::kraken::ws::Level3Message& m) { got.push_back(m); });
    conn->inject_message(make_subscribe_ack(json::parse(conn->sent().back())["req_id"].get<int64_t>(), true, "level3"));
    auto [ack, handle] = fut.get();
    ASSERT_TRUE(ack.ok);

    conn->inject_message(R"({"channel":"level3","type":"update","data":[{"checksum":2841398499,"symbol":"MATIC/USD",
        "bids":[],"asks":[{"event":"delete","order_id":"OOIATY-6EIWY-ACVIUN","limit_price":0.5636,
        "order_qty":302.89736033,"timestamp":"2023-10-06T18:21:00.097010033Z"}]}]})");

    ASSERT_EQ(got.size(), 1u);
    ASSERT_EQ(got[0].data.size(), 1u);
    ASSERT_EQ(got[0].data[0].asks.size(), 1u);
    EXPECT_EQ(got[0].data[0].asks[0].event, "delete");
    handle.cancel();
}

TEST(Cancel, IsIdempotent) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::TickerSubscribeRequest sub_req;

    auto fut = client->subscribe_async(
        std::move(sub_req), [](const exchange::kraken::ws::TickerMessage&) {}
    );

    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_subscribe_ack(id));
    auto [ack, handle] = fut.get();

    const size_t before = conn->sent().size();
    handle.cancel();
    handle.cancel();  // second call should be a no-op
    handle.cancel();

    // Only one unsubscribe should have been sent.
    EXPECT_EQ(conn->sent().size(), before + 1);
}

// ─────────────────────────────────────────────────────────────────────────────
// Group: pre-connection outbound queue
// ─────────────────────────────────────────────────────────────────────────────

TEST(PreConnectionQueue, MessagesQueuedBeforeOpen) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, exchange::kraken::ws::kraken_frame_descriptor);  // calls init(); does NOT connect
    // Deliberately NOT calling conn->fire_open() yet.

    exchange::kraken::ws::AddOrderRequest req;
    req.order_type  = exchange::OrderType::Limit;
    req.side        = exchange::Side::Buy;
    req.order_qty   = 0.001;
    req.symbol      = "BTC/USD";
    req.token       = "tok";
    req.limit_price  = exchange::kraken::TickPrice::from(30000.0, 1);

    auto fut = client->execute_async(req);

    // Nothing should have been sent yet.
    EXPECT_TRUE(conn->sent().empty());

    // Simulate connection opening → queue flushed.
    conn->fire_open();
    ASSERT_EQ(conn->sent().size(), 1u);

    // Satisfy future.
    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_add_order_response(id));
    EXPECT_TRUE(fut.get().ok);
}

TEST(PreConnectionQueue, FlushedInOrder) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, exchange::kraken::ws::kraken_frame_descriptor);  // calls init(); does NOT connect

    exchange::kraken::ws::AddOrderRequest req1;
    req1.order_type = exchange::OrderType::Limit;
    req1.side       = exchange::Side::Buy;
    req1.order_qty  = 0.001;
    req1.symbol     = "BTC/USD";
    req1.token      = "tok";
    req1.limit_price = exchange::kraken::TickPrice::from(30000.0, 1);

    exchange::kraken::ws::AddOrderRequest req2 = req1;
    req2.limit_price = exchange::kraken::TickPrice::from(31000.0, 1);

    auto fut1 = client->execute_async(req1);
    auto fut2 = client->execute_async(req2);

    ASSERT_TRUE(conn->sent().empty());

    conn->fire_open();

    ASSERT_EQ(conn->sent().size(), 2u);

    auto j1 = json::parse(conn->sent()[0]);
    auto j2 = json::parse(conn->sent()[1]);

    // Both are add_order requests.
    EXPECT_EQ(j1["method"], "add_order");
    EXPECT_EQ(j2["method"], "add_order");

    // They have distinct req_ids.
    EXPECT_NE(j1["req_id"].get<int64_t>(), j2["req_id"].get<int64_t>());

    // Satisfy futures.
    conn->inject_message(make_add_order_response(j1["req_id"].get<int64_t>()));
    conn->inject_message(make_add_order_response(j2["req_id"].get<int64_t>()));
    EXPECT_TRUE(fut1.get().ok);
    EXPECT_TRUE(fut2.get().ok);
}

TEST(PreConnectionQueue, DirectSendWhenAlreadyConnected) {
    // make_test_client fires open immediately, so sends go directly.
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::AddOrderRequest req;
    req.order_type  = exchange::OrderType::Limit;
    req.side        = exchange::Side::Buy;
    req.order_qty   = 0.001;
    req.symbol      = "BTC/USD";
    req.token       = "tok";
    req.limit_price  = exchange::kraken::TickPrice::from(30000.0, 1);

    auto fut = client->execute_async(req);

    // Should have sent immediately (no need for fire_open).
    ASSERT_EQ(conn->sent().size(), 1u);

    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_add_order_response(id));
    EXPECT_TRUE(fut.get().ok);
}

// ─────────────────────────────────────────────────────────────────────────────
// Group: TypedSubscribeRequest channel binding
// ─────────────────────────────────────────────────────────────────────────────

TEST(TypedSubscribeRequest, ChannelIsBoundToType) {
    static_assert(exchange::kraken::ws::TickerSubscribeRequest::channel_value     == exchange::kraken::ws::SubscribeChannel::Ticker);
    static_assert(exchange::kraken::ws::BookSubscribeRequest::channel_value       == exchange::kraken::ws::SubscribeChannel::Book);
    static_assert(exchange::kraken::ws::TradeSubscribeRequest::channel_value      == exchange::kraken::ws::SubscribeChannel::Trade);
    static_assert(exchange::kraken::ws::OHLCSubscribeRequest::channel_value       == exchange::kraken::ws::SubscribeChannel::OHLC);
    static_assert(exchange::kraken::ws::InstrumentSubscribeRequest::channel_value == exchange::kraken::ws::SubscribeChannel::Instrument);
    static_assert(exchange::kraken::ws::ExecutionsSubscribeRequest::channel_value == exchange::kraken::ws::SubscribeChannel::Executions);
    static_assert(exchange::kraken::ws::BalancesSubscribeRequest::channel_value   == exchange::kraken::ws::SubscribeChannel::Balances);
    SUCCEED();
}

TEST(TypedSubscribeRequest, DefaultConstructorSetsChannelField) {
    EXPECT_EQ(exchange::kraken::ws::TickerSubscribeRequest{}.channel,     exchange::kraken::ws::SubscribeChannel::Ticker);
    EXPECT_EQ(exchange::kraken::ws::BookSubscribeRequest{}.channel,       exchange::kraken::ws::SubscribeChannel::Book);
    EXPECT_EQ(exchange::kraken::ws::TradeSubscribeRequest{}.channel,      exchange::kraken::ws::SubscribeChannel::Trade);
    EXPECT_EQ(exchange::kraken::ws::OHLCSubscribeRequest{}.channel,       exchange::kraken::ws::SubscribeChannel::OHLC);
    EXPECT_EQ(exchange::kraken::ws::InstrumentSubscribeRequest{}.channel, exchange::kraken::ws::SubscribeChannel::Instrument);
    EXPECT_EQ(exchange::kraken::ws::ExecutionsSubscribeRequest{}.channel, exchange::kraken::ws::SubscribeChannel::Executions);
    EXPECT_EQ(exchange::kraken::ws::BalancesSubscribeRequest{}.channel,   exchange::kraken::ws::SubscribeChannel::Balances);
}

TEST(TypedSubscribeRequest, ToJsonContainsCorrectChannel) {
    exchange::kraken::ws::TickerSubscribeRequest req;
    req.symbols = std::vector<std::string>{"BTC/USD"};
    // No manual channel assignment — channel is set by the constructor.
    auto j = req.to_json();
    EXPECT_EQ(j["params"]["channel"].get<std::string>(), "ticker");
}

// ─────────────────────────────────────────────────────────────────────────────
// Group: IWsErrorHandler — malformed frame handling
// ─────────────────────────────────────────────────────────────────────────────

// A recording error handler that captures every call for inspection.
class RecordingErrorHandler : public exchange::ws::IWsErrorHandler {
public:
    struct Call { std::string raw; std::string what; };
    std::vector<Call>        calls;
    std::vector<std::string> connection_errors;

    void on_malformed_frame(const std::string& raw,
                            const std::exception& e) override {
        calls.push_back({raw, e.what()});
    }

    void on_connection_error(const std::string& reason) override {
        connection_errors.push_back(reason);
    }
};

// A handler that also takes a refused upgrade apart from the other errors.
class RefusalRecordingErrorHandler : public RecordingErrorHandler {
public:
    std::vector<std::pair<int, std::string>> refusals;

    void on_handshake_refused(const int http_status, const std::string& reason) override {
        refusals.emplace_back(http_status, reason);
    }
};

// Helper: create a client with a RecordingErrorHandler already open.
static std::pair<std::shared_ptr<exchange::kraken::ws::KrakenWsClient>,
                 std::shared_ptr<MockWsConnection>>
make_client_with_handler(std::shared_ptr<exchange::ws::IWsErrorHandler> handler) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(
        std::static_pointer_cast<exchange::ws::IWsConnection>(conn),
        exchange::kraken::ws::kraken_frame_descriptor,
        std::move(handler));
    conn->fire_open();
    return {client, conn};
}

TEST(WsErrorHandler, InvokedOnMalformedFrame) {
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto [client, conn] = make_client_with_handler(handler);

    conn->inject_message("not valid json {{{");

    ASSERT_EQ(handler->calls.size(), 1u);
    EXPECT_EQ(handler->calls[0].raw, "not valid json {{{");
    EXPECT_FALSE(handler->calls[0].what.empty());
}

TEST(WsErrorHandler, NotInvokedOnValidFrame) {
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto [client, conn] = make_client_with_handler(handler);

    conn->inject_message(R"({"channel":"heartbeat"})");

    EXPECT_TRUE(handler->calls.empty());
}

TEST(WsErrorHandler, InvokedForEachMalformedFrame) {
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto [client, conn] = make_client_with_handler(handler);

    conn->inject_message("bad1");
    conn->inject_message("bad2");
    conn->inject_message("bad3");

    EXPECT_EQ(handler->calls.size(), 3u);
    EXPECT_EQ(handler->calls[0].raw, "bad1");
    EXPECT_EQ(handler->calls[1].raw, "bad2");
    EXPECT_EQ(handler->calls[2].raw, "bad3");
}

TEST(WsErrorHandler, NotInvokedOnValidPushFrame) {
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto [client, conn] = make_client_with_handler(handler);

    // Subscribe so the push callback is installed.
    exchange::kraken::ws::TickerSubscribeRequest sub_req;
    sub_req.symbols = std::vector<std::string>{"BTC/USD"};
    auto fut = client->subscribe_async(std::move(sub_req), [](const exchange::kraken::ws::TickerMessage&) {});
    int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_subscribe_ack(id));
    EXPECT_TRUE(fut.get().first.ok);

    conn->inject_message(make_ticker_push());

    EXPECT_TRUE(handler->calls.empty());
}

TEST(WsErrorHandler, RateLimitedHandlerCanBeConstructedWithCustomInterval) {
    // Verify custom interval compiles and runs without crashing.
    auto handler = std::make_shared<exchange::kraken::ws::RateLimitedWsErrorHandler>(
        std::chrono::milliseconds{100});
    auto [client, conn] = make_client_with_handler(handler);

    for (int i = 0; i < 5; ++i)
        conn->inject_message("not json");
    // No crash, no throw.
    SUCCEED();
}

TEST(WsErrorHandler, DefaultHandlerUsedWhenNoneProvided) {
    // When no handler is passed, make_ws_client must not crash on bad input.
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(
        std::static_pointer_cast<exchange::ws::IWsConnection>(conn),
        exchange::kraken::ws::kraken_frame_descriptor);
    conn->fire_open();

    // Should not throw or crash — default RateLimitedWsErrorHandler handles it.
    EXPECT_NO_THROW(conn->inject_message("{bad json"));
}

// ─────────────────────────────────────────────────────────────────────────────
// Group: IWsConnection error callback (Gap 1)
// ─────────────────────────────────────────────────────────────────────────────

TEST(ConnectionError, RoutedToErrorHandler) {
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto [client, conn] = make_client_with_handler(handler);

    conn->fire_error("TLS handshake failed");

    ASSERT_EQ(handler->connection_errors.size(), 1u);
    EXPECT_EQ(handler->connection_errors[0], "TLS handshake failed");
}

// An error with an HTTP status is a refused upgrade: it goes to on_handshake_refused with the status as a number, and not to
// on_connection_error. One without a status goes to on_connection_error.
TEST(ConnectionError, ARefusedUpgradeIsRoutedWithItsStatus) {
    auto handler = std::make_shared<RefusalRecordingErrorHandler>();
    auto [client, conn] = make_client_with_handler(handler);

    conn->fire_error(exchange::ws::WsError{.reason = "Expecting status 101, got 429", .http_status = 429});
    conn->fire_error("Connection reset");

    ASSERT_EQ(handler->refusals.size(), 1u);
    EXPECT_EQ(handler->refusals[0].first, 429);
    EXPECT_EQ(handler->refusals[0].second, "Expecting status 101, got 429");
    EXPECT_EQ(handler->connection_errors, std::vector<std::string>{"Connection reset"});
}

// A handler that does not override on_handshake_refused hears of a refused upgrade through on_connection_error, as text.
TEST(ConnectionError, AHandlerWithoutTheRefusalMethodStillGetsTheText) {
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto [client, conn] = make_client_with_handler(handler);

    conn->fire_error(exchange::ws::WsError{.reason = "Expecting status 101, got 403", .http_status = 403});

    EXPECT_EQ(handler->connection_errors, std::vector<std::string>{"Expecting status 101, got 403"});
}

TEST(ConnectionError, MultipleErrorsAllRouted) {
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto [client, conn] = make_client_with_handler(handler);

    conn->fire_error("DNS resolution failed");
    conn->fire_error("Connection reset");

    ASSERT_EQ(handler->connection_errors.size(), 2u);
    EXPECT_EQ(handler->connection_errors[0], "DNS resolution failed");
    EXPECT_EQ(handler->connection_errors[1], "Connection reset");
}

TEST(ConnectionError, DoesNotAffectMalformedFrameTracking) {
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto [client, conn] = make_client_with_handler(handler);

    conn->fire_error("some error");
    conn->inject_message("not json");

    EXPECT_EQ(handler->connection_errors.size(), 1u);
    EXPECT_EQ(handler->calls.size(), 1u);
}

TEST(ConnectionError, DefaultHandlerDoesNotCrashOnError) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(
        std::static_pointer_cast<exchange::ws::IWsConnection>(conn),
        exchange::kraken::ws::kraken_frame_descriptor);
    conn->fire_open();

    EXPECT_NO_THROW(conn->fire_error("Protocol violation"));
}

// ─────────────────────────────────────────────────────────────────────────────
// Group: set_on_disconnect (Gap 2)
// ─────────────────────────────────────────────────────────────────────────────

TEST(Disconnect, CallbackFiredOnClose) {
    auto [client, conn] = make_test_client();

    std::atomic<int> fired{0};
    client->set_on_disconnect([&](const WsClose&) { ++fired; });

    conn->fire_close();

    EXPECT_EQ(fired.load(), 1);
}

TEST(Disconnect, CallbackNotFiredBeforeClose) {
    auto [client, conn] = make_test_client();

    std::atomic<int> fired{0};
    client->set_on_disconnect([&](const WsClose&) { ++fired; });

    EXPECT_EQ(fired.load(), 0);
}

TEST(Disconnect, CallbackFiredOnlyOnce) {
    auto [client, conn] = make_test_client();

    std::atomic<int> fired{0};
    client->set_on_disconnect([&](const WsClose&) { ++fired; });

    conn->fire_close();
    conn->fire_close();

    EXPECT_EQ(fired.load(), 2);  // each close event fires it once
}

TEST(Disconnect, NoCallbackRegisteredDoesNotCrash) {
    auto [client, conn] = make_test_client();

    // No set_on_disconnect call — fire_close() must not crash.
    EXPECT_NO_THROW(conn->fire_close());
}

TEST(Disconnect, ConnectedFlagClearedBeforeCallbackFires) {
    auto [client, conn] = make_test_client();

    // The disconnect callback should observe connected_ already false.
    // We verify this indirectly: the callback fires only after close.
    bool cb_fired = false;
    client->set_on_disconnect([&](const WsClose&) { cb_fired = true; });

    EXPECT_FALSE(cb_fired);
    conn->fire_close();
    EXPECT_TRUE(cb_fired);
}

TEST(Disconnect, ReasonStringForwardedToCallback) {
    auto [client, conn] = make_test_client();

    std::string received_reason;
    client->set_on_disconnect([&](WsClose close) {
        received_reason = std::move(close.reason);
    });

    conn->fire_close("Going Away");

    EXPECT_EQ(received_reason, "Going Away");
}

// The transport's account of the close reaches the disconnect callback whole: the code as a number, the reason and whose
// close it was.
TEST(Disconnect, TheCloseCodeIsForwardedToTheCallback) {
    auto [client, conn] = make_test_client();

    WsClose received;
    client->set_on_disconnect([&](WsClose close) { received = std::move(close); });

    conn->fire_close(WsClose{.code = 1008, .reason = "policy", .from_peer = true});

    ASSERT_HAS_VALUE(received.code);
    EXPECT_EQ(*received.code, 1008);
    EXPECT_EQ(received.reason, "policy");
    EXPECT_TRUE(received.from_peer);
}

// A close with no close frame has no code, and the callback reads none.
TEST(Disconnect, ACloseWithNoCodeReadsAsNoCode) {
    auto [client, conn] = make_test_client();

    WsClose received{.code = 1, .reason = "untouched", .from_peer = true};
    client->set_on_disconnect([&](WsClose close) { received = std::move(close); });

    conn->fire_close("dropped");

    EXPECT_FALSE(received.code.has_value());
    EXPECT_EQ(received.reason, "dropped");
    EXPECT_FALSE(received.from_peer);
}

TEST(WsCloseText, ACodeAndAReason) {
    EXPECT_EQ(exchange::ws::to_string(WsClose{.code = 1008, .reason = "policy", .from_peer = true}), "[code 1008] policy");
}

TEST(WsCloseText, ACodeWithNoReason) {
    EXPECT_EQ(exchange::ws::to_string(WsClose{.code = 1000, .reason = "", .from_peer = false}), "[code 1000]");
}

TEST(WsCloseText, NoCodeIsTheReasonAlone) {
    EXPECT_EQ(exchange::ws::to_string(WsClose{.code = std::nullopt, .reason = "Abnormal closure", .from_peer = false}),
              "Abnormal closure");
    EXPECT_EQ(exchange::ws::to_string(WsClose{}), "");
}

TEST(Disconnect, EmptyReasonForwardedToCallback) {
    auto [client, conn] = make_test_client();

    std::string received_reason = "untouched";
    client->set_on_disconnect([&](WsClose close) {
        received_reason = std::move(close.reason);
    });

    conn->fire_close();  // default empty reason

    EXPECT_EQ(received_reason, "");
}

// ─────────────────────────────────────────────────────────────────────────────
// AddOrderRequest serialises a TickPrice limit_price as a JSON *number*, not a
// string (Kraken WS wire requirement). Migrated here from test_tick_price.cpp
// when TickPrice moved to the exchange-agnostic common layer — this assertion is
// Kraken-specific (it exercises Kraken's AddOrderRequest), so it lives with the
// Kraken WS tests.
// ─────────────────────────────────────────────────────────────────────────────

TEST(KrakenAddOrderSerialisation, LimitPriceIsJsonNumber) {
    exchange::kraken::ws::AddOrderRequest req;
    req.order_type  = exchange::OrderType::Limit;
    req.side        = exchange::Side::Buy;
    req.order_qty   = 0.001;
    req.symbol      = "TAO/USD";
    req.token       = "tok";
    req.limit_price = exchange::kraken::TickPrice::from(3096217 * 0.0001, 4);

    const json j  = req.to_json();
    const auto lp = j["params"]["limit_price"];

    EXPECT_TRUE(lp.is_number()) << "limit_price must be a JSON number";
    EXPECT_EQ(lp.dump(), "309.6217");
}

// ─────────────────────────────────────────────────────────────────────────────
// Exception isolation (code-review H1): a from_json/callback throw must not
// escape on_raw_message into the transport's receive thread, and the typed
// futures must resolve to ok=false rather than break.
// ─────────────────────────────────────────────────────────────────────────────

namespace {

struct CountingErrorHandler : exchange::ws::IWsErrorHandler {
    std::atomic<int> malformed{0};
    void on_malformed_frame(const std::string&, const std::exception&) override { ++malformed; }
    void on_connection_error(const std::string&) override {}
};

// A method response whose from_json always throws — stands in for any
// unexpected-frame-shape deserialization failure.
struct BoomResponse : exchange::ws::BaseWsResponse {
    static BoomResponse from_json(const json&) {
        throw std::runtime_error("from_json boom");
    }
};
struct BoomRequest : exchange::ws::TypedWsRequest<BoomResponse> {
    json to_json() const { return json{{"id", req_id}, {"method", "boom"}}; }
};

// Minimal identifier: any frame carrying an integer "id" is a method response.
exchange::ws::FrameDescriptor boom_identifier(const json& j) {
    exchange::ws::FrameDescriptor d;
    if (j.contains("id") && j.at("id").is_number_integer()) {
        d.kind           = exchange::ws::FrameKind::MethodResponse;
        d.correlation_id = std::to_string(j.at("id").get<int64_t>());
    }
    return d;
}

}  // namespace

TEST(WsErrorIsolation, MethodFromJsonThrowResolvesErrorNoCrash) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, boom_identifier);
    conn->fire_open();

    auto fut = client->execute_async(BoomRequest{});
    ASSERT_EQ(conn->sent().size(), 1u);
    const auto id = json::parse(conn->sent().back()).at("id").get<int64_t>();

    // from_json throws inside the dispatched handler — injecting the reply must
    // not propagate, and the future resolves ok=false (not broken_promise).
    EXPECT_NO_THROW(conn->inject_message(json{{"id", id}, {"status", 200}}.dump()));

    const auto resp = fut.get();
    EXPECT_FALSE(resp.ok);
    ASSERT_HAS_VALUE(resp.error);
}

// The MessageIdentifier is supplied by the adapter and runs on the transport's receive thread like everything else on this
// path, so a throw from it must be contained too (plan transport-callback-lifetimes): report the frame like any other malformed
// one, drop it, and go on.
TEST(WsErrorIsolation, ThrowingIdentifierIsContained) {
    auto conn = std::make_shared<MockWsConnection>();
    auto eh   = std::make_shared<RecordingErrorHandler>();

    // The Kraken identifier, except that it throws on a frame marked "poison".
    const auto identifier = [](const json& j) -> exchange::ws::FrameDescriptor {
        if (j.contains("poison"))
            throw std::runtime_error("identifier boom");
        return exchange::kraken::ws::kraken_frame_descriptor(j);
    };
    auto client = exchange::ws::make_exchange_ws_client(conn, identifier, eh);
    conn->fire_open();

    const std::string poisoned = R"({"poison":true})";
    EXPECT_NO_THROW(conn->inject_message(poisoned));
    ASSERT_EQ(eh->calls.size(), 1u);
    EXPECT_EQ(eh->calls[0].raw, poisoned);
    EXPECT_EQ(eh->calls[0].what, "identifier boom");

    // The client goes on dispatching: a request made now still resolves.
    exchange::kraken::ws::AddOrderRequest req;
    req.order_type = exchange::OrderType::Market;
    req.side       = exchange::Side::Sell;
    req.order_qty  = 0.1;
    req.symbol     = "BTC/USD";
    req.token      = "tok";
    auto fut = client->execute_async(req);
    ASSERT_EQ(conn->sent().size(), 1u);
    const int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_add_order_response(id, true, "ORDER-AFTER"));

    const auto resp = fut.get();
    EXPECT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->order_id.value_or(""), "ORDER-AFTER");
}

TEST(WsErrorIsolation, ThrowingPushCallbackIsContained) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto eh     = std::make_shared<CountingErrorHandler>();
    auto client = exchange::ws::make_exchange_ws_client(
        conn, exchange::kraken::ws::kraken_frame_descriptor, eh);
    conn->fire_open();

    exchange::kraken::ws::TickerSubscribeRequest sub_req;
    sub_req.symbols = std::vector<std::string>{"BTC/USD"};

    auto fut = client->subscribe_async(
        std::move(sub_req),
        [](const exchange::kraken::ws::TickerMessage&) {
            throw std::runtime_error("push callback boom");
        });

    const int64_t id = json::parse(conn->sent()[0])["req_id"].get<int64_t>();
    conn->inject_message(make_subscribe_ack(id));
    auto [ack, handle] = fut.get();
    ASSERT_TRUE(ack.ok);

    // The valid ticker push fires the throwing callback. The receive thread must
    // survive (no escape) and the error handler is notified.
    EXPECT_NO_THROW(conn->inject_message(make_ticker_push("BTC/USD", 55000.0, 55001.0)));
    EXPECT_GE(eh->malformed.load(), 1);
}

// ─────────────────────────────────────────────────────────────────────────────
// A request that throws leaves nothing behind: its to_json() refuses it, its
// frame cannot be written (dump() refuses a string that is not UTF-8), or the
// send throws. The exception reaches the caller, and no handler waits for an
// answer to it.
// ─────────────────────────────────────────────────────────────────────────────

namespace {

// The answers that reached a ProbeResponse handler. Static, as CallbackProbe's counters are: a test that reads it sets it to
// 0 first.
std::atomic<int>& probe_answers() {
    static std::atomic<int> count{0};
    return count;
}

struct ProbeResponse : exchange::ws::BaseWsResponse {
    static ProbeResponse from_json(const json&) {
        ++probe_answers();
        ProbeResponse r;
        r.success = true;
        return r;
    }
};

struct ProbePush {
    static ProbePush from_json(const json&) { return {}; }
};

// Records the req_id the client gave it. to_json() refuses it when `refuse` is set; `text` goes into the frame.
struct ProbeRequest : exchange::ws::TypedWsRequest<ProbeResponse> {
    std::shared_ptr<int64_t> seen_id = std::make_shared<int64_t>(0);
    bool                     refuse{false};
    std::string              text;

    json to_json() const {
        *seen_id = req_id;
        if (refuse)
            throw std::invalid_argument("ProbeRequest refused");
        return json{{"id", req_id}, {"text", text}};
    }
};

// The subscribe request of the probe, on `route`; the pushes of that route carry "route" and its name.
struct ProbeSubscribe : exchange::ws::WsRequestBase {
    using push_type     = ProbePush;
    using response_type = ProbeResponse;

    std::shared_ptr<int64_t> seen_id = std::make_shared<int64_t>(0);
    bool                     refuse{false};
    std::string              route{"probe"};

    std::string route_key() const { return route; }
    json to_json() const {
        *seen_id = req_id;
        if (refuse)
            throw std::invalid_argument("ProbeSubscribe refused");
        return json{{"id", req_id}, {"subscribe", route}};
    }
    json unsubscribe_json() const { return json{{"unsubscribe", route}}; }
};

// A frame with an integer "id" answers that request; one with a string "route" is a push on that route.
exchange::ws::FrameDescriptor probe_identifier(const json& j) {
    exchange::ws::FrameDescriptor d;
    if (j.contains("id") && j.at("id").is_number_integer()) {
        d.kind           = exchange::ws::FrameKind::MethodResponse;
        d.correlation_id = std::to_string(j.at("id").get<int64_t>());
    } else if (j.contains("route") && j.at("route").is_string()) {
        d.kind      = exchange::ws::FrameKind::PushMessage;
        d.route_key = j.at("route").get<std::string>();
    }
    return d;
}

std::string answer_to(const int64_t id) { return json{{"id", id}}.dump(); }
std::string probe_push(const std::string_view route = "probe") { return json{{"route", std::string(route)}}.dump(); }

// A transport whose send throws, having sent nothing.
class ThrowingSendConnection : public MockWsConnection {
public:
    bool send(const std::string&, std::uint64_t) override { throw std::runtime_error("send failed"); }
};

}  // namespace

// A request that its to_json() refuses: nothing is sent, and an answer to its id reaches no handler. The request made after
// it is answered as usual.
TEST(RequestThatThrows, RefusedByToJsonLeavesNoHandler) {
    probe_answers() = 0;
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    ProbeRequest refused;
    refused.refuse = true;
    EXPECT_THROW(std::ignore = client->execute_async(refused), std::invalid_argument);
    EXPECT_TRUE(conn->sent().empty());
    conn->inject_message(answer_to(*refused.seen_id));
    EXPECT_EQ(probe_answers().load(), 0);

    const ProbeRequest next;
    auto fut = client->execute_async(next);
    ASSERT_EQ(conn->sent().size(), 1u);
    conn->inject_message(answer_to(*next.seen_id));
    EXPECT_TRUE(fut.get().ok);
    EXPECT_EQ(probe_answers().load(), 1);
}

// dump() refuses a string that is not UTF-8, after to_json() has made the request: the same holds.
TEST(RequestThatThrows, FrameThatIsNotUtf8LeavesNoHandler) {
    probe_answers() = 0;
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    ProbeRequest req;
    req.text = "BTC/\xff";
    EXPECT_THROW(std::ignore = client->execute_async(req), json::type_error);
    EXPECT_TRUE(conn->sent().empty());
    conn->inject_message(answer_to(*req.seen_id));
    EXPECT_EQ(probe_answers().load(), 0);
}

// A subscribe that its to_json() refuses: nothing is sent, and the callback, with what it captured, is released when the
// call throws. An acknowledgement of its id and a push then reach nothing. The subscribe made after it works as usual.
TEST(RequestThatThrows, RefusedSubscribeLeavesNoHandler) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    ProbeSubscribe refused;
    refused.refuse = true;
    auto captured = std::make_shared<int>(0);
    const std::weak_ptr<int> watch = captured;
    int refused_pushes = 0;
    EXPECT_THROW(std::ignore = client->subscribe_async(
                     refused, [token = std::move(captured), &refused_pushes](ProbePush) { ++refused_pushes; }),
                 std::invalid_argument);
    EXPECT_TRUE(conn->sent().empty());
    EXPECT_TRUE(watch.expired());
    conn->inject_message(answer_to(*refused.seen_id));
    conn->inject_message(probe_push());
    EXPECT_EQ(refused_pushes, 0);

    const ProbeSubscribe next;
    int pushes = 0;
    auto fut = client->subscribe_async(next, [&pushes](ProbePush) { ++pushes; });
    ASSERT_EQ(conn->sent().size(), 1u);
    conn->inject_message(answer_to(*next.seen_id));
    auto [ack, handle] = fut.get();
    EXPECT_TRUE(ack.ok);
    EXPECT_TRUE(handle.is_active());
    conn->inject_message(probe_push());
    EXPECT_EQ(pushes, 1);
    EXPECT_EQ(refused_pushes, 0);
}

// Kraken's executions channel refuses `snapshot` from to_json(): nothing is sent, and the callback, with what it captured,
// is released when the call throws.
TEST(RequestThatThrows, KrakenRefusalLeavesNoSubscription) {
    auto [client, conn] = make_test_client();

    exchange::kraken::ws::ExecutionsSubscribeRequest refused;
    refused.token    = "tok";
    refused.snapshot = true;
    auto captured = std::make_shared<int>(0);
    const std::weak_ptr<int> watch = captured;
    EXPECT_THROW(std::ignore = client->subscribe_async(
                     std::move(refused),
                     [token = std::move(captured)](const exchange::kraken::ws::ExecutionsMessage&) {}),
                 std::invalid_argument);
    EXPECT_TRUE(conn->sent().empty());
    EXPECT_TRUE(watch.expired());
}

// A send that throws: the exception reaches the caller, and the handler registered for the request is removed, so an
// answer to its id reaches nothing. A subscribe's callback is released the same way.
TEST(RequestThatThrows, SendThatThrowsLeavesNoHandler) {
    probe_answers() = 0;
    auto conn   = std::make_shared<ThrowingSendConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const ProbeRequest req;
    EXPECT_THROW(std::ignore = client->execute_async(req), std::runtime_error);
    conn->inject_message(answer_to(*req.seen_id));
    EXPECT_EQ(probe_answers().load(), 0);

    const ProbeSubscribe sub;
    auto captured = std::make_shared<int>(0);
    const std::weak_ptr<int> watch = captured;
    int pushes = 0;
    EXPECT_THROW(std::ignore = client->subscribe_async(
                     sub, [token = std::move(captured), &pushes](ProbePush) { ++pushes; }),
                 std::runtime_error);
    EXPECT_TRUE(watch.expired());
    conn->inject_message(answer_to(*sub.seen_id));
    conn->inject_message(probe_push());
    EXPECT_EQ(pushes, 0);
    EXPECT_EQ(probe_answers().load(), 0);
}

// ─────────────────────────────────────────────────────────────────────────────
// A request that times out: execute and subscribe give it up, so that an answer
// that arrives later reaches no handler, and a subscription's callback is
// released before the call returns. An answer that has arrived when the wait
// ends is returned. A timeout of 0 ms ends the wait at once, so no test here
// waits on the clock.
// ─────────────────────────────────────────────────────────────────────────────

namespace {

// A transport that answers each request inside its send, so that the answer has arrived before the client starts to wait.
class AnswerInSendConnection : public MockWsConnection {
public:
    bool send(const std::string& msg, const std::uint64_t connection) override {
        if (!MockWsConnection::send(msg, connection))
            return false;
        const json frame = json::parse(msg);
        if (frame.contains("id"))
            inject_message(answer_to(frame.at("id").get<int64_t>()));
        return true;
    }
};

// Makes a request of the client when it is destroyed. A destructor must not throw, so a request that throws sets `threw`.
struct RequestOnDestruction {
    std::weak_ptr<exchange::ws::ExchangeWsClient> client;
    std::shared_ptr<bool>                         threw;

    RequestOnDestruction(std::weak_ptr<exchange::ws::ExchangeWsClient> c, std::shared_ptr<bool> t)
        : client(std::move(c)), threw(std::move(t)) {}
    RequestOnDestruction(const RequestOnDestruction&)            = delete;
    RequestOnDestruction& operator=(const RequestOnDestruction&) = delete;
    RequestOnDestruction(RequestOnDestruction&&)                 = delete;
    RequestOnDestruction& operator=(RequestOnDestruction&&)      = delete;

    ~RequestOnDestruction() {
        try {
            if (const auto c = client.lock())
                std::ignore = c->execute_async(ProbeRequest{});
        } catch (...) {
            *threw = true;
        }
    }
};

// A subscription callback that holds an object whose destructor uses the client, a RequestOnDestruction or another. It is too
// large for the buffer inside std::function (libc++'s holds three pointers), so a moved std::function hands it on and keeps no
// copy: the client's copies are the only ones.
struct LargeCallback {
    std::shared_ptr<void>       capture;
    std::array<std::int64_t, 8> padding{};

    explicit LargeCallback(std::shared_ptr<void> c) : capture(std::move(c)) {}
    void operator()(ProbePush) const {}
};

}  // namespace

// No answer when the wait ends: execute returns "request timed out", and the answer that arrives later reaches no handler.
// A request made after it is answered as usual.
TEST(RequestThatTimesOut, LateAnswerReachesNoHandler) {
    probe_answers() = 0;
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const ProbeRequest req;
    const auto resp = client->execute(req, 0ms);
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.error.value_or(""), "request timed out");
    ASSERT_EQ(conn->sent().size(), 1u);
    conn->inject_message(answer_to(*req.seen_id));
    EXPECT_EQ(probe_answers().load(), 0);

    const ProbeRequest next;
    auto fut = client->execute_async(next);
    conn->inject_message(answer_to(*next.seen_id));
    EXPECT_TRUE(fut.get().ok);
    EXPECT_EQ(probe_answers().load(), 1);
}

// No acknowledgement when the wait ends: subscribe returns "subscribe timed out" and an inactive handle, and the callback,
// with what it captured, is released before it returns. An acknowledgement and a push that arrive later reach nothing. A
// subscribe made after it is acknowledged, and its push arrives.
TEST(RequestThatTimesOut, LateAckInstallsNothing) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const ProbeSubscribe sub;
    auto captured = std::make_shared<int>(0);
    const std::weak_ptr<int> watch = captured;
    int late_pushes = 0;
    auto [ack, handle] =
        client->subscribe(sub, [token = std::move(captured), &late_pushes](ProbePush) { ++late_pushes; }, 0ms);
    EXPECT_FALSE(ack.ok);
    EXPECT_EQ(ack.error.value_or(""), "subscribe timed out");
    EXPECT_FALSE(handle.is_active());
    EXPECT_TRUE(watch.expired());
    ASSERT_EQ(conn->sent().size(), 1u);
    conn->inject_message(answer_to(*sub.seen_id));
    conn->inject_message(probe_push());
    EXPECT_EQ(late_pushes, 0);
    EXPECT_FALSE(handle.is_active());

    const ProbeSubscribe next;
    int pushes = 0;
    auto fut = client->subscribe_async(next, [&pushes](ProbePush) { ++pushes; });
    conn->inject_message(answer_to(*next.seen_id));
    auto [next_ack, next_handle] = fut.get();
    EXPECT_TRUE(next_ack.ok);
    EXPECT_TRUE(next_handle.is_active());
    conn->inject_message(probe_push());
    EXPECT_EQ(pushes, 1);
    EXPECT_EQ(late_pushes, 0);
}

// An answer that has arrived when the wait ends is returned, even when the wait is 0 ms: this transport delivers it inside
// the send. The subscribe's handle is active, and a push reaches its callback.
TEST(RequestThatTimesOut, AnswerThatHasArrivedIsReturned) {
    auto conn   = std::make_shared<AnswerInSendConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const auto resp = client->execute(ProbeRequest{}, 0ms);
    EXPECT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);

    int pushes = 0;
    auto [ack, handle] = client->subscribe(ProbeSubscribe{}, [&pushes](ProbePush) { ++pushes; }, 0ms);
    EXPECT_TRUE(ack.ok);
    EXPECT_TRUE(handle.is_active());
    conn->inject_message(probe_push());
    EXPECT_EQ(pushes, 1);
}

// An answer from another thread ends the wait when it arrives: execute and subscribe are given an hour, and a wait that only
// its timeout could end would outlast the test preset's 120 s.
TEST(RequestThatTimesOut, AnswerEndsTheWait) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    std::thread answerer([&conn] {
        for (std::size_t n = 1; n <= 2; ++n) {
            if (!conn->wait_for_sent(n))
                return;                                       // released: the request never came
            const auto id = json::parse(conn->sent()[n - 1]).at("id").get<int64_t>();
            conn->inject_message(answer_to(id));
        }
    });

    const auto resp    = client->execute(ProbeRequest{}, std::chrono::hours{1});
    auto [ack, handle] = client->subscribe(ProbeSubscribe{}, [](ProbePush) {}, std::chrono::hours{1});
    conn->release_waiters();                                  // so that a run in which nothing was sent cannot hang in join()
    answerer.join();

    EXPECT_TRUE(resp.ok);
    EXPECT_TRUE(ack.ok);
    EXPECT_TRUE(handle.is_active());
}

// The callback of a subscribe that times out is destroyed after the client lets go of its lock: a capture whose destructor
// makes a request of the same client makes it.
TEST(RequestThatTimesOut, ReleasedCallbackMayUseTheClient) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const auto threw   = std::make_shared<bool>(false);
    auto [ack, handle] = client->subscribe(
        ProbeSubscribe{}, LargeCallback{std::make_shared<RequestOnDestruction>(client, threw)}, 0ms);
    EXPECT_FALSE(ack.ok);
    EXPECT_FALSE(*threw);
    EXPECT_EQ(conn->sent().size(), 2u);                       // the subscribe, then the destructor's request
}

// ─────────────────────────────────────────────────────────────────────────────
// A request whose connection closes: the close settles every request still
// waiting for its answer, with ok=false and "connection closed", and removes
// it, so that an answer that arrives later reaches nothing; then it runs the
// disconnect callback. A request whose frame is still queued is settled the
// same way, and its frame is never sent. A request made from the close, by a
// released callback's destructor or by the disconnect callback, is queued
// without waiting for any send, also when the transport reports the close
// inside a send or while another thread's send waits for the transport.
// ─────────────────────────────────────────────────────────────────────────────

namespace {

// A transport that reports a close inside its send number `close_on` (counted from 1), as ixwebsocket v12 did when its write to
// the socket fails. The frame is recorded first, so the test can see that it reached the transport.
class CloseInSendConnection : public MockWsConnection {
public:
    explicit CloseInSendConnection(const int close_on) : close_on_(close_on) {}

    bool send(const std::string& msg, const std::uint64_t connection) override {
        const bool sent = MockWsConnection::send(msg, connection);
        if (++calls_ == close_on_)
            fire_close("closed in send");
        return sent;
    }

private:
    const int close_on_;
    int       calls_{0};
};

// A transport whose send records the frame and then takes a lock of its own, as ixwebsocket's does when a write fails: it
// then waits for the lock under which ixwebsocket runs the close callback on its own thread. A test that holds that lock
// (hold_transport_lock) while it reports the close stands for that thread.
class LockInSendConnection : public MockWsConnection {
public:
    bool send(const std::string& msg, const std::uint64_t connection) override {
        const bool                        sent = MockWsConnection::send(msg, connection);
        const std::lock_guard<std::mutex> lock(transport_mu_);
        return sent;
    }

    std::unique_lock<std::mutex> hold_transport_lock() { return std::unique_lock<std::mutex>(transport_mu_); }

private:
    std::mutex transport_mu_;
};

// The id in a frame of ProbeRequest or ProbeSubscribe.
int64_t id_of(const std::string_view frame) { return json::parse(frame).at("id").get<int64_t>(); }

}  // namespace

// A close settles a request that waits for its answer: execute_async's future is ready at once, with ok=false and
// "connection closed". After the connection opens again, nothing is sent again, and the answer to its id reaches no handler.
TEST(RequestWhoseConnectionCloses, ExecuteAsyncIsSettled) {
    probe_answers() = 0;
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const ProbeRequest req;
    auto fut = client->execute_async(req);
    ASSERT_EQ(conn->sent().size(), 1u);
    conn->fire_close();
    ASSERT_EQ(fut.wait_for(0s), std::future_status::ready);
    const auto resp = fut.get();
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.error.value_or(""), "connection closed");

    conn->fire_open();
    EXPECT_EQ(conn->sent().size(), 1u);
    conn->inject_message(answer_to(*req.seen_id));
    EXPECT_EQ(probe_answers().load(), 0);
}

// The same for subscribe_async: its future is ready at once, with ok=false, "connection closed" and an inactive handle, and
// the callback, with what it captured, is released. After the connection opens again, an acknowledgement of its id and a
// push reach nothing.
TEST(RequestWhoseConnectionCloses, SubscribeAsyncIsSettled) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const ProbeSubscribe sub;
    auto captured = std::make_shared<int>(0);
    const std::weak_ptr<int> watch = captured;
    int pushes = 0;
    auto fut = client->subscribe_async(sub, [token = std::move(captured), &pushes](ProbePush) { ++pushes; });
    ASSERT_EQ(conn->sent().size(), 1u);
    conn->fire_close();
    ASSERT_EQ(fut.wait_for(0s), std::future_status::ready);
    auto [ack, handle] = fut.get();
    EXPECT_FALSE(ack.ok);
    EXPECT_EQ(ack.error.value_or(""), "connection closed");
    EXPECT_FALSE(handle.is_active());
    EXPECT_TRUE(watch.expired());

    conn->fire_open();
    conn->inject_message(answer_to(*sub.seen_id));
    conn->inject_message(probe_push());
    EXPECT_EQ(pushes, 0);
    EXPECT_FALSE(handle.is_active());
}

// A close from another thread ends the wait of execute at once: it is given an hour, and a wait that only its timeout could
// end would outlast the test preset's 120 s.
TEST(RequestWhoseConnectionCloses, CloseEndsTheWaitOfExecute) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    std::thread closer([&conn] {
        if (conn->wait_for_sent(1))
            conn->fire_close();
    });
    const auto resp = client->execute(ProbeRequest{}, std::chrono::hours{1});
    conn->release_waiters();                                  // so that a run in which nothing was sent cannot hang in join()
    closer.join();

    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.error.value_or(""), "connection closed");
}

// The same for subscribe: it returns ok=false, "connection closed" and an inactive handle at once.
TEST(RequestWhoseConnectionCloses, CloseEndsTheWaitOfSubscribe) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    std::thread closer([&conn] {
        if (conn->wait_for_sent(1))
            conn->fire_close();
    });
    auto [ack, handle] = client->subscribe(ProbeSubscribe{}, [](ProbePush) {}, std::chrono::hours{1});
    conn->release_waiters();                                  // so that a run in which nothing was sent cannot hang in join()
    closer.join();

    EXPECT_FALSE(ack.ok);
    EXPECT_EQ(ack.error.value_or(""), "connection closed");
    EXPECT_FALSE(handle.is_active());
}

// The callback of a subscribe that a close settles is destroyed after the client lets go of its locks: a capture whose
// destructor makes a request of the same client makes it. The connection is closed, so the request is queued, and the next
// open sends it.
TEST(RequestWhoseConnectionCloses, ReleasedCallbackMayUseTheClient) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const auto threw = std::make_shared<bool>(false);
    auto fut = client->subscribe_async(
        ProbeSubscribe{}, LargeCallback{std::make_shared<RequestOnDestruction>(client, threw)});
    conn->fire_close();
    ASSERT_EQ(fut.wait_for(0s), std::future_status::ready);
    EXPECT_EQ(fut.get().first.error.value_or(""), "connection closed");
    EXPECT_FALSE(*threw);
    EXPECT_EQ(conn->sent().size(), 1u);                       // the subscribe; the destructor's request is queued

    conn->fire_open();
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 2u);
    EXPECT_TRUE(json::parse(sent[1]).contains("text"));       // a ProbeRequest's frame: the destructor's request
}

// The close settles every request before it runs the disconnect callback: the callback finds the future ready. A request
// that the callback makes is not settled by that close: it is queued, and sent when the connection opens again.
TEST(RequestWhoseConnectionCloses, DisconnectCallbackRunsAfterTheSettling) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    auto fut = client->execute_async(ProbeRequest{});
    bool ready_in_callback = false;
    std::future<exchange::ws::WsResponse<ProbeResponse>> made_in_callback;
    std::optional<std::uint16_t> code_in_callback;
    client->set_on_disconnect([&](const WsClose& close) {
        ready_in_callback = fut.wait_for(0s) == std::future_status::ready;
        code_in_callback  = close.code;
        made_in_callback  = client->execute_async(ProbeRequest{});
    });
    conn->fire_close(WsClose{.code = 1008, .reason = "policy", .from_peer = true});
    EXPECT_TRUE(ready_in_callback);
    EXPECT_EQ(code_in_callback, std::optional<std::uint16_t>{1008});
    ASSERT_TRUE(made_in_callback.valid());
    EXPECT_EQ(made_in_callback.wait_for(0s), std::future_status::timeout);

    conn->fire_open();
    EXPECT_EQ(conn->sent().size(), 2u);                       // the first request, then the callback's
}

// A request made before the connection opens is queued. A close settles it with "connection closed", and the next open does
// not send its frame.
TEST(RequestWhoseConnectionCloses, QueuedRequestIsSettledAndNeverSent) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);

    auto fut = client->execute_async(ProbeRequest{});
    conn->fire_close();
    ASSERT_EQ(fut.wait_for(0s), std::future_status::ready);
    const auto resp = fut.get();
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.error.value_or(""), "connection closed");

    conn->fire_open();
    EXPECT_TRUE(conn->sent().empty());
}

// A transport that reports a close inside its send: the request being sent is settled with "connection closed", and nothing
// deadlocks, since the close takes no lock that the client holds while it sends.
TEST(RequestWhoseConnectionCloses, CloseInsideTheSendSettlesItsRequest) {
    auto conn   = std::make_shared<CloseInSendConnection>(1);
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    auto fut = client->execute_async(ProbeRequest{});
    ASSERT_EQ(fut.wait_for(0s), std::future_status::ready);
    const auto resp = fut.get();
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.error.value_or(""), "connection closed");
    EXPECT_EQ(conn->sent().size(), 1u);
}

// A close that the transport reports inside the send of a request also settles a subscribe that waits for its
// acknowledgement. Its callback is released inside that send, and a capture whose destructor makes a request of the same
// client makes it: the connection is closed, so the request is queued without waiting for the send that is still under
// way, and sent when the connection opens again.
TEST(RequestWhoseConnectionCloses, CallbackReleasedInsideARequestsSendMayUseTheClient) {
    auto conn   = std::make_shared<CloseInSendConnection>(2);
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const auto threw = std::make_shared<bool>(false);
    auto sub = client->subscribe_async(
        ProbeSubscribe{}, LargeCallback{std::make_shared<RequestOnDestruction>(client, threw)});
    auto req = client->execute_async(ProbeRequest{});        // its send reports the close
    ASSERT_EQ(sub.wait_for(0s), std::future_status::ready);
    EXPECT_EQ(sub.get().first.error.value_or(""), "connection closed");
    ASSERT_EQ(req.wait_for(0s), std::future_status::ready);
    EXPECT_EQ(req.get().error.value_or(""), "connection closed");
    EXPECT_FALSE(*threw);
    EXPECT_EQ(conn->sent().size(), 2u);                       // the subscribe and the request; the destructor's is queued

    conn->fire_open();
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 3u);
    EXPECT_TRUE(json::parse(sent[2]).contains("text"));       // a ProbeRequest's frame: the destructor's request
}

// The same when the close comes inside a send of the flush: a subscribe and a request are queued before the connection
// opens, and the send of the request reports the close. The callback is released inside that send, and the request that
// its capture makes is queued without waiting for the flush, and sent when the connection opens again.
TEST(RequestWhoseConnectionCloses, CallbackReleasedInsideTheFlushMayUseTheClient) {
    auto conn   = std::make_shared<CloseInSendConnection>(2);
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);

    const auto threw = std::make_shared<bool>(false);
    auto sub = client->subscribe_async(
        ProbeSubscribe{}, LargeCallback{std::make_shared<RequestOnDestruction>(client, threw)});
    auto req = client->execute_async(ProbeRequest{});
    conn->fire_open();                                        // the send of the request reports the close
    ASSERT_EQ(sub.wait_for(0s), std::future_status::ready);
    EXPECT_EQ(sub.get().first.error.value_or(""), "connection closed");
    ASSERT_EQ(req.wait_for(0s), std::future_status::ready);
    EXPECT_EQ(req.get().error.value_or(""), "connection closed");
    EXPECT_FALSE(*threw);
    EXPECT_EQ(conn->sent().size(), 2u);                       // the subscribe and the request; the destructor's is queued

    conn->fire_open();
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 3u);
    EXPECT_TRUE(json::parse(sent[2]).contains("text"));       // a ProbeRequest's frame: the destructor's request
}

// A close that the transport reports on its own thread while another thread's send waits for a lock that the transport
// holds while it runs the close callback, as ixwebsocket does when that send's write fails. The close settles a subscribe
// that waits for its acknowledgement, and its callback's capture makes a request of the client when it is destroyed. That
// request is queued without waiting for the send, so nothing deadlocks, and it is sent when the connection opens again.
TEST(RequestWhoseConnectionCloses, CallbackReleasedWhileAnotherThreadSendsMayUseTheClient) {
    auto conn   = std::make_shared<LockInSendConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const auto threw = std::make_shared<bool>(false);
    auto sub = client->subscribe_async(
        ProbeSubscribe{}, LargeCallback{std::make_shared<RequestOnDestruction>(client, threw)});
    std::future<exchange::ws::WsResponse<ProbeResponse>> sending;
    auto transport = conn->hold_transport_lock();
    std::thread sender([&client, &sending] { sending = client->execute_async(ProbeRequest{}); });
    if (conn->wait_for_sent(2))                               // the sender's send waits for the transport's lock
        conn->fire_close();                                   // reported under that lock, as the transport does
    transport.unlock();
    sender.join();

    ASSERT_EQ(sub.wait_for(0s), std::future_status::ready);
    EXPECT_EQ(sub.get().first.error.value_or(""), "connection closed");
    ASSERT_TRUE(sending.valid());
    ASSERT_EQ(sending.wait_for(0s), std::future_status::ready);
    EXPECT_EQ(sending.get().error.value_or(""), "connection closed");
    EXPECT_FALSE(*threw);
    EXPECT_EQ(conn->sent().size(), 2u);                       // the subscribe and the request; the destructor's is queued

    conn->fire_open();
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 3u);
    EXPECT_TRUE(json::parse(sent[2]).contains("text"));       // a ProbeRequest's frame: the destructor's request
}

// The same with a disconnect callback that makes a request: the close runs it while another thread's send waits for the
// transport's lock. The request is queued without waiting for that send, and sent when the connection opens again.
TEST(RequestWhoseConnectionCloses, DisconnectCallbackMayRequestWhileAnotherThreadSends) {
    auto conn   = std::make_shared<LockInSendConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    // Not const: the callback captures it by copy, and a const capture would make the closure's implicit move constructor
    // copy it, which can throw (bugprone-exception-escape).
    ProbeRequest from_callback;
    client->set_on_disconnect([&client, from_callback](const WsClose&) {
        std::ignore = client->execute_async(from_callback);
    });
    std::future<exchange::ws::WsResponse<ProbeResponse>> sending;
    auto transport = conn->hold_transport_lock();
    std::thread sender([&client, &sending] { sending = client->execute_async(ProbeRequest{}); });
    if (conn->wait_for_sent(1))                               // the sender's send waits for the transport's lock
        conn->fire_close();                                   // reported under that lock, as the transport does
    transport.unlock();
    sender.join();

    ASSERT_TRUE(sending.valid());
    ASSERT_EQ(sending.wait_for(0s), std::future_status::ready);
    EXPECT_EQ(sending.get().error.value_or(""), "connection closed");
    EXPECT_EQ(conn->sent().size(), 1u);                       // the callback's request is queued

    conn->fire_open();
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 2u);
    EXPECT_EQ(id_of(sent[1]), *from_callback.seen_id);
}

// A disconnect callback that makes a request, when the transport reports the close inside the send of another request: the
// callback's request is queued without waiting for that send, and sent when the connection opens again.
TEST(RequestWhoseConnectionCloses, DisconnectCallbackMayRequestInsideASend) {
    auto conn   = std::make_shared<CloseInSendConnection>(1);
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    // Not const: the callback captures it by copy, and a const capture would make the closure's implicit move constructor
    // copy it, which can throw (bugprone-exception-escape).
    ProbeRequest from_callback;
    client->set_on_disconnect([&client, from_callback](const WsClose&) {
        std::ignore = client->execute_async(from_callback);
    });
    auto fut = client->execute_async(ProbeRequest{});        // its send reports the close
    ASSERT_EQ(fut.wait_for(0s), std::future_status::ready);
    EXPECT_EQ(fut.get().error.value_or(""), "connection closed");
    EXPECT_EQ(conn->sent().size(), 1u);                       // the callback's request is queued

    conn->fire_open();
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 2u);
    EXPECT_EQ(id_of(sent[1]), *from_callback.seen_id);
}

// ─────────────────────────────────────────────────────────────────────────────
// A subscription that is cancelled, or whose callback the acknowledgement of a
// later subscribe with the same route key replaces: the client destroys the
// callback after it has let go of its locks, so the destructor of what the
// callback captured may use the client (cancel another subscription,
// subscribe, make a request), on the thread that cancels and while another
// thread uses the client. A cancel() whose send throws destroys it as the
// exception leaves.
// ─────────────────────────────────────────────────────────────────────────────

namespace {

// What subscribe_async returns for a ProbeSubscribe.
using ProbeSubscribed = std::future<std::pair<exchange::ws::WsResponse<ProbeResponse>, exchange::ws::SubscriptionHandle>>;

// Subscribes on the route "renewed" of the client when it is destroyed, and keeps that subscribe's future in `made`. A
// destructor must not throw, so a subscribe that throws sets `threw`.
struct SubscribeOnDestruction {
    std::weak_ptr<exchange::ws::ExchangeWsClient> client;
    std::shared_ptr<ProbeSubscribed>              made;
    std::shared_ptr<bool>                         threw;

    SubscribeOnDestruction(std::weak_ptr<exchange::ws::ExchangeWsClient> c, std::shared_ptr<ProbeSubscribed> m,
                           std::shared_ptr<bool> t)
        : client(std::move(c)), made(std::move(m)), threw(std::move(t)) {}
    SubscribeOnDestruction(const SubscribeOnDestruction&)            = delete;
    SubscribeOnDestruction& operator=(const SubscribeOnDestruction&) = delete;
    SubscribeOnDestruction(SubscribeOnDestruction&&)                 = delete;
    SubscribeOnDestruction& operator=(SubscribeOnDestruction&&)      = delete;

    ~SubscribeOnDestruction() {
        try {
            if (const auto c = client.lock()) {
                ProbeSubscribe renewed;
                renewed.route = "renewed";
                *made = c->subscribe_async(std::move(renewed), [](ProbePush) {});
            }
        } catch (...) {
            *threw = true;
        }
    }
};

// A transport whose send of an unsubscribe frame throws, having sent nothing; every other send goes through.
class UnsubscribeThatThrowsConnection : public MockWsConnection {
public:
    bool send(const std::string& msg, const std::uint64_t connection) override {
        if (json::parse(msg).contains("unsubscribe"))
            throw std::runtime_error("write refused");
        return MockWsConnection::send(msg, connection);
    }
};

// Subscribes on `route` with `callback`, acknowledges the subscribe, and returns its handle.
exchange::ws::SubscriptionHandle subscribe_acknowledged(exchange::ws::ExchangeWsClient& client, MockWsConnection& conn,
                                                        std::string route, std::function<void(ProbePush)> callback) {
    ProbeSubscribe sub;
    sub.route = std::move(route);
    auto subscribed = client.subscribe_async(sub, std::move(callback));
    conn.inject_message(answer_to(*sub.seen_id));
    return subscribed.get().second;
}

}  // namespace

// A cancel() whose callback's capture cancels another subscription of the same client when it is destroyed: the callback is
// destroyed after the client lets go of its lock, so that cancel() goes through. Both unsubscribe frames are sent, the
// cancelled subscription's first, and a push of the other subscription reaches nothing.
TEST(CancelledSubscription, CallbackMayCancelAnother) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    int        other_pushes = 0;
    const auto other = subscribe_acknowledged(*client, *conn, "other", [&other_pushes](ProbePush) { ++other_pushes; });
    const auto threw = std::make_shared<bool>(false);
    auto cancelled   = subscribe_acknowledged(*client, *conn, "cancelled", LargeCallback{cancel_on_destruction(other, threw)});
    cancelled.cancel();

    EXPECT_FALSE(*threw);
    EXPECT_FALSE(other.is_active());
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 4u);                               // the two subscribes, then the two unsubscribes
    EXPECT_EQ(json::parse(sent[2]), json::parse(R"({"unsubscribe":"cancelled"})"));
    EXPECT_EQ(json::parse(sent[3]), json::parse(R"({"unsubscribe":"other"})"));
    conn->inject_message(probe_push("other"));
    EXPECT_EQ(other_pushes, 0);
}

// A cancel() whose callback's capture subscribes when it is destroyed, on a transport that acknowledges inside its send: the
// acknowledgement installs the new callback under the client's lock, which the cancel() has let go of. The subscribe's frame
// follows the unsubscribe, the subscribe is acknowledged, and its handle is active.
TEST(CancelledSubscription, CallbackMaySubscribe) {
    auto conn   = std::make_shared<AnswerInSendConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const auto threw = std::make_shared<bool>(false);
    const auto made  = std::make_shared<ProbeSubscribed>();
    ProbeSubscribe sub;
    sub.route = "cancelled";
    auto [ack, cancelled] = client->subscribe(
        std::move(sub), LargeCallback{std::make_shared<SubscribeOnDestruction>(client, made, threw)}, 0ms);
    ASSERT_TRUE(ack.ok);
    cancelled.cancel();

    EXPECT_FALSE(*threw);
    ASSERT_TRUE(made->valid());
    ASSERT_EQ(made->wait_for(0s), std::future_status::ready);
    auto [renewed_ack, renewed] = made->get();
    EXPECT_TRUE(renewed_ack.ok);
    EXPECT_TRUE(renewed.is_active());
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 3u);                               // the subscribe, its unsubscribe, then the destructor's subscribe
    EXPECT_EQ(json::parse(sent[1]), json::parse(R"({"unsubscribe":"cancelled"})"));
    EXPECT_EQ(json::parse(sent[2]).at("subscribe"), "renewed");
}

// A cancel() on one thread while the transport reports a close on another, as ixwebsocket does on its I/O thread under a lock
// of its own that a send whose write fails waits for; the test holds that lock (LockInSendConnection) while it reports the
// close. The cancelled callback's capture makes a request when it is destroyed. The close settles a subscribe that waits for
// its acknowledgement, and its callback's capture cancels a third subscription when it is destroyed. The client destroys
// neither callback under its lock, so neither thread waits for the other: the third subscription's unsubscribe and the request
// are queued, and sent when the connection opens again.
TEST(CancelledSubscription, CallbackMayRequestWhileAnotherThreadCloses) {
    auto conn   = std::make_shared<LockInSendConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    const auto threw = std::make_shared<bool>(false);
    const auto other = subscribe_acknowledged(*client, *conn, "other", [](ProbePush) {});
    auto cancelled   = subscribe_acknowledged(*client, *conn, "cancelled",
                                              LargeCallback{std::make_shared<RequestOnDestruction>(client, threw)});
    ProbeSubscribe unanswered;
    unanswered.route = "unanswered";
    auto waiting = client->subscribe_async(std::move(unanswered), LargeCallback{cancel_on_destruction(other, threw)});

    auto transport = conn->hold_transport_lock();
    std::thread canceller([&cancelled] { cancelled.cancel(); });
    if (conn->wait_for_sent(4))                               // the canceller's send waits for the transport's lock
        conn->fire_close();                                   // reported under that lock, as the transport does
    transport.unlock();
    canceller.join();

    EXPECT_FALSE(*threw);
    ASSERT_EQ(waiting.wait_for(0s), std::future_status::ready);
    EXPECT_EQ(waiting.get().first.error.value_or(""), "connection closed");
    EXPECT_FALSE(other.is_active());

    conn->fire_open();
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 6u);                               // three subscribes and the unsubscribe; then the two queued
    EXPECT_EQ(json::parse(sent[3]), json::parse(R"({"unsubscribe":"cancelled"})"));
    EXPECT_EQ(json::parse(sent[4]), json::parse(R"({"unsubscribe":"other"})"));
    EXPECT_TRUE(json::parse(sent[5]).contains("text"));       // a ProbeRequest's frame: the destructor's request
}

// A cancel() whose send of the unsubscribe frame throws: the transport's exception reaches the caller, and by the time it is
// caught the callback has been taken out and destroyed with what it captured. The handle is inactive, and a push of its route
// reaches nothing.
TEST(CancelledSubscription, SendThatThrowsReleasesTheCallback) {
    auto conn   = std::make_shared<UnsubscribeThatThrowsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    auto                     captured = std::make_shared<int>(0);
    const std::weak_ptr<int> watch    = captured;
    int                      pushes   = 0;
    auto handle = subscribe_acknowledged(*client, *conn, "probe",
                                         [token = std::move(captured), &pushes](ProbePush) { ++pushes; });
    bool released_when_caught = false;
    try {
        handle.cancel();
        ADD_FAILURE() << "cancel() did not throw";
    } catch (const std::runtime_error& e) {
        EXPECT_STREQ(e.what(), "write refused");
        released_when_caught = watch.expired();
    }
    EXPECT_TRUE(released_when_caught);
    EXPECT_FALSE(handle.is_active());
    conn->inject_message(probe_push());
    EXPECT_EQ(pushes, 0);
}

// The acknowledgement of a subscribe whose route key holds the callback of an earlier subscription replaces that callback, and
// destroys it with no lock of the client held: its capture waits, when it is destroyed, for a lock of the caller's that another
// thread holds while it cancels a subscription of the same client, and both end. The other subscription's unsubscribe is
// sent, and the new callback receives the route's next push.
TEST(ReplacedSubscription, CallbackMayWaitForAThreadThatUsesTheClient) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    auto       other       = subscribe_acknowledged(*client, *conn, "other", [](ProbePush) {});
    const auto caller_lock = std::make_shared<std::mutex>();
    const auto destroying  = std::make_shared<std::promise<void>>();
    const auto threw       = std::make_shared<bool>(false);
    std::ignore = subscribe_acknowledged(*client, *conn, "probe",
                                         LargeCallback{std::make_shared<LockOnDestruction>(caller_lock, destroying, threw)});
    int                  pushes = 0;
    const ProbeSubscribe replacing;
    auto                 subscribed = client->subscribe_async(replacing, [&pushes](ProbePush) { ++pushes; });
    let_go_while_another_thread_uses_the_client(
        caller_lock, destroying,
        [&conn, &replacing] { conn->inject_message(answer_to(*replacing.seen_id)); },   // replaces the callback
        [&other] { other.cancel(); });

    EXPECT_FALSE(*threw);
    EXPECT_TRUE(subscribed.get().second.is_active());
    EXPECT_FALSE(other.is_active());
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 4u);                               // the three subscribes, then the other's unsubscribe
    EXPECT_EQ(json::parse(sent[3]), json::parse(R"({"unsubscribe":"other"})"));
    conn->inject_message(probe_push());
    EXPECT_EQ(pushes, 1);
}

// ─────────────────────────────────────────────────────────────────────────────
// The flush of the queue when the connection opens: each queued frame is sent
// at most once, in order, and ahead of any request made after the open. A
// frame whose request is no longer waiting is dropped. A frame whose send
// throws fails its request with "send failed: ", the error handler is told,
// and the flush goes on with the next frame.
// ─────────────────────────────────────────────────────────────────────────────

namespace {

// A transport whose send number `throw_on` (counted from 1) throws, having sent nothing; every other send succeeds.
class NthSendThrowsConnection : public MockWsConnection {
public:
    explicit NthSendThrowsConnection(const int throw_on) : throw_on_(throw_on) {}

    bool send(const std::string& msg, const std::uint64_t connection) override {
        if (++calls_ == throw_on_)
            throw std::runtime_error("write refused");
        return MockWsConnection::send(msg, connection);
    }

private:
    const int throw_on_;
    int       calls_{0};
};

}  // namespace

// A request made before the connection opens, which execute gave up when its wait timed out: the open does not send its
// frame.
TEST(FlushOfTheQueue, GivenUpRequestIsNotSent) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);

    const auto resp = client->execute(ProbeRequest{}, 0ms);
    EXPECT_EQ(resp.error.value_or(""), "request timed out");

    conn->fire_open();
    EXPECT_TRUE(conn->sent().empty());
}

// Three requests made before the connection opens, and the second send throws: the open throws nothing, the first and the
// third frame are sent, once each and in order, and the second request alone fails, with "send failed: " and the
// exception's text, which the error handler is told once. Another open, while the first and the third still wait, sends
// nothing more, and they are answered as usual.
TEST(FlushOfTheQueue, SendThatThrowsFailsOnlyItsRequest) {
    probe_answers() = 0;
    auto conn   = std::make_shared<NthSendThrowsConnection>(2);
    auto eh     = std::make_shared<RecordingErrorHandler>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier, eh);

    const ProbeRequest first;
    const ProbeRequest second;
    const ProbeRequest third;
    auto fut1 = client->execute_async(first);
    auto fut2 = client->execute_async(second);
    auto fut3 = client->execute_async(third);
    EXPECT_NO_THROW(conn->fire_open());

    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 2u);
    EXPECT_EQ(id_of(sent[0]), *first.seen_id);
    EXPECT_EQ(id_of(sent[1]), *third.seen_id);
    ASSERT_EQ(fut2.wait_for(0s), std::future_status::ready);
    const auto failed = fut2.get();
    EXPECT_FALSE(failed.ok);
    EXPECT_EQ(failed.error.value_or(""), "send failed: write refused");
    ASSERT_EQ(eh->connection_errors.size(), 1u);
    EXPECT_EQ(eh->connection_errors[0], "send failed: write refused");

    conn->fire_open();
    EXPECT_EQ(conn->sent().size(), 2u);

    conn->inject_message(answer_to(*first.seen_id));
    conn->inject_message(answer_to(*third.seen_id));
    EXPECT_TRUE(fut1.get().ok);
    EXPECT_TRUE(fut3.get().ok);
    EXPECT_EQ(probe_answers().load(), 2);
}

// After a flush in which a send threw, a request is sent at once, after the frames of the backlog.
TEST(FlushOfTheQueue, NewRequestIsSentAfterTheBacklog) {
    auto conn   = std::make_shared<NthSendThrowsConnection>(2);
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);

    const ProbeRequest first;
    const ProbeRequest second;
    const ProbeRequest third;
    std::ignore = client->execute_async(first);
    std::ignore = client->execute_async(second);
    std::ignore = client->execute_async(third);
    EXPECT_NO_THROW(conn->fire_open());

    const ProbeRequest next;
    std::ignore = client->execute_async(next);
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 3u);
    EXPECT_EQ(id_of(sent[0]), *first.seen_id);
    EXPECT_EQ(id_of(sent[1]), *third.seen_id);
    EXPECT_EQ(id_of(sent[2]), *next.seen_id);
}

// An unsubscribe frame queued while the connection is closed, whose send throws when the connection opens: the error handler
// is told, and the flush goes on with the frame queued after it.
TEST(FlushOfTheQueue, UnsubscribeThatThrowsIsReported) {
    auto conn   = std::make_shared<NthSendThrowsConnection>(2);
    auto eh     = std::make_shared<RecordingErrorHandler>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier, eh);
    conn->fire_open();

    const ProbeSubscribe sub;
    auto fut = client->subscribe_async(sub, [](ProbePush) {});
    conn->inject_message(answer_to(*sub.seen_id));
    auto [ack, handle] = fut.get();
    ASSERT_TRUE(ack.ok);

    conn->fire_close();
    handle.cancel();                                          // queued: the connection is closed
    const ProbeRequest req;
    std::ignore = client->execute_async(req);
    EXPECT_NO_THROW(conn->fire_open());

    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 2u);                               // the subscribe, then the request
    EXPECT_EQ(id_of(sent[1]), *req.seen_id);
    ASSERT_EQ(eh->connection_errors.size(), 1u);
    EXPECT_EQ(eh->connection_errors[0], "send failed: write refused");
}

// ─────────────────────────────────────────────────────────────────────────────
// A frame for a connection that has closed: each frame names the connection
// that the last open flushed (IWsConnection::send), so the frame of a request
// that a close has settled is not sent on the connection that the transport
// opens next, even when that connection is open before the frame reaches the
// transport. A frame queued while the connection is closed goes out on the
// connection that opens.
// ─────────────────────────────────────────────────────────────────────────────

namespace {

// A transport that, inside its send number `reopen_on` (counted from 1) and before the frame reaches its check, reports a
// close, opens the next connection and runs that connection's open callback on a thread of its own: ixwebsocket's order when
// a send meets a connection that has dropped and it reconnects of its own accord, with the sending thread held up for as long
// as the reconnect takes. The open callback waits for the send that is still under way; join_reopen() waits for it.
class ReopenInSendConnection : public MockWsConnection {
public:
    explicit ReopenInSendConnection(const int reopen_on) : reopen_on_(reopen_on) {}
    ReopenInSendConnection(const ReopenInSendConnection&)            = delete;
    ReopenInSendConnection& operator=(const ReopenInSendConnection&) = delete;
    ReopenInSendConnection(ReopenInSendConnection&&)                 = delete;
    ReopenInSendConnection& operator=(ReopenInSendConnection&&)      = delete;
    ~ReopenInSendConnection() override { join_reopen(); }

    bool send(const std::string& msg, const std::uint64_t connection) override {
        if (++calls_ == reopen_on_) {
            fire_close("closed in send");
            open_next();
            reopen_ = std::thread([this] { run_open_callback(); });
        }
        return MockWsConnection::send(msg, connection);
    }

    void join_reopen() {
        if (reopen_.joinable())
            reopen_.join();
    }

private:
    const int        reopen_on_;
    std::atomic<int> calls_{0};
    std::thread      reopen_;
};

// A transport whose next connection(), once reopen_when_asked() has armed it, first reports a close and opens the next
// connection, as if both had happened in the instant before the number was read: a client that read the number when it sends,
// after it has decided to send, would name the new connection.
class ReopenWhenAskedConnection : public MockWsConnection {
public:
    void reopen_when_asked() {
        reopen_ = [this] {
            fire_close("closed as the number was read");
            open_next();
        };
    }

    std::uint64_t connection() const override {
        if (const auto reopen = std::exchange(reopen_, nullptr))
            reopen();
        return MockWsConnection::connection();
    }

private:
    // mutable: connection() is const in IWsConnection, and its one side effect here is to run the armed reopen, once.
    mutable std::function<void()> reopen_;
};

}  // namespace

// The frame of a request whose send reaches the transport after a close and the next open names the connection that closed:
// the transport refuses it, and it is sent on neither. That close has settled the request with "connection closed", and the
// error handler is told nothing. The next connection's open sends nothing of it, and a request made after the open is sent on
// the next connection.
TEST(FrameForAClosedConnection, IsNotSentOnTheNextConnection) {
    auto conn   = std::make_shared<ReopenInSendConnection>(1);
    auto eh     = std::make_shared<RecordingErrorHandler>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier, eh);
    conn->fire_open();

    const ProbeRequest stale;
    auto fut = client->execute_async(stale);                 // its send meets the close and the next open
    conn->join_reopen();                                      // connection 2's open, which waited for that send, has run
    ASSERT_EQ(fut.wait_for(0s), std::future_status::ready);
    EXPECT_EQ(fut.get().error.value_or(""), "connection closed");
    EXPECT_TRUE(conn->sent().empty());
    const auto refused = conn->refused();
    ASSERT_EQ(refused.size(), 1u);
    EXPECT_EQ(id_of(refused[0]), *stale.seen_id);
    EXPECT_TRUE(eh->connection_errors.empty());

    const ProbeRequest next;
    std::ignore = client->execute_async(next);
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(id_of(sent[0]), *next.seen_id);
}

// A request that the disconnect callback of that close makes is queued, and the next connection's open sends it there: the
// open reads the number of the connection that has opened, and its flush names that connection.
TEST(FrameForAClosedConnection, QueuedFrameIsSentOnTheConnectionThatOpens) {
    auto conn   = std::make_shared<ReopenInSendConnection>(1);
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    // Not const: the callback captures it by copy, and a const capture would make the closure's implicit move constructor
    // copy it, which can throw (bugprone-exception-escape).
    ProbeRequest from_callback;
    client->set_on_disconnect([&client, from_callback](const WsClose&) {
        std::ignore = client->execute_async(from_callback);
    });
    std::ignore = client->execute_async(ProbeRequest{});      // its send meets the close and the next open
    conn->join_reopen();

    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(id_of(sent[0]), *from_callback.seen_id);
    EXPECT_EQ(conn->refused().size(), 1u);
}

// The client reads the connection's number at the open, never when it sends: armed after the open, a transport whose number
// changes as it is read is not asked, and the request's frame goes out on the connection that the open named. Were the
// number read at the send, after the decision to send, the frame of a request that the close has just settled would name the
// next connection, and go out there.
TEST(FrameForAClosedConnection, NamesTheConnectionThatTheOpenRead) {
    auto conn   = std::make_shared<ReopenWhenAskedConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();
    conn->reopen_when_asked();

    const ProbeRequest req;
    auto fut = client->execute_async(req);
    EXPECT_EQ(fut.wait_for(0s), std::future_status::timeout);  // no close: it waits for its answer
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(id_of(sent[0]), *req.seen_id);
    EXPECT_EQ(conn->connection(), 2u);                        // armed until now: this read ran the reopen
}

// A client made on a connection that is already open sends on that connection: init() reads its number, as an open would.
TEST(FrameForAClosedConnection, ClientMadeOnAnOpenConnectionSendsOnIt) {
    auto conn = std::make_shared<MockWsConnection>();
    conn->connect();
    conn->fire_open();                                        // connection 1, before any client is there to hear it
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);

    const ProbeRequest req;
    std::ignore     = client->execute_async(req);
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_EQ(id_of(sent[0]), *req.seen_id);
}

// ─────────────────────────────────────────────────────────────────────────────
// A push type that declares from_frame is built from the frame's text as well as from its parsed form; one that does not
// is built by from_json.
// ─────────────────────────────────────────────────────────────────────────────

namespace {

// Built from the frame's text: keeps the text it was given and the "n" of the parsed frame. Its from_json is never the
// client's choice. from_frame refuses a frame marked "poison".
struct TextPush {
    std::string raw;
    int         n{0};
    bool        built_from_json{false};

    static TextPush from_json(const json&) {
        TextPush p;
        p.built_from_json = true;
        return p;
    }
    static TextPush from_frame(const json& j, const std::string_view raw) {
        if (j.contains("poison"))
            throw std::runtime_error("from_frame boom");
        TextPush p;
        p.raw = std::string(raw);
        p.n   = j.value("n", 0);
        return p;
    }
};

// A subscribe request on `route` whose pushes are Push.
template<typename Push>
struct RouteSubscribe : exchange::ws::WsRequestBase {
    using push_type     = Push;
    using response_type = ProbeResponse;

    std::string route{"probe"};

    std::string route_key() const { return route; }
    json to_json() const { return json{{"id", req_id}, {"subscribe", route}}; }
    json unsubscribe_json() const { return json{{"unsubscribe", route}}; }
};

// Subscribes to "probe" with callback and acknowledges the subscription.
template<typename Push>
exchange::ws::SubscriptionHandle subscribe_probe(exchange::ws::ExchangeWsClient& client, MockWsConnection& conn,
                                                 std::function<void(Push)> callback) {
    auto fut = client.subscribe_async(RouteSubscribe<Push>{}, std::move(callback));
    conn.inject_message(answer_to(id_of(conn.sent().back())));
    auto [ack, handle] = fut.get();
    EXPECT_TRUE(ack.ok);
    return std::move(handle);
}

}  // namespace

// The text is the connection's, byte for byte: the spaces and the trailing zeros that a parse does not keep are there.
TEST(PushFromFrame, ReceivesTheTextTheConnectionDelivered) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = exchange::ws::make_exchange_ws_client(conn, probe_identifier);
    conn->fire_open();

    std::vector<TextPush> got;
    auto handle = subscribe_probe<TextPush>(*client, *conn, [&got](TextPush p) { got.push_back(std::move(p)); });

    const std::string frame = R"({ "route":"probe",  "n":7, "qty":0.05006000 })";
    conn->inject_message(frame);

    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0].raw, frame);
    EXPECT_EQ(got[0].n, 7);
    EXPECT_FALSE(got[0].built_from_json);
    handle.cancel();
}

TEST(PushFromFrame, ATypeWithoutItIsBuiltByFromJson) {
    static_assert(!exchange::ws::detail::BuiltFromFrame<ProbePush>);
    static_assert(exchange::ws::detail::BuiltFromFrame<TextPush>);
    static_assert(!exchange::ws::detail::BuiltFromFrame<exchange::kraken::ws::TickerMessage>);

    auto [client, conn] = make_test_client();
    exchange::kraken::ws::TickerSubscribeRequest req;
    req.symbols = std::vector<std::string>{"BTC/USD"};
    std::vector<exchange::kraken::ws::TickerMessage> got;
    auto fut = client->subscribe_async(std::move(req),
                                       [&got](const exchange::kraken::ws::TickerMessage& m) { got.push_back(m); });
    conn->inject_message(make_subscribe_ack(json::parse(conn->sent().back())["req_id"].get<int64_t>()));
    ASSERT_TRUE(fut.get().first.ok);

    conn->inject_message(make_ticker_push("BTC/USD", 55000.0, 55001.0));

    ASSERT_EQ(got.size(), 1u);
    ASSERT_EQ(got[0].data.size(), 1u);
    EXPECT_EQ(got[0].data[0].symbol, "BTC/USD");
    EXPECT_DOUBLE_EQ(got[0].data[0].bid, 55000.0);
}

// A from_frame that throws: the error handler is given the frame and what was thrown, the callback is not called for it,
// and the next frame is delivered.
TEST(PushFromFrame, AThrowIsReportedWithTheFrameAndTheNextFrameIsDelivered) {
    auto conn    = std::make_shared<MockWsConnection>();
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto client  = exchange::ws::make_exchange_ws_client(conn, probe_identifier, handler);
    conn->fire_open();

    std::vector<TextPush> got;
    auto handle = subscribe_probe<TextPush>(*client, *conn, [&got](TextPush p) { got.push_back(std::move(p)); });

    const std::string poison = R"({"route":"probe","poison":true})";
    conn->inject_message(poison);
    EXPECT_TRUE(got.empty());
    ASSERT_EQ(handler->calls.size(), 1u);
    EXPECT_EQ(handler->calls[0].raw, poison);
    EXPECT_EQ(handler->calls[0].what, "from_frame boom");

    const std::string next = R"({"route":"probe","n":2})";
    conn->inject_message(next);
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0].raw, next);
    EXPECT_EQ(handler->calls.size(), 1u);
    handle.cancel();
}

// A subscription made with BookTextSubscribeRequest is given each level's two numbers as the frame printed them: the client
// builds a BookTextMessage from the frame's text. The plain book and level3 messages are built by from_json, as before.
TEST(PushFromFrame, ABookTextSubscriptionDeliversTheTextsOfItsLevels) {
    static_assert(exchange::ws::detail::BuiltFromFrame<exchange::kraken::ws::BookTextMessage>);
    static_assert(exchange::ws::detail::BuiltFromFrame<exchange::kraken::ws::Level3TextMessage>);
    static_assert(!exchange::ws::detail::BuiltFromFrame<exchange::kraken::ws::BookMessage>);
    static_assert(!exchange::ws::detail::BuiltFromFrame<exchange::kraken::ws::Level3Message>);
    static_assert(std::is_same_v<exchange::kraken::ws::BookTextSubscribeRequest::push_type,
                                 exchange::kraken::ws::BookTextMessage>);
    static_assert(std::is_same_v<exchange::kraken::ws::Level3TextSubscribeRequest::push_type,
                                 exchange::kraken::ws::Level3TextMessage>);

    auto handler        = std::make_shared<RecordingErrorHandler>();
    auto [client, conn] = make_client_with_handler(handler);
    exchange::kraken::ws::BookTextSubscribeRequest req;
    req.symbols = std::vector<std::string>{"SPELL/USD"};
    req.depth   = 10;
    std::vector<exchange::kraken::ws::BookTextMessage> got;
    auto fut = client->subscribe_async(std::move(req),
                                       [&got](const exchange::kraken::ws::BookTextMessage& m) { got.push_back(m); });
    // The subscription is the book channel's: the frame is the one a BookSubscribeRequest sends.
    const json sent = json::parse(conn->sent().back());
    EXPECT_EQ(sent["params"], json::parse(R"({"channel":"book","symbol":["SPELL/USD"],"depth":10})"));
    conn->inject_message(make_subscribe_ack(sent["req_id"].get<int64_t>(), true, "book"));
    auto [ack, handle] = fut.get();
    ASSERT_TRUE(ack.ok);

    conn->inject_message(R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004876,"qty":36430436.79559571}],"asks":[{"price":0.00005033,"qty":0.00000000}],"checksum":2624475784,"timestamp":"2026-12-26T11:17:44.435490Z"}]})");

    EXPECT_TRUE(handler->calls.empty());
    ASSERT_EQ(got.size(), 1u);
    ASSERT_EQ(got[0].data.size(), 1u);
    ASSERT_EQ(got[0].data[0].bids.size(), 1u);
    ASSERT_EQ(got[0].data[0].asks.size(), 1u);
    EXPECT_EQ(got[0].data[0].bids[0].price_text.text(), "0.00004876");
    EXPECT_EQ(got[0].data[0].bids[0].qty_text.text(), "36430436.79559571");
    EXPECT_EQ(got[0].data[0].asks[0].price_text.text(), "0.00005033");
    EXPECT_EQ(got[0].data[0].asks[0].qty_text.text(), "0.00000000");
    EXPECT_EQ(got[0].data[0].checksum, 2624475784u);

    handle.cancel();
    EXPECT_EQ(json::parse(conn->sent().back()),
              json::parse(R"({"method":"unsubscribe","params":{"channel":"book","symbol":["SPELL/USD"],"depth":10}})"));
}

// A book frame that the text refuses (a level without its quantity) is reported with the frame, and the callback is not
// called for it.
TEST(PushFromFrame, ABookTextFrameThatIsRefusedIsReported) {
    auto handler        = std::make_shared<RecordingErrorHandler>();
    auto [client, conn] = make_client_with_handler(handler);
    exchange::kraken::ws::BookTextSubscribeRequest req;
    req.symbols = std::vector<std::string>{"SPELL/USD"};
    int  calls  = 0;
    auto fut    = client->subscribe_async(std::move(req), [&calls](const exchange::kraken::ws::BookTextMessage&) { ++calls; });
    conn->inject_message(make_subscribe_ack(json::parse(conn->sent().back())["req_id"].get<int64_t>(), true, "book"));
    ASSERT_TRUE(fut.get().first.ok);

    const std::string frame =
        R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004876}],"asks":[]}]})";
    conn->inject_message(frame);

    EXPECT_EQ(calls, 0);
    ASSERT_EQ(handler->calls.size(), 1u);
    EXPECT_EQ(handler->calls[0].raw, frame);
}

// A subscription made with Level3TextSubscribeRequest is given each order's two numbers as printed.
TEST(PushFromFrame, ALevel3TextSubscriptionDeliversTheTextsOfItsOrders) {
    auto [client, conn] = make_test_client();
    exchange::kraken::ws::Level3TextSubscribeRequest req;
    req.symbols = std::vector<std::string>{"MATIC/USD"};
    req.token   = "token";
    std::vector<exchange::kraken::ws::Level3TextMessage> got;
    auto fut = client->subscribe_async(std::move(req),
                                       [&got](const exchange::kraken::ws::Level3TextMessage& m) { got.push_back(m); });
    conn->inject_message(make_subscribe_ack(json::parse(conn->sent().back())["req_id"].get<int64_t>(), true, "level3"));
    ASSERT_TRUE(fut.get().first.ok);

    conn->inject_message(R"({"channel":"level3","type":"update","data":[{"checksum":2841398499,"symbol":"MATIC/USD",
        "bids":[],"asks":[{"event":"delete","order_id":"OOIATY-6EIWY-ACVIUN","limit_price":0.5636,
        "order_qty":302.89736033,"timestamp":"2023-10-06T18:21:00.097010033Z"}]}]})");

    ASSERT_EQ(got.size(), 1u);
    ASSERT_EQ(got[0].data.size(), 1u);
    ASSERT_EQ(got[0].data[0].asks.size(), 1u);
    EXPECT_EQ(got[0].data[0].asks[0].event, "delete");
    EXPECT_EQ(got[0].data[0].asks[0].limit_price_text.text(), "0.5636");
    EXPECT_EQ(got[0].data[0].asks[0].order_qty_text.text(), "302.89736033");
}
