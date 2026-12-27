// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Verifies the Revolut X REST response types against the venue's own bodies, field by field: the public ones are captures from
// production (revolutx_rest_example_json.hpp) and the private ones are the venue's documented examples
// (revolutx_account_example_json.hpp), each parsed through parse_revolutx_response as the client parses it.

#include "exchange/revolutx/rest_api.hpp"

#include "assert_has_value.hpp"
#include "revolutx_account_example_json.hpp"
#include "revolutx_rest_example_json.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace exchange::revolutx::rest;
using exchange::revolutx::json;
using exchange::revolutx::parse_revolutx_response;
using exchange::Side;
using exchange::TimeInForce;
using exchange::revolutx::RevolutXExecutionInstruction;
using exchange::revolutx::RevolutXOrderStatus;
using exchange::revolutx::RevolutXOrderType;
using exchange::revolutx::RevolutXTriggerDirection;

namespace {

// The result of a 200 with `body`; the test fails here when the response is not ok.
template<typename T>
T parsed(const std::string_view body) {
    auto resp = parse_revolutx_response<T>(200, body);
    EXPECT_TRUE(resp.ok);
    if (!resp.result.has_value()) throw std::runtime_error("the response has no result");
    return std::move(*resp.result);
}

} // namespace

// ── Public order book ────────────────────────────────────────────────────────

TEST(RevolutXPublicOrderBookTest, ParsesTheLiveCapture) {
    const auto book = parsed<RevolutXPublicOrderBook>(revolutx_fixtures::PUBLIC_ORDER_BOOK_JSON);

    ASSERT_EQ(book.asks.size(), 3U);
    EXPECT_DOUBLE_EQ(book.asks[0].price, 49881.65);
    EXPECT_DOUBLE_EQ(book.asks[0].quantity, 0.30073436);
    EXPECT_EQ(book.asks[0].count, 1);
    EXPECT_DOUBLE_EQ(book.asks[2].price, 49883.23);
    EXPECT_LT(book.asks[0].price, book.asks[1].price);  // ascending

    ASSERT_EQ(book.bids.size(), 3U);
    EXPECT_DOUBLE_EQ(book.bids[0].price, 49875.41);
    EXPECT_DOUBLE_EQ(book.bids[0].quantity, 0.10022401);
    EXPECT_DOUBLE_EQ(book.bids[2].quantity, 0.70168081);
    EXPECT_GT(book.bids[0].price, book.bids[1].price);  // descending

    EXPECT_EQ(book.region, "EEA");
    EXPECT_EQ(book.timestamp, 1798382745116);
}

TEST(RevolutXPublicOrderBookTest, AnEmptySideIsAnEmptyList) {
    const auto book = parsed<RevolutXPublicOrderBook>(
        R"({"data":{"asks":[],"bids":[]},"metadata":{"region":"UK","timestamp":1}})");
    EXPECT_TRUE(book.asks.empty());
    EXPECT_TRUE(book.bids.empty());
}

TEST(RevolutXPublicOrderBookTest, AMissingRequiredFieldThrowsAndIsNotZero) {
    // A level with no quantity.
    EXPECT_THROW(parse_revolutx_response<RevolutXPublicOrderBook>(
                     200, R"({"data":{"asks":[{"price":"1","count":1}],"bids":[]},"metadata":{"region":"UK","timestamp":1}})"),
                 json::out_of_range);
}

// ── Tickers ──────────────────────────────────────────────────────────────────

TEST(RevolutXTickersTest, ParsesTheLiveCapture) {
    const auto r = parsed<RevolutXTickers>(revolutx_fixtures::PUBLIC_TICKERS_JSON);
    EXPECT_EQ(r.timestamp, 1798382749398);
    ASSERT_EQ(r.tickers.size(), 3U);

    const auto& btc = r.tickers[0];
    EXPECT_EQ(btc.symbol, "BTC/USD");  // a slash in a response
    ASSERT_HAS_VALUE(btc.bid);
    EXPECT_DOUBLE_EQ(*btc.bid, 49872.59);
    ASSERT_HAS_VALUE(btc.ask);
    EXPECT_DOUBLE_EQ(*btc.ask, 49884.61);
    ASSERT_HAS_VALUE(btc.mid);
    EXPECT_DOUBLE_EQ(*btc.mid, 49878.60);
    ASSERT_HAS_VALUE(btc.index_price);
    EXPECT_DOUBLE_EQ(*btc.index_price, 49882.28);
    ASSERT_HAS_VALUE(btc.last_price);
    EXPECT_DOUBLE_EQ(*btc.last_price, 49900.00);
    ASSERT_HAS_VALUE(btc.low_24h);
    EXPECT_DOUBLE_EQ(*btc.low_24h, 48983.53);
    ASSERT_HAS_VALUE(btc.high_24h);
    EXPECT_DOUBLE_EQ(*btc.high_24h, 50100.0);
    ASSERT_HAS_VALUE(btc.price_change_24h);
    EXPECT_DOUBLE_EQ(*btc.price_change_24h, 565.32);
    ASSERT_HAS_VALUE(btc.volume_24h);
    EXPECT_DOUBLE_EQ(*btc.volume_24h, 62.77);
    ASSERT_HAS_VALUE(btc.quote_volume_24h);
    EXPECT_DOUBLE_EQ(*btc.quote_volume_24h, 3122272.68);
    ASSERT_HAS_VALUE(btc.region);
    EXPECT_EQ(*btc.region, "UK");

    const auto& magic = r.tickers[1];
    ASSERT_HAS_VALUE(magic.price_change_24h);
    EXPECT_DOUBLE_EQ(*magic.price_change_24h, -0.0022);  // a negative change
}

