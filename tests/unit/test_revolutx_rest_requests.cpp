// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Verifies what each Revolut X REST request builds: the method, the path (which starts at /api, the path the venue signs), the
// query with its values percent-encoded, an optional parameter absent when it is unset, and the refusal of an empty required
// field. No request is sent.

#include "exchange/revolutx/rest_api.hpp"

#include "revolutx_account_example_json.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace exchange::revolutx::rest;
using exchange::revolutx::json;
using exchange::revolutx::RevolutXExecutionInstruction;
using exchange::revolutx::RevolutXOrderStatus;
using exchange::revolutx::RevolutXOrderType;
using exchange::Side;
using exchange::TimeInForce;

namespace {

// What a callable throws as std::invalid_argument, as text; "" when it throws nothing.
template<typename F>
std::string invalid_argument_text(F&& f) {
    try {
        std::forward<F>(f)();
    } catch (const std::invalid_argument& e) {
        return e.what();
    }
    return "";
}

// A GET with no body and no header: what every public request must be.
void expect_plain_get(const HttpRequest& r) {
    EXPECT_EQ(r.method, HttpRequest::Method::GET);
    EXPECT_TRUE(r.body.empty());
    EXPECT_TRUE(r.headers.empty());
}

} // namespace

// ── Public order book ────────────────────────────────────────────────────────

TEST(RevolutXPublicOrderBookRequestTest, PathIsVersionTwoAndHasNoQueryByDefault) {
    RevolutXPublicOrderBookRequest req;
    req.symbol = "BTC-USD";
    const auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/2.0/public/order-book/BTC-USD");
    EXPECT_EQ(r.query, "");
}

TEST(RevolutXPublicOrderBookRequestTest, LimitAndRegion) {
    RevolutXPublicOrderBookRequest req;
    req.symbol = "ETH-EUR";
    req.limit  = 192;
    req.region = "EEA";
    const auto r = req.build();
    EXPECT_EQ(r.path, "/api/2.0/public/order-book/ETH-EUR");
    EXPECT_EQ(r.query, "limit=192&region=EEA");
}

TEST(RevolutXPublicOrderBookRequestTest, AnEmptySymbolIsRefusedByName) {
    const RevolutXPublicOrderBookRequest req;
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXPublicOrderBookRequest: symbol is required and is empty");
}

// ── Public tickers ───────────────────────────────────────────────────────────

TEST(RevolutXPublicTickersRequestTest, NoSymbolsAsksForEveryPair) {
    const RevolutXPublicTickersRequest req;
    const auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/public/tickers");
    EXPECT_EQ(r.query, "");
}

TEST(RevolutXPublicTickersRequestTest, SymbolsAreJoinedWithAnEncodedComma) {
    RevolutXPublicTickersRequest req;
    req.symbols = {"BTC-USD", "ETH-USD"};
    req.region  = "UK";
    EXPECT_EQ(req.build().query, "symbols=BTC-USD%2CETH-USD&region=UK");
}

TEST(RevolutXPublicTickersRequestTest, OneSymbolHasNoComma) {
    RevolutXPublicTickersRequest req;
    req.symbols = {"BTC-USD"};
    EXPECT_EQ(req.build().query, "symbols=BTC-USD");
}

// ── Public candles ───────────────────────────────────────────────────────────

TEST(RevolutXPublicCandlesRequestTest, PathAndNoQueryByDefault) {
    RevolutXPublicCandlesRequest req;
    req.symbol = "BTC-USD";
    const auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/public/candles/BTC-USD");
    EXPECT_EQ(r.query, "");
}

TEST(RevolutXPublicCandlesRequestTest, EveryParameter) {
    RevolutXPublicCandlesRequest req;
    req.symbol   = "BTC-USD";
    req.interval = 60;
    req.since    = 1798083000000;
    req.until    = 1798382751722;
    req.region   = "EEA";
    EXPECT_EQ(req.build().query, "interval=60&since=1798083000000&until=1798382751722&region=EEA");
}

TEST(RevolutXPublicCandlesRequestTest, AnEmptySymbolIsRefusedByName) {
    const RevolutXPublicCandlesRequest req;
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXPublicCandlesRequest: symbol is required and is empty");
}

