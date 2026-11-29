// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Kraken WebSocket v2 trading methods: the frame each request writes, against the request example on its page under
// docs.kraken.com/exchange/api-reference/spot-websocket-v2/ (read 2026-11-29), and the requests the pages forbid. The answers
// are read in test_ws_responses.cpp.

#include "exchange/kraken/ws_api.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

using namespace exchange::kraken::ws;
using exchange::kraken::FeePreference;
using exchange::kraken::OrderParams;
using exchange::kraken::PriceType;
using exchange::kraken::StpType;
using exchange::kraken::TickPrice;
using exchange::kraken::TriggerReference;
using exchange::kraken::Triggers;
using exchange::kraken::Conditional;
using exchange::OrderType;
using exchange::Side;
using exchange::TimeInForce;

namespace {

// The frame without its req_id, for the examples that carry none.
json without_req_id(json frame) {
    frame.erase("req_id");
    return frame;
}

// to_json() of the request throws std::invalid_argument whose message names `name`.
template<typename Req>
void expect_refused(const Req& req, const std::string& name) {
    try {
        std::ignore = req.to_json();
        ADD_FAILURE() << "the request was written";
    } catch (const std::invalid_argument& e) {
        EXPECT_NE(std::string(e.what()).find(name), std::string::npos) << e.what();
    }
}

} // namespace

// ── add_order ────────────────────────────────────────────────────────────────

TEST(KrakenWsAddOrder, LimitMatchesTheDocExample) {
    AddOrderRequest req;
    req.order_type    = OrderType::Limit;
    req.side          = Side::Buy;
    req.limit_price   = TickPrice::from(26500.4, 1);
    req.order_userref = 100054;
    req.order_qty     = 1.2;
    req.symbol        = "BTC/USD";
    req.token         = "G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY";
    req.req_id        = 123456789;
    EXPECT_EQ(req.to_json(), json::parse(R"({"method":"add_order","params":{"order_type":"limit","side":"buy","limit_price":26500.4,"order_userref":100054,"order_qty":1.2,"symbol":"BTC/USD","token":"G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY"},"req_id":123456789})"));
}

TEST(KrakenWsAddOrder, StopLossWithARelativeTriggerMatchesTheDocExample) {
    AddOrderRequest req;
    req.order_type = OrderType::StopLoss;
    req.side       = Side::Sell;
    req.order_qty  = 100;
    req.symbol     = "MATIC/USD";
    Triggers triggers;
    triggers.reference  = TriggerReference::Last;
    triggers.price      = TickPrice::from(-2.0, 1);
    triggers.price_type = PriceType::Pct;
    req.triggers = triggers;
    req.token    = "G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY";
    EXPECT_EQ(without_req_id(req.to_json()), json::parse(R"({"method":"add_order","params":{"order_type":"stop-loss","side":"sell","order_qty":100,"symbol":"MATIC/USD","triggers":{"reference":"last","price":-2.0,"price_type":"pct"},"token":"G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY"}})"));
}

TEST(KrakenWsAddOrder, LimitWithAConditionalCloseMatchesTheDocExample) {
    AddOrderRequest req;
    req.order_type  = OrderType::Limit;
    req.side        = Side::Buy;
    req.order_qty   = 1.2;
    req.symbol      = "BTC/USD";
    req.limit_price = TickPrice::from(28440, 0);
    Conditional conditional;
    conditional.order_type    = OrderType::StopLossLimit;
    conditional.trigger_price = TickPrice::from(28410, 0);
    conditional.limit_price   = TickPrice::from(28400, 0);
    req.conditional = conditional;
    req.token       = "G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY";
    EXPECT_EQ(without_req_id(req.to_json()), json::parse(R"({"method":"add_order","params":{"order_type":"limit","side":"buy","order_qty":1.2,"symbol":"BTC/USD","limit_price":28440,"conditional":{"order_type":"stop-loss-limit","trigger_price":28410,"limit_price":28400},"token":"G38a1tGFzqGiUCmnegBcm8d4nfP3tytiNQz6tkCBYXY"}})"));
}

