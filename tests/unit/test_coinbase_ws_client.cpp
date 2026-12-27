// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Verifies the bespoke CoinbaseStreamClient (plan coinbase-exchange-adapter §2 Option A) against the
// shared MockWsConnection — no sockets, no sleeps: pre-open queuing, typed
// type-keyed dispatch, the signed user-channel subscribe frame, subscriptions/
// error routing, malformed-frame handling, idempotent cancel(), a subscribe that
// throws, concurrent subscribes of one message type, the one callback object of
// a subscription, and the callbacks that cancel() and the observers' setters
// let go of, which are destroyed after the client's lock.

#include "exchange/coinbase/ws_streams.hpp"
#include "assert_has_value.hpp"
#include "mock_ws_connection.hpp"
#include "coinbase_ws_example_json.hpp"
#include "on_destruction.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

using namespace exchange::coinbase::ws;
namespace wf = coinbase_ws_fixtures;

namespace {

struct RecordingErrorHandler : exchange::ws::IWsErrorHandler {
    int         malformed{0};
    int         conn_errors{0};
    std::string last_conn_msg;
    void on_malformed_frame(const std::string&, const std::exception&) override { ++malformed; }
    void on_connection_error(const std::string& reason) override {
        ++conn_errors;
        last_conn_msg = reason;
    }
};

CoinbaseWsCredentials test_creds() {
    return CoinbaseWsCredentials{"my-key", "dGVzdHNlY3JldGtleQ==", "my-pass"};
}

} // namespace

// ── Pre-open queuing + subscribe frame shape ──────────────────────────────────

TEST(CoinbaseWsClient, PreOpenSubscribeIsQueuedThenFlushed) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);

    auto h = client->subscribe_ticker({"BTC-USD"}, [](const CoinbaseTickerEvent&) {});
    EXPECT_TRUE(conn->sent().empty());  // queued until open
    EXPECT_TRUE(h.is_active());

    conn->fire_open();

    ASSERT_EQ(conn->sent().size(), 1u);
    auto sub = json::parse(conn->sent()[0]);
    EXPECT_EQ(sub.at("type"), "subscribe");
    EXPECT_EQ(sub.at("channels"), json::array({"ticker"}));
    EXPECT_EQ(sub.at("product_ids"), json::array({"BTC-USD"}));
}

// ── Typed dispatch by message "type" ──────────────────────────────────────────

TEST(CoinbaseWsClient, TickerFrameDispatchedToTypedCallback) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);

    std::optional<CoinbaseTickerEvent> got;
    client->subscribe_ticker({"BTC-USD"}, [&](CoinbaseTickerEvent e) { got = std::move(e); });
    conn->fire_open();
    conn->inject_message(std::string(wf::TICKER_JSON));

    ASSERT_HAS_VALUE(got);
    EXPECT_EQ(got->product_id, "BTC-USD");
    EXPECT_EQ(got->trade_id, 1040406588);
    EXPECT_DOUBLE_EQ(got->price, 63212.97);
    EXPECT_DOUBLE_EQ(got->best_bid, 63212.97);
    EXPECT_DOUBLE_EQ(got->best_ask, 63212.98);
    EXPECT_EQ(got->side, "buy");
}

TEST(CoinbaseWsClient, Level2SnapshotAndUpdateRouteToTheirCallbacks) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);

    std::optional<CoinbaseL2Snapshot> snap;
    std::optional<CoinbaseL2Update>   upd;
    client->subscribe_level2({"BTC-USD"},
                             [&](CoinbaseL2Snapshot s) { snap = std::move(s); },
                             [&](CoinbaseL2Update u)   { upd  = std::move(u); });
    conn->fire_open();

    conn->inject_message(std::string(wf::SNAPSHOT_JSON));
    ASSERT_HAS_VALUE(snap);
    ASSERT_EQ(snap->bids.size(), 2u);
    EXPECT_DOUBLE_EQ(snap->bids[0].price, 63210.11);
    EXPECT_DOUBLE_EQ(snap->asks[1].size, 2.1);

    conn->inject_message(std::string(wf::L2UPDATE_JSON));
    ASSERT_HAS_VALUE(upd);
    ASSERT_EQ(upd->changes.size(), 2u);
    EXPECT_EQ(upd->changes[0].side, "buy");
    EXPECT_DOUBLE_EQ(upd->changes[0].price, 63210.11);
    EXPECT_DOUBLE_EQ(upd->changes[0].size, 0.3);
}

TEST(CoinbaseWsClient, Level2BatchSubscribeFrameUsesLevel2BatchChannel) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);

    client->subscribe_level2_batch({"BTC-USD", "ETH-USD"},
                                   [](const CoinbaseL2Snapshot&) {},
                                   [](const CoinbaseL2Update&) {});
    conn->fire_open();

    ASSERT_EQ(conn->sent().size(), 1u);
    auto sub = json::parse(conn->sent()[0]);
    EXPECT_EQ(sub.at("type"), "subscribe");
    EXPECT_EQ(sub.at("channels"), json::array({"level2_batch"}));
    EXPECT_EQ(sub.at("product_ids"), json::array({"BTC-USD", "ETH-USD"}));
}

TEST(CoinbaseWsClient, Level2BatchSnapshotAndUpdateRouteToTheirCallbacks) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);

    std::optional<CoinbaseL2Snapshot> snap;
    std::optional<CoinbaseL2Update>   upd;
    client->subscribe_level2_batch({"BTC-USD"},
                                   [&](CoinbaseL2Snapshot s) { snap = std::move(s); },
                                   [&](CoinbaseL2Update u)   { upd  = std::move(u); });
    conn->fire_open();

    conn->inject_message(std::string(wf::SNAPSHOT_JSON));
    ASSERT_HAS_VALUE(snap);
    ASSERT_EQ(snap->bids.size(), 2u);
    EXPECT_DOUBLE_EQ(snap->bids[0].price, 63210.11);
    EXPECT_DOUBLE_EQ(snap->asks[1].size, 2.1);

    conn->inject_message(std::string(wf::L2UPDATE_JSON));
    ASSERT_HAS_VALUE(upd);
    ASSERT_EQ(upd->changes.size(), 2u);
    EXPECT_EQ(upd->changes[0].side, "buy");
    EXPECT_DOUBLE_EQ(upd->changes[0].price, 63210.11);
    EXPECT_DOUBLE_EQ(upd->changes[0].size, 0.3);
}