// ── Public trades ────────────────────────────────────────────────────────────

TEST(RevolutXPublicTradesRequestTest, PathAndNoQueryByDefault) {
    const RevolutXPublicTradesRequest req;
    const auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/public/trades/all");
    EXPECT_EQ(r.query, "");
}

TEST(RevolutXPublicTradesRequestTest, EveryParameterAndTheCursorIsPercentEncoded) {
    RevolutXPublicTradesRequest req;
    req.symbol     = "BTC-USD";
    req.start_date = 1798300000000;
    req.end_date   = 1798382753918;
    req.cursor     = "ZGF0ZT0x+a/b==";  // base64: '+', '/' and '=' must not reach the venue as they are
    req.limit      = 100;
    req.region     = "UK";
    EXPECT_EQ(req.build().query,
              "symbol=BTC-USD&start_date=1798300000000&end_date=1798382753918&cursor=ZGF0ZT0x%2Ba%2Fb%3D%3D&limit=100&region=UK");
}

// ── Public configuration ─────────────────────────────────────────────────────

TEST(RevolutXPublicCurrenciesRequestTest, PathAndRegion) {
    RevolutXPublicCurrenciesRequest req;
    auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/public/configuration/currencies");
    EXPECT_EQ(r.query, "");

    req.region = "EEA";
    EXPECT_EQ(req.build().query, "region=EEA");
}

TEST(RevolutXPublicPairsRequestTest, PathAndRegion) {
    RevolutXPublicPairsRequest req;
    auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/public/configuration/pairs");
    EXPECT_EQ(r.query, "");

    req.region = "UK";
    EXPECT_EQ(req.build().query, "region=UK");
}

// ── Private reads: account and configuration ─────────────────────────────────
//
// A private request is built without the X-Revx-* headers: the client signs it.

TEST(RevolutXBalancesRequestTest, Path) {
    const auto r = RevolutXBalancesRequest{}.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/balances");
    EXPECT_EQ(r.query, "");
}

TEST(RevolutXConfigurationRequestTest, Paths) {
    const auto currencies = RevolutXCurrenciesRequest{}.build();
    expect_plain_get(currencies);
    EXPECT_EQ(currencies.path, "/api/1.0/configuration/currencies");
    EXPECT_EQ(currencies.query, "");

    const auto pairs = RevolutXPairsRequest{}.build();
    expect_plain_get(pairs);
    EXPECT_EQ(pairs.path, "/api/1.0/configuration/pairs");
    EXPECT_EQ(pairs.query, "");

    const auto tiers = RevolutXFeeTiersRequest{}.build();
    expect_plain_get(tiers);
    EXPECT_EQ(tiers.path, "/api/1.0/configuration/fees/tiers");
    EXPECT_EQ(tiers.query, "");
}

// ── Private market data ──────────────────────────────────────────────────────

TEST(RevolutXOrderBookRequestTest, PathIsVersionOneAndLimitIsOptional) {
    RevolutXOrderBookRequest req;
    req.symbol = "BTC-USD";
    auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/order-book/BTC-USD");
    EXPECT_EQ(r.query, "");

    req.limit = 20;
    EXPECT_EQ(req.build().query, "limit=20");
}

TEST(RevolutXOrderBookRequestTest, AnEmptySymbolIsRefusedByName) {
    const RevolutXOrderBookRequest req;
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXOrderBookRequest: symbol is required and is empty");
}

TEST(RevolutXTickersRequestTest, PathAndSymbols) {
    RevolutXTickersRequest req;
    auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/tickers");
    EXPECT_EQ(r.query, "");

    req.symbols = {"BTC-USD", "ETH-USD"};
    EXPECT_EQ(req.build().query, "symbols=BTC-USD%2CETH-USD");
}

TEST(RevolutXCandlesRequestTest, PathAndEveryParameter) {
    RevolutXCandlesRequest req;
    req.symbol = "BTC-USD";
    auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/candles/BTC-USD");
    EXPECT_EQ(r.query, "");

    req.interval = 1440;
    req.since    = 3318215482991;
    req.until    = 3318215782991;
    EXPECT_EQ(req.build().query, "interval=1440&since=3318215482991&until=3318215782991");
}