TEST(RevolutXTickersTest, AFigureTheVenueSendsAsAnEmptyStringIsAnEmptyOptionalAndNotZero) {
    const auto  r   = parsed<RevolutXTickers>(revolutx_fixtures::PUBLIC_TICKERS_JSON);
    const auto& ast = r.tickers.at(2);
    EXPECT_EQ(ast.symbol, "AST/USD");
    EXPECT_FALSE(ast.bid.has_value());
    EXPECT_FALSE(ast.ask.has_value());
    EXPECT_FALSE(ast.mid.has_value());
    EXPECT_FALSE(ast.last_price.has_value());
    EXPECT_FALSE(ast.low_24h.has_value());
    EXPECT_FALSE(ast.high_24h.has_value());
    EXPECT_FALSE(ast.price_change_24h.has_value());
    EXPECT_FALSE(ast.quote_volume_24h.has_value());
    // The two it does send: a zero volume is a value.
    ASSERT_HAS_VALUE(ast.index_price);
    EXPECT_DOUBLE_EQ(*ast.index_price, 0.00079);
    ASSERT_HAS_VALUE(ast.volume_24h);
    EXPECT_DOUBLE_EQ(*ast.volume_24h, 0.0);
}

// ── Candles ──────────────────────────────────────────────────────────────────

TEST(RevolutXCandlesTest, ParsesTheLiveCapture) {
    const auto r = parsed<RevolutXCandles>(revolutx_fixtures::PUBLIC_CANDLES_JSON);
    ASSERT_EQ(r.candles.size(), 3U);
    EXPECT_EQ(r.candles[0].start, 1798083000000);
    EXPECT_DOUBLE_EQ(r.candles[0].open, 47025.85);
    EXPECT_DOUBLE_EQ(r.candles[0].high, 47025.85);
    EXPECT_DOUBLE_EQ(r.candles[0].low, 46958.0);
    EXPECT_DOUBLE_EQ(r.candles[0].close, 46958.0);
    EXPECT_DOUBLE_EQ(r.candles[0].volume, 0.02308368);
    EXPECT_EQ(r.candles[1].start - r.candles[0].start, 300000);  // the default interval, five minutes
    EXPECT_DOUBLE_EQ(r.candles[2].close, 46997.78);

    ASSERT_HAS_VALUE(r.region);
    EXPECT_EQ(*r.region, "EEA");
    ASSERT_HAS_VALUE(r.timestamp);
    EXPECT_EQ(*r.timestamp, 1798382751722);
}

// ── Public trades ────────────────────────────────────────────────────────────

TEST(RevolutXPublicTradesTest, ParsesTheLiveCapture) {
    const auto r = parsed<RevolutXPublicTrades>(revolutx_fixtures::PUBLIC_TRADES_JSON);
    ASSERT_EQ(r.trades.size(), 3U);

    EXPECT_EQ(r.trades[0].id, "398f9864-1b20-3572-9c44-ced07a4f7039");
    EXPECT_EQ(r.trades[0].symbol, "BTC/EUR");
    EXPECT_DOUBLE_EQ(r.trades[0].price, 46543.11);
    EXPECT_DOUBLE_EQ(r.trades[0].quantity, 0.00106418);
    EXPECT_EQ(r.trades[0].side, Side::Buy);
    EXPECT_EQ(r.trades[0].timestamp, 1798382753880);
    EXPECT_EQ(r.trades[0].region, "EEA");

    EXPECT_EQ(r.trades[2].symbol, "EGLD/USD");
    EXPECT_EQ(r.trades[2].side, Side::Sell);

    EXPECT_EQ(r.timestamp, 1798382753918);
    ASSERT_HAS_VALUE(r.next_cursor);
    EXPECT_EQ(*r.next_cursor, "ZGF0ZT0xNzk4MzgyNzI2ODkxO2lkPTFmY2EyMDI2LTAwNzAtM2VmOS1iZmJlLWFlOWUyN2U0NWQxOQ==");
}

TEST(RevolutXPublicTradesTest, TheLastPageHasNoCursor) {
    const auto r = parsed<RevolutXPublicTrades>(R"({"data":[],"metadata":{"timestamp":5}})");
    EXPECT_TRUE(r.trades.empty());
    EXPECT_FALSE(r.next_cursor.has_value());
}

TEST(RevolutXPublicTradesTest, ASideTheReferenceDoesNotListThrows) {
    EXPECT_THROW(parse_revolutx_response<RevolutXPublicTrades>(
                     200, R"({"data":[{"id":"x","symbol":"BTC/EUR","price":"1","quantity":"1","timestamp":1,)"
                          R"("region":"EEA","side":"BUYI"}],"metadata":{"timestamp":5}})"),
                 std::invalid_argument);
}

// ── Currencies ───────────────────────────────────────────────────────────────

TEST(RevolutXCurrenciesTest, ParsesTheLiveCaptureWhichIsABareMap) {
    const auto r = parsed<RevolutXCurrencies>(revolutx_fixtures::PUBLIC_CURRENCIES_JSON);
    ASSERT_EQ(r.currencies.size(), 3U);  // in the order of their codes: BTC, ETH, USD

    EXPECT_EQ(r.currencies[0].code, "BTC");
    EXPECT_EQ(r.currencies[0].symbol, "BTC");
    EXPECT_EQ(r.currencies[0].name, "Bitcoin");
    EXPECT_EQ(r.currencies[0].scale, 8);
    EXPECT_EQ(r.currencies[0].asset_type, "crypto");
    EXPECT_EQ(r.currencies[0].status, "active");

    EXPECT_EQ(r.currencies[1].code, "ETH");

    EXPECT_EQ(r.currencies[2].code, "USD");
    EXPECT_EQ(r.currencies[2].symbol, "$");  // the display symbol, not the code
    EXPECT_EQ(r.currencies[2].name, "United States Dollar");
    EXPECT_EQ(r.currencies[2].scale, 2);
    EXPECT_EQ(r.currencies[2].asset_type, "fiat");
}

TEST(RevolutXCurrenciesTest, ABodyThatIsNotAMapThrows) {
    EXPECT_THROW(parse_revolutx_response<RevolutXCurrencies>(200, "[]"), std::invalid_argument);
}

// ── Pairs ────────────────────────────────────────────────────────────────────

