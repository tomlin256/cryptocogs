// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Revolut X WebSocket unit tests, on MockWsConnection (no network):
//   - the subscribe and unsubscribe frames against the venue's examples;
//   - revolutx_frame_descriptor on every fixture;
//   - the acknowledgement, the error and each push event, field by field;
//   - the subscribe lifecycle through make_revolutx_ws_client: acknowledged, refused, pushed to, cancelled;
//   - RevolutXErrorTap: which frames reach the error callback, that every frame is forwarded, and every forwarded member;
//   - the handshake's headers, verified with the key's public half.

#include "exchange/revolutx/ws.hpp"

#include "exchange/common/base64.hpp"

#include "assert_has_value.hpp"
#include "mock_ws_connection.hpp"
#include "revolutx_test_keys.hpp"
#include "revolutx_ws_example_json.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

using namespace exchange::revolutx::ws;
using json = nlohmann::json;
namespace fx = revolutx_ws_fixtures;

static_assert(std::is_same_v<std::underlying_type_t<RevolutXWsEventKind>, std::uint8_t>);
static_assert(WS_CLOSE_CONNECTION_LIMIT == 1008);

namespace {

// A fixture with its subscription_id replaced by `id`, as the venue sends it for a subscription the client numbered.
std::string with_id(const std::string_view fixture, const std::string_view id) {
    json j = json::parse(fixture);
    if (j.contains("data"))
        j["data"]["subscription_id"] = id;
    else
        j["subscription_id"] = id;
    return j.dump();
}

// The subscription_id of a frame the client sent.
std::string sent_subscription_id(const std::string& raw) {
    return json::parse(raw).at("args").at("subscription_id").get<std::string>();
}

// The venue's example request, with the subscription_id the client chose.
json example_with_id(const std::string_view fixture, const std::string_view id) {
    json j = json::parse(fixture);
    j["args"]["subscription_id"] = id;
    return j;
}

// What the error callback and the IWsErrorHandler were told.
struct Reported {
    std::vector<RevolutXWsError> errors;
};

class RecordingErrorHandler : public IWsErrorHandler {
public:
    void on_malformed_frame(const std::string& raw, const std::exception& e) override {
        malformed.emplace_back(raw, e.what());
    }
    void on_connection_error(const std::string& reason) override { connection_errors.push_back(reason); }

    std::vector<std::pair<std::string, std::string>> malformed;
    std::vector<std::string>                         connection_errors;
};

RevolutXWsErrorCallback record_into(Reported& reported) {
    return [&reported](const RevolutXWsError& e) { reported.errors.push_back(e); };
}

RevolutXOrderBookSubscribe book_request() {
    RevolutXOrderBookSubscribe req;
    req.symbol = "BTC-USD";
    req.limit  = 10;
    return req;
}

RevolutXTickersSubscribe tickers_request() {
    RevolutXTickersSubscribe req;
    req.symbols = {"BTC-USD", "ETH-USD"};
    return req;
}

RevolutXCredentials test_creds() {
    return RevolutXCredentials{"my-api-key", revolutx_test::ed25519_pem_from_seed(revolutx_test::RFC8032_TEST1_SEED)};
}

} // namespace

// ── Requests ──────────────────────────────────────────────────────────────────

TEST(RevolutXWsRequests, OrderBookSubscribeIsTheVenuesExampleWithTheRequestsId) {
    RevolutXOrderBookSubscribe req = book_request();
    req.req_id = 7;
    EXPECT_EQ(req.to_json(), example_with_id(fx::SUBSCRIBE_ORDER_BOOK, "7"));
    EXPECT_EQ(req.route_key(), "order_book:7");
    EXPECT_EQ(req.unsubscribe_json(), example_with_id(fx::UNSUBSCRIBE_ORDER_BOOK, "7"));
}

TEST(RevolutXWsRequests, TickersSubscribeJoinsItsSymbolsWithCommas) {
    RevolutXTickersSubscribe req = tickers_request();
    req.req_id = 8;
    EXPECT_EQ(req.to_json(), example_with_id(fx::SUBSCRIBE_TICKERS, "8"));
    EXPECT_EQ(req.route_key(), "tickers:8");
    const json unsub = req.unsubscribe_json();
    EXPECT_EQ(unsub, json::parse(R"({"action":"unsubscribe","args":{"channel":"tickers","subscription_id":"8"}})"));
}

TEST(RevolutXWsRequests, ARequestWithAMissingFieldIsRefusedByName) {
    const auto refused_with = [](const auto& req) -> std::string {
        try {
            std::ignore = req.to_json();
        } catch (const std::invalid_argument& e) {
            return e.what();
        }
        return "<accepted>";
    };

    RevolutXOrderBookSubscribe book = book_request();
    book.symbol.clear();
    EXPECT_EQ(refused_with(book), "RevolutXOrderBookSubscribe: symbol is required and is empty");

    EXPECT_EQ(refused_with([] { auto r = book_request(); r.limit = 0; return r; }()),
              "RevolutXOrderBookSubscribe: limit is required, from 1 to 50, and is 0");
    EXPECT_EQ(refused_with([] { auto r = book_request(); r.limit = 51; return r; }()),
              "RevolutXOrderBookSubscribe: limit is required, from 1 to 50, and is 51");
    EXPECT_EQ(refused_with([] { auto r = book_request(); r.limit = 1; return r; }()), "<accepted>");
    EXPECT_EQ(refused_with([] { auto r = book_request(); r.limit = 50; return r; }()), "<accepted>");

    EXPECT_EQ(refused_with(RevolutXTickersSubscribe{}), "RevolutXTickersSubscribe: symbols is required and is empty");
    EXPECT_EQ(refused_with([] { RevolutXTickersSubscribe r; r.symbols = {"BTC-USD", ""}; return r; }()),
              "RevolutXTickersSubscribe: symbols holds an empty symbol");
    EXPECT_EQ(refused_with([] { RevolutXTickersSubscribe r; r.symbols = {"BTC-USD,ETH-USD"}; return r; }()),
              "RevolutXTickersSubscribe: symbols holds \"BTC-USD,ETH-USD\", which has a comma: give each symbol as an "
              "element of its own");
}

