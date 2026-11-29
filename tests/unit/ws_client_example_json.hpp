// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Kraken WebSocket v2 frames, used as test fixtures in test_ws_responses.cpp.
//
// A frame of a public channel (ticker, book, trade, ohlc, instrument, status, heartbeat) is a real frame from
// wss://ws.kraken.com/v2, captured on the date beside it. A frame of a private channel (executions, balances, level3) is an
// example from its page under docs.kraken.com/exchange/api-reference/spot-websocket-v2/ (read 2026-11-29): a private channel
// cannot be read here. The method responses at the end (pong, add_order, ...) are the pages' examples too.

#pragma once

#include <string_view>

namespace exchange::kraken::ws::test {

// ─────────────────────────────────────────────────────────────────────────────
// Admin — Status / Heartbeat
// ─────────────────────────────────────────────────────────────────────────────

// Real frame received on every new connection, 2026-03-15.
inline constexpr std::string_view kStatusUpdateJson = R"({"channel":"status","data":[{"api_version":"v2","connection_id":8869243459854524911,"system":"online","version":"2.0.10"}],"type":"update"})";

// Real frame, 2026-11-29: the two lists are empty when nothing is scheduled or happening.
inline constexpr std::string_view kStatusUpdateLiveJson = R"({"channel":"status","type":"update","data":[{"version":"2.0.10","system":"online","api_version":"v2","connection_id":164539514248269777,"upcoming_maintenance":[],"emergency":[]}]})";

// The status page's example with a maintenance window and an incident. Its connection_id does not fit an int64_t.
inline constexpr std::string_view kStatusMaintenanceDocJson = R"({"channel":"status","data":[{"api_version":"v2","connection_id":13834774380200032777,"system":"online","version":"2.0.0","upcoming_maintenance":[{"event_id":21,"title":"Scheduled Maintenance","expected_start_utc":"2025-08-12T02:00:00Z","expected_end_utc":"2025-08-12T03:00:00Z","time_to_start_s":1800,"phase":"approaching_30m","affected_services":["futures_ws","futures_trading"],"order_submission":"discouraged","recommended_action":"reduce_activity","cancel_before_utc":"2025-08-12T01:55:00Z","source_url":"https://stspg.io/mt18zxvtzz00"}],"emergency":[{"event_id":4821,"title":"Spot Connectivity Incident","incident_status":"identified","impact":"major","affected_services":["futures_ws"],"started_at_utc":"2025-08-12T00:14:30Z","next_steps":[{"applies_to":["futures_ws"],"type":"expected_restart","expected_at_utc":"2025-08-12T00:45:00Z"}],"source_url":"https://status.kraken.com/incidents/4821"}]}],"type":"update"})";

// Real frame sent by the server every second.
inline constexpr std::string_view kHeartbeatJson = R"({"channel":"heartbeat"})";

// ─────────────────────────────────────────────────────────────────────────────
// Subscribe response
// ─────────────────────────────────────────────────────────────────────────────

// Real subscribe-ack for the ticker channel (no req_id — not included in
// the outbound subscribe request, so the server does not echo one back).
inline constexpr std::string_view kSubscribeResponseJson = R"({"method":"subscribe","result":{"channel":"ticker","event_trigger":"trades","snapshot":true,"symbol":"BTC/USD"},"success":true,"time_in":"2026-03-15T11:25:20.538603Z","time_out":"2026-03-15T11:25:20.538627Z"})";

// ─────────────────────────────────────────────────────────────────────────────
// Ticker (Level 1)
// ─────────────────────────────────────────────────────────────────────────────

// Real snapshot frame, 2026-03-15 — sent immediately after a successful subscribe.
inline constexpr std::string_view kTickerSnapshotJson = R"({"channel":"ticker","data":[{"ask":71770.4,"ask_qty":1.72978253,"bid":71770.3,"bid_qty":0.03155564,"change":1087.6,"change_pct":1.54,"high":72000.0,"last":71770.4,"low":70510.9,"symbol":"BTC/USD","timestamp":"2026-03-15T11:25:19.200068Z","volume":636.8977771,"vwap":71318.4}],"type":"snapshot"})";

// Real snapshot frame, 2026-11-29, with the time of its data. Its "trades" is not on the ticker page, and is not read.
inline constexpr std::string_view kTickerSnapshotLiveJson = R"({"channel":"ticker","type":"snapshot","data":[{"symbol":"BTC/USD","bid":59913.2,"bid_qty":0.00033416,"ask":59913.3,"ask_qty":0.29551752,"last":59913.2,"volume":2521.78023404,"vwap":59241.8,"low":58200.0,"high":60133.2,"change":552.8,"change_pct":0.93,"trades":120911,"timestamp":"2026-11-29T16:27:01.742525Z"}]})";

// ─────────────────────────────────────────────────────────────────────────────
// Book (Level 2)
// ─────────────────────────────────────────────────────────────────────────────

// Real depth-10 snapshot for BTC/USD.
inline constexpr std::string_view kBookSnapshotJson = R"({"channel":"book","data":[{"asks":[{"price":71770.4,"qty":1.80783344},{"price":71770.6,"qty":5.1e-05},{"price":71770.8,"qty":0.69666257},{"price":71771.7,"qty":0.69665386},{"price":71772.0,"qty":0.01617936},{"price":71774.2,"qty":5.1e-05},{"price":71774.6,"qty":0.69662614},{"price":71774.7,"qty":0.06},{"price":71777.5,"qty":0.009},{"price":71777.6,"qty":0.0776}],"bids":[{"price":71770.3,"qty":0.03228444},{"price":71769.0,"qty":0.002348},{"price":71767.1,"qty":5.1e-05},{"price":71763.5,"qty":5.1e-05},{"price":71760.5,"qty":0.11146517},{"price":71760.4,"qty":0.15525921},{"price":71760.0,"qty":5.1e-05},{"price":71758.6,"qty":0.02},{"price":71758.1,"qty":1.210778},{"price":71756.4,"qty":5.1e-05}],"checksum":2552662837,"symbol":"BTC/USD","timestamp":"2026-03-15T11:25:44.470825Z"}],"type":"snapshot"})";

// Real update frame, 2026-11-29.
inline constexpr std::string_view kBookUpdateLiveJson = R"({"channel":"book","type":"update","data":[{"symbol":"BTC/USD","bids":[],"asks":[{"price":59913.3,"qty":0.0020935}],"checksum":1825896462,"timestamp":"2026-11-29T16:27:01.843948Z"}]})";

// ─────────────────────────────────────────────────────────────────────────────
// Level3 (individual orders) — the page's examples
// ─────────────────────────────────────────────────────────────────────────────

inline constexpr std::string_view kLevel3SnapshotDocJson = R"({"channel":"level3","type":"snapshot","data":[{"symbol":"MATIC/USD","checksum":281817320,"bids":[{"order_id":"O6ZQNQ-BXL4E-5WGINO","limit_price":0.5629,"order_qty":111.56125344,"timestamp":"2023-10-06T17:35:00.279389650Z"},{"order_id":"OEP26Y-YAFEF-OFR62B","limit_price":0.5625,"order_qty":6390.19338,"timestamp":"2023-10-06T18:19:55.056070105Z"},{"order_id":"OKNAY7-67JRK-AIZ4JO","limit_price":0.5625,"order_qty":14084.5,"timestamp":"2023-10-06T18:20:55.357467423Z"}],"asks":[{"order_id":"OLLSXO-HDMT3-BUOKEI","limit_price":0.563,"order_qty":4422.9978357,"timestamp":"2023-10-06T18:18:20.734897896Z"},{"order_id":"O5SR5W-L7OLY-BLDEJV","limit_price":0.563,"order_qty":420.0,"timestamp":"2023-10-06T18:18:20.738706230Z"},{"order_id":"OXV6QS-2GG4Q-F4EECM","limit_price":0.563,"order_qty":490.0,"timestamp":"2023-10-06T18:18:21.064657206Z"}]}]})";

inline constexpr std::string_view kLevel3UpdateDocJson = R"({"channel":"level3","type":"update","data":[{"checksum":2841398499,"symbol":"MATIC/USD","bids":[],"asks":[{"event":"delete","order_id":"OOIATY-6EIWY-ACVIUN","limit_price":0.5636,"order_qty":302.89736033,"timestamp":"2023-10-06T18:21:00.097010033Z"},{"event":"add","order_id":"O2BN53-5RSB2-V3J57T","limit_price":0.564,"order_qty":3500.77668626,"timestamp":"2023-10-06T18:20:27.383408052Z"},{"event":"add","order_id":"OWG5ZU-LHUHH-BICPEX","limit_price":0.564,"order_qty":22149.62881248,"timestamp":"2023-10-06T18:20:50.842854530Z"},{"event":"add","order_id":"ONVDB3-2DRUF-Y6MF7D","limit_price":0.564,"order_qty":42196.34088652,"timestamp":"2023-10-06T18:20:58.101850535Z"}]}]})";

// ─────────────────────────────────────────────────────────────────────────────
// Trade
// ─────────────────────────────────────────────────────────────────────────────

// Real trade update — note trade_id is an integer as returned by the API.
inline constexpr std::string_view kTradeUpdateJson = R"({"channel":"trade","data":[{"ord_type":"limit","price":71749.0,"qty":0.00220616,"side":"sell","symbol":"BTC/USD","timestamp":"2026-03-15T11:26:23.023215Z","trade_id":97184416}],"type":"update"})";

// ─────────────────────────────────────────────────────────────────────────────
// OHLC / Candles
// ─────────────────────────────────────────────────────────────────────────────

// Real 1-minute candle update.  interval_begin is an ISO 8601 timestamp
// (not an integer); interval carries the candle width in minutes.
inline constexpr std::string_view kOhlcUpdateJson = R"({"channel":"ohlc","data":[{"close":71712.0,"high":71749.1,"interval":1,"interval_begin":"2026-03-15T11:26:00.000000000Z","low":71712.0,"open":71749.1,"symbol":"BTC/USD","timestamp":"2026-03-15T11:27:00.000000Z","trades":14,"volume":0.06060006,"vwap":71738.2}],"timestamp":"2026-03-15T11:26:42.303671050Z","type":"update"})";

// ─────────────────────────────────────────────────────────────────────────────
// Instrument
// ─────────────────────────────────────────────────────────────────────────────

// Real snapshot frame, 2026-11-29, cut to two of its 3787 assets (one of them a tokenised asset) and two of its 1793 pairs
// (one marginable). Its "underlying_symbol" and "max_collateral_usd_value" are not on the instrument page, which deprecates
// its "tick_size"; none of the three is read.
inline constexpr std::string_view kInstrumentSnapshotJson = R"({"channel":"instrument","type":"snapshot","data":{"assets":[{"id":"BTC","status":"enabled","precision":10,"precision_display":5,"borrowable":true,"collateral_value":0.99,"class":"currency","margin_rate":0.01},{"id":"TSLAx","underlying_symbol":"TSLA","precision":8,"precision_display":8,"collateral_value":0.8,"max_collateral_usd_value":250000,"class":"tokenized_asset","multiplier":1}],"pairs":[{"symbol":"BTC/USD","base":"BTC","quote":"USD","status":"online","qty_precision":8,"qty_increment":1e-08,"price_precision":1,"cost_precision":5,"marginable":true,"has_index":false,"ws_display_price_precision":1,"cost_min":0.5,"margin_initial":0.1,"position_limit_long":350,"position_limit_short":250,"tick_size":0.1,"price_increment":0.1,"qty_min":6e-05},{"symbol":"EUR/USD","base":"EUR","quote":"USD","status":"online","qty_precision":8,"qty_increment":1e-08,"price_precision":5,"cost_precision":5,"marginable":false,"has_index":false,"ws_display_price_precision":5,"cost_min":0.5,"tick_size":1e-05,"price_increment":1e-05,"qty_min":4.0}]}})";

// ─────────────────────────────────────────────────────────────────────────────
// Executions / Balances (private channels — the pages' examples)
// ─────────────────────────────────────────────────────────────────────────────

// The executions page's three updates of one order: pending_new, new, then a fill. The first has "limit_price_type", which
// the page does not list among the fields, and the deprecated "stop_price"; neither is read.
inline constexpr std::string_view kExecutionsPendingNewDocJson = R"({"channel":"executions","type":"update","data":[{"order_id":"OK4GJX-KSTLS-7DZZO5","order_userref":3,"symbol":"BTC/USD","order_qty":0.005,"cum_cost":0.0,"time_in_force":"GTC","exec_type":"pending_new","side":"sell","order_type":"limit","limit_price_type":"static","limit_price":26500.0,"stop_price":0.0,"order_status":"pending_new","fee_usd_equiv":0.0,"fee_ccy_pref":"fciq","timestamp":"2023-09-22T10:33:05.709950Z"}],"sequence":8})";

inline constexpr std::string_view kExecutionsNewDocJson = R"({"channel":"executions","type":"update","data":[{"timestamp":"2023-09-22T10:33:05.709982Z","order_status":"new","exec_type":"new","order_userref":3,"order_id":"OK4GJX-KSTLS-7DZZO5"}],"sequence":9})";

inline constexpr std::string_view kExecutionsTradeDocJson = R"({"channel":"executions","type":"update","data":[{"order_id":"OK4GJX-KSTLS-7DZZO5","order_userref":3,"exec_id":"TGBB7L-HT5LX-J3BZ4A","exec_type":"trade","trade_id":62887576,"symbol":"BTC/USD","side":"sell","last_qty":0.005,"last_price":26599.9,"liquidity_ind":"t","cost":132.9995,"order_type":"limit","timestamp":"2023-09-22T10:33:05.709993Z","order_status":"partially_filled","cum_qty":0.005,"cum_cost":132.9995,"avg_price":26599.9,"fee_usd_equiv":0.3458,"fees":[{"asset":"USD","qty":0.3458}]}],"sequence":10})";

// The balances page's snapshot, and its update for a deposit.
inline constexpr std::string_view kBalancesSnapshotDocJson = R"({"channel":"balances","data":[{"asset":"BTC","asset_class":"currency","balance":1.2,"wallets":[{"type":"spot","id":"main","balance":1.2}]},{"asset":"MATIC","asset_class":"currency","balance":500,"wallets":[{"type":"spot","id":"main","balance":300},{"type":"earn","id":"flex","balance":200}]},{"asset":"USD","asset_class":"currency","balance":80595.4943,"wallets":[{"type":"spot","id":"main","balance":80595.4943}]}],"type":"snapshot","sequence":1})";

inline constexpr std::string_view kBalancesUpdateDocJson = R"({"channel":"balances","type":"update","data":[{"ledger_id":"ADKKFF-WEA5A-CNUBHG","ref_id":"AGBWUJRU-LAREZ-W3UFAN","timestamp":"2023-09-22T10:23:42.925034Z","type":"deposit","asset":"BTC","asset_class":"currency","category":"deposit","wallet_type":"spot","wallet_id":"main","amount":0.01,"fee":0.0,"balance":0.02}],"sequence":2})";

// ─────────────────────────────────────────────────────────────────────────────
// Method responses — the response example of each method's page (read 2026-11-29)
// ─────────────────────────────────────────────────────────────────────────────

inline constexpr std::string_view kPongJson = R"({"method":"pong","req_id":101,"time_in":"2023-09-24T14:10:23.799685Z","time_out":"2023-09-24T14:10:23.799703Z"})";

inline constexpr std::string_view kAddOrderResponseJson = R"({"method":"add_order","req_id":123456789,"result":{"order_id":"AA5JGQ-SBMRC-SCJ7J7","order_userref":100054},"success":true,"time_in":"2023-09-21T14:15:07.197274Z","time_out":"2023-09-21T14:15:07.205301Z"})";

inline constexpr std::string_view kAddOrderErrorResponseJson = R"({"error":"EOrder:Insufficient funds","method":"add_order","req_id":123456789,"success":false,"time_in":"2023-09-21T14:15:07.197274Z","time_out":"2023-09-21T14:15:07.205301Z"})";

inline constexpr std::string_view kAmendOrderResponseJson = R"({"method":"amend_order","result":{"amend_id":"TTW6PD-RC36L-ZZSWNU","cl_ord_id":"2c6be801-1f53-4f79-a0bb-4ea1c95dfae9"},"success":true,"time_in":"2024-07-26T13:39:04.922699Z","time_out":"2024-07-26T13:39:04.924912Z"})";

// One order's answer; a request that names several orders is answered once per order (the page).
inline constexpr std::string_view kCancelOrderResponseJson = R"({"method":"cancel_order","req_id":123456789,"result":{"order_id":"OLUMT4-UTEGU-ZYM7E9"},"success":true,"time_in":"2023-09-21T14:36:57.428972Z","time_out":"2023-09-21T14:36:57.437952Z"})";

inline constexpr std::string_view kCancelAllResponseJson = R"({"method":"cancel_all","req_id":1234567890,"result":{"count":1},"success":true,"time_in":"2023-09-26T13:09:48.463201Z","time_out":"2023-09-26T13:09:48.471419Z"})";

// The method is cancel_all_orders_after, and the times are in camel case.
inline constexpr std::string_view kCancelAllOrdersAfterResponseJson = R"({"method":"cancel_all_orders_after","req_id":1234567890,"result":{"currentTime":"2023-09-21T15:49:29Z","triggerTime":"2023-09-21T15:51:09Z"},"success":true,"time_in":"2023-09-21T15:49:28.627900Z","time_out":"2023-09-21T15:49:28.649057Z"})";

// The result is the list of orders itself.
inline constexpr std::string_view kBatchAddResponseJson = R"({"method":"batch_add","req_id":1234567890,"result":[{"order_id":"ORDERX-IDXXX-XXXXX1","order_userref":1},{"order_id":"ORDERX-IDXXX-XXXXX2","order_userref":2}],"success":true,"time_in":"2022-06-13T08:09:10.123456Z","time_out":"2022-06-13T08:09:10.7890123"})";

inline constexpr std::string_view kBatchCancelResponseJson = R"({"method":"batch_cancel","req_id":1234567890,"result":{"count":3},"success":true,"time_in":"2022-06-13T08:09:10.123456Z","time_out":"2022-06-13T08:09:10.7890123"})";

inline constexpr std::string_view kEditOrderResponseJson = R"({"method":"edit_order","req_id":1234567890,"result":{"order_id":"ORDERX-IDXXX-XXXXX2","original_order_id":"ORDERX-IDXXX-XXXXX1"},"success":true,"time_in":"2022-07-15T12:56:09.876488Z","time_out":"2022-07-15T12:56:09.923422Z"})";

} // namespace exchange::kraken::ws::test