TEST(RevolutXPairsTest, ParsesTheLiveCaptureWhichIsABareMap) {
    const auto r = parsed<RevolutXPairs>(revolutx_fixtures::PUBLIC_PAIRS_JSON);
    ASSERT_EQ(r.pairs.size(), 2U);

    const auto& btc = r.pairs[0];
    EXPECT_EQ(btc.pair, "BTC/USD");
    EXPECT_EQ(btc.base, "BTC");
    EXPECT_EQ(btc.quote, "USD");
    EXPECT_DOUBLE_EQ(btc.base_step, 0.00000001);
    EXPECT_DOUBLE_EQ(btc.quote_step, 0.01);
    EXPECT_DOUBLE_EQ(btc.min_order_size, 0.00000001);
    EXPECT_DOUBLE_EQ(btc.max_order_size, 200.0);
    EXPECT_DOUBLE_EQ(btc.min_order_size_quote, 0.1);
    ASSERT_HAS_VALUE(btc.max_order_size_quote);
    EXPECT_DOUBLE_EQ(*btc.max_order_size_quote, 10000000.0);
    ASSERT_HAS_VALUE(btc.slippage);
    EXPECT_DOUBLE_EQ(*btc.slippage, 5.0);
    EXPECT_EQ(btc.status, "active");

    EXPECT_EQ(r.pairs[1].pair, "ETH/EUR");
    EXPECT_DOUBLE_EQ(r.pairs[1].max_order_size, 7000.0);
}

TEST(RevolutXPairsTest, TheTwoFieldsTheReferenceLacksMayBeAbsent) {
    // The pair as the venue's reference documents it.
    const auto r = parsed<RevolutXPairs>(
        R"({"BTC/USD":{"base":"BTC","quote":"USD","base_step":"0.0000001","quote_step":"0.01",)"
        R"("min_order_size":"0.0000001","max_order_size":"1000","min_order_size_quote":"0.01","status":"active"}})");
    ASSERT_EQ(r.pairs.size(), 1U);
    EXPECT_FALSE(r.pairs[0].max_order_size_quote.has_value());
    EXPECT_FALSE(r.pairs[0].slippage.has_value());
    EXPECT_DOUBLE_EQ(r.pairs[0].max_order_size, 1000.0);
}

TEST(RevolutXPairsTest, ABodyThatIsNotAMapThrows) {
    EXPECT_THROW(parse_revolutx_response<RevolutXPairs>(200, "[]"), std::invalid_argument);
}

// ═════════════════════════════════════════════════════════════════════════════
// Private reads (the venue's documented examples)
// ═════════════════════════════════════════════════════════════════════════════

// ── Balances ─────────────────────────────────────────────────────────────────

TEST(RevolutXBalancesTest, ParsesTheBareArray) {
    const auto r = parsed<RevolutXBalances>(revolutx_fixtures::BALANCES_JSON);
    ASSERT_EQ(r.balances.size(), 3U);

    EXPECT_EQ(r.balances[0].currency, "BTC");
    EXPECT_DOUBLE_EQ(r.balances[0].available, 1.25);
    EXPECT_DOUBLE_EQ(r.balances[0].reserved, 0.10);
    EXPECT_DOUBLE_EQ(r.balances[0].total, 1.35);

    EXPECT_EQ(r.balances[2].currency, "USD");
    EXPECT_DOUBLE_EQ(r.balances[2].available, 5400.50);
    EXPECT_DOUBLE_EQ(r.balances[2].reserved, 100.0);
    EXPECT_DOUBLE_EQ(r.balances[2].total, 5500.50);
}

TEST(RevolutXBalancesTest, StakedIsEmptyWhenTheVenueDoesNotSendIt) {
    const auto r = parsed<RevolutXBalances>(revolutx_fixtures::BALANCES_JSON);
    ASSERT_EQ(r.balances.size(), 3U);
    EXPECT_FALSE(r.balances[0].staked.has_value());  // BTC
    const auto& eth_staked = r.balances[1].staked;   // ETH
    ASSERT_HAS_VALUE(eth_staked);
    EXPECT_DOUBLE_EQ(*eth_staked, 32.0);
    EXPECT_FALSE(r.balances[2].staked.has_value());  // USD
}

TEST(RevolutXBalancesTest, AnAccountWithNothingIsAnEmptyList) {
    EXPECT_TRUE(parsed<RevolutXBalances>("[]").balances.empty());
}

TEST(RevolutXBalancesTest, ABodyThatIsNotAnArrayThrows) {
    EXPECT_THROW(parse_revolutx_response<RevolutXBalances>(200, R"({"data":[]})"), std::invalid_argument);
}

// ── Configuration ────────────────────────────────────────────────────────────

TEST(RevolutXCurrenciesTest, ParsesTheDocumentedPrivateExample) {
    const auto r = parsed<RevolutXCurrencies>(revolutx_fixtures::CURRENCIES_JSON);
    ASSERT_EQ(r.currencies.size(), 2U);
    EXPECT_EQ(r.currencies[0].code, "BTC");
    EXPECT_EQ(r.currencies[0].name, "Bitcoin");
    EXPECT_EQ(r.currencies[1].code, "ETH");
    EXPECT_EQ(r.currencies[1].symbol, "ETH");
    EXPECT_EQ(r.currencies[1].scale, 8);
}

TEST(RevolutXPairsTest, ParsesTheDocumentedPrivateExample) {
    const auto r = parsed<RevolutXPairs>(revolutx_fixtures::PAIRS_JSON);
    ASSERT_EQ(r.pairs.size(), 2U);
    EXPECT_EQ(r.pairs[1].pair, "ETH/EUR");
    EXPECT_EQ(r.pairs[1].base, "ETH");
    EXPECT_EQ(r.pairs[1].quote, "EUR");
    EXPECT_DOUBLE_EQ(r.pairs[1].base_step, 0.0000001);
    EXPECT_DOUBLE_EQ(r.pairs[1].min_order_size, 0.00001);
    EXPECT_DOUBLE_EQ(r.pairs[1].max_order_size, 9000.0);
    EXPECT_DOUBLE_EQ(r.pairs[1].min_order_size_quote, 0.01);
    EXPECT_EQ(r.pairs[1].status, "active");
}