// ── Descriptor: every fixture ─────────────────────────────────────────────────

TEST(RevolutXWsDescriptor, AnAcknowledgementIsAMethodResponseByItsSubscriptionId) {
    for (const std::string_view frame : {fx::SUBSCRIBE_ACK_SYNTHETIC, fx::UNSUBSCRIBE_ACK}) {
        const auto d = revolutx_frame_descriptor(json::parse(frame));
        EXPECT_EQ(d.kind, FrameKind::MethodResponse) << frame;
        ASSERT_HAS_VALUE(d.correlation_id);
        EXPECT_EQ(*d.correlation_id, "book-btc-usd");
        EXPECT_TRUE(d.route_key.empty());
    }
}

TEST(RevolutXWsDescriptor, AnErrorThatNamesASubscriptionIsItsMethodResponse) {
    for (const std::string_view frame : {fx::ERROR_VALIDATION, fx::ERROR_CONFLICT}) {
        const auto d = revolutx_frame_descriptor(json::parse(frame));
        EXPECT_EQ(d.kind, FrameKind::MethodResponse) << frame;
        ASSERT_HAS_VALUE(d.correlation_id);
        EXPECT_EQ(*d.correlation_id, "book-btc");
    }
}

TEST(RevolutXWsDescriptor, APushIsRoutedByChannelAndSubscriptionId) {
    for (const std::string_view frame : {fx::ORDER_BOOK_SNAPSHOT, fx::ORDER_BOOK_DELTA,
                                         fx::ORDER_BOOK_DELTA_NO_LEVELS_SYNTHETIC, fx::ORDER_BOOK_RESYNC}) {
        const auto d = revolutx_frame_descriptor(json::parse(frame));
        EXPECT_EQ(d.kind, FrameKind::PushMessage) << frame;
        EXPECT_EQ(d.route_key, "order_book:book-btc-usd") << frame;
        EXPECT_FALSE(d.correlation_id.has_value());
    }
    for (const std::string_view frame : {fx::TICKER_SNAPSHOT, fx::TICKER_SNAPSHOT_LAST_ONLY_SYNTHETIC, fx::TICKER_RESYNC}) {
        const auto d = revolutx_frame_descriptor(json::parse(frame));
        EXPECT_EQ(d.kind, FrameKind::PushMessage) << frame;
        EXPECT_EQ(d.route_key, "tickers:major-pairs") << frame;
    }
}

TEST(RevolutXWsDescriptor, WhatItCannotPlaceIsUnknownAndItNeverThrows) {
    for (const std::string_view frame :
         {fx::ERROR_NO_SUBSCRIPTION_ID, fx::SUBSCRIPTION_LIST, std::string_view("{}"), std::string_view("[]"),
          std::string_view("42"), std::string_view(R"({"code":7,"subscription_id":"1"})"),
          std::string_view(R"({"data":"text","metadata":{"type":"snapshot"}})"),
          std::string_view(R"({"data":{"subscription_id":5},"metadata":{"type":"snapshot","channel":"tickers"}})"),
          std::string_view(R"({"data":{"subscription_id":"1"},"metadata":{"type":"something_new","channel":"tickers"}})"),
          std::string_view(R"({"data":{"subscription_id":"1"},"metadata":7})")}) {
        const auto d = revolutx_frame_descriptor(json::parse(frame));
        EXPECT_EQ(d.kind, FrameKind::Unknown) << frame;
        EXPECT_FALSE(d.correlation_id.has_value()) << frame;
        EXPECT_TRUE(d.route_key.empty()) << frame;
    }
}

// ── Acknowledgement and error ─────────────────────────────────────────────────

TEST(RevolutXWsAck, AnAcceptedAcknowledgementIsSuccess) {
    const auto ack = RevolutXSubscribeAck::from_json(json::parse(fx::SUBSCRIBE_ACK_SYNTHETIC));
    EXPECT_TRUE(ack.success);
    EXPECT_FALSE(ack.error.has_value());
    EXPECT_EQ(ack.status, "accepted");
    EXPECT_EQ(ack.subscription_id, "book-btc-usd");
    EXPECT_EQ(ack.symbol, "BTC-USD");
    EXPECT_EQ(ack.channel, "order_book");
    EXPECT_EQ(ack.sent_at, "2026-07-29T12:23:53.816Z");
    EXPECT_FALSE(ack.rejection.has_value());
}

TEST(RevolutXWsAck, AnyOtherStatusIsNotSuccessAndSaysWhich) {
    const auto ack = RevolutXSubscribeAck::from_json(json::parse(fx::UNSUBSCRIBE_ACK));
    EXPECT_FALSE(ack.success);
    ASSERT_HAS_VALUE(ack.error);
    EXPECT_EQ(*ack.error, "the acknowledgement's status is \"unsubscribed\", not \"accepted\"");
}

TEST(RevolutXWsAck, AnErrorFrameIsARejectionWithItsCodeAndMessage) {
    const auto ack = RevolutXSubscribeAck::from_json(json::parse(fx::ERROR_VALIDATION));
    EXPECT_FALSE(ack.success);
    ASSERT_HAS_VALUE(ack.error);
    EXPECT_EQ(*ack.error, "validation_error: Request validation failed");
    EXPECT_EQ(ack.subscription_id, "book-btc");
    EXPECT_EQ(ack.channel, "order_book");
    ASSERT_HAS_VALUE(ack.rejection);
    EXPECT_EQ(ack.rejection->code, "validation_error");
    ASSERT_EQ(ack.rejection->violations.size(), 1u);
    EXPECT_EQ(ack.rejection->violations[0].pointer, "/args/limit");
}