TEST(RevolutXCandlesRequestTest, AnEmptySymbolIsRefusedByName) {
    const RevolutXCandlesRequest req;
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXCandlesRequest: symbol is required and is empty");
}

TEST(RevolutXAllTradesRequestTest, PathAndEveryParameter) {
    RevolutXAllTradesRequest req;
    req.symbol = "BTC-USD";
    auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/trades/all/BTC-USD");
    EXPECT_EQ(r.query, "");

    req.start_date = 3318215482991;
    req.end_date   = 3318561082991;
    req.cursor     = "GF0ZT0x==";
    req.limit      = 50;
    EXPECT_EQ(req.build().query, "start_date=3318215482991&end_date=3318561082991&cursor=GF0ZT0x%3D%3D&limit=50");
}

TEST(RevolutXAllTradesRequestTest, AnEmptySymbolIsRefusedByName) {
    const RevolutXAllTradesRequest req;
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXAllTradesRequest: symbol is required and is empty");
}

TEST(RevolutXOwnTradesRequestTest, PathAndEveryParameter) {
    RevolutXOwnTradesRequest req;
    req.symbol = "ETH-EUR";
    auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/trades/private/ETH-EUR");
    EXPECT_EQ(r.query, "");

    req.start_date = 1;
    req.end_date   = 2;
    req.cursor     = "abc";
    req.limit      = 10;
    EXPECT_EQ(req.build().query, "start_date=1&end_date=2&cursor=abc&limit=10");
}

TEST(RevolutXOwnTradesRequestTest, AnEmptySymbolIsRefusedByName) {
    const RevolutXOwnTradesRequest req;
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXOwnTradesRequest: symbol is required and is empty");
}

// ── Place order ──────────────────────────────────────────────────────────────
//
// Each body is compared, as JSON, with the venue's documented example of that configuration: the same keys and the same values,
// and no key of ours beside them.

namespace {

constexpr std::string_view EXAMPLE_ID = "3fa85f64-5717-4562-b3fc-2c963f66afa6";

RevolutXPlaceOrderRequest order(const Side side, RevolutXOrderConfiguration configuration) {
    RevolutXPlaceOrderRequest req;
    req.client_order_id = std::string(EXAMPLE_ID);
    req.symbol          = "BTC-USD";
    req.side            = side;
    req.configuration   = std::move(configuration);
    return req;
}

// What build() of an order with `configuration` throws.
std::string refusal(RevolutXOrderConfiguration configuration) {
    const auto req = order(Side::Buy, std::move(configuration));
    return invalid_argument_text([&req] { std::ignore = req.build(); });
}

} // namespace

TEST(RevolutXPlaceOrderRequestTest, IsAPostToOrdersWhoseBodyIsItsJson) {
    RevolutXLimitOrder limit;
    limit.price     = "50000.50";
    limit.base_size = "0.1";
    const auto req = order(Side::Buy, limit);
    const auto r   = req.build();
    EXPECT_EQ(r.method, HttpRequest::Method::POST);
    EXPECT_EQ(r.path, "/api/1.0/orders");
    EXPECT_EQ(r.query, "");
    EXPECT_TRUE(r.headers.empty());
    EXPECT_EQ(r.body, req.to_json().dump());
    EXPECT_EQ(r.body.find(' '), std::string::npos);  // minified: the venue signs the body as sent
}

TEST(RevolutXPlaceOrderRequestTest, LimitByBaseSizePostOnly) {
    RevolutXLimitOrder limit;
    limit.price                  = "50000.50";
    limit.base_size              = "0.1";
    limit.execution_instructions.emplace(1, RevolutXExecutionInstruction::PostOnly);
    EXPECT_EQ(order(Side::Sell, limit).to_json(), json::parse(revolutx_fixtures::PLACE_LIMIT_BASE_POST_ONLY_REQUEST_JSON));
}

TEST(RevolutXPlaceOrderRequestTest, LimitByQuoteSizeSendsNoUnsetOptional) {
    RevolutXLimitOrder limit;
    limit.price      = "50000.50";
    limit.quote_size = "0.1";
    const json j = order(Side::Buy, limit).to_json();
    EXPECT_EQ(j, json::parse(revolutx_fixtures::PLACE_LIMIT_QUOTE_REQUEST_JSON));
    const json& config = j.at("order_configuration").at("limit");
    EXPECT_FALSE(config.contains("base_size"));
    EXPECT_FALSE(config.contains("time_in_force"));
    EXPECT_FALSE(config.contains("execution_instructions"));
}