TEST(RevolutXFeeTiersTest, ParsesBothGroups) {
    const auto r = parsed<RevolutXFeeTiers>(revolutx_fixtures::FEE_TIERS_JSON);
    EXPECT_EQ(r.timestamp, 3318215482991);
    ASSERT_EQ(r.groups.size(), 2U);

    const auto& spot = r.groups[0];
    EXPECT_EQ(spot.type, "spot");
    ASSERT_HAS_VALUE(spot.current_tier);
    EXPECT_EQ(*spot.current_tier, 1);
    EXPECT_EQ(spot.currency, "USD");
    ASSERT_EQ(spot.tiers.size(), 3U);
    EXPECT_EQ(spot.tiers[1].tier, 1);
    EXPECT_DOUBLE_EQ(spot.tiers[1].volume_from, 10000000.0);
    const auto& volume_to = spot.tiers[1].volume_to;
    ASSERT_HAS_VALUE(volume_to);
    EXPECT_DOUBLE_EQ(*volume_to, 50000000.0);
    EXPECT_DOUBLE_EQ(spot.tiers[1].maker_fee, 0.0);
    EXPECT_DOUBLE_EQ(spot.tiers[1].taker_fee, 0.0004);
}

TEST(RevolutXFeeTiersTest, TheTopTierHasNoVolumeTo) {
    const auto r = parsed<RevolutXFeeTiers>(revolutx_fixtures::FEE_TIERS_JSON);
    ASSERT_EQ(r.groups.size(), 2U);
    ASSERT_EQ(r.groups[0].tiers.size(), 3U);
    EXPECT_FALSE(r.groups[0].tiers[2].volume_to.has_value());
    EXPECT_DOUBLE_EQ(r.groups[0].tiers[2].volume_from, 50000000.0);
    EXPECT_DOUBLE_EQ(r.groups[0].tiers[2].taker_fee, 0.0002);
    ASSERT_EQ(r.groups[1].tiers.size(), 2U);
    EXPECT_FALSE(r.groups[1].tiers[1].volume_to.has_value());
}

TEST(RevolutXFeeTiersTest, ANullCurrentTierIsAnEmptyOptional) {
    const auto r = parsed<RevolutXFeeTiers>(revolutx_fixtures::FEE_TIERS_JSON);
    ASSERT_EQ(r.groups.size(), 2U);
    EXPECT_EQ(r.groups[1].type, "futures");
    EXPECT_FALSE(r.groups[1].current_tier.has_value());
}

TEST(RevolutXFeeTiersTest, NoTiersIsAnEmptyList) {
    const auto r = parsed<RevolutXFeeTiers>(R"({"data":[],"metadata":{"timestamp":7}})");
    EXPECT_TRUE(r.groups.empty());
    EXPECT_EQ(r.timestamp, 7);
}

// ── Private order book ───────────────────────────────────────────────────────

TEST(RevolutXOrderBookTest, ParsesEveryFieldOfALevel) {
    const auto book = parsed<RevolutXOrderBook>(revolutx_fixtures::ORDER_BOOK_JSON);
    EXPECT_EQ(book.timestamp, 3318215482991);
    ASSERT_EQ(book.asks.size(), 2U);

    const auto& ask = book.asks[0];
    EXPECT_EQ(ask.asset_id, "ETH");
    EXPECT_EQ(ask.asset_name, "Ethereum");
    EXPECT_EQ(ask.side, Side::Sell);
    EXPECT_DOUBLE_EQ(ask.price, 4555.0);
    EXPECT_EQ(ask.price_currency, "USD");
    EXPECT_EQ(ask.price_notation, "MONE");
    EXPECT_DOUBLE_EQ(ask.quantity, 2.1234);
    EXPECT_EQ(ask.quantity_currency, "ETH");
    EXPECT_EQ(ask.quantity_notation, "UNIT");
    EXPECT_EQ(ask.venue, "REVX");
    EXPECT_EQ(ask.orders, 2);  // "no" is a string on the wire
    EXPECT_EQ(ask.trading_system, "CLOB");
    EXPECT_EQ(ask.published, 3318215482991);

    EXPECT_DOUBLE_EQ(book.asks[1].price, 4600.0);
    EXPECT_EQ(book.asks[1].orders, 3);
}

TEST(RevolutXOrderBookTest, TheBuyiSideOfABidIsBuy) {
    const auto book = parsed<RevolutXOrderBook>(revolutx_fixtures::ORDER_BOOK_JSON);
    ASSERT_EQ(book.bids.size(), 2U);
    EXPECT_EQ(book.bids[0].side, Side::Buy);
    EXPECT_DOUBLE_EQ(book.bids[0].price, 4550.0);
    EXPECT_DOUBLE_EQ(book.bids[0].quantity, 0.25);
    EXPECT_EQ(book.bids[1].side, Side::Buy);
    EXPECT_DOUBLE_EQ(book.bids[1].quantity, 24.42);
    EXPECT_EQ(book.bids[1].orders, 5);
}

TEST(RevolutXOrderBookTest, ASideThatIsNeitherBuyiNorSellThrowsAndIsNamed) {
    // "BUY" is not what the venue writes for a level.
    try {
        parse_revolutx_response<RevolutXOrderBook>(
            200, R"({"data":{"asks":[],"bids":[{"aid":"ETH","anm":"Ethereum","s":"BUY","p":"1","pc":"USD","pn":"MONE",)"
                 R"("q":"1","qc":"ETH","qn":"UNIT","ve":"REVX","no":"1","ts":"CLOB","pdt":1}]},"metadata":{"timestamp":1}})");
        FAIL() << "a level with the side BUY was accepted";
    } catch (const std::invalid_argument& e) {
        EXPECT_STREQ(e.what(), "Unknown Revolut X order-book side: BUY");
    }
}

// ── Private tickers and candles ──────────────────────────────────────────────