TEST(RevolutXWsErrorFrame, EveryFieldOfTheValidationExample) {
    const auto e = RevolutXWsError::from_json(json::parse(fx::ERROR_VALIDATION));
    EXPECT_EQ(e.code, "validation_error");
    EXPECT_EQ(e.message, "Request validation failed");
    EXPECT_EQ(e.error_id, "019c6e27-e55b-73d1-87d8-4e01f1f75043");
    EXPECT_EQ(e.channel, "order_book");
    ASSERT_HAS_VALUE(e.subscription_id);
    EXPECT_EQ(*e.subscription_id, "book-btc");
    ASSERT_EQ(e.violations.size(), 1u);
    EXPECT_EQ(e.violations[0].message, "limit must be between 1 and 50");
    EXPECT_EQ(e.violations[0].location, "body");
    EXPECT_EQ(e.violations[0].pointer, "/args/limit");
    EXPECT_EQ(e.violations[0].parameter, "");
}

TEST(RevolutXWsErrorFrame, WithNoSubscriptionIdAndNoViolations) {
    const auto e = RevolutXWsError::from_json(json::parse(fx::ERROR_NO_SUBSCRIPTION_ID));
    EXPECT_EQ(e.code, "invalid_subscription_id");
    EXPECT_EQ(e.message, "subscription_id is required");
    EXPECT_FALSE(e.subscription_id.has_value());
    EXPECT_TRUE(e.violations.empty());
}

TEST(RevolutXWsErrorFrame, ReadsWhatItCanOfAFrameThatBreaksTheContractAndNeverThrows) {
    const auto e = RevolutXWsError::from_json(json::parse(
        R"({"code":"new_code","message":5,"channel":null,"subscription_id":9,)"
        R"("violations":[7,{"message":"m","source":"nowhere"},{"source":{"location":"header","parameter":"X-Revx-API-Key"}}]})"));
    EXPECT_EQ(e.code, "new_code");
    EXPECT_EQ(e.message, "");
    EXPECT_EQ(e.error_id, "");
    EXPECT_EQ(e.channel, "");
    EXPECT_FALSE(e.subscription_id.has_value());
    ASSERT_EQ(e.violations.size(), 3u);
    EXPECT_EQ(e.violations[0].message, "");
    EXPECT_EQ(e.violations[1].message, "m");
    EXPECT_EQ(e.violations[1].location, "");
    EXPECT_EQ(e.violations[2].location, "header");
    EXPECT_EQ(e.violations[2].parameter, "X-Revx-API-Key");

    EXPECT_NO_THROW(std::ignore = RevolutXWsError::from_json(json::parse("[1,2]")));
    EXPECT_NO_THROW(std::ignore = RevolutXWsError::from_json(json::parse(R"({"violations":{"a":1}})")));
}

// ── Push events ───────────────────────────────────────────────────────────────

TEST(RevolutXWsEvents, KindNames) {
    EXPECT_EQ(to_string(RevolutXWsEventKind::Snapshot), "snapshot");
    EXPECT_EQ(to_string(RevolutXWsEventKind::Delta), "delta");
    EXPECT_EQ(to_string(RevolutXWsEventKind::Resync), "resync");
    EXPECT_EQ(revolutx_ws_event_kind_from_string("snapshot"), RevolutXWsEventKind::Snapshot);
    EXPECT_EQ(revolutx_ws_event_kind_from_string("delta"), RevolutXWsEventKind::Delta);
    EXPECT_EQ(revolutx_ws_event_kind_from_string("resync"), RevolutXWsEventKind::Resync);
    try {
        std::ignore = revolutx_ws_event_kind_from_string("SNAPSHOT");
        FAIL() << "an unknown event type was accepted";
    } catch (const std::invalid_argument& e) {
        EXPECT_STREQ(e.what(), "Unknown Revolut X WebSocket event type: SNAPSHOT");
    }
}

TEST(RevolutXWsEvents, OrderBookSnapshot) {
    const auto e = RevolutXOrderBookEvent::from_json(json::parse(fx::ORDER_BOOK_SNAPSHOT));
    EXPECT_EQ(e.kind, RevolutXWsEventKind::Snapshot);
    EXPECT_EQ(e.symbol, "BTC-USD");
    EXPECT_EQ(e.subscription_id, "book-btc-usd");
    ASSERT_HAS_VALUE(e.seq);
    EXPECT_EQ(*e.seq, 8412);
    ASSERT_HAS_VALUE(e.limit);
    EXPECT_EQ(*e.limit, 10);
    ASSERT_EQ(e.bids.size(), 1u);
    EXPECT_EQ(e.bids[0].price_text, "120000.00");
    EXPECT_EQ(e.bids[0].quantity_text, "0.25");
    EXPECT_DOUBLE_EQ(e.bids[0].price, 120000.0);
    EXPECT_DOUBLE_EQ(e.bids[0].quantity, 0.25);
    EXPECT_EQ(e.bids[0].count, 1);
    ASSERT_EQ(e.asks.size(), 1u);
    EXPECT_EQ(e.asks[0].price_text, "120050.00");
    EXPECT_EQ(e.asks[0].quantity_text, "1.7000");  // the venue's digits, trailing zeros and all
    EXPECT_DOUBLE_EQ(e.asks[0].quantity, 1.7);
    EXPECT_EQ(e.asks[0].count, 3);
    EXPECT_EQ(e.source_event_generated_at, "2026-07-29T12:23:53.811Z");
    EXPECT_EQ(e.sent_at, "2026-07-29T12:23:53.816Z");
    EXPECT_EQ(e.reason, "");
}

TEST(RevolutXWsEvents, OrderBookDeltaWithAZeroQuantity) {
    const auto e = RevolutXOrderBookEvent::from_json(json::parse(fx::ORDER_BOOK_DELTA));
    EXPECT_EQ(e.kind, RevolutXWsEventKind::Delta);
    ASSERT_HAS_VALUE(e.seq);
    EXPECT_EQ(*e.seq, 8413);
    ASSERT_EQ(e.bids.size(), 1u);
    EXPECT_EQ(e.bids[0].quantity_text, "0");
    EXPECT_EQ(e.bids[0].quantity, 0.0);  // exactly zero: the level leaves the book
    EXPECT_EQ(e.bids[0].count, 0);
    ASSERT_EQ(e.asks.size(), 1u);
    EXPECT_DOUBLE_EQ(e.asks[0].price, 120040.0);
    EXPECT_DOUBLE_EQ(e.asks[0].quantity, 0.5);
}