TEST(CoinbaseWsClient, MatchFrameDispatched) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);

    std::optional<CoinbaseMatchEvent> got;
    client->subscribe_matches({"BTC-USD"}, [&](CoinbaseMatchEvent e) { got = std::move(e); });
    conn->fire_open();
    conn->inject_message(std::string(wf::MATCH_JSON));

    ASSERT_HAS_VALUE(got);
    EXPECT_EQ(got->trade_id, 1040406589);
    EXPECT_DOUBLE_EQ(got->price, 63212.98);
    EXPECT_EQ(got->side, "sell");
    EXPECT_EQ(got->maker_order_id, "m1b2c3d4-0000-4000-8000-000000000001");
}

TEST(CoinbaseWsClient, HeartbeatFrameDispatched) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);

    std::optional<CoinbaseHeartbeatEvent> got;
    client->subscribe_heartbeat({"BTC-USD"}, [&](CoinbaseHeartbeatEvent e) { got = std::move(e); });
    conn->fire_open();
    conn->inject_message(std::string(wf::HEARTBEAT_JSON));

    ASSERT_HAS_VALUE(got);
    EXPECT_EQ(got->sequence, 7100000003);
    EXPECT_EQ(got->last_trade_id, 1040406590);
    EXPECT_EQ(got->product_id, "BTC-USD");
}

// ── subscriptions ack + error routing ─────────────────────────────────────────

TEST(CoinbaseWsClient, SubscriptionsConfirmationObserved) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);

    std::optional<json> captured;
    client->set_on_subscriptions([&](const json& j) { captured = j; });
    conn->fire_open();
    conn->inject_message(std::string(wf::SUBSCRIPTIONS_JSON));

    ASSERT_HAS_VALUE(captured);
    EXPECT_EQ(captured->at("type"), "subscriptions");
}

TEST(CoinbaseWsClient, ErrorFrameRoutedToCallbackAndErrorHandler) {
    auto conn    = std::make_shared<MockWsConnection>();
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto client  = make_coinbase_stream_client(conn, handler);

    std::optional<CoinbaseErrorEvent> err;
    client->set_on_error([&](const CoinbaseErrorEvent& e) { err = e; });
    conn->fire_open();
    conn->inject_message(std::string(wf::ERROR_JSON));

    ASSERT_HAS_VALUE(err);
    EXPECT_EQ(err->message, "Failed to subscribe");
    EXPECT_EQ(handler->conn_errors, 1);
    EXPECT_EQ(handler->last_conn_msg, "Failed to subscribe");
}

// A transport error with an HTTP status is a refused upgrade and goes to on_handshake_refused with the status; one without
// goes to on_connection_error. A handler that overrides only on_connection_error gets the refusal's text there.
TEST(CoinbaseWsClient, ARefusedUpgradeIsRoutedWithItsStatus) {
    struct RefusalHandler : RecordingErrorHandler {
        std::vector<int> refused;
        void on_handshake_refused(const int http_status, const std::string&) override { refused.push_back(http_status); }
    };
    auto conn    = std::make_shared<MockWsConnection>();
    auto handler = std::make_shared<RefusalHandler>();
    auto client  = make_coinbase_stream_client(conn, handler);

    conn->fire_error(exchange::ws::WsError{.reason = "Expecting status 101, got 429", .http_status = 429});
    EXPECT_EQ(handler->refused, std::vector<int>{429});
    EXPECT_EQ(handler->conn_errors, 0);

    conn->fire_error("Connection reset");
    EXPECT_EQ(handler->refused, std::vector<int>{429});
    EXPECT_EQ(handler->conn_errors, 1);
    EXPECT_EQ(handler->last_conn_msg, "Connection reset");
}

TEST(CoinbaseWsClient, AHandlerWithoutTheRefusalMethodStillGetsTheText) {
    auto conn    = std::make_shared<MockWsConnection>();
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto client  = make_coinbase_stream_client(conn, handler);

    conn->fire_error(exchange::ws::WsError{.reason = "Expecting status 101, got 403", .http_status = 403});
    EXPECT_EQ(handler->conn_errors, 1);
    EXPECT_EQ(handler->last_conn_msg, "Expecting status 101, got 403");
}

TEST(CoinbaseWsClient, MalformedFrameGoesToErrorHandler) {
    auto conn    = std::make_shared<MockWsConnection>();
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto client  = make_coinbase_stream_client(conn, handler);

    conn->fire_open();
    conn->inject_message("{ this is not valid json");

    EXPECT_EQ(handler->malformed, 1);
}

// ── Authenticated user channel ────────────────────────────────────────────────

TEST(CoinbaseWsClient, UserChannelSubscribeFrameIsSigned) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);
    const auto creds = test_creds();

    client->subscribe_user(creds, {"BTC-USD"}, [](const CoinbaseLifecycleEvent&) {});
    conn->fire_open();

    ASSERT_EQ(conn->sent().size(), 1u);
    auto frame = json::parse(conn->sent()[0]);
    EXPECT_EQ(frame.at("type"), "subscribe");
    EXPECT_EQ(frame.at("channels"), json::array({"user"}));
    EXPECT_EQ(frame.at("key"), "my-key");
    EXPECT_EQ(frame.at("passphrase"), "my-pass");

    const std::string ts = frame.at("timestamp");
    EXPECT_FALSE(ts.empty());
    EXPECT_EQ(frame.at("signature"),
              exchange::coinbase::rest::detail::coinbase_sign(
                  creds.api_secret, ts, "GET", "/users/self/verify", ""));
}