TEST(RevolutXPlaceOrderRequestTest, LimitTimeInForceAndAnEmptyInstructionList) {
    RevolutXLimitOrder limit;
    limit.price                  = "1";
    limit.base_size              = "2";
    limit.time_in_force          = TimeInForce::IOC;
    limit.execution_instructions = std::vector<RevolutXExecutionInstruction>{};
    const json config = order(Side::Buy, limit).to_json().at("order_configuration").at("limit");
    EXPECT_EQ(config.at("time_in_force"), "ioc");
    EXPECT_EQ(config.at("execution_instructions"), json::array());  // [] is sent, and is not the same as no field

    limit.time_in_force = TimeInForce::GTC;
    EXPECT_EQ(order(Side::Buy, limit).to_json().at("order_configuration").at("limit").at("time_in_force"), "gtc");
}

TEST(RevolutXPlaceOrderRequestTest, MarketByQuoteSize) {
    RevolutXMarketOrder market;
    market.quote_size = "0.1";
    EXPECT_EQ(order(Side::Sell, market).to_json(), json::parse(revolutx_fixtures::PLACE_MARKET_QUOTE_REQUEST_JSON));
}

TEST(RevolutXPlaceOrderRequestTest, ConditionalThatPlacesAMarketOrder) {
    RevolutXConditionalOrder conditional;
    conditional.base_size     = "0.1";
    conditional.trigger_price = "100000";
    const json j = order(Side::Sell, conditional).to_json();
    EXPECT_EQ(j, json::parse(revolutx_fixtures::PLACE_CONDITIONAL_MARKET_REQUEST_JSON));
    EXPECT_FALSE(j.at("order_configuration").at("conditional").contains("limit_price"));
}

TEST(RevolutXPlaceOrderRequestTest, ConditionalThatPlacesALimitOrder) {
    RevolutXConditionalOrder conditional;
    conditional.quote_size    = "500";
    conditional.trigger_price = "90000";
    conditional.limit_price   = "89900";
    EXPECT_EQ(order(Side::Buy, conditional).to_json(), json::parse(revolutx_fixtures::PLACE_CONDITIONAL_LIMIT_REQUEST_JSON));
}

TEST(RevolutXPlaceOrderRequestTest, TpslWithBothLegs) {
    RevolutXTpslOrder tpsl;
    tpsl.base_size   = "0.1";
    tpsl.take_profit = RevolutXTpslLeg{"110000", std::nullopt};
    tpsl.stop_loss   = RevolutXTpslLeg{"90000", std::nullopt};
    EXPECT_EQ(order(Side::Sell, tpsl).to_json(), json::parse(revolutx_fixtures::PLACE_TPSL_REQUEST_JSON));
}

TEST(RevolutXPlaceOrderRequestTest, TpslWithOneLegAndALimitPrice) {
    RevolutXTpslOrder tpsl;
    tpsl.base_size = "0.1";
    tpsl.stop_loss = RevolutXTpslLeg{"90000", "89950"};
    const json config = order(Side::Sell, tpsl).to_json().at("order_configuration").at("tpsl");
    EXPECT_FALSE(config.contains("take_profit"));
    EXPECT_EQ(config.at("stop_loss"), (json{{"trigger_price", "90000"}, {"limit_price", "89950"}}));
}

TEST(RevolutXPlaceOrderRequestTest, TheBodyHoldsExactlyOneConfiguration) {
    RevolutXMarketOrder market;
    market.base_size = "1";
    const json j = order(Side::Buy, market).to_json();
    EXPECT_EQ(j.size(), 4U);  // client_order_id, symbol, side, order_configuration
    EXPECT_EQ(j.at("order_configuration").size(), 1U);
}

// ── Place order: what build() refuses ────────────────────────────────────────