TEST(RevolutXWsEvents, OrderBookDeltaWithNoLevelsStillCarriesItsSeq) {
    const auto e = RevolutXOrderBookEvent::from_json(json::parse(fx::ORDER_BOOK_DELTA_NO_LEVELS_SYNTHETIC));
    EXPECT_EQ(e.kind, RevolutXWsEventKind::Delta);
    ASSERT_HAS_VALUE(e.seq);
    EXPECT_EQ(*e.seq, 8414);
    EXPECT_TRUE(e.bids.empty());
    EXPECT_TRUE(e.asks.empty());
}

TEST(RevolutXWsEvents, OrderBookResyncHasAReasonAndNoSeq) {
    const auto e = RevolutXOrderBookEvent::from_json(json::parse(fx::ORDER_BOOK_RESYNC));
    EXPECT_EQ(e.kind, RevolutXWsEventKind::Resync);
    EXPECT_EQ(e.symbol, "BTC-USD");
    EXPECT_EQ(e.subscription_id, "book-btc-usd");
    EXPECT_EQ(e.reason, "source_unavailable");
    EXPECT_FALSE(e.seq.has_value());
    EXPECT_FALSE(e.limit.has_value());
    EXPECT_TRUE(e.bids.empty());
    EXPECT_EQ(e.sent_at, "2026-07-29T12:23:53.816Z");
}

// A seq is a 64-bit integer, and one above 2^53 is not a value a double holds: it must arrive digit for digit.
TEST(RevolutXWsEvents, ASeqAbove2To53Survives) {
    constexpr std::int64_t big = std::numeric_limits<std::int64_t>::max();  // 9223372036854775807
    std::string frame(fx::ORDER_BOOK_DELTA);
    const std::size_t at = frame.find("8413");
    ASSERT_NE(at, std::string::npos);
    frame.replace(at, 4, "9223372036854775807");

    const auto e = RevolutXOrderBookEvent::from_json(json::parse(frame));
    ASSERT_HAS_VALUE(e.seq);
    EXPECT_EQ(*e.seq, big);
    frame.replace(frame.find("9223372036854775807"), 19, "9007199254740993");  // 2^53 + 1
    const auto odd = RevolutXOrderBookEvent::from_json(json::parse(frame));
    ASSERT_HAS_VALUE(odd.seq);
    EXPECT_EQ(*odd.seq, 9007199254740993LL);
}

TEST(RevolutXWsEvents, AnOrderBookFrameThatMissesARequiredFieldThrows) {
    for (const std::string_view key : {"seq", "bids", "asks", "symbol", "subscription_id"}) {
        json j = json::parse(fx::ORDER_BOOK_SNAPSHOT);
        j["data"].erase(std::string(key));
        EXPECT_THROW(std::ignore = RevolutXOrderBookEvent::from_json(j), json::exception) << key;
    }
    json no_limit = json::parse(fx::ORDER_BOOK_DELTA);
    no_limit["metadata"].erase("limit");
    EXPECT_THROW(std::ignore = RevolutXOrderBookEvent::from_json(no_limit), json::exception);

    json new_type = json::parse(fx::ORDER_BOOK_DELTA);
    new_type["metadata"]["type"] = "checkpoint";
    EXPECT_THROW(std::ignore = RevolutXOrderBookEvent::from_json(new_type), std::invalid_argument);
}

TEST(RevolutXWsEvents, TickerSnapshot) {
    const auto e = RevolutXTickerEvent::from_json(json::parse(fx::TICKER_SNAPSHOT));
    EXPECT_EQ(e.kind, RevolutXWsEventKind::Snapshot);
    EXPECT_EQ(e.symbol, "BTC-USD");
    EXPECT_EQ(e.subscription_id, "major-pairs");
    ASSERT_HAS_VALUE(e.last_price);
    EXPECT_DOUBLE_EQ(*e.last_price, 119980.0);
    ASSERT_HAS_VALUE(e.bid);
    EXPECT_DOUBLE_EQ(*e.bid, 119950.0);
    ASSERT_HAS_VALUE(e.ask);
    EXPECT_DOUBLE_EQ(*e.ask, 120050.0);
    ASSERT_HAS_VALUE(e.mid);
    EXPECT_DOUBLE_EQ(*e.mid, 120000.0);
    EXPECT_EQ(e.source_event_generated_at, "2026-07-29T12:23:53.911Z");
    EXPECT_EQ(e.sent_at, "2026-07-29T12:23:53.916Z");
}

TEST(RevolutXWsEvents, TickerSnapshotWithALastPriceOnly) {
    const auto e = RevolutXTickerEvent::from_json(json::parse(fx::TICKER_SNAPSHOT_LAST_ONLY_SYNTHETIC));
    EXPECT_EQ(e.symbol, "ETH-USD");
    ASSERT_HAS_VALUE(e.last_price);
    EXPECT_DOUBLE_EQ(*e.last_price, 4100.5);
    EXPECT_FALSE(e.bid.has_value());  // absent, not zero
    EXPECT_FALSE(e.ask.has_value());
    EXPECT_FALSE(e.mid.has_value());
}

TEST(RevolutXWsEvents, TickerResyncHasAReasonAndNoPrice) {
    const auto e = RevolutXTickerEvent::from_json(json::parse(fx::TICKER_RESYNC));
    EXPECT_EQ(e.kind, RevolutXWsEventKind::Resync);
    EXPECT_EQ(e.symbol, "BTC-USD");
    EXPECT_EQ(e.reason, "source_unavailable");
    EXPECT_FALSE(e.last_price.has_value());
}