TEST(CoinbaseWsClient, UserLifecycleEventsDispatched) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);

    std::optional<CoinbaseLifecycleEvent> ev;
    client->subscribe_user(test_creds(), {"BTC-USD"},
                           [&](CoinbaseLifecycleEvent e) { ev = std::move(e); });
    conn->fire_open();

    conn->inject_message(std::string(wf::USER_RECEIVED_JSON));
    ASSERT_HAS_VALUE(ev);
    EXPECT_EQ(ev->type, "received");
    EXPECT_EQ(ev->order_id, "d0c5a4f3-0000-4000-8000-000000000010");
    EXPECT_EQ(ev->side, "buy");
    ASSERT_HAS_VALUE(ev->price);
    EXPECT_DOUBLE_EQ(*ev->price, 30000.0);

    conn->inject_message(std::string(wf::USER_DONE_JSON));
    ASSERT_HAS_VALUE(ev);
    EXPECT_EQ(ev->type, "done");
    ASSERT_HAS_VALUE(ev->reason);
    EXPECT_EQ(*ev->reason, "filled");
    ASSERT_HAS_VALUE(ev->remaining_size);
    EXPECT_DOUBLE_EQ(*ev->remaining_size, 0.0);
}

// ── Cancellation ──────────────────────────────────────────────────────────────

TEST(CoinbaseWsClient, CancelRemovesCallbackSendsUnsubscribeAndIsIdempotent) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);

    int count = 0;
    auto h = client->subscribe_ticker({"BTC-USD"}, [&](const CoinbaseTickerEvent&) { ++count; });
    conn->fire_open();                       // flushes the subscribe (sent[0])
    conn->inject_message(std::string(wf::TICKER_JSON));
    EXPECT_EQ(count, 1);

    h.cancel();
    ASSERT_EQ(conn->sent().size(), 2u);  // subscribe + unsubscribe
    auto unsub = json::parse(conn->sent()[1]);
    EXPECT_EQ(unsub.at("type"), "unsubscribe");
    EXPECT_EQ(unsub.at("channels"), json::array({"ticker"}));
    EXPECT_FALSE(h.is_active());

    conn->inject_message(std::string(wf::TICKER_JSON));   // callback removed
    EXPECT_EQ(count, 1);

    h.cancel();                              // idempotent — no extra unsubscribe
    EXPECT_EQ(conn->sent().size(), 2u);
}

// ── A subscribe that throws ───────────────────────────────────────────────────
//
// A frame that cannot be made (dump() refuses a string that is not UTF-8) or a
// send that throws: the exception reaches the caller, each message type is left
// as if the subscribe had never been made, and the subscribe's own callback is
// released.
// A callback that a subscribe replaces or releases is destroyed after the
// client's lock is released.

namespace {

// A transport whose next send, once fail_next_send() has armed it, throws instead of sending. Before it throws it runs the
// action given to fail_next_send(), if any, which may call back into the client; the sends of that call, and every send after
// the one that throws, go through.
class FailingSendConnection : public MockWsConnection {
public:
    void fail_next_send(std::function<void()> during_send = {}) {
        fail_next_   = true;
        during_send_ = std::move(during_send);
    }

    bool send(const std::string& msg, const std::uint64_t connection) override {
        if (!fail_next_)
            return MockWsConnection::send(msg, connection);
        fail_next_             = false;
        const auto during_send = std::exchange(during_send_, nullptr);
        if (during_send)
            during_send();
        throw std::runtime_error("send failed");
    }

private:
    bool                  fail_next_{false};
    std::function<void()> during_send_;
};

// Subscribes to the heartbeat channel on the client when it is destroyed. A destructor must not throw, so a subscribe that
// throws sets `threw`.
struct SubscribeOnDestruction {
    std::weak_ptr<CoinbaseStreamClient> client;
    std::shared_ptr<bool>               threw;

    SubscribeOnDestruction(std::weak_ptr<CoinbaseStreamClient> c, std::shared_ptr<bool> t)
        : client(std::move(c)), threw(std::move(t)) {}
    SubscribeOnDestruction(const SubscribeOnDestruction&)            = delete;
    SubscribeOnDestruction& operator=(const SubscribeOnDestruction&) = delete;
    SubscribeOnDestruction(SubscribeOnDestruction&&)                 = delete;
    SubscribeOnDestruction& operator=(SubscribeOnDestruction&&)      = delete;

    ~SubscribeOnDestruction() {
        try {
            if (const auto c = client.lock())
                std::ignore = c->subscribe_heartbeat({"BTC-USD"}, [](const CoinbaseHeartbeatEvent&) {});
        } catch (...) {
            *threw = true;
        }
    }
};

// A callback of any of the client's kinds (a subscription's, the error or the subscriptions observer) that holds an object
// whose destructor uses the client, a SubscribeOnDestruction or another. It is too large for the buffer inside std::function
// (libc++'s holds three pointers), so a moved std::function hands it on and keeps no copy: the client holds the only one.
struct LargeCallback {
    std::shared_ptr<void>       capture;
    std::array<std::int64_t, 8> padding{};

    explicit LargeCallback(std::shared_ptr<void> c) : capture(std::move(c)) {}
    template<typename Event>
    void operator()(const Event&) const {}
};

}  // namespace