// The page documents fok ("Available for limit orders only").
TEST(KrakenWsAddOrder, FillOrKillIsWritten) {
    AddOrderRequest req;
    req.order_type    = OrderType::Limit;
    req.limit_price   = TickPrice::from(100.5, 1);
    req.time_in_force = TimeInForce::FOK;
    EXPECT_EQ(req.to_json()["params"]["time_in_force"], "fok");
}

// ── amend_order ──────────────────────────────────────────────────────────────

TEST(KrakenWsAmendOrder, ByClientIdMatchesTheDocExample) {
    AmendOrderRequest req;
    req.cl_ord_id   = "2c6be801-1f53-4f79-a0bb-4ea1c95dfae9";
    req.limit_price = TickPrice::from(490795, 0);
    req.order_qty   = 1.2;
    req.token       = "PM5Qm0MDrS54l657aQAtb7AhrwN30e2LBg1nUYOd6vU";
    EXPECT_EQ(without_req_id(req.to_json()), json::parse(R"({"method":"amend_order","params":{"cl_ord_id":"2c6be801-1f53-4f79-a0bb-4ea1c95dfae9","limit_price":490795,"order_qty":1.2,"token":"PM5Qm0MDrS54l657aQAtb7AhrwN30e2LBg1nUYOd6vU"}})"));
}

TEST(KrakenWsAmendOrder, ByOrderIdMatchesTheDocExample) {
    AmendOrderRequest req;
    req.order_id    = "OAIYAU-LGI3M-PFM5VW";
    req.limit_price = TickPrice::from(61031.3, 1);
    req.deadline    = "2024-07-21T09:53:59.050Z";
    req.post_only   = true;
    req.token       = "DGB00LiKlPlLI/amQaSKUUr8niqXDb+1zwvtjp34nzk";
    EXPECT_EQ(without_req_id(req.to_json()), json::parse(R"({"method":"amend_order","params":{"order_id":"OAIYAU-LGI3M-PFM5VW","limit_price":61031.3,"deadline":"2024-07-21T09:53:59.050Z","post_only":true,"token":"DGB00LiKlPlLI/amQaSKUUr8niqXDb+1zwvtjp34nzk"}})"));
}

TEST(KrakenWsAmendOrder, TriggerPriceAndSymbol) {
    AmendOrderRequest req;
    req.order_id           = "OAIYAU-LGI3M-PFM5VW";
    req.trigger_price      = TickPrice::from(-1.5, 1);
    req.trigger_price_type = PriceType::Pct;
    req.limit_price_type   = PriceType::Quote;
    req.symbol             = "TSLAx/USD";
    const json params = req.to_json()["params"];
    EXPECT_EQ(params["trigger_price"], -1.5);
    EXPECT_EQ(params["trigger_price_type"], "pct");
    EXPECT_EQ(params["limit_price_type"], "quote");
    EXPECT_EQ(params["symbol"], "TSLAx/USD");
    EXPECT_FALSE(params.contains("triggers"));
}

// "Either order_id or cl_ord_id is required."
TEST(KrakenWsAmendOrder, WithoutAnOrderIsRefused) {
    AmendOrderRequest req;
    req.limit_price = TickPrice::from(100.0, 1);
    expect_refused(req, "order_id");
}

// ── cancel_order ─────────────────────────────────────────────────────────────

// The page's example names two orders; a request here names one (the client resolves a request with its first answer, and
// each order is answered separately), so it is the example with its second order alone.
TEST(KrakenWsCancelOrder, OneOrderMatchesTheDocExample) {
    CancelOrderRequest req;
    req.order_id = "OLUMT4-UTEGU-ZYM7E9";
    req.token    = "zGXT1dUQQjJjy5VmGXMegdDQngXXehNo5qbMBVolwEQ";
    req.req_id   = 123456789;
    EXPECT_EQ(req.to_json(), json::parse(R"({"method":"cancel_order","params":{"order_id":["OLUMT4-UTEGU-ZYM7E9"],"token":"zGXT1dUQQjJjy5VmGXMegdDQngXXehNo5qbMBVolwEQ"},"req_id":123456789})"));
}

