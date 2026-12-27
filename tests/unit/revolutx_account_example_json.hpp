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

// ── Orders ───────────────────────────────────────────────────────────────────

// POST /api/1.0/orders: the six documented request bodies.
inline constexpr std::string_view PLACE_LIMIT_BASE_POST_ONLY_REQUEST_JSON =
    R"({"client_order_id":"3fa85f64-5717-4562-b3fc-2c963f66afa6","symbol":"BTC-USD","side":"sell",)"
    R"("order_configuration":{"limit":{"base_size":"0.1","price":"50000.50","execution_instructions":["post_only"]}}})";
inline constexpr std::string_view PLACE_LIMIT_QUOTE_REQUEST_JSON =
    R"({"client_order_id":"3fa85f64-5717-4562-b3fc-2c963f66afa6","symbol":"BTC-USD","side":"buy",)"
    R"("order_configuration":{"limit":{"quote_size":"0.1","price":"50000.50"}}})";
inline constexpr std::string_view PLACE_MARKET_QUOTE_REQUEST_JSON =
    R"({"client_order_id":"3fa85f64-5717-4562-b3fc-2c963f66afa6","symbol":"BTC-USD","side":"sell",)"
    R"("order_configuration":{"market":{"quote_size":"0.1"}}})";
inline constexpr std::string_view PLACE_CONDITIONAL_MARKET_REQUEST_JSON =
    R"({"client_order_id":"3fa85f64-5717-4562-b3fc-2c963f66afa6","symbol":"BTC-USD","side":"sell",)"
    R"("order_configuration":{"conditional":{"base_size":"0.1","trigger_price":"100000"}}})";
inline constexpr std::string_view PLACE_CONDITIONAL_LIMIT_REQUEST_JSON =
    R"({"client_order_id":"3fa85f64-5717-4562-b3fc-2c963f66afa6","symbol":"BTC-USD","side":"buy",)"
    R"("order_configuration":{"conditional":{"quote_size":"500","trigger_price":"90000","limit_price":"89900"}}})";
inline constexpr std::string_view PLACE_TPSL_REQUEST_JSON =
    R"({"client_order_id":"3fa85f64-5717-4562-b3fc-2c963f66afa6","symbol":"BTC-USD","side":"sell",)"
    R"("order_configuration":{"tpsl":{"base_size":"0.1","take_profit":{"trigger_price":"110000"},)"
    R"("stop_loss":{"trigger_price":"90000"}}}})";

// POST /api/1.0/orders: the response.
inline constexpr std::string_view PLACE_ORDER_JSON =
    R"({"data":{"venue_order_id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b",)"
    R"("client_order_id":"984a4d8a-2a9b-4950-822f-2a40037f02bd","state":"new"}})";

// PUT /api/1.0/orders/{venue_order_id}: the four request examples of the venue's OpenAPI document (a limit order, a price alone,
// a conditional order, and a tpsl order that loses its stop loss). The response has the shape of PLACE_ORDER_JSON.
inline constexpr std::string_view REPLACE_LIMIT_REQUEST_JSON =
    R"({"client_order_id":"3fa85f64-5717-4562-b3fc-2c963f66afa6","base_size":"0.1","price":"120000.50",)"
    R"("execution_instructions":["post_only"]})";

inline constexpr std::string_view REPLACE_PRICE_REQUEST_JSON =
    R"({"client_order_id":"3fa85f64-5717-4562-b3fc-2c963f66afa6","price":"120000.50"})";

inline constexpr std::string_view REPLACE_CONDITIONAL_REQUEST_JSON =
    R"({"client_order_id":"3fa85f64-5717-4562-b3fc-2c963f66afa6","base_size":"0.003",)"
    R"("conditional":{"limit_price":"117900.00","trigger_price":"117950.00"}})";

inline constexpr std::string_view REPLACE_TPSL_REQUEST_JSON =
    R"({"client_order_id":"3fa85f64-5717-4562-b3fc-2c963f66afa6","base_size":"0.002",)"
    R"("take_profit":{"trigger_price":"126000.00","limit_price":"125900.00"},"stop_loss":null})";

