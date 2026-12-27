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
// production (revolutx_rest_example_json.hpp), parsed through parse_revolutx_response as the client parses them.

#include "exchange/revolutx/rest_api.hpp"

#include "assert_has_value.hpp"
#include "revolutx_rest_example_json.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

using namespace exchange::revolutx::rest;
using exchange::revolutx::json;
using exchange::revolutx::parse_revolutx_response;
using exchange::Side;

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
