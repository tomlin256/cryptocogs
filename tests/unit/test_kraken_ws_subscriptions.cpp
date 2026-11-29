// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Kraken WebSocket v2 subscriptions: the frames that SubscribeRequest and the unsubscribe of a TypedSubscribeRequest write,
// and the acknowledgements that SubscribeResponse reads. A frame named "doc" is the example on its channel's page under
// docs.kraken.com/exchange/api-reference/spot-websocket-v2/ (read 2026-11-29); a frame named "live" is what Kraken's public
// endpoint, wss://ws.kraken.com/v2, sent that day.

#include "assert_has_value.hpp"
#include "exchange/kraken/ws_api.hpp"
#include "exchange/kraken/ws_client.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

using namespace exchange::kraken::ws;
using exchange::kraken::ExecutionVenue;

namespace {

// The token of the pages' examples.
constexpr std::string_view kDocToken = "G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY";

// The frame without its req_id: most of the pages' examples carry none, and to_json() always writes one.
json without_req_id(json frame) {
    frame.erase("req_id");
    return frame;
}

template<typename T>
concept HasSnapshotTrades = requires(T r) { r.snapshot_trades; };

} // namespace

// Kraken deprecates `snapshot_trades` ("Use snap_trades"); the type does not offer it.
static_assert(!HasSnapshotTrades<SubscribeRequest>);

// ── Subscribe: each channel's page ───────────────────────────────────────────

TEST(KrakenWsSubscribe, TickerMatchesTheDocExample) {
    TickerSubscribeRequest req;
    req.symbols = std::vector<std::string>{"ALGO/USD"};
    EXPECT_EQ(without_req_id(req.to_json()),
              json::parse(R"({"method":"subscribe","params":{"channel":"ticker","symbol":["ALGO/USD"]}})"));
}

TEST(KrakenWsSubscribe, BookMatchesTheDocExample) {
    BookSubscribeRequest req;
    req.symbols = std::vector<std::string>{"ALGO/USD", "MATIC/USD"};
    EXPECT_EQ(without_req_id(req.to_json()),
              json::parse(R"({"method":"subscribe","params":{"channel":"book","symbol":["ALGO/USD","MATIC/USD"]}})"));
}

TEST(KrakenWsSubscribe, Level3MatchesTheDocExample) {
    SubscribeRequest req;
    req.channel  = SubscribeChannel::Level3;
    req.symbols  = std::vector<std::string>{"ALGO/USD", "MATIC/USD"};
    req.snapshot = true;
    req.token    = std::string(kDocToken);
    EXPECT_EQ(without_req_id(req.to_json()),
              json::parse(R"({"method":"subscribe","params":{"channel":"level3","symbol":["ALGO/USD","MATIC/USD"],
                              "snapshot":true,"token":"G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY"}})"));
}

TEST(KrakenWsSubscribe, OhlcMatchesTheDocExample) {
    OHLCSubscribeRequest req;
    req.symbols  = std::vector<std::string>{"ALGO/USD", "MATIC/USD"};
    req.interval = 5;
    EXPECT_EQ(without_req_id(req.to_json()),
              json::parse(R"({"method":"subscribe","params":{"channel":"ohlc","symbol":["ALGO/USD","MATIC/USD"],"interval":5}})"));
}

TEST(KrakenWsSubscribe, TradeMatchesTheDocExample) {
    TradeSubscribeRequest req;
    req.symbols  = std::vector<std::string>{"MATIC/USD"};
    req.snapshot = true;
    EXPECT_EQ(without_req_id(req.to_json()),
              json::parse(R"({"method":"subscribe","params":{"channel":"trade","symbol":["MATIC/USD"],"snapshot":true}})"));
}

TEST(KrakenWsSubscribe, InstrumentMatchesTheDocExample) {
    InstrumentSubscribeRequest req;
    req.req_id = 79;
    EXPECT_EQ(req.to_json(), json::parse(R"({"method":"subscribe","params":{"channel":"instrument"},"req_id":79})"));
}