// A product id that is not UTF-8: subscribe_ticker throws json::type_error and sends nothing, and the callback, with what it
// captured, is released when the call throws. A ticker frame injected after it reaches nothing.
TEST(CoinbaseSubscribeThatThrows, ProductIdThatIsNotUtf8LeavesNoCallback) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    auto captured = std::make_shared<int>(0);
    const std::weak_ptr<int> watch = captured;
    int calls = 0;
    EXPECT_THROW(std::ignore = client->subscribe_ticker(
                     {"BTC-\xff"}, [token = std::move(captured), &calls](const CoinbaseTickerEvent&) { ++calls; }),
                 json::type_error);
    EXPECT_TRUE(conn->sent().empty());
    EXPECT_TRUE(watch.expired());
    conn->inject_message(std::string(wf::TICKER_JSON));
    EXPECT_EQ(calls, 0);
}

// A user-channel credential that is not UTF-8: the unsubscribe frame, which carries no credential, can be made, and the
// subscribe frame cannot. The same holds: json::type_error, nothing sent, the capture released, and frames of the channel's
// types reach nothing.
TEST(CoinbaseSubscribeThatThrows, CredentialThatIsNotUtf8LeavesNoCallback) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    auto creds    = test_creds();
    creds.api_key = "my-key\xff";
    auto captured = std::make_shared<int>(0);
    const std::weak_ptr<int> watch = captured;
    int calls = 0;
    EXPECT_THROW(std::ignore = client->subscribe_user(
                     creds, {"BTC-USD"},
                     [token = std::move(captured), &calls](const CoinbaseLifecycleEvent&) { ++calls; }),
                 json::type_error);
    EXPECT_TRUE(conn->sent().empty());
    EXPECT_TRUE(watch.expired());
    conn->inject_message(std::string(wf::USER_RECEIVED_JSON));
    conn->inject_message(std::string(wf::USER_DONE_JSON));
    EXPECT_EQ(calls, 0);
}

// A send that throws, on an open connection: the exception reaches the caller, the callbacks, with what they captured, are
// released, and frames of both of the channel's types injected after it reach nothing.
TEST(CoinbaseSubscribeThatThrows, SendThatThrowsLeavesNoCallback) {
    auto conn   = std::make_shared<FailingSendConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    auto captured = std::make_shared<int>(0);
    const std::weak_ptr<int> watch = captured;
    int calls = 0;
    conn->fail_next_send();
    EXPECT_THROW(std::ignore = client->subscribe_level2(
                     {"BTC-USD"},
                     [token = std::move(captured), &calls](const CoinbaseL2Snapshot&) { ++calls; },
                     [&calls](const CoinbaseL2Update&) { ++calls; }),
                 std::runtime_error);
    EXPECT_TRUE(conn->sent().empty());
    EXPECT_TRUE(watch.expired());
    conn->inject_message(std::string(wf::SNAPSHOT_JSON));
    conn->inject_message(std::string(wf::L2UPDATE_JSON));
    EXPECT_EQ(calls, 0);
}

// A re-subscribe whose send throws leaves the previous subscription's callback in place: it receives the next frame, and the
// callback of the re-subscribe never does.
TEST(CoinbaseSubscribeThatThrows, FailedResubscribeKeepsThePreviousCallback) {
    auto conn   = std::make_shared<FailingSendConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    int previous_calls = 0;
    int failed_calls   = 0;
    const auto handle =
        client->subscribe_ticker({"BTC-USD"}, [&previous_calls](const CoinbaseTickerEvent&) { ++previous_calls; });
    conn->fail_next_send();
    EXPECT_THROW(std::ignore = client->subscribe_ticker(
                     {"ETH-USD"}, [&failed_calls](const CoinbaseTickerEvent&) { ++failed_calls; }),
                 std::runtime_error);
    EXPECT_TRUE(handle.is_active());
    EXPECT_EQ(conn->sent().size(), 1u);
    conn->inject_message(std::string(wf::TICKER_JSON));
    EXPECT_EQ(previous_calls, 1);
    EXPECT_EQ(failed_calls, 0);
}

// A message type that something else changed while the subscribe was under way keeps what it holds: this transport's send
// makes a nested subscribe of the same type through the client, whose own send goes through, and then throws. The nested
// subscribe's callback receives the next frame; neither the failed subscribe's callback nor the one it replaced does.
TEST(CoinbaseSubscribeThatThrows, NestedSubscribeDuringTheSendStands) {
    auto conn   = std::make_shared<FailingSendConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    int previous_calls = 0;
    int nested_calls   = 0;
    int failed_calls   = 0;
    std::ignore = client->subscribe_ticker({"BTC-USD"}, [&previous_calls](const CoinbaseTickerEvent&) { ++previous_calls; });
    CoinbaseSubscriptionHandle nested;
    conn->fail_next_send([&client, &nested, &nested_calls] {
        nested = client->subscribe_ticker({"BTC-USD"}, [&nested_calls](const CoinbaseTickerEvent&) { ++nested_calls; });
    });
    EXPECT_THROW(std::ignore = client->subscribe_ticker(
                     {"BTC-USD"}, [&failed_calls](const CoinbaseTickerEvent&) { ++failed_calls; }),
                 std::runtime_error);
    EXPECT_TRUE(nested.is_active());
    EXPECT_EQ(conn->sent().size(), 2u);                        // the first subscribe and the nested one
    conn->inject_message(std::string(wf::TICKER_JSON));
    EXPECT_EQ(nested_calls, 1);
    EXPECT_EQ(failed_calls, 0);
    EXPECT_EQ(previous_calls, 0);
}

