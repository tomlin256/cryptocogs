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

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>

using namespace exchange::revolutx::rest;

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

// ── Percent-encoding ─────────────────────────────────────────────────────────

TEST(RevolutXQueryEncoding, UnreservedCharactersAreLeftAndTheRestAreEncodedInUpperCaseHex) {
    RevolutXPublicCurrenciesRequest req;
    req.region = "Az09-._~ &=?#%/\xC3\xA9";  // the last two bytes are a UTF-8 e-acute
    EXPECT_EQ(req.build().query, "region=Az09-._~%20%26%3D%3F%23%25%2F%C3%A9");
}