TEST(KrakenWsSubscribe, ExecutionsMatchesTheDocExample) {
    ExecutionsSubscribeRequest req;
    req.token       = std::string(kDocToken);
    req.snap_orders = true;
    req.snap_trades = true;
    EXPECT_EQ(without_req_id(req.to_json()),
              json::parse(R"({"method":"subscribe","params":{"channel":"executions",
                              "token":"G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY","snap_orders":true,"snap_trades":true}})"));
}

TEST(KrakenWsSubscribe, BalancesMatchesTheDocExample) {
    BalancesSubscribeRequest req;
    req.token = std::string(kDocToken);
    EXPECT_EQ(without_req_id(req.to_json()),
              json::parse(R"({"method":"subscribe","params":{"channel":"balances",
                              "token":"G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY"}})"));
}

// ── Subscribe: each member, set and unset ────────────────────────────────────

TEST(KrakenWsSubscribe, NoMemberIsWrittenUnlessSet) {
    for (const auto channel : {SubscribeChannel::Ticker, SubscribeChannel::Instrument, SubscribeChannel::Executions,
                               SubscribeChannel::Balances}) {
        SubscribeRequest req;
        req.channel = channel;
        EXPECT_EQ(req.to_json()["params"], json({{"channel", to_string(channel)}}));
    }
}

TEST(KrakenWsSubscribe, TickerEventTrigger) {
    TickerSubscribeRequest req;
    req.symbols = std::vector<std::string>{"BTC/USD"};

    req.event_trigger = EventTrigger::Bbo;
    EXPECT_EQ(req.to_json()["params"]["event_trigger"], "bbo");

    req.event_trigger = EventTrigger::Trades;
    EXPECT_EQ(req.to_json()["params"]["event_trigger"], "trades");
}

TEST(KrakenWsSubscribe, InstrumentTokenizedAssetsAndVenue) {
    InstrumentSubscribeRequest req;
    req.include_tokenized_assets = true;
    req.execution_venue          = ExecutionVenue::BitnomialExchange;
    const json params = req.to_json()["params"];
    EXPECT_EQ(params["include_tokenized_assets"], true);
    EXPECT_EQ(params["execution_venue"], "bitnomial-exchange");

    req.include_tokenized_assets = false;
    req.execution_venue          = ExecutionVenue::International;
    EXPECT_EQ(req.to_json()["params"]["include_tokenized_assets"], false);
    EXPECT_EQ(req.to_json()["params"]["execution_venue"], "international");
}

TEST(KrakenWsSubscribe, ExecutionsParameters) {
    ExecutionsSubscribeRequest req;
    req.token        = std::string(kDocToken);
    req.snap_orders  = false;
    req.snap_trades  = true;
    req.order_status = false;
    req.ratecounter  = true;
    req.rebased      = false;
    req.users        = UserScope::All;
    EXPECT_EQ(req.to_json()["params"],
              json::parse(R"({"channel":"executions","token":"G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY",
                              "snap_orders":false,"snap_trades":true,"order_status":false,"ratecounter":true,
                              "rebased":false,"users":"all"})"));
}

TEST(KrakenWsSubscribe, BalancesRebasedAndUsers) {
    BalancesSubscribeRequest req;
    req.token   = std::string(kDocToken);
    req.rebased = true;
    req.users   = UserScope::All;
    const json params = req.to_json()["params"];
    EXPECT_EQ(params["rebased"], true);
    EXPECT_EQ(params["users"], "all");
}

// ── Subscribe: what the pages forbid ─────────────────────────────────────────