TEST(RevolutXTickersTest, ParsesTheDocumentedPrivateExampleWhichHasNoRegion) {
    const auto r = parsed<RevolutXTickers>(revolutx_fixtures::TICKERS_JSON);
    EXPECT_EQ(r.timestamp, 1770201294631);
    ASSERT_EQ(r.tickers.size(), 2U);
    EXPECT_EQ(r.tickers[0].symbol, "BTC/USD");
    EXPECT_FALSE(r.tickers[0].region.has_value());
    const auto& btc = r.tickers[0];
    ASSERT_HAS_VALUE(btc.index_price);
    EXPECT_DOUBLE_EQ(*btc.index_price, 0.02);
    ASSERT_HAS_VALUE(btc.volume_24h);
    EXPECT_DOUBLE_EQ(*btc.volume_24h, 123456.78);
    ASSERT_HAS_VALUE(btc.quote_volume_24h);
    EXPECT_DOUBLE_EQ(*btc.quote_volume_24h, 2469.1356);
}

TEST(RevolutXTickersTest, TheDocumentedEmptyStringFieldsAreEmptyOptionals) {
    const auto  r   = parsed<RevolutXTickers>(revolutx_fixtures::TICKERS_JSON);
    const auto& eth = r.tickers.at(1);
    EXPECT_EQ(eth.symbol, "ETH/USD");
    EXPECT_FALSE(eth.index_price.has_value());
    EXPECT_FALSE(eth.quote_volume_24h.has_value());
    ASSERT_HAS_VALUE(eth.bid);
    EXPECT_DOUBLE_EQ(*eth.bid, 0.02);
    ASSERT_HAS_VALUE(eth.high_24h);
    EXPECT_DOUBLE_EQ(*eth.high_24h, 0.03);
}

TEST(RevolutXCandlesTest, ParsesTheDocumentedPrivateExampleWhichHasNoMetadata) {
    const auto r = parsed<RevolutXCandles>(revolutx_fixtures::CANDLES_JSON);
    ASSERT_EQ(r.candles.size(), 2U);
    EXPECT_EQ(r.candles[0].start, 3318215482991);
    EXPECT_DOUBLE_EQ(r.candles[0].open, 92087.81);
    EXPECT_DOUBLE_EQ(r.candles[0].high, 92133.89);
    EXPECT_DOUBLE_EQ(r.candles[0].low, 92052.39);
    EXPECT_DOUBLE_EQ(r.candles[0].close, 92067.31);
    EXPECT_DOUBLE_EQ(r.candles[0].volume, 0.00067964);
    EXPECT_DOUBLE_EQ(r.candles[1].high, 90395.0);
    EXPECT_FALSE(r.region.has_value());
    EXPECT_FALSE(r.timestamp.has_value());
}

// ── Trades ───────────────────────────────────────────────────────────────────

TEST(RevolutXTradesTest, ParsesEveryFieldOfATrade) {
    const auto r = parsed<RevolutXTrades>(revolutx_fixtures::TRADES_JSON);
    ASSERT_EQ(r.trades.size(), 1U);
    const auto& t = r.trades[0];
    EXPECT_EQ(t.traded, 3318215482991);
    EXPECT_EQ(t.asset_id, "BTC");
    EXPECT_EQ(t.asset_name, "Bitcoin");
    EXPECT_DOUBLE_EQ(t.price, 125056.76);
    EXPECT_EQ(t.price_currency, "USD");
    EXPECT_EQ(t.price_notation, "MONE");
    EXPECT_DOUBLE_EQ(t.quantity, 0.00003999);
    EXPECT_EQ(t.quantity_currency, "BTC");
    EXPECT_EQ(t.quantity_notation, "UNIT");
    EXPECT_EQ(t.venue, "REVX");
    EXPECT_EQ(t.published, 3318215482991);
    EXPECT_EQ(t.publication_venue, "REVX");
    EXPECT_EQ(t.id, "80654a036323311cb0ea28462b42db6d");

    ASSERT_HAS_VALUE(r.timestamp);
    EXPECT_EQ(*r.timestamp, 3318215482991);
    ASSERT_HAS_VALUE(r.next_cursor);
    EXPECT_EQ(*r.next_cursor, "GF0ZT0xNzY0OTMx...");
}

TEST(RevolutXTradesTest, AnswerWithNoMetadataHasNeitherTimestampNorCursor) {
    const auto r = parsed<RevolutXTrades>(R"({"data":[]})");
    EXPECT_TRUE(r.trades.empty());
    EXPECT_FALSE(r.timestamp.has_value());
    EXPECT_FALSE(r.next_cursor.has_value());
}

// ═════════════════════════════════════════════════════════════════════════════
// Orders (the venue's documented examples)
// ═════════════════════════════════════════════════════════════════════════════

namespace {

std::vector<RevolutXExecutionInstruction> allow_taker() { return {RevolutXExecutionInstruction::AllowTaker}; }
std::vector<RevolutXExecutionInstruction> post_only() { return {RevolutXExecutionInstruction::PostOnly}; }

} // namespace

TEST(RevolutXOrderPlacementTest, ParsesTheDataObject) {
    const auto p = parsed<RevolutXOrderPlacement>(revolutx_fixtures::PLACE_ORDER_JSON);
    EXPECT_EQ(p.venue_order_id, "7a52e92e-8639-4fe1-abaa-68d3a2d5234b");
    EXPECT_EQ(p.client_order_id, "984a4d8a-2a9b-4950-822f-2a40037f02bd");
    EXPECT_EQ(p.state, RevolutXOrderStatus::New);
}

// PUT /orders/{id} answers in the shape POST /orders does; a replaced order's answer may say so in its state.
TEST(RevolutXOrderPlacementTest, ParsesTheAnswerToAReplace) {
    const auto r = parse_revolutx_response<RevolutXReplaceOrderRequest::response_type>(200, revolutx_fixtures::PLACE_ORDER_JSON);
    ASSERT_TRUE(r.ok);
    ASSERT_HAS_VALUE(r.result);
    EXPECT_EQ(r.result->venue_order_id, "7a52e92e-8639-4fe1-abaa-68d3a2d5234b");
    EXPECT_EQ(r.result->state, RevolutXOrderStatus::New);

    const auto replaced = parse_revolutx_response<RevolutXOrderPlacement>(
        200, R"({"data":{"venue_order_id":"a","client_order_id":"b","state":"replaced"}})");
    ASSERT_HAS_VALUE(replaced.result);
    EXPECT_EQ(replaced.result->state, RevolutXOrderStatus::Replaced);
}