TEST(RevolutXWsEvents, ATickerDeltaAndATickerSnapshotWithNoLastPriceAreRefused) {
    json delta = json::parse(fx::TICKER_SNAPSHOT);
    delta["metadata"]["type"] = "delta";
    EXPECT_THROW(std::ignore = RevolutXTickerEvent::from_json(delta), std::invalid_argument);

    json no_price = json::parse(fx::TICKER_SNAPSHOT);
    no_price["data"].erase("last_price");
    EXPECT_THROW(std::ignore = RevolutXTickerEvent::from_json(no_price), json::exception);
}

// ── Lifecycle through the factory ─────────────────────────────────────────────

TEST(RevolutXWsLifecycle, AnAcceptedAckSettlesTheSubscribeAndEachKindReachesTheCallback) {
    Reported reported;
    auto     conn   = std::make_shared<MockWsConnection>();
    auto     client = make_revolutx_ws_client(conn, record_into(reported));
    conn->fire_open();

    std::vector<RevolutXOrderBookEvent> received;
    auto fut = client->subscribe_async(book_request(), [&](RevolutXOrderBookEvent e) { received.push_back(std::move(e)); });

    ASSERT_EQ(conn->sent().size(), 1u);
    const std::string id = sent_subscription_id(conn->sent()[0]);
    EXPECT_EQ(json::parse(conn->sent()[0]), example_with_id(fx::SUBSCRIBE_ORDER_BOOK, id));

    // A push that arrives before the acknowledgement has no callback yet.
    conn->inject_message(with_id(fx::ORDER_BOOK_SNAPSHOT, id));
    EXPECT_TRUE(received.empty());

    conn->inject_message(with_id(fx::SUBSCRIBE_ACK_SYNTHETIC, id));
    auto [ack, handle] = fut.get();
    EXPECT_TRUE(ack.ok);
    ASSERT_HAS_VALUE(ack.result);
    EXPECT_EQ(ack.result->status, "accepted");
    EXPECT_EQ(ack.result->subscription_id, id);
    EXPECT_TRUE(handle.is_active());

    conn->inject_message(with_id(fx::ORDER_BOOK_SNAPSHOT, id));
    conn->inject_message(with_id(fx::ORDER_BOOK_DELTA, id));
    conn->inject_message(with_id(fx::ORDER_BOOK_DELTA_NO_LEVELS_SYNTHETIC, id));
    conn->inject_message(with_id(fx::ORDER_BOOK_RESYNC, id));
    ASSERT_EQ(received.size(), 4u);
    EXPECT_EQ(received[0].kind, RevolutXWsEventKind::Snapshot);
    EXPECT_EQ(received[1].kind, RevolutXWsEventKind::Delta);
    EXPECT_EQ(received[1].bids.at(0).quantity, 0.0);
    EXPECT_EQ(received[2].kind, RevolutXWsEventKind::Delta);
    EXPECT_TRUE(received[2].bids.empty());
    EXPECT_EQ(received[3].kind, RevolutXWsEventKind::Resync);
    EXPECT_EQ(received[3].reason, "source_unavailable");
    EXPECT_TRUE(reported.errors.empty());

    // Cancelling sends the venue's unsubscribe frame, and its acknowledgement disturbs nothing.
    handle.cancel();
    EXPECT_FALSE(handle.is_active());
    ASSERT_EQ(conn->sent().size(), 2u);
    EXPECT_EQ(json::parse(conn->sent()[1]), example_with_id(fx::UNSUBSCRIBE_ORDER_BOOK, id));
    conn->inject_message(with_id(fx::UNSUBSCRIBE_ACK, id));
    conn->inject_message(with_id(fx::ORDER_BOOK_DELTA, id));  // a delta already on its way
    EXPECT_EQ(received.size(), 4u);
    EXPECT_TRUE(reported.errors.empty());
}

TEST(RevolutXWsLifecycle, AnErrorWithTheSubscriptionIdSettlesTheSubscribeNotOk) {
    Reported reported;
    auto     conn   = std::make_shared<MockWsConnection>();
    auto     client = make_revolutx_ws_client(conn, record_into(reported));
    conn->fire_open();

    int  pushes = 0;
    auto fut    = client->subscribe_async(book_request(), [&](const RevolutXOrderBookEvent&) { ++pushes; });
    const std::string id = sent_subscription_id(conn->sent().at(0));

    conn->inject_message(with_id(fx::ERROR_VALIDATION, id));
    auto [ack, handle] = fut.get();
    EXPECT_FALSE(ack.ok);
    ASSERT_HAS_VALUE(ack.error);
    EXPECT_EQ(*ack.error, "validation_error: Request validation failed");
    EXPECT_FALSE(handle.is_active());

    // The callback was not installed.
    conn->inject_message(with_id(fx::ORDER_BOOK_SNAPSHOT, id));
    EXPECT_EQ(pushes, 0);

    // The error callback heard of it as well, whole.
    ASSERT_EQ(reported.errors.size(), 1u);
    EXPECT_EQ(reported.errors[0].code, "validation_error");
    const auto& reported_id = reported.errors[0].subscription_id;
    ASSERT_HAS_VALUE(reported_id);
    EXPECT_EQ(*reported_id, id);
    ASSERT_EQ(reported.errors[0].violations.size(), 1u);
    EXPECT_EQ(reported.errors[0].violations[0].message, "limit must be between 1 and 50");
}