TEST(KrakenWsCancelOrder, ByClientIdOrUserRef) {
    CancelOrderRequest by_cl;
    by_cl.cl_ord_id = "6d1b345e-2821-40e2-ad83-4ecb18a06876";
    EXPECT_EQ(by_cl.to_json()["params"]["cl_ord_id"], json::array({"6d1b345e-2821-40e2-ad83-4ecb18a06876"}));
    EXPECT_FALSE(by_cl.to_json()["params"].contains("order_id"));

    CancelOrderRequest by_ref;
    by_ref.order_userref = 42;
    EXPECT_EQ(by_ref.to_json()["params"]["order_userref"], json::array({42}));
}

// "Cannot be combined": exactly one identifier.
TEST(KrakenWsCancelOrder, NoneOrTwoIdentifiersAreRefused) {
    expect_refused(CancelOrderRequest{}, "exactly one");

    CancelOrderRequest two;
    two.order_id  = "OLUMT4-UTEGU-ZYM7E9";
    two.cl_ord_id = "6d1b345e-2821-40e2-ad83-4ecb18a06876";
    expect_refused(two, "exactly one");
}

// ── cancel_all, cancel_all_orders_after ──────────────────────────────────────

TEST(KrakenWsCancelAll, MatchesTheDocExample) {
    CancelAllRequest req;
    req.token  = "weeBxllys/7kHy/zHpkATSDIS42BvDgWS2b04ZSZHZ5";
    req.req_id = 1234567890;
    EXPECT_EQ(req.to_json(), json::parse(R"({"method":"cancel_all","params":{"token":"weeBxllys/7kHy/zHpkATSDIS42BvDgWS2b04ZSZHZ5"},"req_id":1234567890})"));
}

TEST(KrakenWsCancelAllOrdersAfter, MatchesTheDocExample) {
    CancelAllOrdersAfterRequest req;
    req.timeout = 100;
    req.token   = "zwpdzWUe18Bn6h4TAMorh26+QbcMeST2B5tamfe+pgQ";
    req.req_id  = 1234567890;
    EXPECT_EQ(req.to_json(), json::parse(R"({"method":"cancel_all_orders_after","params":{"timeout":100,"token":"zwpdzWUe18Bn6h4TAMorh26+QbcMeST2B5tamfe+pgQ"},"req_id":1234567890})"));
}

// Its answer has the method's name, so identify_message() knows it; the client routes it by req_id.
TEST(KrakenWsCancelAllOrdersAfter, TheAnswerIsClassified) {
    const json answer = json::parse(R"({"method":"cancel_all_orders_after","req_id":1234567890,
        "result":{"currentTime":"2023-09-21T15:49:29Z","triggerTime":"2023-09-21T15:51:09Z"},"success":true})");
    EXPECT_EQ(identify_message(answer), MessageKind::CancelAllOrdersAfterResponse);
    const auto desc = kraken_frame_descriptor(answer);
    EXPECT_EQ(desc.kind, exchange::ws::FrameKind::MethodResponse);
    EXPECT_EQ(desc.correlation_id, "1234567890");
}

// ── batch_add, batch_cancel ──────────────────────────────────────────────────

// The orders carry neither the symbol nor the deadline nor validate: those are the batch's.
TEST(KrakenWsBatchAdd, MatchesTheDocExample) {
    auto limit = [](Side side, double qty, double price, int64_t userref) {
        OrderParams o;
        o.order_type    = OrderType::Limit;
        o.side          = side;
        o.order_qty     = qty;
        o.limit_price   = TickPrice::from(price, 1);
        o.order_userref = userref;
        return o;
    };
    BatchAddRequest req;
    req.deadline = "2022-06-13T08:09:10.123456Z";
    req.orders.push_back(limit(Side::Buy, 0.123456789, 1010.1, 1));
    req.orders.push_back(limit(Side::Sell, 0.987654321, 2020.2, 2));
    req.orders.back().stp_type = StpType::CancelBoth;
    req.symbol   = "BTC/USD";
    req.token    = "TxxxxxxxxxOxxxxxxxxxxKxxxxxxxExxxxxxxxN";
    req.validate = false;
    req.req_id   = 1234567890;
    EXPECT_EQ(req.to_json(), json::parse(R"({"method":"batch_add","params":{"deadline":"2022-06-13T08:09:10.123456Z","orders":[{"limit_price":1010.1,"order_qty":0.123456789,"order_type":"limit","order_userref":1,"side":"buy"},{"limit_price":2020.2,"order_qty":0.987654321,"order_type":"limit","order_userref":2,"side":"sell","stp_type":"cancel_both"}],"symbol":"BTC/USD","token":"TxxxxxxxxxOxxxxxxxxxxKxxxxxxxExxxxxxxxN","validate":false},"req_id":1234567890})"));
}