// A cancel() made while the subscribe was under way stands: this transport's send cancels the previous subscription of the
// same type, whose unsubscribe goes through, and then throws. The type keeps no callback, so the next frame reaches neither
// the cancelled subscription's callback nor the failed subscribe's.
TEST(CoinbaseSubscribeThatThrows, CancelDuringTheSendStands) {
    auto conn   = std::make_shared<FailingSendConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    int previous_calls = 0;
    int failed_calls   = 0;
    auto previous =
        client->subscribe_ticker({"BTC-USD"}, [&previous_calls](const CoinbaseTickerEvent&) { ++previous_calls; });
    conn->fail_next_send([&previous] { previous.cancel(); });
    EXPECT_THROW(std::ignore = client->subscribe_ticker(
                     {"BTC-USD"}, [&failed_calls](const CoinbaseTickerEvent&) { ++failed_calls; }),
                 std::runtime_error);
    EXPECT_FALSE(previous.is_active());
    ASSERT_EQ(conn->sent().size(), 2u);                        // the first subscribe and the cancel's unsubscribe
    EXPECT_EQ(json::parse(conn->sent()[1]).at("type"), "unsubscribe");
    conn->inject_message(std::string(wf::TICKER_JSON));
    EXPECT_EQ(previous_calls, 0);
    EXPECT_EQ(failed_calls, 0);
}

// The callback of a subscribe whose send throws is destroyed after the client lets go of its lock: a capture whose destructor
// subscribes on the same client does so, and its frame is sent.
TEST(CoinbaseSubscribeThatThrows, ReleasedCallbackMayUseTheClient) {
    auto conn   = std::make_shared<FailingSendConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    const auto threw = std::make_shared<bool>(false);
    conn->fail_next_send();
    EXPECT_THROW(std::ignore = client->subscribe_ticker(
                     {"BTC-USD"}, LargeCallback{std::make_shared<SubscribeOnDestruction>(client, threw)}),
                 std::runtime_error);
    EXPECT_FALSE(*threw);
    ASSERT_EQ(conn->sent().size(), 1u);                        // the destructor's subscribe
    EXPECT_EQ(json::parse(conn->sent()[0]).at("channels"), json::array({"heartbeat"}));
}

// A re-subscribe destroys the callback it replaces after the client lets go of its lock: a capture whose destructor subscribes
// on the same client does so, and its frame is sent after the re-subscribe's.
TEST(CoinbaseWsClient, ReplacedCallbackMayUseTheClient) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    const auto threw = std::make_shared<bool>(false);
    std::ignore = client->subscribe_ticker(
        {"BTC-USD"}, LargeCallback{std::make_shared<SubscribeOnDestruction>(client, threw)});
    std::ignore = client->subscribe_ticker({"BTC-USD"}, [](const CoinbaseTickerEvent&) {});
    EXPECT_FALSE(*threw);
    ASSERT_EQ(conn->sent().size(), 3u);                        // both ticker subscribes, then the destructor's
    EXPECT_EQ(json::parse(conn->sent()[2]).at("channels"), json::array({"heartbeat"}));
}

// ── Callbacks that the client lets go of ──────────────────────────────────────
//
// set_on_error and set_on_subscriptions replace the callback set before, and
// cancel() removes its subscription's callback. The client destroys what it
// lets go of after it has released its lock, so the destructor of what a
// callback captured may use the client (cancel another subscription,
// subscribe), on the thread that lets go of it and while another thread uses
// the client. A cancel() whose send throws destroys it as the exception leaves.

// set_on_error destroys the callback it replaces with no lock of the client held: its capture waits, when it is destroyed, for a
// lock of the caller's that another thread holds while it subscribes on the same client, and both end. The subscribe is sent,
// and the new callback receives the next error frame.
TEST(CoinbaseWsClient, ReplacedErrorCallbackMayWaitForAThreadThatUsesTheClient) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    const auto caller_lock = std::make_shared<std::mutex>();
    const auto destroying  = std::make_shared<std::promise<void>>();
    const auto threw       = std::make_shared<bool>(false);
    client->set_on_error(LargeCallback{std::make_shared<LockOnDestruction>(caller_lock, destroying, threw)});
    int errors = 0;
    let_go_while_another_thread_uses_the_client(
        caller_lock, destroying,
        [&client, &errors] { client->set_on_error([&errors](const CoinbaseErrorEvent&) { ++errors; }); },
        [&client] { std::ignore = client->subscribe_heartbeat({"BTC-USD"}, [](const CoinbaseHeartbeatEvent&) {}); });

    EXPECT_FALSE(*threw);
    ASSERT_EQ(conn->sent().size(), 1u);                        // the other thread's subscribe
    EXPECT_EQ(json::parse(conn->sent()[0]).at("channels"), json::array({"heartbeat"}));
    conn->inject_message(std::string(wf::ERROR_JSON));
    EXPECT_EQ(errors, 1);
}

// The same for set_on_subscriptions: the new callback receives the next subscriptions frame.
TEST(CoinbaseWsClient, ReplacedSubscriptionsCallbackMayWaitForAThreadThatUsesTheClient) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    const auto caller_lock = std::make_shared<std::mutex>();
    const auto destroying  = std::make_shared<std::promise<void>>();
    const auto threw       = std::make_shared<bool>(false);
    client->set_on_subscriptions(LargeCallback{std::make_shared<LockOnDestruction>(caller_lock, destroying, threw)});
    int confirmations = 0;
    let_go_while_another_thread_uses_the_client(
        caller_lock, destroying,
        [&client, &confirmations] { client->set_on_subscriptions([&confirmations](const json&) { ++confirmations; }); },
        [&client] { std::ignore = client->subscribe_heartbeat({"BTC-USD"}, [](const CoinbaseHeartbeatEvent&) {}); });

    EXPECT_FALSE(*threw);
    ASSERT_EQ(conn->sent().size(), 1u);                        // the other thread's subscribe
    EXPECT_EQ(json::parse(conn->sent()[0]).at("channels"), json::array({"heartbeat"}));
    conn->inject_message(std::string(wf::SUBSCRIPTIONS_JSON));
    EXPECT_EQ(confirmations, 1);
}