TEST(RevolutXPlaceOrderRefusals, AnEmptyClientOrderIdIsNotInvented) {
    RevolutXMarketOrder market;
    market.base_size = "1";
    auto req = order(Side::Buy, market);
    req.client_order_id.clear();
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXPlaceOrderRequest: client_order_id is required and is empty");
}

TEST(RevolutXPlaceOrderRefusals, AnEmptySymbol) {
    RevolutXMarketOrder market;
    market.base_size = "1";
    auto req = order(Side::Buy, market);
    req.symbol.clear();
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXPlaceOrderRequest: symbol is required and is empty");
}

TEST(RevolutXPlaceOrderRefusals, ABareRequestIsALimitOrderWithNothingSet) {
    const RevolutXPlaceOrderRequest req;
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXPlaceOrderRequest: client_order_id is required and is empty");
}

TEST(RevolutXPlaceOrderRefusals, NeitherSize) {
    RevolutXLimitOrder limit;
    limit.price = "1";
    EXPECT_EQ(refusal(limit), "RevolutXPlaceOrderRequest: limit.base_size / limit.quote_size: neither is set, and the venue "
                              "takes exactly one");
    EXPECT_EQ(refusal(RevolutXMarketOrder{}), "RevolutXPlaceOrderRequest: market.base_size / market.quote_size: neither is "
                                              "set, and the venue takes exactly one");
    RevolutXConditionalOrder conditional;
    conditional.trigger_price = "1";
    EXPECT_EQ(refusal(conditional), "RevolutXPlaceOrderRequest: conditional.base_size / conditional.quote_size: neither is "
                                    "set, and the venue takes exactly one");
}

TEST(RevolutXPlaceOrderRefusals, BothSizes) {
    RevolutXLimitOrder limit;
    limit.price      = "1";
    limit.base_size  = "1";
    limit.quote_size = "1";
    EXPECT_EQ(refusal(limit), "RevolutXPlaceOrderRequest: limit.base_size / limit.quote_size: both are set, and the venue "
                              "takes exactly one");
    RevolutXMarketOrder market;
    market.base_size  = "1";
    market.quote_size = "1";
    EXPECT_EQ(refusal(market), "RevolutXPlaceOrderRequest: market.base_size / market.quote_size: both are set, and the venue "
                               "takes exactly one");
    RevolutXConditionalOrder conditional;
    conditional.trigger_price = "1";
    conditional.base_size     = "1";
    conditional.quote_size    = "1";
    EXPECT_EQ(refusal(conditional), "RevolutXPlaceOrderRequest: conditional.base_size / conditional.quote_size: both are "
                                    "set, and the venue takes exactly one");
}

TEST(RevolutXPlaceOrderRefusals, ASizeThatIsAnEmptyString) {
    RevolutXMarketOrder market;
    market.quote_size = "";
    EXPECT_EQ(refusal(market), "RevolutXPlaceOrderRequest: market.quote_size is empty");
}

TEST(RevolutXPlaceOrderRefusals, ALimitOrderWithNoPrice) {
    RevolutXLimitOrder limit;
    limit.base_size = "1";
    EXPECT_EQ(refusal(limit), "RevolutXPlaceOrderRequest: limit.price is required and is empty");
}

TEST(RevolutXPlaceOrderRefusals, ALimitTimeInForceTheVenueDoesNotTake) {
    RevolutXLimitOrder limit;
    limit.price     = "1";
    limit.base_size = "1";
    for (const TimeInForce tif : {TimeInForce::FOK, TimeInForce::GTD}) {
        limit.time_in_force = tif;
        EXPECT_EQ(refusal(limit), "RevolutXPlaceOrderRequest: limit.time_in_force must be GTC or IOC");
    }
}

TEST(RevolutXPlaceOrderRefusals, AConditionalOrderWithNoTriggerPrice) {
    RevolutXConditionalOrder conditional;
    conditional.base_size = "1";
    EXPECT_EQ(refusal(conditional), "RevolutXPlaceOrderRequest: conditional.trigger_price is required and is empty");
}

TEST(RevolutXPlaceOrderRefusals, ATpslOrderWithNeitherLeg) {
    RevolutXTpslOrder tpsl;
    tpsl.base_size = "1";
    EXPECT_EQ(refusal(tpsl), "RevolutXPlaceOrderRequest: tpsl.take_profit / tpsl.stop_loss: neither is set, and the venue "
                             "takes at least one");
}

