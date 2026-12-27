// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Responses of the Revolut X public REST endpoints, captured from production (revx.revolut.com) on 2026-12-27 and used as
// fixtures by test_revolutx_rest_responses.cpp. Every element is as the venue sent it, character for character; a list or a map
// is cut to its first few elements (each constant says how many of how many), because a full response is up to 200 kB.

#pragma once

#include <string_view>

namespace revolutx_fixtures {

// GET /api/2.0/public/order-book/BTC-USD: the first three levels of each side, of 50.
inline constexpr std::string_view PUBLIC_ORDER_BOOK_JSON =
    R"({"data":{"asks":[{"price":"49881.65","quantity":"0.30073436","count":1},)"
    R"({"price":"49883.09","quantity":"1.10269267","count":1},)"
    R"({"price":"49883.23","quantity":"0.10024012","count":1}],"bids":[{"price":"49875.41","quantity":"0.10022401","count":1},)"
    R"({"price":"49875.40","quantity":"0.10024012","count":1},)"
    R"({"price":"49872.27","quantity":"0.70168081","count":1}]},)"
    R"("metadata":{"region":"EEA","timestamp":1798382745116}})";

// GET /api/1.0/public/tickers: three of 822 tickers: two with every figure, and one for which the venue has no price ("" for most figures).
inline constexpr std::string_view PUBLIC_TICKERS_JSON =
    R"({"data":[{"symbol":"BTC/USD","bid":"49872.59","ask":"49884.61","mid":"49878.60","index_price":"49882.28","last_price":"49900.00","low_24h":"48983.53","high_24h":"50100","price_change_24h":"565.32","volume_24h":"62.77","quote_volume_24h":"3122272.68","region":"UK"},)"
    R"({"symbol":"MAGIC/USD","bid":"0.0780","ask":"0.0781","mid":"0.0780","index_price":"0.0778","last_price":"0.0780","low_24h":"0.0777","high_24h":"0.082","price_change_24h":"-0.0022","volume_24h":"692.91","quote_volume_24h":"54.78","region":"UK"},)"
    R"({"symbol":"AST/USD","bid":"","ask":"","mid":"","index_price":"0.00079","last_price":"","low_24h":"","high_24h":"","price_change_24h":"","volume_24h":"0.0000","quote_volume_24h":"","region":"UK"}],"metadata":{"timestamp":1798382749398}})";

// GET /api/1.0/public/candles/BTC-USD: the first three candles of 1000.
inline constexpr std::string_view PUBLIC_CANDLES_JSON =
    R"({"data":[{"start":1798083000000,"open":"47025.85","high":"47025.85","low":"46958","close":"46958","volume":"0.02308368"},)"
    R"({"start":1798083300000,"open":"46958","high":"46979.85","low":"46958","close":"46973.48","volume":"0.00279704"},)"
    R"({"start":1798083600000,"open":"46973.48","high":"47001.05","low":"46970.73","close":"46997.78","volume":"0.00603817"}],"metadata":{"timestamp":1798382751722,"region":"EEA"}})";

// GET /api/1.0/public/trades/all: the first three trades of 100; next_cursor is base64 and ends in "==".
inline constexpr std::string_view PUBLIC_TRADES_JSON =
    R"({"data":[{"id":"398f9864-1b20-3572-9c44-ced07a4f7039","symbol":"BTC/EUR","price":"46543.11","quantity":"0.00106418","timestamp":1798382753880,"region":"EEA","side":"buy"},)"
    R"({"id":"9e953c35-0478-3191-93f0-df3c70e99da3","symbol":"ETH/USD","price":"1596.18","quantity":"0.06703505","timestamp":1798382753076,"region":"EEA","side":"buy"},)"
    R"({"id":"cb4ed992-58ce-3c12-8fe4-8f4e5baa1b0c","symbol":"EGLD/USD","price":"2.436","quantity":"0.04105000","timestamp":1798382752768,"region":"EEA","side":"sell"}],"metadata":{"timestamp":1798382753918,"next_cursor":"ZGF0ZT0xNzk4MzgyNzI2ODkxO2lkPTFmY2EyMDI2LTAwNzAtM2VmOS1iZmJlLWFlOWUyN2U0NWQxOQ=="}})";

// GET /api/1.0/public/configuration/currencies: three of 337 currencies; a bare map. The symbol of USD is "$", not its code.
inline constexpr std::string_view PUBLIC_CURRENCIES_JSON =
    R"({"BTC":{"name":"Bitcoin","symbol":"BTC","scale":8,"asset_type":"crypto","status":"active"},)"
    R"("USD":{"name":"United States Dollar","symbol":"$","scale":2,"asset_type":"fiat","status":"active"},)"
    R"("ETH":{"name":"Ethereum","symbol":"ETH","scale":8,"asset_type":"crypto","status":"active"}})";

// GET /api/1.0/public/configuration/pairs: two of 482 pairs; a bare map. max_order_size_quote and slippage are not in the venue's reference.
inline constexpr std::string_view PUBLIC_PAIRS_JSON =
    R"({"BTC/USD":{"base":"BTC","quote":"USD","base_step":"0.00000001","quote_step":"0.01","min_order_size":"0.00000001","max_order_size":"200","min_order_size_quote":"0.1","max_order_size_quote":"10000000","status":"active","slippage":5},)"
    R"("ETH/EUR":{"base":"ETH","quote":"EUR","base_step":"0.00000001","quote_step":"0.01","min_order_size":"0.00000001","max_order_size":"7000","min_order_size_quote":"0.1","max_order_size_quote":"1000000","status":"active","slippage":5}})";

} // namespace revolutx_fixtures