TEST(RevolutXWsLifecycle, TwoSubscriptionsOfOneChannelEachGetTheirOwnPushes) {
    Reported reported;
    auto     conn   = std::make_shared<MockWsConnection>();
    auto     client = make_revolutx_ws_client(conn, record_into(reported));
    conn->fire_open();

    std::vector<std::string> first;
    std::vector<std::string> second;
    auto fut1 = client->subscribe_async(tickers_request(), [&](const RevolutXTickerEvent& e) { first.push_back(e.symbol); });
    auto fut2 = client->subscribe_async(tickers_request(), [&](const RevolutXTickerEvent& e) { second.push_back(e.symbol); });
    ASSERT_EQ(conn->sent().size(), 2u);
    const std::string id1 = sent_subscription_id(conn->sent()[0]);
    const std::string id2 = sent_subscription_id(conn->sent()[1]);
    ASSERT_NE(id1, id2);
    EXPECT_EQ(json::parse(conn->sent()[0]), example_with_id(fx::SUBSCRIBE_TICKERS, id1));

    json ack = json::parse(fx::SUBSCRIBE_ACK_SYNTHETIC);
    ack["metadata"]["channel"] = "tickers";
    ack["data"]["symbol"]      = "BTC-USD,ETH-USD";
    conn->inject_message(with_id(ack.dump(), id2));
    conn->inject_message(with_id(ack.dump(), id1));
    EXPECT_TRUE(fut1.get().first.ok);
    EXPECT_TRUE(fut2.get().first.ok);

    conn->inject_message(with_id(fx::TICKER_SNAPSHOT, id1));
    conn->inject_message(with_id(fx::TICKER_SNAPSHOT_LAST_ONLY_SYNTHETIC, id2));
    conn->inject_message(with_id(fx::TICKER_RESYNC, id2));
    EXPECT_EQ(first, (std::vector<std::string>{"BTC-USD"}));
    EXPECT_EQ(second, (std::vector<std::string>{"ETH-USD", "BTC-USD"}));

    // An order book push with a tickers subscription's id is another channel's, and reaches neither.
    conn->inject_message(with_id(fx::ORDER_BOOK_SNAPSHOT, id1));
    EXPECT_EQ(first.size(), 1u);
    EXPECT_EQ(second.size(), 2u);
}

TEST(RevolutXWsLifecycle, ARequestThatToJsonRefusesThrowsAndSendsNothing) {
    Reported reported;
    auto     conn   = std::make_shared<MockWsConnection>();
    auto     client = make_revolutx_ws_client(conn, record_into(reported));
    conn->fire_open();

    RevolutXOrderBookSubscribe req = book_request();
    req.limit = 0;
    EXPECT_THROW(std::ignore = client->subscribe_async(req, [](const RevolutXOrderBookEvent&) {}), std::invalid_argument);
    EXPECT_TRUE(conn->sent().empty());
}

TEST(RevolutXWsLifecycle, APushThatCannotBeReadIsReportedAndTheNextOneStillArrives) {
    Reported reported;
    auto     handler = std::make_shared<RecordingErrorHandler>();
    auto     conn    = std::make_shared<MockWsConnection>();
    auto     client  = make_revolutx_ws_client(conn, record_into(reported), handler);
    conn->fire_open();

    int  pushes = 0;
    auto fut    = client->subscribe_async(book_request(), [&](const RevolutXOrderBookEvent&) { ++pushes; });
    const std::string id = sent_subscription_id(conn->sent().at(0));
    conn->inject_message(with_id(fx::SUBSCRIBE_ACK_SYNTHETIC, id));
    ASSERT_TRUE(fut.get().first.ok);

    json broken = json::parse(with_id(fx::ORDER_BOOK_SNAPSHOT, id));
    broken["data"].erase("seq");
    conn->inject_message(broken.dump());
    EXPECT_EQ(pushes, 0);
    ASSERT_EQ(handler->malformed.size(), 1u);
    EXPECT_EQ(handler->malformed[0].first, broken.dump());

    conn->inject_message(with_id(fx::ORDER_BOOK_SNAPSHOT, id));
    EXPECT_EQ(pushes, 1);
}

// ── The error tap ─────────────────────────────────────────────────────────────

TEST(RevolutXWsErrorTap, AnErrorWithNoSubscriptionIdReachesTheErrorCallbackWhole) {
    Reported reported;
    auto     conn   = std::make_shared<MockWsConnection>();
    auto     client = make_revolutx_ws_client(conn, record_into(reported));
    conn->fire_open();

    conn->inject_message(std::string(fx::ERROR_NO_SUBSCRIPTION_ID));
    ASSERT_EQ(reported.errors.size(), 1u);
    EXPECT_EQ(reported.errors[0].code, "invalid_subscription_id");
    EXPECT_EQ(reported.errors[0].message, "subscription_id is required");
    EXPECT_EQ(reported.errors[0].error_id, "019c6e27-e55b-73d1-87d8-4e01f1f75043");
    EXPECT_EQ(reported.errors[0].channel, "order_book");
    EXPECT_FALSE(reported.errors[0].subscription_id.has_value());

    // With violations and no subscription_id: a request whose arguments could not be read at all.
    json no_id = json::parse(fx::ERROR_VALIDATION);
    no_id.erase("subscription_id");
    conn->inject_message(no_id.dump());
    ASSERT_EQ(reported.errors.size(), 2u);
    ASSERT_EQ(reported.errors[1].violations.size(), 1u);
    EXPECT_EQ(reported.errors[1].violations[0].message, "limit must be between 1 and 50");
    EXPECT_EQ(reported.errors[1].violations[0].location, "body");
    EXPECT_EQ(reported.errors[1].violations[0].pointer, "/args/limit");
}

// An error that names a subscription no request waits for (the answer to an unsubscribe, or to a subscribe that timed out)
// is a MethodResponse the client drops. The tap has reported it by then.
TEST(RevolutXWsErrorTap, AnErrorForASubscriptionNoRequestWaitsForIsReportedToo) {
    Reported reported;
    auto     conn   = std::make_shared<MockWsConnection>();
    auto     client = make_revolutx_ws_client(conn, record_into(reported));
    conn->fire_open();

    json not_found = json::parse(fx::ERROR_CONFLICT);
    not_found["code"]    = "subscription_not_found";
    not_found["message"] = "Subscription not found";
    conn->inject_message(not_found.dump());

    ASSERT_EQ(reported.errors.size(), 1u);
    EXPECT_EQ(reported.errors[0].code, "subscription_not_found");
    const auto& reported_id = reported.errors[0].subscription_id;
    ASSERT_HAS_VALUE(reported_id);
    EXPECT_EQ(*reported_id, "book-btc");
}