TEST(RevolutXPlaceOrderRefusals, ATpslOrderWithNoBaseSizeOrALegWithNoTriggerPrice) {
    RevolutXTpslOrder tpsl;
    tpsl.take_profit = RevolutXTpslLeg{"1", std::nullopt};
    EXPECT_EQ(refusal(tpsl), "RevolutXPlaceOrderRequest: tpsl.base_size is required and is empty");

    tpsl.base_size   = "1";
    tpsl.take_profit = RevolutXTpslLeg{};
    EXPECT_EQ(refusal(tpsl), "RevolutXPlaceOrderRequest: tpsl.take_profit.trigger_price is required and is empty");

    tpsl.take_profit = RevolutXTpslLeg{"1", std::nullopt};
    tpsl.stop_loss   = RevolutXTpslLeg{};
    EXPECT_EQ(refusal(tpsl), "RevolutXPlaceOrderRequest: tpsl.stop_loss.trigger_price is required and is empty");
}

// ── Order reads ──────────────────────────────────────────────────────────────

TEST(RevolutXGetOrderRequestTest, PathAndRefusal) {
    RevolutXGetOrderRequest req;
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXGetOrderRequest: venue_order_id is required and is empty");
    req.venue_order_id = "7a52e92e-8639-4fe1-abaa-68d3a2d5234b";
    const auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/orders/7a52e92e-8639-4fe1-abaa-68d3a2d5234b");
    EXPECT_EQ(r.query, "");
}

TEST(RevolutXActiveOrdersRequestTest, NoFilterIsNoQuery) {
    const auto r = RevolutXActiveOrdersRequest{}.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/orders/active");
    EXPECT_EQ(r.query, "");
}

TEST(RevolutXActiveOrdersRequestTest, ListFiltersAreJoinedWithCommas) {
    RevolutXActiveOrdersRequest req;
    req.symbols      = {"BTC-USD", "ETH-USD"};
    req.order_states = {RevolutXOrderStatus::New, RevolutXOrderStatus::PartiallyFilled};
    req.order_types  = {RevolutXOrderType::Limit, RevolutXOrderType::Conditional, RevolutXOrderType::Tpsl};
    req.side         = Side::Sell;
    req.cursor       = "c==";
    req.limit        = 10;
    EXPECT_EQ(req.build().query,
              "symbols=BTC-USD%2CETH-USD&order_states=new%2Cpartially_filled&order_types=limit%2Cconditional%2Ctpsl"
              "&side=sell&cursor=c%3D%3D&limit=10");
}

TEST(RevolutXHistoricalOrdersRequestTest, PathAndEveryParameter) {
    RevolutXHistoricalOrdersRequest req;
    auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/orders/historical");
    EXPECT_EQ(r.query, "");

    req.symbols      = {"BTC-USD"};
    req.order_states = {RevolutXOrderStatus::Filled, RevolutXOrderStatus::Cancelled, RevolutXOrderStatus::Rejected,
                        RevolutXOrderStatus::Replaced};
    req.order_types  = {RevolutXOrderType::Market, RevolutXOrderType::Limit};
    req.start_date   = 3318215482991;
    req.end_date     = 3318561082991;
    req.cursor       = "abc";
    req.limit        = 1900;
    EXPECT_EQ(req.build().query,
              "symbols=BTC-USD&order_states=filled%2Ccancelled%2Crejected%2Creplaced&order_types=market%2Climit"
              "&start_date=3318215482991&end_date=3318561082991&cursor=abc&limit=1900");
}

TEST(RevolutXOrderFillsRequestTest, PathAndRefusal) {
    RevolutXOrderFillsRequest req;
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXOrderFillsRequest: venue_order_id is required and is empty");
    req.venue_order_id = "abc-123";
    const auto r = req.build();
    expect_plain_get(r);
    EXPECT_EQ(r.path, "/api/1.0/orders/fills/abc-123");
}

// ── Cancel ───────────────────────────────────────────────────────────────────