TEST(RevolutXOrdersTest, AnActiveLimitOrder) {
    const auto r = parsed<RevolutXOrders>(revolutx_fixtures::ACTIVE_ORDERS_JSON);
    EXPECT_EQ(r.timestamp, 3318215482991);
    ASSERT_HAS_VALUE(r.next_cursor);
    EXPECT_EQ(*r.next_cursor, "GF0ZT0xNzY0OTMx...");
    ASSERT_EQ(r.orders.size(), 1U);

    const auto& o = r.orders[0];
    EXPECT_EQ(o.id, "7a52e92e-8639-4fe1-abaa-68d3a2d5234b");
    EXPECT_FALSE(o.previous_order_id.has_value());
    EXPECT_EQ(o.client_order_id, "984a4d8a-2a9b-4950-822f-2a40037f02bd");
    EXPECT_EQ(o.symbol, "BTC/USD");
    EXPECT_EQ(o.side, Side::Buy);
    EXPECT_EQ(o.type, RevolutXOrderType::Limit);
    ASSERT_HAS_VALUE(o.quantity);
    EXPECT_DOUBLE_EQ(*o.quantity, 0.002);
    EXPECT_DOUBLE_EQ(o.filled_quantity, 0.0);
    ASSERT_HAS_VALUE(o.leaves_quantity);
    EXPECT_DOUBLE_EQ(*o.leaves_quantity, 0.002);
    EXPECT_FALSE(o.amount.has_value());
    EXPECT_FALSE(o.filled_amount.has_value());
    ASSERT_HAS_VALUE(o.price);
    EXPECT_DOUBLE_EQ(*o.price, 98745.0);
    EXPECT_FALSE(o.average_fill_price.has_value());
    EXPECT_EQ(o.status, RevolutXOrderStatus::New);
    EXPECT_FALSE(o.reject_reason.has_value());
    EXPECT_EQ(o.time_in_force, TimeInForce::GTC);
    EXPECT_EQ(o.execution_instructions, allow_taker());
    EXPECT_FALSE(o.conditional.has_value());
    EXPECT_FALSE(o.take_profit.has_value());
    EXPECT_FALSE(o.stop_loss.has_value());
    EXPECT_FALSE(o.total_fee.has_value());
    EXPECT_FALSE(o.fee_currency.has_value());
    EXPECT_FALSE(o.triggered_by.has_value());
    EXPECT_FALSE(o.on_fill.has_value());
    EXPECT_EQ(o.created_date, 3318215482991);
    EXPECT_EQ(o.updated_date, 3318215482991);
}

TEST(RevolutXOrdersTest, AFilledMarketOrderHasItsAmountsAndIsIoc) {
    const auto r = parsed<RevolutXOrders>(revolutx_fixtures::HISTORICAL_MARKET_ORDER_JSON);
    ASSERT_EQ(r.orders.size(), 1U);
    const auto& o = r.orders[0];
    EXPECT_EQ(o.type, RevolutXOrderType::Market);
    EXPECT_EQ(o.status, RevolutXOrderStatus::Filled);
    EXPECT_EQ(o.time_in_force, TimeInForce::IOC);
    EXPECT_DOUBLE_EQ(o.filled_quantity, 0.002);
    ASSERT_HAS_VALUE(o.leaves_quantity);
    EXPECT_DOUBLE_EQ(*o.leaves_quantity, 0.0);
    ASSERT_HAS_VALUE(o.amount);
    EXPECT_DOUBLE_EQ(*o.amount, 200.0);
    ASSERT_HAS_VALUE(o.filled_amount);
    EXPECT_DOUBLE_EQ(*o.filled_amount, 197.49);
    ASSERT_HAS_VALUE(o.price);
    EXPECT_DOUBLE_EQ(*o.price, 98745.0);
    ASSERT_HAS_VALUE(o.average_fill_price);
    EXPECT_DOUBLE_EQ(*o.average_fill_price, 98745.0);
}

TEST(RevolutXOrdersTest, TheLastPageHasNoCursor) {
    const auto r = parsed<RevolutXOrders>(R"({"data":[],"metadata":{"timestamp":9}})");
    EXPECT_TRUE(r.orders.empty());
    EXPECT_EQ(r.timestamp, 9);
    EXPECT_FALSE(r.next_cursor.has_value());
}

TEST(RevolutXOrderDetailsTest, ALimitOrder) {
    const auto o = parsed<RevolutXOrderDetails>(revolutx_fixtures::ORDER_LIMIT_JSON).order;
    EXPECT_EQ(o.id, "7a52e92e-8639-4fe1-abaa-68d3a2d5234b");
    EXPECT_EQ(o.type, RevolutXOrderType::Limit);
    ASSERT_HAS_VALUE(o.price);
    EXPECT_DOUBLE_EQ(*o.price, 98745.0);
    ASSERT_HAS_VALUE(o.average_fill_price);
    EXPECT_DOUBLE_EQ(*o.average_fill_price, 89794.51);
    EXPECT_EQ(o.status, RevolutXOrderStatus::New);
}