// GET /api/1.0/orders/active.
inline constexpr std::string_view ACTIVE_ORDERS_JSON =
    R"({"data":[{"id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b","client_order_id":"984a4d8a-2a9b-4950-822f-2a40037f02bd",)"
    R"("symbol":"BTC/USD","side":"buy","type":"limit","quantity":"0.002","filled_quantity":"0","leaves_quantity":"0.002",)"
    R"("price":"98745","status":"new","time_in_force":"gtc","execution_instructions":["allow_taker"],)"
    R"("created_date":3318215482991,"updated_date":3318215482991}],)"
    R"("metadata":{"timestamp":3318215482991,"next_cursor":"GF0ZT0xNzY0OTMx..."}})";

// GET /api/1.0/orders/historical: a filled market order, whose price is the average execution price.
inline constexpr std::string_view HISTORICAL_MARKET_ORDER_JSON =
    R"({"data":[{"id":"3f1c9d84-2b77-4a10-9c53-1e2f7a6b0d45","client_order_id":"b8e0c1a2-64d3-4f8e-9a71-5c2d3e4f6a70",)"
    R"("symbol":"BTC/USD","side":"buy","type":"market","quantity":"0.002","filled_quantity":"0.002","leaves_quantity":"0",)"
    R"("amount":"200","filled_amount":"197.49","price":"98745","average_fill_price":"98745","status":"filled",)"
    R"("time_in_force":"ioc","execution_instructions":["allow_taker"],)"
    R"("created_date":3318215482991,"updated_date":3318215482991}],)"
    R"("metadata":{"timestamp":3318215482991,"next_cursor":"GF0ZT0xNzY0OTMx..."}})";

// GET /api/1.0/orders/{id}: the five documented examples.
inline constexpr std::string_view ORDER_LIMIT_JSON =
    R"({"data":{"id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b","client_order_id":"984a4d8a-2a9b-4950-822f-2a40037f02bd",)"
    R"("symbol":"BTC/USD","side":"buy","type":"limit","quantity":"0.002","filled_quantity":"0","leaves_quantity":"0.002",)"
    R"("price":"98745","average_fill_price":"89794.51","status":"new","time_in_force":"gtc",)"
    R"("execution_instructions":["allow_taker"],"created_date":3318215482991,"updated_date":3318215482991}})";
inline constexpr std::string_view ORDER_TPSL_JSON =
    R"({"data":{"id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b","client_order_id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b",)"
    R"("symbol":"BTC/USD","side":"sell","type":"tpsl","quantity":"0.002","filled_quantity":"0","leaves_quantity":"0.002",)"
    R"("status":"new","time_in_force":"gtc","execution_instructions":[],)"
    R"("take_profit":{"trigger_price":"0.003","type":"limit","trigger_direction":"ge","limit_price":"0.004",)"
    R"("time_in_force":"gtc","execution_instructions":["allow_taker"]},)"
    R"("stop_loss":{"trigger_price":"0.001","type":"market","trigger_direction":"le","time_in_force":"ioc",)"
    R"("execution_instructions":["allow_taker"]},"created_date":1770197897742,"updated_date":1770197897742}})";
inline constexpr std::string_view ORDER_CONDITIONAL_JSON =
    R"({"data":{"id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b","client_order_id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b",)"
    R"("symbol":"BTC/USD","side":"buy","type":"conditional","quantity":"0.003","filled_quantity":"0",)"
    R"("leaves_quantity":"0.003","amount":"1","status":"new","time_in_force":"gtc","execution_instructions":[],)"
    R"("conditional":{"trigger_price":"0.002","type":"limit","trigger_direction":"le","limit_price":"0.003",)"
    R"("time_in_force":"gtc","execution_instructions":["allow_taker"]},)"
    R"("created_date":3318215482991,"updated_date":3318215482991}})";