// A cancel() whose callback's capture cancels another subscription of the same client when it is destroyed: the callback is
// destroyed after the client lets go of its lock, so that cancel() goes through. Both unsubscribe frames are sent, the
// cancelled subscription's first, and a frame of the other subscription reaches nothing.
TEST(CoinbaseCancel, CallbackMayCancelAnother) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    int        heartbeats = 0;
    const auto heartbeat =
        client->subscribe_heartbeat({"BTC-USD"}, [&heartbeats](const CoinbaseHeartbeatEvent&) { ++heartbeats; });
    const auto threw  = std::make_shared<bool>(false);
    auto       ticker = client->subscribe_ticker({"BTC-USD"}, LargeCallback{cancel_on_destruction(heartbeat, threw)});
    ticker.cancel();

    EXPECT_FALSE(*threw);
    EXPECT_FALSE(heartbeat.is_active());
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 4u);                                // the two subscribes, then the two unsubscribes
    EXPECT_EQ(json::parse(sent[2]).at("type"), "unsubscribe");
    EXPECT_EQ(json::parse(sent[2]).at("channels"), json::array({"ticker"}));
    EXPECT_EQ(json::parse(sent[3]).at("type"), "unsubscribe");
    EXPECT_EQ(json::parse(sent[3]).at("channels"), json::array({"heartbeat"}));
    conn->inject_message(std::string(wf::HEARTBEAT_JSON));
    EXPECT_EQ(heartbeats, 0);
}

// A cancel() whose callback's capture subscribes on the same client when it is destroyed: the subscribe goes through, and its
// frame follows the unsubscribe.
TEST(CoinbaseCancel, CallbackMaySubscribe) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    const auto threw = std::make_shared<bool>(false);
    auto ticker =
        client->subscribe_ticker({"BTC-USD"}, LargeCallback{std::make_shared<SubscribeOnDestruction>(client, threw)});
    ticker.cancel();

    EXPECT_FALSE(*threw);
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 3u);                                // the ticker's subscribe and unsubscribe, then the destructor's
    EXPECT_EQ(json::parse(sent[1]).at("type"), "unsubscribe");
    EXPECT_EQ(json::parse(sent[2]).at("type"), "subscribe");
    EXPECT_EQ(json::parse(sent[2]).at("channels"), json::array({"heartbeat"}));
}

// A cancel() whose callback's capture waits, when it is destroyed, for a lock of the caller's that another thread holds while it
// subscribes on the same client. The client holds no lock while it destroys the callback, so the other thread's subscribe goes
// through and lets the caller's lock go, and the destructor then takes it. The subscribe follows the unsubscribe.
TEST(CoinbaseCancel, CallbackMayWaitForAThreadThatUsesTheClient) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    const auto caller_lock = std::make_shared<std::mutex>();
    const auto destroying  = std::make_shared<std::promise<void>>();
    const auto threw       = std::make_shared<bool>(false);
    auto ticker = client->subscribe_ticker(
        {"BTC-USD"}, LargeCallback{std::make_shared<LockOnDestruction>(caller_lock, destroying, threw)});
    let_go_while_another_thread_uses_the_client(
        caller_lock, destroying, [&ticker] { ticker.cancel(); },
        [&client] { std::ignore = client->subscribe_heartbeat({"BTC-USD"}, [](const CoinbaseHeartbeatEvent&) {}); });

    EXPECT_FALSE(*threw);
    const auto sent = conn->sent();
    ASSERT_EQ(sent.size(), 3u);                                // the ticker's subscribe and unsubscribe, then the other thread's
    EXPECT_EQ(json::parse(sent[1]).at("type"), "unsubscribe");
    EXPECT_EQ(json::parse(sent[2]).at("channels"), json::array({"heartbeat"}));
}

// A cancel() of a channel of two message types (level2: snapshot and l2update) takes the callback out of both: neither frame
// reaches it afterwards.
TEST(CoinbaseCancel, RemovesEveryMessageTypeOfTheChannel) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    int  calls  = 0;
    auto level2 = client->subscribe_level2(
        {"BTC-USD"}, [&calls](const CoinbaseL2Snapshot&) { ++calls; }, [&calls](const CoinbaseL2Update&) { ++calls; });
    level2.cancel();
    conn->inject_message(std::string(wf::SNAPSHOT_JSON));
    conn->inject_message(std::string(wf::L2UPDATE_JSON));
    EXPECT_EQ(calls, 0);
}

// A cancel() whose send of the unsubscribe frame throws: the transport's exception reaches the caller, and by the time it is
// caught the callback has been taken out and destroyed with what it captured. The handle is inactive, and a ticker frame
// reaches nothing.
TEST(CoinbaseCancel, SendThatThrowsReleasesTheCallback) {
    auto conn   = std::make_shared<FailingSendConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    auto                     captured = std::make_shared<int>(0);
    const std::weak_ptr<int> watch    = captured;
    int                      calls    = 0;
    auto ticker = client->subscribe_ticker(
        {"BTC-USD"}, [token = std::move(captured), &calls](const CoinbaseTickerEvent&) { ++calls; });
    conn->fail_next_send();
    bool released_when_caught = false;
    try {
        ticker.cancel();
        ADD_FAILURE() << "cancel() did not throw";
    } catch (const std::runtime_error& e) {
        EXPECT_STREQ(e.what(), "send failed");
        released_when_caught = watch.expired();
    }
    EXPECT_TRUE(released_when_caught);
    EXPECT_FALSE(ticker.is_active());
    conn->inject_message(std::string(wf::TICKER_JSON));
    EXPECT_EQ(calls, 0);
}

// ── Concurrent subscribes of one message type ─────────────────────────────────
//
// Subscribes on threads of their own, each stopped inside its send at a gate of
// its own: the test sets the order in which they are installed, the order in
// which they end, and whether each send goes through or throws. However they
// end, the type is left as if the subscribes that threw had never been made.

namespace {

// A transport whose next n sends, once gate_next(n) has armed it, stop at gates: the i-th of them (from 0) waits at gate i
// until the test opens it, and then goes through or throws, as open() says. wait_until_arrived(n) returns once n of them have
// reached their gates. Every other send goes through.
class GatedConnection : public MockWsConnection {
public:
    enum class Gate : std::uint8_t { Closed, Send, Throw };