TEST(RevolutXOrderDetailsTest, ATpslOrderHasBothTriggersAndNoPrice) {
    const auto o = parsed<RevolutXOrderDetails>(revolutx_fixtures::ORDER_TPSL_JSON).order;
    EXPECT_EQ(o.type, RevolutXOrderType::Tpsl);
    EXPECT_EQ(o.side, Side::Sell);
    EXPECT_FALSE(o.price.has_value());
    EXPECT_TRUE(o.execution_instructions.empty());  // [] on the wire
    EXPECT_EQ(o.created_date, 1770197897742);

    ASSERT_HAS_VALUE(o.take_profit);
    EXPECT_DOUBLE_EQ(o.take_profit->trigger_price, 0.003);
    EXPECT_EQ(o.take_profit->type, RevolutXOrderType::Limit);
    EXPECT_EQ(o.take_profit->trigger_direction, RevolutXTriggerDirection::Ge);
    ASSERT_HAS_VALUE(o.take_profit->limit_price);
    EXPECT_DOUBLE_EQ(*o.take_profit->limit_price, 0.004);
    EXPECT_EQ(o.take_profit->time_in_force, TimeInForce::GTC);
    EXPECT_EQ(o.take_profit->execution_instructions, allow_taker());

    ASSERT_HAS_VALUE(o.stop_loss);
    EXPECT_DOUBLE_EQ(o.stop_loss->trigger_price, 0.001);
    EXPECT_EQ(o.stop_loss->type, RevolutXOrderType::Market);
    EXPECT_EQ(o.stop_loss->trigger_direction, RevolutXTriggerDirection::Le);
    EXPECT_FALSE(o.stop_loss->limit_price.has_value());
    EXPECT_EQ(o.stop_loss->time_in_force, TimeInForce::IOC);

    EXPECT_FALSE(o.conditional.has_value());
}

TEST(RevolutXOrderDetailsTest, AConditionalOrderHasItsTriggerAndAnAmount) {
    const auto o = parsed<RevolutXOrderDetails>(revolutx_fixtures::ORDER_CONDITIONAL_JSON).order;
    EXPECT_EQ(o.type, RevolutXOrderType::Conditional);
    ASSERT_HAS_VALUE(o.amount);
    EXPECT_DOUBLE_EQ(*o.amount, 1.0);
    EXPECT_FALSE(o.price.has_value());
    ASSERT_HAS_VALUE(o.conditional);
    EXPECT_DOUBLE_EQ(o.conditional->trigger_price, 0.002);
    EXPECT_EQ(o.conditional->type, RevolutXOrderType::Limit);
    EXPECT_EQ(o.conditional->trigger_direction, RevolutXTriggerDirection::Le);
    ASSERT_HAS_VALUE(o.conditional->limit_price);
    EXPECT_DOUBLE_EQ(*o.conditional->limit_price, 0.003);
    EXPECT_FALSE(o.take_profit.has_value());
    EXPECT_FALSE(o.stop_loss.has_value());
}

TEST(RevolutXOrderDetailsTest, TriggeredBy) {
    const auto o = parsed<RevolutXOrderDetails>(revolutx_fixtures::ORDER_TRIGGERED_BY_JSON).order;
    EXPECT_EQ(o.status, RevolutXOrderStatus::Cancelled);
    EXPECT_EQ(o.execution_instructions, post_only());
    EXPECT_FALSE(o.on_fill.has_value());
    ASSERT_HAS_VALUE(o.triggered_by);
    EXPECT_EQ(o.triggered_by->reason, "conditional");
    ASSERT_HAS_VALUE(o.triggered_by->conditional);
    EXPECT_DOUBLE_EQ(o.triggered_by->conditional->trigger_price, 1000.0);
    ASSERT_HAS_VALUE(o.triggered_by->conditional->limit_price);
    EXPECT_DOUBLE_EQ(*o.triggered_by->conditional->limit_price, 1001.0);
    EXPECT_EQ(o.triggered_by->conditional->trigger_direction, RevolutXTriggerDirection::Le);
    EXPECT_FALSE(o.triggered_by->take_profit.has_value());
    EXPECT_FALSE(o.triggered_by->stop_loss.has_value());
}

TEST(RevolutXOrderDetailsTest, OnFill) {
    const auto o = parsed<RevolutXOrderDetails>(revolutx_fixtures::ORDER_ON_FILL_JSON).order;
    EXPECT_EQ(o.status, RevolutXOrderStatus::Filled);
    EXPECT_FALSE(o.triggered_by.has_value());
    ASSERT_HAS_VALUE(o.on_fill);
    ASSERT_HAS_VALUE(o.on_fill->id);
    EXPECT_EQ(*o.on_fill->id, "794b48be-9f32-46b4-a9cc-38ca8ea227ac");
    ASSERT_HAS_VALUE(o.on_fill->take_profit);
    EXPECT_DOUBLE_EQ(o.on_fill->take_profit->trigger_price, 100000.0);
    EXPECT_EQ(o.on_fill->take_profit->type, RevolutXOrderType::Market);
    EXPECT_EQ(o.on_fill->take_profit->trigger_direction, RevolutXTriggerDirection::Ge);
    ASSERT_HAS_VALUE(o.on_fill->stop_loss);
    EXPECT_DOUBLE_EQ(o.on_fill->stop_loss->trigger_price, 1000.0);
    EXPECT_EQ(o.on_fill->stop_loss->trigger_direction, RevolutXTriggerDirection::Le);
}

TEST(RevolutXOrderDetailsTest, ATwapOrderIsParsedAsItsTypeWithoutItsQuantities) {
    const auto o = parsed<RevolutXOrderDetails>(revolutx_fixtures::ORDER_TWAP_SYNTHETIC_JSON).order;
    EXPECT_EQ(o.type, RevolutXOrderType::Twap);
    EXPECT_EQ(o.status, RevolutXOrderStatus::PartiallyFilled);
    EXPECT_FALSE(o.quantity.has_value());
    EXPECT_FALSE(o.leaves_quantity.has_value());
    EXPECT_FALSE(o.price.has_value());
    EXPECT_DOUBLE_EQ(o.filled_quantity, 0.01);
    ASSERT_HAS_VALUE(o.amount);
    EXPECT_DOUBLE_EQ(*o.amount, 1000.0);
    EXPECT_EQ(o.updated_date, 3318215782991);
}

TEST(RevolutXOrderDetailsTest, TheFieldsTheReferenceNamesAndDoesNotPrint) {
    const auto o = parsed<RevolutXOrderDetails>(revolutx_fixtures::ORDER_REJECTED_SYNTHETIC_JSON).order;
    EXPECT_EQ(o.status, RevolutXOrderStatus::Rejected);
    ASSERT_HAS_VALUE(o.reject_reason);
    EXPECT_EQ(*o.reject_reason, "insufficient_balance");
    ASSERT_HAS_VALUE(o.previous_order_id);
    EXPECT_EQ(*o.previous_order_id, "11111111-2222-4333-8444-555555555555");
    EXPECT_EQ(o.time_in_force, TimeInForce::FOK);
    ASSERT_HAS_VALUE(o.total_fee);
    EXPECT_DOUBLE_EQ(*o.total_fee, 0.18);
    ASSERT_HAS_VALUE(o.fee_currency);
    EXPECT_EQ(*o.fee_currency, "USD");
}