// The executions page deprecates `snapshot` ("Use snap_orders or snap_trades"): a request that sets it is refused, whatever
// its value, and the message names the replacements.
TEST(KrakenWsSubscribe, SnapshotOnExecutionsIsRefused) {
    for (const bool value : {true, false}) {
        ExecutionsSubscribeRequest req;
        req.token    = std::string(kDocToken);
        req.snapshot = value;
        try {
            std::ignore = req.to_json();
            ADD_FAILURE() << "snapshot=" << value << " on executions was written";
        } catch (const std::invalid_argument& e) {
            const std::string what = e.what();
            EXPECT_NE(what.find("snap_orders"), std::string::npos) << what;
            EXPECT_NE(what.find("snap_trades"), std::string::npos) << what;
        }
    }
}

// Every other channel documents `snapshot`.
TEST(KrakenWsSubscribe, SnapshotOnOtherChannelsIsWritten) {
    BookSubscribeRequest book;
    book.symbols  = std::vector<std::string>{"BTC/USD"};
    book.snapshot = false;
    EXPECT_EQ(book.to_json()["params"]["snapshot"], false);

    BalancesSubscribeRequest balances;
    balances.token    = std::string(kDocToken);
    balances.snapshot = true;
    EXPECT_EQ(balances.to_json()["params"]["snapshot"], true);
}

// ── Unsubscribe: every parameter that tells one subscription from another ────

// Live: after a book subscription at depth 25, an unsubscribe without depth was answered "Subscription with depth 10 not
// Found BTC/USD", and one with it succeeded.
TEST(KrakenWsUnsubscribe, BookCarriesItsDepth) {
    BookSubscribeRequest req;
    req.symbols = std::vector<std::string>{"BTC/USD"};
    req.depth   = 25;
    EXPECT_EQ(req.unsubscribe_json(),
              json::parse(R"({"method":"unsubscribe","params":{"channel":"book","symbol":["BTC/USD"],"depth":25}})"));
}

TEST(KrakenWsUnsubscribe, BookWithoutDepthMatchesTheDocExample) {
    BookSubscribeRequest req;
    req.symbols = std::vector<std::string>{"ALGO/USD", "MATIC/USD"};
    EXPECT_EQ(req.unsubscribe_json(),
              json::parse(R"({"method":"unsubscribe","params":{"channel":"book","symbol":["ALGO/USD","MATIC/USD"]}})"));
}

// Live: after OHLC at interval 5, an unsubscribe without interval was answered "Subscription Not Found".
TEST(KrakenWsUnsubscribe, OhlcCarriesItsIntervalAsTheDocExampleDoes) {
    OHLCSubscribeRequest req;
    req.symbols  = std::vector<std::string>{"ALGO/USD", "MATIC/USD"};
    req.interval = 5;
    EXPECT_EQ(req.unsubscribe_json(),
              json::parse(R"({"method":"unsubscribe","params":{"channel":"ohlc","symbol":["ALGO/USD","MATIC/USD"],"interval":5}})"));
}

// Live: after a ticker on bbo, an unsubscribe without event_trigger was answered "Subscription Not Found".
TEST(KrakenWsUnsubscribe, TickerCarriesItsEventTrigger) {
    TickerSubscribeRequest req;
    req.symbols       = std::vector<std::string>{"BTC/USD"};
    req.event_trigger = EventTrigger::Bbo;
    EXPECT_EQ(req.unsubscribe_json(),
              json::parse(R"({"method":"unsubscribe","params":{"channel":"ticker","symbol":["BTC/USD"],"event_trigger":"bbo"}})"));
}

// Live: after an instrument subscription with execution_venue bitnomial-exchange, or with include_tokenized_assets, an
// unsubscribe without that parameter was answered "Subscription Not Found"; the page does not list either on unsubscribe.
TEST(KrakenWsUnsubscribe, InstrumentCarriesItsVenueAndTokenizedAssets) {
    InstrumentSubscribeRequest req;
    req.execution_venue          = ExecutionVenue::BitnomialExchange;
    req.include_tokenized_assets = true;
    EXPECT_EQ(req.unsubscribe_json(),
              json::parse(R"({"method":"unsubscribe","params":{"channel":"instrument",
                              "include_tokenized_assets":true,"execution_venue":"bitnomial-exchange"}})"));
}