    void gate_next(const std::size_t n) {
        const std::lock_guard<std::mutex> lock(gate_mu_);
        gates_.assign(n, Gate::Closed);
        arrived_ = 0;
    }

    void wait_until_arrived(const std::size_t n) {
        std::unique_lock<std::mutex> lock(gate_mu_);
        gate_cv_.wait(lock, [this, n] { return arrived_ >= n; });
    }

    void open(const std::size_t gate, const Gate outcome) {
        {
            const std::lock_guard<std::mutex> lock(gate_mu_);
            gates_.at(gate) = outcome;
        }
        gate_cv_.notify_all();
    }

    bool send(const std::string& msg, const std::uint64_t connection) override {
        Gate outcome = Gate::Send;
        {
            std::unique_lock<std::mutex> lock(gate_mu_);
            if (arrived_ < gates_.size()) {
                const std::size_t mine = arrived_++;
                gate_cv_.notify_all();
                gate_cv_.wait(lock, [this, mine] { return gates_[mine] != Gate::Closed; });
                outcome = gates_[mine];
            }
        }
        if (outcome == Gate::Throw)
            throw std::runtime_error("send failed");
        return MockWsConnection::send(msg, connection);
    }

private:
    std::mutex              gate_mu_;
    std::condition_variable gate_cv_;
    std::vector<Gate>       gates_;
    std::size_t             arrived_{0};
};

// What became of each subscribe of run_concurrent and its callback: index 0 is the subscription made before the others,
// index i the i-th of them.
struct Outcomes {
    std::vector<bool> threw;     // whether the subscribe threw
    std::vector<int>  frames;    // the ticker frames its callback received
    std::vector<bool> released;  // whether what its callback captured has been released
};

// Subscribes to ticker on an open client (callback 0), then makes one more ticker subscribe per entry of `goes_through`, each
// on a thread of its own, starting each once the one before is stopped inside its send, so that they are installed in that
// order. With `cancel_first`, callback 0's subscription is cancelled while they are all stopped. Then, for each subscribe in
// `end_order` (1 is the first of them), opens its gate, so that its send goes through or throws as `goes_through` says, and
// waits for it to end before the next. Then one ticker frame is injected.
Outcomes run_concurrent(const std::vector<bool>& goes_through, const std::vector<std::size_t>& end_order,
                        const bool cancel_first = false) {
    const std::size_t               n = goes_through.size();
    std::vector<int>                threw(n + 1, 0);    // thread i writes element i only, before it ends
    std::vector<int>                frames(n + 1, 0);
    std::vector<std::weak_ptr<int>> watches;
    const auto callback = [&frames, &watches](const std::size_t i) {
        auto token = std::make_shared<int>(0);
        watches.emplace_back(token);
        return [&frames, i, token = std::move(token)](const CoinbaseTickerEvent&) { ++frames[i]; };
    };

    auto conn   = std::make_shared<GatedConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();
    auto first = client->subscribe_ticker({"BTC-USD"}, callback(0));

    conn->gate_next(n);
    std::vector<std::thread> threads;
    threads.reserve(n);
    for (std::size_t i = 1; i <= n; ++i) {
        threads.emplace_back([&client, &threw, i, cb = callback(i)]() mutable {
            try {
                std::ignore = client->subscribe_ticker({"BTC-USD"}, std::move(cb));
            } catch (const std::runtime_error&) {
                threw[i] = 1;
            }
        });
        conn->wait_until_arrived(i);
    }
    if (cancel_first)
        first.cancel();
    for (const std::size_t i : end_order) {
        conn->open(i - 1, goes_through[i - 1] ? GatedConnection::Gate::Send : GatedConnection::Gate::Throw);
        threads[i - 1].join();
    }
    conn->inject_message(std::string(wf::TICKER_JSON));

    Outcomes out{{}, frames, {}};
    for (const int t : threw)
        out.threw.push_back(t != 0);
    for (const auto& watch : watches)
        out.released.push_back(watch.expired());
    return out;
}

std::string describe(const std::vector<bool>& goes_through, const std::vector<std::size_t>& end_order) {
    std::string text = "goes through:";
    for (const bool g : goes_through)
        text.append(g ? " yes" : " no");
    text.append("; end order:");
    for (const std::size_t i : end_order)
        text.append(" ").append(std::to_string(i));
    return text;
}

}  // namespace

// While a re-subscribe is stopped inside its send, the type's frames go to its callback (a subscription is optimistic), and
// they still do once it has returned; the callback that it replaced receives none.
TEST(CoinbaseConcurrentSubscribes, FrameDuringTheSendReachesTheNewCallback) {
    auto conn   = std::make_shared<GatedConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    int previous_calls = 0;
    int new_calls      = 0;
    std::ignore = client->subscribe_ticker({"BTC-USD"}, [&previous_calls](const CoinbaseTickerEvent&) { ++previous_calls; });
    conn->gate_next(1);
    std::thread resubscribe([&client, &new_calls] {
        std::ignore = client->subscribe_ticker({"BTC-USD"}, [&new_calls](const CoinbaseTickerEvent&) { ++new_calls; });
    });
    conn->wait_until_arrived(1);
    conn->inject_message(std::string(wf::TICKER_JSON));
    conn->open(0, GatedConnection::Gate::Send);
    resubscribe.join();
    conn->inject_message(std::string(wf::TICKER_JSON));
    EXPECT_EQ(new_calls, 2);
    EXPECT_EQ(previous_calls, 0);
}

