// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Responses of the Revolut X private REST endpoints, used as fixtures by test_revolutx_rest_responses.cpp. There is no test
// environment and these tests have no key, so none is a capture: each is THE VENUE'S DOCUMENTED EXAMPLE, copied from the
// reference in its client repository (github.com/revolut-engineering/revolut-x-api, revolut-x-api-for-llm.md, read
// 2026-12-27) with only its white space taken out. A constant that is not the venue's example says "synthetic" and why.

#pragma once

#include <string_view>

namespace revolutx_fixtures {

// GET /api/1.0/balances: a bare array. ETH has a staked amount; BTC and USD have none.
inline constexpr std::string_view BALANCES_JSON =
    R"([{"currency":"BTC","available":"1.25000000","reserved":"0.10000000","total":"1.35000000"},)"
    R"({"currency":"ETH","available":"10.00000000","reserved":"0.00000000","staked":"32.00000000","total":"10.00000000"},)"
    R"({"currency":"USD","available":"5400.50","reserved":"100.00","total":"5500.50"}])";

// GET /api/1.0/configuration/currencies: a bare map.
inline constexpr std::string_view CURRENCIES_JSON =
    R"({"BTC":{"symbol":"BTC","name":"Bitcoin","scale":8,"asset_type":"crypto","status":"active"},)"
    R"("ETH":{"symbol":"ETH","name":"Ethereum","scale":8,"asset_type":"crypto","status":"active"}})";

// GET /api/1.0/configuration/pairs: a bare map.
inline constexpr std::string_view PAIRS_JSON =
    R"({"BTC/USD":{"base":"BTC","quote":"USD","base_step":"0.0000001","quote_step":"0.01",)"
    R"("min_order_size":"0.0000001","max_order_size":"1000","min_order_size_quote":"0.01","status":"active"},)"
    R"("ETH/EUR":{"base":"ETH","quote":"EUR","base_step":"0.0000001","quote_step":"0.01",)"
    R"("min_order_size":"0.00001","max_order_size":"9000","min_order_size_quote":"0.01","status":"active"}})";

// GET /api/1.0/configuration/fees/tiers: the top tier of each ladder has no volume_to, and the futures group's
// current_tier is null.
inline constexpr std::string_view FEE_TIERS_JSON =
    R"({"data":[{"type":"spot","current_tier":1,"currency":"USD","tiers":[)"
    R"({"tier":0,"volume_from":"0","volume_to":"10000000","maker_fee":"0","taker_fee":"0.0009"},)"
    R"({"tier":1,"volume_from":"10000000","volume_to":"50000000","maker_fee":"0","taker_fee":"0.0004"},)"
    R"({"tier":2,"volume_from":"50000000","maker_fee":"0","taker_fee":"0.0002"}]},)"
    R"({"type":"futures","current_tier":null,"currency":"USD","tiers":[)"
    R"({"tier":0,"volume_from":"0","volume_to":"10000000","maker_fee":"0","taker_fee":"0.0009"},)"
    R"({"tier":1,"volume_from":"10000000","maker_fee":"0","taker_fee":"0.0004"}]}],)"
    R"("metadata":{"timestamp":3318215482991}})";

// GET /api/1.0/order-book/ETH-USD: the side of a bid is "BUYI".
inline constexpr std::string_view ORDER_BOOK_JSON =
    R"({"data":{"asks":[)"
    R"({"aid":"ETH","anm":"Ethereum","s":"SELL","p":"4555","pc":"USD","pn":"MONE","q":"2.1234","qc":"ETH","qn":"UNIT",)"
    R"("ve":"REVX","no":"2","ts":"CLOB","pdt":3318215482991},)"
    R"({"aid":"ETH","anm":"Ethereum","s":"SELL","p":"4600","pc":"USD","pn":"MONE","q":"17","qc":"ETH","qn":"UNIT",)"
    R"("ve":"REVX","no":"3","ts":"CLOB","pdt":3318215482991}],"bids":[)"
    R"({"aid":"ETH","anm":"Ethereum","s":"BUYI","p":"4550","pc":"USD","pn":"MONE","q":"0.25","qc":"ETH","qn":"UNIT",)"
    R"("ve":"REVX","no":"1","ts":"CLOB","pdt":3318215482991},)"
    R"({"aid":"ETH","anm":"Ethereum","s":"BUYI","p":"4500","pc":"USD","pn":"MONE","q":"24.42","qc":"ETH","qn":"UNIT",)"
    R"("ve":"REVX","no":"5","ts":"CLOB","pdt":3318215482991}]},"metadata":{"timestamp":3318215482991}})";

// GET /api/1.0/tickers: no region, and the second ticker has "" for index_price and quote_volume_24h.
inline constexpr std::string_view TICKERS_JSON =
    R"({"data":[{"symbol":"BTC/USD","bid":"0.02","ask":"0.02","mid":"0.02","index_price":"0.02","last_price":"0.02",)"
    R"("low_24h":"0.01","high_24h":"0.03","price_change_24h":"0.01","volume_24h":"123456.78000000",)"
    R"("quote_volume_24h":"2469.13560000"},)"
    R"({"symbol":"ETH/USD","bid":"0.02","ask":"0.02","mid":"0.02","index_price":"","last_price":"0.02",)"
    R"("low_24h":"0.01","high_24h":"0.03","price_change_24h":"0.01","volume_24h":"123456.78000000",)"
    R"("quote_volume_24h":""}],"metadata":{"timestamp":1770201294631}})";

// GET /api/1.0/candles/BTC-USD: no metadata.
inline constexpr std::string_view CANDLES_JSON =
    R"({"data":[)"
    R"({"start":3318215482991,"open":"92087.81","high":"92133.89","low":"92052.39","close":"92067.31","volume":"0.00067964"},)"
    R"({"start":3318215782991,"open":"90390.46","high":"90395","low":"90358.84","close":"90395","volume":"0.00230816"}]})";

// GET /api/1.0/trades/all/BTC-USD, and the shape of GET /api/1.0/trades/private/{symbol}.
inline constexpr std::string_view TRADES_JSON =
    R"({"data":[{"tdt":3318215482991,"aid":"BTC","anm":"Bitcoin","p":"125056.76","pc":"USD","pn":"MONE",)"
    R"("q":"0.00003999","qc":"BTC","qn":"UNIT","ve":"REVX","pdt":3318215482991,"vp":"REVX",)"
    R"("tid":"80654a036323311cb0ea28462b42db6d"}],)"
    R"("metadata":{"timestamp":3318215482991,"next_cursor":"GF0ZT0xNzY0OTMx..."}})";

} // namespace revolutx_fixtures