TEST(RevolutXCancelOrderRequestTest, IsADeleteOfTheOrder) {
    RevolutXCancelOrderRequest req;
    EXPECT_EQ(invalid_argument_text([&req] { std::ignore = req.build(); }),
              "RevolutXCancelOrderRequest: venue_order_id is required and is empty");
    req.venue_order_id = "abc-123";
    const auto r = req.build();
    EXPECT_EQ(r.method, HttpRequest::Method::DELETE);
    EXPECT_EQ(r.path, "/api/1.0/orders/abc-123");
    EXPECT_EQ(r.query, "");
    EXPECT_TRUE(r.body.empty());
    EXPECT_TRUE(r.headers.empty());
}

TEST(RevolutXCancelAllOrdersRequestTest, IsADeleteOfOrders) {
    const auto r = RevolutXCancelAllOrdersRequest{}.build();
    EXPECT_EQ(r.method, HttpRequest::Method::DELETE);
    EXPECT_EQ(r.path, "/api/1.0/orders");
    EXPECT_EQ(r.query, "");
    EXPECT_TRUE(r.body.empty());
}

// ── Replace ──────────────────────────────────────────────────────────────────

namespace {

constexpr std::string_view REPLACEMENT_ID = "3fa85f64-5717-4562-b3fc-2c963f66afa6";

RevolutXReplaceOrderRequest replacement() {
    RevolutXReplaceOrderRequest req;
    req.venue_order_id  = "abc-123";
    req.client_order_id = std::string(REPLACEMENT_ID);
    return req;
}

std::string replace_refusal(const RevolutXReplaceOrderRequest& req) {
    return invalid_argument_text([&req] { std::ignore = req.build(); });
}

} // namespace

TEST(RevolutXReplaceOrderRequestTest, IsAPutOfTheOrderWithAJsonBody) {
    auto req  = replacement();
    req.price = "120000.50";
    const auto r = req.build();
    EXPECT_EQ(r.method, HttpRequest::Method::PUT);
    EXPECT_EQ(r.path, "/api/1.0/orders/abc-123");
    EXPECT_EQ(r.query, "");
    EXPECT_TRUE(r.headers.empty());
    EXPECT_EQ(json::parse(r.body), json::parse(revolutx_fixtures::REPLACE_PRICE_REQUEST_JSON));
    EXPECT_EQ(r.body, req.to_json().dump());
}

TEST(RevolutXReplaceOrderRequestTest, ABareReplacementSendsItsClientOrderIdAlone) {
    const json j = replacement().to_json();
    EXPECT_EQ(j, (json{{"client_order_id", REPLACEMENT_ID}}));
}

TEST(RevolutXReplaceOrderRequestTest, TheVenuesLimitExample) {
    auto req                   = replacement();
    req.base_size              = "0.1";
    req.price                  = "120000.50";
    req.execution_instructions = std::vector<RevolutXExecutionInstruction>{RevolutXExecutionInstruction::PostOnly};
    EXPECT_EQ(req.to_json(), json::parse(revolutx_fixtures::REPLACE_LIMIT_REQUEST_JSON));
}

TEST(RevolutXReplaceOrderRequestTest, TheVenuesConditionalExample) {
    auto req        = replacement();
    req.base_size   = "0.003";
    req.conditional = RevolutXTpslLeg{"117950.00", "117900.00"};
    EXPECT_EQ(req.to_json(), json::parse(revolutx_fixtures::REPLACE_CONDITIONAL_REQUEST_JSON));
}

TEST(RevolutXReplaceOrderRequestTest, TheVenuesTpslExampleRemovesTheStopLossWithANull) {
    auto req        = replacement();
    req.base_size   = "0.002";
    req.take_profit = RevolutXTpslLeg{"126000.00", "125900.00"};
    req.stop_loss   = RevolutXRemoveLeg{};
    const json j    = req.to_json();
    EXPECT_EQ(j, json::parse(revolutx_fixtures::REPLACE_TPSL_REQUEST_JSON));
    EXPECT_TRUE(j.at("stop_loss").is_null());
}

TEST(RevolutXReplaceOrderRequestTest, ALegThatIsKeptIsNotSentAndATriggerWithNoLimitPriceSendsNone) {
    auto req      = replacement();
    req.stop_loss = RevolutXTpslLeg{"90000", std::nullopt};
    const json j  = req.to_json();
    EXPECT_FALSE(j.contains("take_profit"));
    EXPECT_EQ(j.at("stop_loss"), (json{{"trigger_price", "90000"}}));
}