TEST(RevolutXWsErrorTap, EveryFrameIsForwardedUntouchedAndOnlyAnErrorIsReported) {
    Reported reported;
    auto     handler = std::make_shared<RecordingErrorHandler>();
    auto     conn    = std::make_shared<MockWsConnection>();
    RevolutXErrorTap tap(conn, record_into(reported), handler);

    std::vector<std::string> forwarded;
    tap.set_on_message([&forwarded](const std::string& raw) { forwarded.push_back(raw); });

    const std::vector<std::string> frames{
        "this is not JSON",
        "",
        "[1,2,3]",
        R"({"code":429})",  // a "code" that is not text is not the venue's error
        std::string(fx::ORDER_BOOK_SNAPSHOT),
        std::string(fx::SUBSCRIBE_ACK_SYNTHETIC),
        std::string(fx::SUBSCRIPTION_LIST),
        std::string(fx::ERROR_NO_SUBSCRIPTION_ID),
    };
    for (const std::string& frame : frames)
        conn->inject_message(frame);

    EXPECT_EQ(forwarded, frames);  // byte for byte, in order
    ASSERT_EQ(reported.errors.size(), 1u);
    EXPECT_EQ(reported.errors[0].code, "invalid_subscription_id");
    EXPECT_TRUE(handler->malformed.empty());
}

TEST(RevolutXWsErrorTap, AnErrorCallbackThatThrowsIsReportedAndTheFrameIsStillForwarded) {
    auto handler = std::make_shared<RecordingErrorHandler>();
    auto conn    = std::make_shared<MockWsConnection>();
    RevolutXErrorTap tap(conn, [](const RevolutXWsError&) { throw std::runtime_error("the log is full"); }, handler);

    std::vector<std::string> forwarded;
    tap.set_on_message([&forwarded](const std::string& raw) { forwarded.push_back(raw); });
    conn->inject_message(std::string(fx::ERROR_NO_SUBSCRIPTION_ID));

    ASSERT_EQ(handler->malformed.size(), 1u);
    EXPECT_EQ(handler->malformed[0].first, fx::ERROR_NO_SUBSCRIPTION_ID);
    EXPECT_EQ(handler->malformed[0].second, "the log is full");
    EXPECT_EQ(forwarded, std::vector<std::string>{std::string(fx::ERROR_NO_SUBSCRIPTION_ID)});
}

// The venue's close of a connection beyond its limit reaches the client's disconnect callback as the code, a number that
// the caller compares with WS_CLOSE_CONNECTION_LIMIT.
TEST(RevolutXWsClient, AConnectionLimitCloseReachesTheDisconnectCallbackAsItsCode) {
    Reported reported;
    auto     conn   = std::make_shared<MockWsConnection>();
    auto     client = make_revolutx_ws_client(conn, record_into(reported));
    std::vector<exchange::ws::WsClose> closes;
    client->set_on_disconnect([&closes](exchange::ws::WsClose close) { closes.push_back(std::move(close)); });

    conn->fire_open();
    conn->fire_close(exchange::ws::WsClose{.code = WS_CLOSE_CONNECTION_LIMIT, .reason = "", .from_peer = true});
    conn->fire_open();
    conn->fire_close("dropped");

    ASSERT_EQ(closes.size(), 2u);
    EXPECT_EQ(closes[0].code, std::optional<std::uint16_t>{WS_CLOSE_CONNECTION_LIMIT});
    EXPECT_TRUE(closes[0].from_peer);
    EXPECT_FALSE(closes[1].code.has_value());
}

TEST(RevolutXWsErrorTap, ForwardsEveryMemberOfTheConnection) {
    Reported reported;
    auto     conn = std::make_shared<MockWsConnection>();
    RevolutXErrorTap tap(conn, record_into(reported), std::make_shared<RecordingErrorHandler>());

    int                      opens = 0;
    std::vector<exchange::ws::WsClose> closes;
    std::vector<std::string>           errors;
    tap.set_on_open([&opens] { ++opens; });
    tap.set_on_close([&closes](exchange::ws::WsClose close) { closes.push_back(std::move(close)); });
    tap.set_on_error([&errors](const exchange::ws::WsError& error) { errors.push_back(error.reason); });

    EXPECT_FALSE(tap.is_connected());
    tap.connect();
    EXPECT_TRUE(conn->is_connected());
    EXPECT_TRUE(tap.is_connected());

    EXPECT_EQ(tap.connection(), 0u);
    conn->fire_open();
    EXPECT_EQ(opens, 1);
    EXPECT_EQ(tap.connection(), 1u);

    EXPECT_TRUE(tap.send("for connection 1", 1));
    EXPECT_FALSE(tap.send("for connection 2", 2));  // the connection's refusal comes back
    EXPECT_EQ(conn->sent(), std::vector<std::string>{"for connection 1"});
    EXPECT_EQ(conn->refused(), std::vector<std::string>{"for connection 2"});

    conn->fire_error("handshake refused: 409");
    EXPECT_EQ(errors, std::vector<std::string>{"handshake refused: 409"});
    conn->fire_close(exchange::ws::WsClose{.code = 1008, .reason = "policy", .from_peer = true});
    ASSERT_EQ(closes.size(), 1u);
    EXPECT_EQ(closes[0].code, std::optional<std::uint16_t>{1008});
    EXPECT_EQ(closes[0].reason, "policy");
    EXPECT_TRUE(closes[0].from_peer);

    tap.disconnect();
    EXPECT_FALSE(conn->is_connected());
    EXPECT_FALSE(tap.is_connected());
}

