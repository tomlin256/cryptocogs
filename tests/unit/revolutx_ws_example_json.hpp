// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Frames of the Revolut X WebSocket API, used as fixtures by test_revolutx_ws_client.cpp. The venue has no test environment
// and these tests have no key, so none is a capture: each is THE EXAMPLE OF THE VENUE'S GUIDE
// (developer.revolut.com/docs/guides/crypto-exchange/websocket-api, the pages protocol, order-book-channel, ticker-channel
// and errors, read 2026-12-27), with only its white space taken out. A constant that is not the guide's example says
// "synthetic" and why; each of those follows the schema of the venue's AsyncAPI contract
// (developer.revolut.com/assets/asyncapi/revolut-x-api/websocket.yaml).

#pragma once

#include <string_view>

namespace revolutx_ws_fixtures {

// ── Requests ──────────────────────────────────────────────────────────────────

inline constexpr std::string_view SUBSCRIBE_ORDER_BOOK =
    R"({"action":"subscribe","args":{"channel":"order_book","symbol":"BTC-USD","limit":10,"subscription_id":"book-btc-usd"}})";

inline constexpr std::string_view SUBSCRIBE_TICKERS =
    R"({"action":"subscribe","args":{"channel":"tickers","symbols":"BTC-USD,ETH-USD","subscription_id":"major-pairs"}})";

inline constexpr std::string_view UNSUBSCRIBE_ORDER_BOOK =
    R"({"action":"unsubscribe","args":{"channel":"order_book","subscription_id":"book-btc-usd"}})";

// ── Acknowledgements ──────────────────────────────────────────────────────────

// Synthetic: the guide prints the acknowledgement of an unsubscribe and describes this one in words ("Subscribe
// acknowledgements use type subscription_ack and status accepted"). It is the next constant with that status.
inline constexpr std::string_view SUBSCRIBE_ACK_SYNTHETIC =
    R"({"data":{"status":"accepted","symbol":"BTC-USD","subscription_id":"book-btc-usd"},)"
    R"("metadata":{"channel":"order_book","type":"subscription_ack","sent_at":"2026-07-29T12:23:53.816Z"}})";

inline constexpr std::string_view UNSUBSCRIBE_ACK =
    R"({"data":{"status":"unsubscribed","symbol":"BTC-USD","subscription_id":"book-btc-usd"},)"
    R"("metadata":{"channel":"order_book","type":"subscription_ack","sent_at":"2026-07-29T12:23:53.816Z"}})";

// The answer to list_subscriptions, which the adapter does not model: a frame the descriptor must call Unknown.
inline constexpr std::string_view SUBSCRIPTION_LIST =
    R"({"data":{"subscriptions":[{"channel":"order_book","symbol":"BTC-USD","limit":10,"subscription_id":"book-btc-usd"}]},)"
    R"("metadata":{"channel":"subscriptions","type":"subscription_list","sent_at":"2026-07-29T12:23:53.816Z"}})";

// ── Order book ────────────────────────────────────────────────────────────────

inline constexpr std::string_view ORDER_BOOK_SNAPSHOT =
    R"({"data":{"symbol":"BTC-USD","subscription_id":"book-btc-usd","seq":8412,)"
    R"("bids":[{"price":"120000.00","quantity":"0.25","count":1}],)"
    R"("asks":[{"price":"120050.00","quantity":"1.7000","count":3}]},)"
    R"("metadata":{"channel":"order_book","type":"snapshot","limit":10,)"
    R"("source_event_generated_at":"2026-07-29T12:23:53.811Z","sent_at":"2026-07-29T12:23:53.816Z"}})";

// The bid leaves the window (quantity "0"); an ask enters it.
inline constexpr std::string_view ORDER_BOOK_DELTA =
    R"({"data":{"symbol":"BTC-USD","subscription_id":"book-btc-usd","seq":8413,)"
    R"("bids":[{"price":"120000.00","quantity":"0","count":0}],)"
    R"("asks":[{"price":"120040.00","quantity":"0.5","count":1}]},)"
    R"("metadata":{"channel":"order_book","type":"delta","limit":10,)"
    R"("source_event_generated_at":"2026-07-29T12:23:53.821Z","sent_at":"2026-07-29T12:23:53.826Z"}})";

// Synthetic: the guide says "If no levels changed, the server omits bids and asks from data; the sequence still advances"
// and prints no such frame. It is the delta above with the two arrays taken out and the next seq.
inline constexpr std::string_view ORDER_BOOK_DELTA_NO_LEVELS_SYNTHETIC =
    R"({"data":{"symbol":"BTC-USD","subscription_id":"book-btc-usd","seq":8414},)"
    R"("metadata":{"channel":"order_book","type":"delta","limit":10,)"
    R"("source_event_generated_at":"2026-07-29T12:23:53.831Z","sent_at":"2026-07-29T12:23:53.836Z"}})";

inline constexpr std::string_view ORDER_BOOK_RESYNC =
    R"({"data":{"symbol":"BTC-USD","subscription_id":"book-btc-usd","reason":"source_unavailable"},)"
    R"("metadata":{"channel":"order_book","type":"resync","sent_at":"2026-07-29T12:23:53.816Z"}})";

// ── Tickers ───────────────────────────────────────────────────────────────────

inline constexpr std::string_view TICKER_SNAPSHOT =
    R"({"data":{"symbol":"BTC-USD","subscription_id":"major-pairs","last_price":"119980.00",)"
    R"("bid":"119950.00","ask":"120050.00","mid":"120000.00"},)"
    R"("metadata":{"channel":"tickers","type":"snapshot",)"
    R"("source_event_generated_at":"2026-07-29T12:23:53.911Z","sent_at":"2026-07-29T12:23:53.916Z"}})";

// Synthetic: the guide says a snapshot "may include bid, ask, and mid when those values are available" and prints only one
// that has all three. It is the snapshot above for another symbol, without them.
inline constexpr std::string_view TICKER_SNAPSHOT_LAST_ONLY_SYNTHETIC =
    R"({"data":{"symbol":"ETH-USD","subscription_id":"major-pairs","last_price":"4100.50"},)"
    R"("metadata":{"channel":"tickers","type":"snapshot",)"
    R"("source_event_generated_at":"2026-07-29T12:23:53.911Z","sent_at":"2026-07-29T12:23:53.916Z"}})";

inline constexpr std::string_view TICKER_RESYNC =
    R"({"data":{"symbol":"BTC-USD","subscription_id":"major-pairs","reason":"source_unavailable"},)"
    R"("metadata":{"channel":"tickers","type":"resync","sent_at":"2026-07-29T12:23:53.816Z"}})";

// ── Errors ────────────────────────────────────────────────────────────────────

inline constexpr std::string_view ERROR_VALIDATION =
    R"({"code":"validation_error","message":"Request validation failed",)"
    R"("error_id":"019c6e27-e55b-73d1-87d8-4e01f1f75043","channel":"order_book","subscription_id":"book-btc",)"
    R"("violations":[{"message":"limit must be between 1 and 50","source":{"location":"body","pointer":"/args/limit"}}]})";

inline constexpr std::string_view ERROR_CONFLICT =
    R"({"code":"subscription_conflict","message":"Subscription for this customization already exists",)"
    R"("error_id":"019c6e27-e55b-73d1-87d8-4e01f1f75043","channel":"order_book","subscription_id":"book-btc"})";

inline constexpr std::string_view ERROR_NO_SUBSCRIPTION_ID =
    R"({"code":"invalid_subscription_id","message":"subscription_id is required",)"
    R"("error_id":"019c6e27-e55b-73d1-87d8-4e01f1f75043","channel":"order_book"})";

} // namespace revolutx_ws_fixtures