TEST(KrakenWsUnsubscribe, Level3MatchesTheDocExample) {
    UnsubscribeRequest req;
    req.channel = SubscribeChannel::Level3;
    req.symbols = std::vector<std::string>{"ALGO/USD", "MATIC/USD"};
    req.token   = std::string(kDocToken);
    EXPECT_EQ(req.to_json(),
              json::parse(R"({"method":"unsubscribe","params":{"channel":"level3","symbol":["ALGO/USD","MATIC/USD"],
                              "token":"G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY"}})"));
}

// The snapshot and the executions-only members choose what a subscription sends, not which one it is: the unsubscribe
// leaves them out, as the executions page's example does.
TEST(KrakenWsUnsubscribe, ExecutionsMatchesTheDocExample) {
    ExecutionsSubscribeRequest req;
    req.token        = std::string(kDocToken);
    req.snap_orders  = true;
    req.snap_trades  = true;
    req.order_status = true;
    req.ratecounter  = true;
    EXPECT_EQ(req.unsubscribe_json(),
              json::parse(R"({"method":"unsubscribe","params":{"channel":"executions",
                              "token":"G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY"}})"));
}

// ── Acknowledgements ─────────────────────────────────────────────────────────

TEST(KrakenWsSubscribeResponse, ReadsTheDocTickerAck) {
    const auto r = SubscribeResponse::from_json(json::parse(
        R"({"method":"subscribe","result":{"channel":"ticker","snapshot":true,"symbol":"ALGO/USD"},"success":true,
            "time_in":"2023-09-25T09:04:31.742599Z","time_out":"2023-09-25T09:04:31.742648Z"})"));
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.channel, "ticker");
    EXPECT_EQ(r.symbol, "ALGO/USD");
    EXPECT_EQ(r.snapshot, true);
    EXPECT_FALSE(r.depth.has_value());
    EXPECT_FALSE(r.warnings.has_value());
}

TEST(KrakenWsSubscribeResponse, ReadsTheDocBookAck) {
    const auto r = SubscribeResponse::from_json(json::parse(
        R"({"method":"subscribe","result":{"channel":"book","depth":10,"snapshot":true,"symbol":"ALGO/USD"},"success":true,
            "time_in":"2023-10-06T17:35:55.219022Z","time_out":"2023-10-06T17:35:55.219067Z"})"));
    EXPECT_EQ(r.depth, 10);
    EXPECT_EQ(r.snapshot, true);
}

TEST(KrakenWsSubscribeResponse, ReadsTheDocOhlcAckAndItsWarning) {
    const auto r = SubscribeResponse::from_json(json::parse(
        R"({"method":"subscribe","result":{"channel":"ohlc","interval":5,"snapshot":true,"symbol":"ALGO/USD",
            "warnings":["timestamp is deprecated, use interval_begin"]},"success":true,
            "time_in":"2023-10-04T16:26:01.802708Z","time_out":"2023-10-04T16:26:01.802791Z"})"));
    EXPECT_EQ(r.interval, 5);
    ASSERT_HAS_VALUE(r.warnings);
    EXPECT_EQ(*r.warnings, std::vector<std::string>{"timestamp is deprecated, use interval_begin"});
}

TEST(KrakenWsSubscribeResponse, ReadsTheDocInstrumentAck) {
    const auto r = SubscribeResponse::from_json(json::parse(
        R"({"method":"subscribe","req_id":79,"result":{"channel":"instrument","snapshot":true,
            "warnings":["tick_size is deprecated, use price_increment"]},"success":true,
            "time_in":"2023-09-26T16:49:20.962586Z","time_out":"2023-09-26T16:49:20.962630Z"})"));
    EXPECT_EQ(r.req_id, 79);
    EXPECT_FALSE(r.symbol.has_value());
    ASSERT_HAS_VALUE(r.warnings);
    EXPECT_EQ(*r.warnings, std::vector<std::string>{"tick_size is deprecated, use price_increment"});
}