TEST(RevolutXReplaceOrderRequestTest, QuoteSizeTimeInForceAndAnEmptyInstructionList) {
    auto req                   = replacement();
    req.quote_size             = "250.00";
    req.time_in_force          = TimeInForce::IOC;
    req.execution_instructions = std::vector<RevolutXExecutionInstruction>{};
    json j                     = req.to_json();
    EXPECT_EQ(j.at("quote_size"), "250.00");
    EXPECT_EQ(j.at("time_in_force"), "ioc");
    EXPECT_EQ(j.at("execution_instructions"), json::array());  // [] clears them, and is not the same as no field
    EXPECT_EQ(j.size(), 4U);

    req.time_in_force = TimeInForce::GTC;
    EXPECT_EQ(req.to_json().at("time_in_force"), "gtc");
}

TEST(RevolutXReplaceOrderRefusals, AnEmptyVenueOrderIdOrClientOrderId) {
    auto req = replacement();
    req.venue_order_id.clear();
    EXPECT_EQ(replace_refusal(req), "RevolutXReplaceOrderRequest: venue_order_id is required and is empty");

    req = replacement();
    req.client_order_id.clear();
    EXPECT_EQ(replace_refusal(req), "RevolutXReplaceOrderRequest: client_order_id is required and is empty");
}

TEST(RevolutXReplaceOrderRefusals, ADecimalSetToAnEmptyString) {
    auto req      = replacement();
    req.base_size = "";
    EXPECT_EQ(replace_refusal(req), "RevolutXReplaceOrderRequest: base_size is set and is empty");

    req            = replacement();
    req.quote_size = "";
    EXPECT_EQ(replace_refusal(req), "RevolutXReplaceOrderRequest: quote_size is set and is empty");

    req       = replacement();
    req.price = "";
    EXPECT_EQ(replace_refusal(req), "RevolutXReplaceOrderRequest: price is set and is empty");
}

TEST(RevolutXReplaceOrderRefusals, ATriggerWithNoTriggerPriceOrAnEmptyLimitPrice) {
    auto req        = replacement();
    req.conditional = RevolutXTpslLeg{};
    EXPECT_EQ(replace_refusal(req), "RevolutXReplaceOrderRequest: conditional.trigger_price is required and is empty");

    req             = replacement();
    req.take_profit = RevolutXTpslLeg{};
    EXPECT_EQ(replace_refusal(req), "RevolutXReplaceOrderRequest: take_profit.trigger_price is required and is empty");

    req           = replacement();
    req.stop_loss = RevolutXTpslLeg{"90000", ""};
    EXPECT_EQ(replace_refusal(req), "RevolutXReplaceOrderRequest: stop_loss.limit_price is set and is empty");
}

TEST(RevolutXReplaceOrderRefusals, ATimeInForceTheVenueDoesNotTake) {
    for (const TimeInForce tif : {TimeInForce::FOK, TimeInForce::GTD}) {
        auto req          = replacement();
        req.time_in_force = tif;
        EXPECT_EQ(replace_refusal(req), "RevolutXReplaceOrderRequest: time_in_force must be GTC or IOC");
    }
}

TEST(RevolutXReplaceOrderRefusals, BothLegsRemoved) {
    auto req        = replacement();
    req.take_profit = RevolutXRemoveLeg{};
    req.stop_loss   = RevolutXRemoveLeg{};
    EXPECT_EQ(replace_refusal(req), "RevolutXReplaceOrderRequest: take_profit / stop_loss: both are removed, and the venue removes at "
                                    "most one in a request");
}

// ── Percent-encoding ─────────────────────────────────────────────────────────

TEST(RevolutXQueryEncoding, UnreservedCharactersAreLeftAndTheRestAreEncodedInUpperCaseHex) {
    RevolutXPublicCurrenciesRequest req;
    req.region = "Az09-._~ &=?#%/\xC3\xA9";  // the last two bytes are a UTF-8 e-acute
    EXPECT_EQ(req.build().query, "region=Az09-._~%20%26%3D%3F%23%25%2F%C3%A9");
}