inline constexpr std::string_view ORDER_TRIGGERED_BY_JSON =
    R"({"data":{"id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b","client_order_id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b",)"
    R"("symbol":"BTC/USD","side":"buy","type":"limit","quantity":"0.005","filled_quantity":"0","leaves_quantity":"0.005",)"
    R"("price":"60000","status":"cancelled","time_in_force":"gtc","execution_instructions":["post_only"],)"
    R"("triggered_by":{"reason":"conditional","conditional":{"trigger_price":"1000","type":"limit",)"
    R"("trigger_direction":"le","limit_price":"1001","time_in_force":"gtc","execution_instructions":["allow_taker"]}},)"
    R"("created_date":3318215482991,"updated_date":3318215482991}})";
inline constexpr std::string_view ORDER_ON_FILL_JSON =
    R"({"data":{"id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b","client_order_id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b",)"
    R"("symbol":"BTC/USD","side":"buy","type":"limit","quantity":"0.1","filled_quantity":"0.1","leaves_quantity":"0",)"
    R"("price":"60000","status":"filled","time_in_force":"gtc","execution_instructions":["post_only"],)"
    R"("on_fill":{"id":"794b48be-9f32-46b4-a9cc-38ca8ea227ac",)"
    R"("take_profit":{"trigger_price":"100000","type":"market","trigger_direction":"ge","time_in_force":"ioc",)"
    R"("execution_instructions":["allow_taker"]},)"
    R"("stop_loss":{"trigger_price":"1000","type":"market","trigger_direction":"le","time_in_force":"ioc",)"
    R"("execution_instructions":["allow_taker"]}},"created_date":3318215482991,"updated_date":3318215482991}})";

// SYNTHETIC: the reference prints no twap order. This is the shape the venue's client declares for one (its Order type, with
// the quantities it marks optional left out and its twap object), made here to hold that an order of type "twap" parses.
inline constexpr std::string_view ORDER_TWAP_SYNTHETIC_JSON =
    R"({"data":{"id":"5b1d2c3e-0000-4000-8000-000000000001","client_order_id":"5b1d2c3e-0000-4000-8000-000000000002",)"
    R"("symbol":"BTC/USD","side":"buy","type":"twap","filled_quantity":"0.01","amount":"1000","status":"partially_filled",)"
    R"("time_in_force":"gtc","execution_instructions":[],)"
    R"("twap":{"type":"market","period":3600,"frequency":60,"total_slices":60,"completed_slices":6,)"
    R"("start_date":3318215482991,"end_date":3318219082991},"created_date":3318215482991,"updated_date":3318215782991}})";

// SYNTHETIC: the reference names reject_reason, previous_order_id, total_fee and fee_currency and prints none of them. The
// documented limit order with those four fields added, a rejected status and a fill-or-kill time in force.
inline constexpr std::string_view ORDER_REJECTED_SYNTHETIC_JSON =
    R"({"data":{"id":"7a52e92e-8639-4fe1-abaa-68d3a2d5234b","previous_order_id":"11111111-2222-4333-8444-555555555555",)"
    R"("client_order_id":"984a4d8a-2a9b-4950-822f-2a40037f02bd","symbol":"BTC/USD","side":"sell","type":"limit",)"
    R"("quantity":"0.002","filled_quantity":"0","leaves_quantity":"0.002","price":"98745","status":"rejected",)"
    R"("reject_reason":"insufficient_balance","time_in_force":"fok","execution_instructions":["allow_taker"],)"
    R"("total_fee":"0.18","fee_currency":"USD","created_date":3318215482991,"updated_date":3318215482991}})";

// GET /api/1.0/orders/fills/{id}: no metadata.
inline constexpr std::string_view ORDER_FILLS_JSON =
    R"({"data":[{"tdt":3318215482991,"aid":"BTC","anm":"Bitcoin","p":"91686.16","pc":"USD","pn":"MONE",)"
    R"("q":"24.90000000","qc":"BTC","qn":"UNIT","ve":"REVX","pdt":3318215482991,"vp":"REVX",)"
    R"("tid":"ad3e8787ab623ba5a1dfea53819be6f9"}]})";

} // namespace revolutx_fixtures