TEST(RevolutXOrderDetailsTest, AStatusTheReferenceDoesNotListFailsTheParse) {
    EXPECT_THROW(parse_revolutx_response<RevolutXOrderDetails>(
                     200, R"({"data":{"id":"a","client_order_id":"b","symbol":"BTC/USD","side":"buy","type":"limit",)"
                          R"("filled_quantity":"0","status":"expired","time_in_force":"gtc","execution_instructions":[],)"
                          R"("created_date":1,"updated_date":1}})"),
                 std::invalid_argument);
}

TEST(RevolutXOrderFillsTest, ParsesTheFillsWhichHaveNoMetadata) {
    const auto r = parsed<RevolutXTrades>(revolutx_fixtures::ORDER_FILLS_JSON);
    ASSERT_EQ(r.trades.size(), 1U);
    EXPECT_DOUBLE_EQ(r.trades[0].price, 91686.16);
    EXPECT_DOUBLE_EQ(r.trades[0].quantity, 24.9);
    EXPECT_EQ(r.trades[0].id, "ad3e8787ab623ba5a1dfea53819be6f9");
    EXPECT_FALSE(r.timestamp.has_value());
    EXPECT_FALSE(r.next_cursor.has_value());
}

TEST(RevolutXCancelResultTest, A204IsOkAndABodyIsIgnored) {
    const auto no_body = parse_revolutx_response<RevolutXCancelResult>(204, "");
    EXPECT_TRUE(no_body.ok);
    EXPECT_TRUE(no_body.result.has_value());

    const auto with_body = parse_revolutx_response<RevolutXCancelResult>(200, "{}");
    EXPECT_TRUE(with_body.ok);
    EXPECT_TRUE(with_body.result.has_value());
}

// ── The HTTP status and Retry-After ───────────────────────────────────────────
//
// parse_revolutx_response(const HttpResponse&) is what the client answers with: the status and, from the venue's
// Retry-After header, which is in milliseconds, the delay.

namespace {

constexpr std::string_view TOO_MANY = R"({"error_id":"e","message":"Too many requests","timestamp":1})";

exchange::rest::HttpResponse too_many(const std::string_view retry_after) {
    return exchange::rest::HttpResponse{429, std::string(TOO_MANY), {{"retry-after", std::string(retry_after)}}};
}

} // namespace

TEST(RevolutXRetryAfter, A429WithTheHeaderGivesTheStatusAndTheMilliseconds) {
    const auto resp = parse_revolutx_response<RevolutXBalances>(too_many("1500"));
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.http_status, 429);
    EXPECT_EQ(resp.retry_after, std::optional<std::chrono::milliseconds>{std::chrono::milliseconds{1500}});
    EXPECT_EQ(resp.first_error(), "Too many requests");
}

TEST(RevolutXRetryAfter, A429WithoutTheHeaderGivesNoDelay) {
    const auto resp = parse_revolutx_response<RevolutXBalances>(exchange::rest::HttpResponse{429, std::string(TOO_MANY)});
    EXPECT_EQ(resp.http_status, 429);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

TEST(RevolutXRetryAfter, A200GivesItsStatusAndNoDelay) {
    const auto resp = parse_revolutx_response<RevolutXBalances>(
        exchange::rest::HttpResponse{200, std::string(revolutx_fixtures::BALANCES_JSON)});
    EXPECT_TRUE(resp.ok);
    EXPECT_EQ(resp.http_status, 200);
    EXPECT_EQ(resp.retry_after, std::nullopt);
}

TEST(RevolutXRetryAfter, AValueThatIsNotANumberGivesNoDelay) {
    for (const std::string_view value : {"abc", "-1", "+5", "1.5", " 5", "5 ", "", "Sun, 27 Dec 2026 12:00:00 GMT",
                                         "123456789012345678901234567890"}) {
        EXPECT_EQ(parse_revolutx_response<RevolutXBalances>(too_many(value)).retry_after, std::nullopt) << "'" << value << "'";
    }
}

TEST(RevolutXRetryAfter, ZeroIsADelayOfNothing) {
    EXPECT_EQ(parse_revolutx_response<RevolutXBalances>(too_many("0")).retry_after,
              std::optional<std::chrono::milliseconds>{std::chrono::milliseconds{0}});
}

// The parser that takes a status and a body sets the status and has no headers to read.
TEST(RevolutXRetryAfter, TheStatusAndBodyParserSetsTheStatus) {
    const auto failed = parse_revolutx_response<RevolutXBalances>(429, TOO_MANY);
    EXPECT_EQ(failed.http_status, 429);
    EXPECT_EQ(failed.retry_after, std::nullopt);
    EXPECT_EQ(parse_revolutx_response<RevolutXBalances>(200, revolutx_fixtures::BALANCES_JSON).http_status, 200);
}

// A 2xx body that is not the JSON the type expects does not throw from this parser: it is a response that is not ok, with
// the status and the delay that the transport did deliver.
TEST(RevolutXRetryAfter, ABodyThatCannotBeParsedIsARequestFailureWithItsStatus) {
    const auto resp = parse_revolutx_response<RevolutXBalances>(exchange::rest::HttpResponse{200, "<html>", {{"retry-after", "7"}}});
    EXPECT_FALSE(resp.ok);
    EXPECT_FALSE(resp.result.has_value());
    EXPECT_EQ(resp.http_status, 200);
    EXPECT_EQ(resp.retry_after, std::optional<std::chrono::milliseconds>{std::chrono::milliseconds{7}});
    ASSERT_EQ(resp.errors.size(), 1U);
    EXPECT_EQ(resp.errors[0].rfind("request failed: ", 0), 0U) << resp.errors[0];
}