// The handler the tap installs owns what it needs: it works after the tap has gone, while the connection lives.
TEST(RevolutXWsErrorTap, ItsHandlerOutlivesTheTap) {
    Reported                 reported;
    std::vector<std::string> forwarded;
    auto                     conn = std::make_shared<MockWsConnection>();
    {
        RevolutXErrorTap tap(conn, record_into(reported), std::make_shared<RecordingErrorHandler>());
        tap.set_on_message([&forwarded](const std::string& raw) { forwarded.push_back(raw); });
    }
    conn->inject_message(std::string(fx::ERROR_NO_SUBSCRIPTION_ID));
    EXPECT_EQ(reported.errors.size(), 1u);
    EXPECT_EQ(forwarded.size(), 1u);
}

TEST(RevolutXWsErrorTap, RefusesAnEmptyArgument) {
    Reported reported;
    auto     conn    = std::make_shared<MockWsConnection>();
    auto     handler = std::make_shared<RecordingErrorHandler>();
    EXPECT_THROW(RevolutXErrorTap(nullptr, record_into(reported), handler), std::invalid_argument);
    EXPECT_THROW(RevolutXErrorTap(conn, RevolutXWsErrorCallback{}, handler), std::invalid_argument);
    EXPECT_THROW(RevolutXErrorTap(conn, record_into(reported), nullptr), std::invalid_argument);
}

// ── The factory ───────────────────────────────────────────────────────────────

TEST(RevolutXWsFactory, GivenNoErrorCallbackItThrowsAndSaysWhy) {
    auto conn = std::make_shared<MockWsConnection>();
    try {
        std::ignore = make_revolutx_ws_client(conn, RevolutXWsErrorCallback{});
        FAIL() << "a client was made with nowhere for the venue's errors to go";
    } catch (const std::invalid_argument& e) {
        EXPECT_STREQ(e.what(), "make_revolutx_ws_client: the error callback is empty; give one, or the venue's errors that "
                               "name no subscription would be lost");
    }
    Reported reported;
    EXPECT_THROW(std::ignore = make_revolutx_ws_client(nullptr, record_into(reported)), std::invalid_argument);
}

TEST(RevolutXWsFactory, ASubscribeMadeBeforeTheOpenIsSentWhenTheConnectionOpens) {
    Reported reported;
    auto     conn   = std::make_shared<MockWsConnection>();
    auto     client = make_revolutx_ws_client(conn, record_into(reported));

    auto fut = client->subscribe_async(book_request(), [](const RevolutXOrderBookEvent&) {});
    EXPECT_TRUE(conn->sent().empty());
    conn->fire_open();
    ASSERT_EQ(conn->sent().size(), 1u);
    conn->inject_message(with_id(fx::SUBSCRIBE_ACK_SYNTHETIC, sent_subscription_id(conn->sent()[0])));
    EXPECT_TRUE(fut.get().first.ok);
}

// ── The handshake's headers ───────────────────────────────────────────────────

TEST(RevolutXWsHeaders, TheThreeHeadersAndASignatureOverTimestampGetAndThePath) {
    const auto headers = revolutx_ws_headers(test_creds(), [] { return std::int64_t{1765360896219}; });

    ASSERT_EQ(headers.size(), 3u);
    EXPECT_EQ(headers.at("X-Revx-API-Key"), "my-api-key");
    EXPECT_EQ(headers.at("X-Revx-Timestamp"), "1765360896219");
    EXPECT_TRUE(revolutx_test::ed25519_verifies(test_creds().private_key_pem, "1765360896219GET/api/ws/1.0",
                                                exchange::base64_decode(headers.at("X-Revx-Signature"))));
    // Not a signature of the REST form of the same path with a query, nor of another time.
    EXPECT_FALSE(revolutx_test::ed25519_verifies(test_creds().private_key_pem, "1765360896220GET/api/ws/1.0",
                                                 exchange::base64_decode(headers.at("X-Revx-Signature"))));
}

TEST(RevolutXWsHeaders, EachCallReadsTheClock) {
    std::int64_t now = 1765360896219;
    const auto   clock = [&now] { return now; };
    const auto   first = revolutx_ws_headers(test_creds(), clock);
    now += 31000;  // past the venue's 30 s
    const auto second = revolutx_ws_headers(test_creds(), clock);

    EXPECT_EQ(first.at("X-Revx-Timestamp"), "1765360896219");
    EXPECT_EQ(second.at("X-Revx-Timestamp"), "1765360927219");
    EXPECT_NE(first.at("X-Revx-Signature"), second.at("X-Revx-Signature"));
    EXPECT_TRUE(revolutx_test::ed25519_verifies(test_creds().private_key_pem, "1765360927219GET/api/ws/1.0",
                                                exchange::base64_decode(second.at("X-Revx-Signature"))));
}

TEST(RevolutXWsHeaders, WithNoClockTheTimestampIsMilliseconds) {
    const auto headers = revolutx_ws_headers(test_creds());
    EXPECT_EQ(headers.at("X-Revx-Timestamp").size(), 13u);
    std::string prehash = headers.at("X-Revx-Timestamp");
    prehash.append("GET").append(WS_PATH);
    EXPECT_TRUE(revolutx_test::ed25519_verifies(test_creds().private_key_pem, prehash,
                                                exchange::base64_decode(headers.at("X-Revx-Signature"))));
}

TEST(RevolutXWsHeaders, CredentialsThatCannotSignAreRefused) {
    EXPECT_THROW(std::ignore = revolutx_ws_headers(RevolutXCredentials{"", test_creds().private_key_pem}), std::invalid_argument);
    EXPECT_THROW(std::ignore = revolutx_ws_headers(RevolutXCredentials{"my-api-key", "not a key"}), std::runtime_error);
}

TEST(RevolutXWsConstants, TheEndpointAndThePingInterval) {
    EXPECT_EQ(WS_URL, "wss://revx.revolut.com/api/ws/1.0");
    EXPECT_EQ(WS_PATH, "/api/ws/1.0");
    EXPECT_EQ(WS_URL.substr(WS_URL.size() - WS_PATH.size()), WS_PATH);  // the signed path is the URL's
    EXPECT_EQ(WS_PING_INTERVAL.count(), 10);
}