// Two ticker subscribes over an existing one, each stopped inside its send; the earlier one's send throws first, then the
// later one's. The type holds the existing subscription's callback again: the next frame reaches it alone, and both failed
// callbacks are released with what they captured.
TEST(CoinbaseConcurrentSubscribes, BothThrowEarlierFirst) {
    const auto out = run_concurrent({false, false}, {1, 2});
    EXPECT_EQ(out.threw, (std::vector<bool>{false, true, true}));
    EXPECT_EQ(out.frames, (std::vector<int>{1, 0, 0}));
    EXPECT_EQ(out.released, (std::vector<bool>{false, true, true}));
}

// The same, with the later one's send throwing first.
TEST(CoinbaseConcurrentSubscribes, BothThrowLaterFirst) {
    const auto out = run_concurrent({false, false}, {2, 1});
    EXPECT_EQ(out.threw, (std::vector<bool>{false, true, true}));
    EXPECT_EQ(out.frames, (std::vector<int>{1, 0, 0}));
    EXPECT_EQ(out.released, (std::vector<bool>{false, true, true}));
}

// A cancel() of the existing subscription while both are stopped stands, whichever send throws first: the type keeps no
// callback, and every callback is released.
TEST(CoinbaseConcurrentSubscribes, CancelWhileBothAreStoppedStands) {
    for (const auto& end_order : {std::vector<std::size_t>{1, 2}, std::vector<std::size_t>{2, 1}}) {
        SCOPED_TRACE(describe({false, false}, end_order));
        const auto out = run_concurrent({false, false}, end_order, true);
        EXPECT_EQ(out.threw, (std::vector<bool>{false, true, true}));
        EXPECT_EQ(out.frames, (std::vector<int>{0, 0, 0}));
        EXPECT_EQ(out.released, (std::vector<bool>{true, true, true}));
    }
}

// Two and three subscribes, in every order of ending and with every combination of sends that go through and sends that
// throw. The type ends as if those that threw had never been made: its callback is that of the last to be installed among
// those whose send went through, or callback 0 if none did. The next frame reaches that callback alone, and every other
// callback is released with what it captured.
TEST(CoinbaseConcurrentSubscribes, EveryOrderEndsAsIfTheFailedOnesWereNeverMade) {
    for (std::size_t n = 2; n <= 3; ++n) {
        for (std::size_t mask = 0; mask < (std::size_t{1} << n); ++mask) {
            std::vector<bool> goes_through(n);
            std::size_t       expected = 0;
            for (std::size_t i = 1; i <= n; ++i) {
                goes_through[i - 1] = ((mask >> (i - 1)) & 1U) != 0;
                if (goes_through[i - 1])
                    expected = i;
            }
            std::vector<std::size_t> end_order(n);
            std::iota(end_order.begin(), end_order.end(), std::size_t{1});
            do {
                SCOPED_TRACE(describe(goes_through, end_order));
                const auto out = run_concurrent(goes_through, end_order);
                for (std::size_t i = 0; i <= n; ++i) {
                    EXPECT_EQ(out.threw[i], i > 0 && !goes_through[i - 1]) << "subscribe " << i;
                    EXPECT_EQ(out.frames[i], i == expected ? 1 : 0) << "callback " << i;
                    EXPECT_EQ(out.released[i], i != expected) << "callback " << i;
                }
            } while (std::next_permutation(end_order.begin(), end_order.end()));
        }
    }
}

// ── One callback object per subscription ──────────────────────────────────────

// A subscription's callback is one object for all of its frames and message types, so the state it keeps persists: a counter
// in a mutable lambda counts a match, a last_match and a match as 1, 2, 3.
TEST(CoinbaseWsClient, CallbackKeepsItsStateFromFrameToFrame) {
    auto conn   = std::make_shared<MockWsConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();

    std::vector<int> counts;
    std::ignore = client->subscribe_matches(
        {"BTC-USD"}, [&counts, count = 0](const CoinbaseMatchEvent&) mutable { counts.push_back(++count); });
    json last_match    = json::parse(wf::MATCH_JSON);
    last_match["type"] = "last_match";
    conn->inject_message(std::string(wf::MATCH_JSON));
    conn->inject_message(last_match.dump());
    conn->inject_message(std::string(wf::MATCH_JSON));
    EXPECT_EQ(counts, (std::vector<int>{1, 2, 3}));
}

// ── The connection a frame goes out on ────────────────────────────────────────

namespace {

// A transport whose next connection(), once reopen_when_asked() has armed it, first reports a close and opens the next
// connection, as if both had happened in the instant between the client's decision to send and its send. It records the
// connection that each frame it sent named.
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

    bool send(const std::string& msg, const std::uint64_t connection) override {
        const bool sent = MockWsConnection::send(msg, connection);
        if (sent)
            named_.push_back(connection);
        return sent;
    }

    const std::vector<std::uint64_t>& named() const { return named_; }

private:
    // mutable: connection() is const in IWsConnection, and its one side effect here is to run the armed reopen, once.
    mutable std::function<void()> reopen_;
    std::vector<std::uint64_t>    named_;
};

} // namespace

// A subscribe decided while connection 1 is open, and sent once the next connection has opened, goes out on that next one:
// the client reads the number at the send. Its subscriptions are optimistic and its handles outlive a reconnect, so the frame
// is better made there than nowhere.
TEST(CoinbaseWsClient, FrameGoesOutOnTheConnectionOpenAtTheSend) {
    auto conn   = std::make_shared<ReopenWhenAskedConnection>();
    auto client = make_coinbase_stream_client(conn);
    conn->fire_open();
    conn->reopen_when_asked();

    const auto handle = client->subscribe_ticker({"BTC-USD"}, [](const CoinbaseTickerEvent&) {});
    EXPECT_TRUE(handle.is_active());
    ASSERT_EQ(conn->sent().size(), 1u);
    EXPECT_EQ(json::parse(conn->sent()[0]).at("type"), "subscribe");
    EXPECT_EQ(conn->named(), std::vector<std::uint64_t>{2});
    EXPECT_TRUE(conn->refused().empty());
}