// A batch order has no symbol, deadline or validate of its own: those are the batch's.
template<typename T> concept HasSymbol   = requires(T o) { o.symbol; };
template<typename T> concept HasDeadline = requires(T o) { o.deadline; };
template<typename T> concept HasValidate = requires(T o) { o.validate; };
static_assert(!HasSymbol<OrderParams>);
static_assert(!HasDeadline<OrderParams>);
static_assert(!HasValidate<OrderParams>);

TEST(KrakenWsBatchAdd, AnOrderWritesNoneOfTheBatchsFields) {
    OrderParams o;
    o.order_type = OrderType::Limit;
    const json order = o.to_json();
    EXPECT_FALSE(order.contains("symbol"));
    EXPECT_FALSE(order.contains("deadline"));
    EXPECT_FALSE(order.contains("validate"));
}

TEST(KrakenWsBatchCancel, MatchesTheDocExample) {
    BatchCancelRequest req;
    req.orders = {"1", "2", "ORDERX-IDXXX-XXXXX3"};
    req.token  = "TxxxxxxxxxOxxxxxxxxxxKxxxxxxxExxxxxxxxN";
    req.req_id = 1234567890;
    EXPECT_EQ(req.to_json(), json::parse(R"({"method":"batch_cancel","params":{"orders":["1","2","ORDERX-IDXXX-XXXXX3"],"token":"TxxxxxxxxxOxxxxxxxxxxKxxxxxxxExxxxxxxxN"},"req_id":1234567890})"));
}

TEST(KrakenWsBatchCancel, ClientIds) {
    BatchCancelRequest req;
    req.orders     = {"ORDERX-IDXXX-XXXXX3"};
    req.cl_ord_ids = std::vector<std::string>{"6d1b345e-2821-40e2-ad83-4ecb18a06876"};
    EXPECT_EQ(req.to_json()["params"]["cl_ord_id"], json::array({"6d1b345e-2821-40e2-ad83-4ecb18a06876"}));
}

// ── edit_order ───────────────────────────────────────────────────────────────

TEST(KrakenWsEditOrder, MatchesTheDocExample) {
    EditOrderRequest req;
    req.order_id  = "ORDERX-IDXXX-XXXXX1";
    req.order_qty = 0.2123456789;
    req.symbol    = "BTC/USD";
    req.token     = "TxxxxxxxxxOxxxxxxxxxxKxxxxxxxExxxxxxxxN";
    req.req_id    = 1234567890;
    EXPECT_EQ(req.to_json(), json::parse(R"({"method":"edit_order","params":{"order_id":"ORDERX-IDXXX-XXXXX1","order_qty":0.2123456789,"symbol":"BTC/USD","token":"TxxxxxxxxxOxxxxxxxxxxKxxxxxxxExxxxxxxxN"},"req_id":1234567890})"));
}

TEST(KrakenWsEditOrder, FeePreferenceUserRefReduceOnlyAndValidate) {
    EditOrderRequest req;
    req.order_id       = "ORDERX-IDXXX-XXXXX1";
    req.symbol         = "BTC/USD";
    req.fee_preference = FeePreference::Base;
    req.order_userref  = 7;
    req.reduce_only    = true;
    req.validate       = false;
    const json params = req.to_json()["params"];
    EXPECT_EQ(params["fee_preference"], "base");
    EXPECT_EQ(params["order_userref"], 7);
    EXPECT_EQ(params["reduce_only"], true);
    EXPECT_EQ(params["validate"], false);
}

// ── ping ─────────────────────────────────────────────────────────────────────

TEST(KrakenWsPing, MatchesTheDocExample) {
    PingRequest req;
    req.req_id = 101;
    EXPECT_EQ(req.to_json(), json::parse(R"({"method":"ping","req_id":101})"));
}