TEST(KrakenWsSubscribeResponse, ReadsTheDocExecutionsAck) {
    const auto r = SubscribeResponse::from_json(json::parse(
        R"({"method":"subscribe","result":{"channel":"executions","maxratecount":125,"snap_orders":true,"snap_trades":true},
            "success":true,"time_in":"2023-10-16T13:18:35.303171Z","time_out":"2023-10-16T13:18:35.318297Z"})"));
    EXPECT_EQ(r.channel, "executions");
    EXPECT_EQ(r.maxratecount, 125);
    EXPECT_EQ(r.snap_orders, true);
    EXPECT_EQ(r.snap_trades, true);
    EXPECT_FALSE(r.snapshot.has_value());
}

TEST(KrakenWsSubscribeResponse, ReadsTheDocTickerUnsubscribeAck) {
    const auto r = SubscribeResponse::from_json(json::parse(
        R"({"method":"unsubscribe","result":{"channel":"ticker","event_trigger":"trades","symbol":"ALGO/USD"},"success":true,
            "time_in":"2023-09-25T09:04:31.742599Z","time_out":"2023-09-25T09:04:31.742648Z"})"));
    EXPECT_EQ(r.method, "unsubscribe");
    EXPECT_EQ(r.event_trigger, "trades");
}

TEST(KrakenWsSubscribeResponse, ReadsTheLiveBookAckAtDepth25) {
    const auto r = SubscribeResponse::from_json(json::parse(
        R"({"method":"subscribe","req_id":1,"result":{"channel":"book","depth":25,"snapshot":false,"symbol":"BTC/USD"},
            "success":true,"time_in":"2026-11-29T15:56:58.693394Z","time_out":"2026-11-29T15:56:58.693434Z"})"));
    EXPECT_EQ(r.depth, 25);
    EXPECT_EQ(r.snapshot, false);
}

TEST(KrakenWsSubscribeResponse, ReadsTheLiveTickerAckOnBbo) {
    const auto r = SubscribeResponse::from_json(json::parse(
        R"({"method":"subscribe","req_id":14,"result":{"channel":"ticker","event_trigger":"bbo","snapshot":false,
            "symbol":"BTC/USD"},"success":true,"time_in":"2026-11-29T15:57:11.464430Z","time_out":"2026-11-29T15:57:11.464478Z"})"));
    EXPECT_EQ(r.event_trigger, "bbo");
}

// The answer to an unsubscribe that named no depth, after a subscription at depth 25. Kraken names its method "subscribe".
TEST(KrakenWsSubscribeResponse, ReadsTheLiveRefusal) {
    const auto r = SubscribeResponse::from_json(json::parse(
        R"({"error":"Subscription with depth 10 not Found BTC/USD","method":"subscribe","req_id":2,"success":false,
            "symbol":"BTC/USD","time_in":"2026-11-29T15:56:58.713529Z","time_out":"2026-11-29T15:56:58.713575Z"})"));
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.error, "Subscription with depth 10 not Found BTC/USD");
    EXPECT_EQ(r.req_id, 2);
    EXPECT_FALSE(r.channel.has_value());
}

// The endpoint that each page names: ws.kraken.com for the public channels and ping, ws-auth.kraken.com for the private
// channels and the trading methods, and ws-l3.kraken.com for level3.
TEST(KrakenWsEndpoints, EachPagesEndpoint) {
    EXPECT_EQ(exchange::kraken::ws::PUBLIC_WS_URL, "wss://ws.kraken.com/v2");
    EXPECT_EQ(exchange::kraken::ws::PRIVATE_WS_URL, "wss://ws-auth.kraken.com/v2");
    EXPECT_EQ(exchange::kraken::ws::LEVEL3_WS_URL, "wss://ws-l3.kraken.com/v2");
}
