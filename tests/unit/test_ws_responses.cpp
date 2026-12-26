// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Unit tests for WebSocket API JSON parsing.
// Every test parses a sample JSON constant from ws_client_example_json.hpp
// and verifies the resulting struct fields.  This ensures that from_json()
// implementations stay in sync with the actual wire format.

#include "exchange/kraken/ws_api.hpp"
#include "assert_has_value.hpp"
#include "ws_client_example_json.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

using json = nlohmann::json;
using namespace exchange::kraken::ws::test;

namespace {

// Members whose wire name Kraken deprecates or does not document: the types do not offer them.
template<typename T> concept HasTimestamp = requires(T v) { v.timestamp; };
template<typename T> concept HasClOrdId = requires(T v) { v.cl_ord_id; };
template<typename T> concept HasNewClOrdId = requires(T v) { v.new_cl_ord_id; };
template<typename T> concept HasTriggers = requires(T v) { v.triggers; };
template<typename T> concept HasOrderIds = requires(T v) { v.order_ids; };
template<typename T> concept HasOrdersCancelled = requires(T v) { v.orders_cancelled; };
template<typename T> concept HasSuccess = requires(T v) { v.success; };
template<typename T> concept HasError = requires(T v) { v.error; };
template<typename T> concept HasLeavesQty = requires(T v) { v.leaves_qty; };
template<typename T> concept HasHoldTrade = requires(T v) { v.hold_trade; };

} // namespace

static_assert(!HasTimestamp<exchange::kraken::ws::OHLCData>);       // deprecated: "use interval_begin"
static_assert(!HasLeavesQty<exchange::kraken::ws::ExecutionData>);  // not on the executions page
static_assert(!HasHoldTrade<exchange::kraken::ws::BalanceData>);    // not on the balances page
static_assert(!HasClOrdId<exchange::kraken::ws::EditOrderRequest>);            // edit_order has no cl_ord_id
static_assert(!HasNewClOrdId<exchange::kraken::ws::EditOrderRequest>);         // nor new_cl_ord_id
static_assert(!HasClOrdId<exchange::kraken::ws::EditOrderResponse>);
static_assert(!HasTriggers<exchange::kraken::ws::AmendOrderRequest>);          // amend_order: trigger_price, trigger_price_type
static_assert(!HasOrderIds<exchange::kraken::ws::BatchCancelRequest>);         // batch_cancel: orders
static_assert(!HasOrdersCancelled<exchange::kraken::ws::BatchCancelResponse>); // its answer: count
static_assert(!HasOrdersCancelled<exchange::kraken::ws::CancelOrderResponse>); // one result per answer
static_assert(!HasSuccess<exchange::kraken::ws::BatchAddResult>);   // not fields of a batch order's result
static_assert(!HasError<exchange::kraken::ws::BatchAddResult>);

// ─────────────────────────────────────────────────────────────────────────────
// identify_message — one test per MessageKind covered by the sample constants
// ─────────────────────────────────────────────────────────────────────────────

TEST(IdentifyMessage, Level3) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kLevel3UpdateDocJson)),
              exchange::kraken::ws::MessageKind::Level3);
}

TEST(IdentifyMessage, Ticker) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kTickerSnapshotJson)),
              exchange::kraken::ws::MessageKind::Ticker);
}

TEST(IdentifyMessage, Book) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kBookSnapshotJson)),
              exchange::kraken::ws::MessageKind::Book);
}

TEST(IdentifyMessage, Trade) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kTradeUpdateJson)),
              exchange::kraken::ws::MessageKind::Trade);
}

TEST(IdentifyMessage, OHLC) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kOhlcUpdateJson)),
              exchange::kraken::ws::MessageKind::OHLC);
}

TEST(IdentifyMessage, Instrument) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kInstrumentSnapshotJson)),
              exchange::kraken::ws::MessageKind::Instrument);
}

TEST(IdentifyMessage, Status) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kStatusUpdateJson)),
              exchange::kraken::ws::MessageKind::Status);
}

TEST(IdentifyMessage, Heartbeat) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kHeartbeatJson)),
              exchange::kraken::ws::MessageKind::Heartbeat);
}

TEST(IdentifyMessage, Executions) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kExecutionsTradeDocJson)),
              exchange::kraken::ws::MessageKind::Executions);
}

TEST(IdentifyMessage, Balances) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kBalancesSnapshotDocJson)),
              exchange::kraken::ws::MessageKind::Balances);
}

TEST(IdentifyMessage, Pong) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kPongJson)),
              exchange::kraken::ws::MessageKind::Pong);
}

TEST(IdentifyMessage, SubscribeResponse) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kSubscribeResponseJson)),
              exchange::kraken::ws::MessageKind::SubscribeResponse);
}

TEST(IdentifyMessage, AddOrderResponse) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kAddOrderResponseJson)),
              exchange::kraken::ws::MessageKind::AddOrderResponse);
}

TEST(IdentifyMessage, AmendOrderResponse) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kAmendOrderResponseJson)),
              exchange::kraken::ws::MessageKind::AmendOrderResponse);
}

TEST(IdentifyMessage, CancelOrderResponse) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kCancelOrderResponseJson)),
              exchange::kraken::ws::MessageKind::CancelOrderResponse);
}

TEST(IdentifyMessage, CancelAllResponse) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kCancelAllResponseJson)),
              exchange::kraken::ws::MessageKind::CancelAllResponse);
}

TEST(IdentifyMessage, CancelAllOrdersAfterResponse) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kCancelAllOrdersAfterResponseJson)),
              exchange::kraken::ws::MessageKind::CancelAllOrdersAfterResponse);
}

TEST(IdentifyMessage, BatchAddResponse) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kBatchAddResponseJson)),
              exchange::kraken::ws::MessageKind::BatchAddResponse);
}

TEST(IdentifyMessage, BatchCancelResponse) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kBatchCancelResponseJson)),
              exchange::kraken::ws::MessageKind::BatchCancelResponse);
}

TEST(IdentifyMessage, EditOrderResponse) {
    EXPECT_EQ(exchange::kraken::ws::identify_message(json::parse(kEditOrderResponseJson)),
              exchange::kraken::ws::MessageKind::EditOrderResponse);
}

// ─────────────────────────────────────────────────────────────────────────────
// StatusMessage
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseStatusMessage, FieldsFromSampleJson) {
    auto m = exchange::kraken::ws::StatusMessage::from_json(json::parse(kStatusUpdateJson));
    EXPECT_EQ(m.channel, "status");
    EXPECT_EQ(m.type, "update");
    EXPECT_EQ(m.system, "online");
    EXPECT_EQ(m.version, "2.0.10");
    EXPECT_EQ(m.api_version, "v2");
    EXPECT_EQ(m.connection_id, 8869243459854524911ULL);
    EXPECT_TRUE(m.upcoming_maintenance.empty());
    EXPECT_TRUE(m.emergency.empty());
}

TEST(ParseStatusMessage, LiveFrameWithEmptyLists) {
    const auto m = exchange::kraken::ws::StatusMessage::from_json(json::parse(kStatusUpdateLiveJson));
    EXPECT_EQ(m.connection_id, 164539514248269777ULL);
    EXPECT_TRUE(m.upcoming_maintenance.empty());
    EXPECT_TRUE(m.emergency.empty());
}

TEST(ParseStatusMessage, DocMaintenanceAndIncident) {
    const auto m = exchange::kraken::ws::StatusMessage::from_json(json::parse(kStatusMaintenanceDocJson));
    EXPECT_EQ(m.version, "2.0.0");
    EXPECT_EQ(m.connection_id, 13834774380200032777ULL);

    ASSERT_EQ(m.upcoming_maintenance.size(), 1u);
    const auto& w = m.upcoming_maintenance[0];
    EXPECT_EQ(w.event_id, 21);
    EXPECT_EQ(w.title, "Scheduled Maintenance");
    EXPECT_EQ(w.expected_start_utc, "2025-08-12T02:00:00Z");
    EXPECT_EQ(w.expected_end_utc, "2025-08-12T03:00:00Z");
    EXPECT_EQ(w.time_to_start_s, 1800);
    EXPECT_EQ(w.phase, "approaching_30m");
    EXPECT_EQ(w.affected_services, (std::vector<std::string>{"futures_ws", "futures_trading"}));
    EXPECT_EQ(w.order_submission, "discouraged");
    EXPECT_EQ(w.recommended_action, "reduce_activity");
    EXPECT_EQ(w.cancel_before_utc, "2025-08-12T01:55:00Z");
    EXPECT_EQ(w.source_url, "https://stspg.io/mt18zxvtzz00");

    ASSERT_EQ(m.emergency.size(), 1u);
    const auto& i = m.emergency[0];
    EXPECT_EQ(i.event_id, 4821);
    EXPECT_EQ(i.title, "Spot Connectivity Incident");
    EXPECT_EQ(i.incident_status, "identified");
    EXPECT_EQ(i.impact, "major");
    EXPECT_EQ(i.affected_services, std::vector<std::string>{"futures_ws"});
    EXPECT_EQ(i.started_at_utc, "2025-08-12T00:14:30Z");
    ASSERT_EQ(i.next_steps.size(), 1u);
    EXPECT_EQ(i.next_steps[0].applies_to, std::vector<std::string>{"futures_ws"});
    EXPECT_EQ(i.next_steps[0].type, "expected_restart");
    EXPECT_EQ(i.next_steps[0].expected_at_utc, "2025-08-12T00:45:00Z");
    EXPECT_EQ(i.source_url, "https://status.kraken.com/incidents/4821");
}

// The page documents expected_end_utc and cancel_before_utc as "string | null": null reads as unset.
TEST(ParseStatusMessage, NullTimesReadAsUnset) {
    json j = json::parse(kStatusMaintenanceDocJson);
    j["data"][0]["upcoming_maintenance"][0]["expected_end_utc"]  = nullptr;
    j["data"][0]["upcoming_maintenance"][0]["cancel_before_utc"] = nullptr;
    const auto m = exchange::kraken::ws::StatusMessage::from_json(j);
    ASSERT_EQ(m.upcoming_maintenance.size(), 1u);
    EXPECT_FALSE(m.upcoming_maintenance[0].expected_end_utc.has_value());
    EXPECT_FALSE(m.upcoming_maintenance[0].cancel_before_utc.has_value());
}

// ─────────────────────────────────────────────────────────────────────────────
// SubscribeResponse
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseSubscribeResponse, FieldsFromSampleJson) {
    auto r = exchange::kraken::ws::SubscribeResponse::from_json(json::parse(kSubscribeResponseJson));
    EXPECT_EQ(r.method, "subscribe");
    EXPECT_TRUE(r.success);
    // No req_id — the outbound subscribe request did not include one.
    EXPECT_FALSE(r.req_id.has_value());
    ASSERT_HAS_VALUE(r.channel);
    EXPECT_EQ(r.channel.value(), "ticker");
    ASSERT_HAS_VALUE(r.symbol);
    EXPECT_EQ(r.symbol.value(), "BTC/USD");
    ASSERT_HAS_VALUE(r.time_in);
    EXPECT_EQ(r.time_in.value(), "2026-03-15T11:25:20.538603Z");
}

// ─────────────────────────────────────────────────────────────────────────────
// TickerMessage
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseTickerMessage, FieldsFromSampleJson) {
    auto m = exchange::kraken::ws::TickerMessage::from_json(json::parse(kTickerSnapshotJson));
    EXPECT_EQ(m.channel, "ticker");
    EXPECT_EQ(m.type, "snapshot");
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_EQ(d.symbol, "BTC/USD");
    EXPECT_DOUBLE_EQ(d.bid, 71770.3);
    EXPECT_DOUBLE_EQ(d.bid_qty, 0.03155564);
    EXPECT_DOUBLE_EQ(d.ask, 71770.4);
    EXPECT_DOUBLE_EQ(d.ask_qty, 1.72978253);
    EXPECT_DOUBLE_EQ(d.last, 71770.4);
    EXPECT_DOUBLE_EQ(d.volume, 636.8977771);
    EXPECT_DOUBLE_EQ(d.vwap, 71318.4);
    EXPECT_DOUBLE_EQ(d.low, 70510.9);
    EXPECT_DOUBLE_EQ(d.high, 72000.0);
    EXPECT_DOUBLE_EQ(d.change, 1087.6);
    EXPECT_DOUBLE_EQ(d.change_pct, 1.54);
}

TEST(ParseTickerMessage, LiveTimestamp) {
    const auto m = exchange::kraken::ws::TickerMessage::from_json(json::parse(kTickerSnapshotLiveJson));
    ASSERT_EQ(m.data.size(), 1u);
    EXPECT_EQ(m.data[0].timestamp, "2026-11-29T16:27:01.742525Z");
    EXPECT_DOUBLE_EQ(m.data[0].last, 59913.2);
}

// ─────────────────────────────────────────────────────────────────────────────
// BookMessage
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseBookMessage, FieldsFromSampleJson) {
    auto m = exchange::kraken::ws::BookMessage::from_json(json::parse(kBookSnapshotJson));
    EXPECT_EQ(m.channel, "book");
    EXPECT_EQ(m.type, "snapshot");
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_EQ(d.symbol, "BTC/USD");
    ASSERT_EQ(d.asks.size(), 10u);
    EXPECT_DOUBLE_EQ(d.asks[0].price, 71770.4);
    EXPECT_DOUBLE_EQ(d.asks[0].qty, 1.80783344);
    ASSERT_EQ(d.bids.size(), 10u);
    EXPECT_DOUBLE_EQ(d.bids[0].price, 71770.3);
    EXPECT_DOUBLE_EQ(d.bids[0].qty, 0.03228444);
    ASSERT_HAS_VALUE(d.checksum);
    EXPECT_EQ(d.checksum.value(), 2552662837u);
}

TEST(ParseBookMessage, LiveUpdateWithTimestamp) {
    const auto m = exchange::kraken::ws::BookMessage::from_json(json::parse(kBookUpdateLiveJson));
    EXPECT_EQ(m.type, "update");
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_TRUE(d.bids.empty());
    ASSERT_EQ(d.asks.size(), 1u);
    EXPECT_DOUBLE_EQ(d.asks[0].price, 59913.3);
    EXPECT_DOUBLE_EQ(d.asks[0].qty, 0.0020935);
    EXPECT_EQ(d.checksum, 1825896462u);
    EXPECT_EQ(d.timestamp, "2026-11-29T16:27:01.843948Z");
}

// ─────────────────────────────────────────────────────────────────────────────
// Level3Message
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseLevel3Message, DocSnapshot) {
    const auto m = exchange::kraken::ws::Level3Message::from_json(json::parse(kLevel3SnapshotDocJson));
    EXPECT_EQ(m.channel, "level3");
    EXPECT_EQ(m.type, "snapshot");
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_EQ(d.symbol, "MATIC/USD");
    EXPECT_EQ(d.checksum, 281817320u);
    ASSERT_EQ(d.bids.size(), 3u);
    EXPECT_FALSE(d.bids[0].event.has_value());
    EXPECT_EQ(d.bids[0].order_id, "O6ZQNQ-BXL4E-5WGINO");
    EXPECT_DOUBLE_EQ(d.bids[0].limit_price, 0.5629);
    EXPECT_DOUBLE_EQ(d.bids[0].order_qty, 111.56125344);
    EXPECT_EQ(d.bids[0].timestamp, "2023-10-06T17:35:00.279389650Z");
    ASSERT_EQ(d.asks.size(), 3u);
    EXPECT_EQ(d.asks[0].order_id, "OLLSXO-HDMT3-BUOKEI");
    EXPECT_DOUBLE_EQ(d.asks[0].limit_price, 0.563);
}

TEST(ParseLevel3Message, DocUpdateCarriesEachOrdersEvent) {
    const auto m = exchange::kraken::ws::Level3Message::from_json(json::parse(kLevel3UpdateDocJson));
    EXPECT_EQ(m.type, "update");
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_EQ(d.checksum, 2841398499u);
    EXPECT_TRUE(d.bids.empty());
    ASSERT_EQ(d.asks.size(), 4u);
    EXPECT_EQ(d.asks[0].event, "delete");
    EXPECT_EQ(d.asks[0].order_id, "OOIATY-6EIWY-ACVIUN");
    EXPECT_DOUBLE_EQ(d.asks[0].order_qty, 302.89736033);
    EXPECT_EQ(d.asks[0].timestamp, "2023-10-06T18:21:00.097010033Z");
    EXPECT_EQ(d.asks[1].event, "add");
    EXPECT_EQ(d.asks[1].order_id, "O2BN53-5RSB2-V3J57T");
}

// ─────────────────────────────────────────────────────────────────────────────
// TradeMessage
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseTradeMessage, FieldsFromSampleJson) {
    auto m = exchange::kraken::ws::TradeMessage::from_json(json::parse(kTradeUpdateJson));
    EXPECT_EQ(m.channel, "trade");
    EXPECT_EQ(m.type, "update");
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_EQ(d.symbol, "BTC/USD");
    EXPECT_DOUBLE_EQ(d.price, 71749.0);
    EXPECT_DOUBLE_EQ(d.qty, 0.00220616);
    EXPECT_EQ(d.side, "sell");
    EXPECT_EQ(d.ord_type, "limit");
    EXPECT_EQ(d.trade_id, 97184416);
    EXPECT_EQ(d.timestamp, "2026-03-15T11:26:23.023215Z");
}

// ─────────────────────────────────────────────────────────────────────────────
// OHLCMessage
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseOHLCMessage, FieldsFromSampleJson) {
    auto m = exchange::kraken::ws::OHLCMessage::from_json(json::parse(kOhlcUpdateJson));
    EXPECT_EQ(m.channel, "ohlc");
    EXPECT_EQ(m.type, "update");
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_EQ(d.symbol, "BTC/USD");
    EXPECT_DOUBLE_EQ(d.open, 71749.1);
    EXPECT_DOUBLE_EQ(d.high, 71749.1);
    EXPECT_DOUBLE_EQ(d.low, 71712.0);
    EXPECT_DOUBLE_EQ(d.close, 71712.0);
    EXPECT_DOUBLE_EQ(d.vwap, 71738.2);
    EXPECT_DOUBLE_EQ(d.volume, 0.06060006);
    EXPECT_EQ(d.trades, 14);
    EXPECT_EQ(d.interval_begin, "2026-03-15T11:26:00.000000000Z");
    ASSERT_HAS_VALUE(d.interval);
    EXPECT_EQ(d.interval.value(), 1);
}

// ─────────────────────────────────────────────────────────────────────────────
// InstrumentMessage — data is {"assets":[…], "pairs":[…]}
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseInstrumentMessage, LiveSnapshot) {
    auto m = exchange::kraken::ws::InstrumentMessage::from_json(json::parse(kInstrumentSnapshotJson));
    EXPECT_EQ(m.channel, "instrument");
    EXPECT_EQ(m.type, "snapshot");

    ASSERT_EQ(m.assets.size(), 2u);
    const auto& btc = m.assets[0];
    EXPECT_EQ(btc.id, "BTC");
    EXPECT_EQ(btc.status, "enabled");
    EXPECT_EQ(btc.precision, 10);
    EXPECT_EQ(btc.precision_display, 5);
    EXPECT_EQ(btc.borrowable, true);
    EXPECT_EQ(btc.collateral_value, 0.99);
    EXPECT_EQ(btc.margin_rate, 0.01);
    EXPECT_EQ(btc.class_, "currency");
    EXPECT_FALSE(btc.multiplier.has_value());
    const auto& tsla = m.assets[1];
    EXPECT_EQ(tsla.id, "TSLAx");
    EXPECT_EQ(tsla.class_, "tokenized_asset");
    EXPECT_EQ(tsla.multiplier, 1.0);
    EXPECT_FALSE(tsla.borrowable.has_value());

    ASSERT_EQ(m.pairs.size(), 2u);
    const auto& p = m.pairs[0];
    EXPECT_EQ(p.symbol, "BTC/USD");
    EXPECT_EQ(p.base, "BTC");
    EXPECT_EQ(p.quote, "USD");
    EXPECT_EQ(p.status, "online");
    EXPECT_DOUBLE_EQ(p.qty_increment, 0.00000001);
    EXPECT_DOUBLE_EQ(p.qty_min, 0.00006);
    EXPECT_DOUBLE_EQ(p.price_increment, 0.1);
    EXPECT_DOUBLE_EQ(p.cost_min, 0.5);
    ASSERT_HAS_VALUE(p.margin_initial);
    EXPECT_DOUBLE_EQ(*p.margin_initial, 0.1);   // a float: read into an integer it was 0
    EXPECT_EQ(p.position_limit_long, 350);
    EXPECT_EQ(p.position_limit_short, 250);
    EXPECT_EQ(p.has_index, false);
    EXPECT_EQ(p.cost_precision, 5);
    EXPECT_EQ(p.qty_precision, 8);
    EXPECT_EQ(p.marginable, true);
    EXPECT_EQ(p.price_precision, 1);
    EXPECT_EQ(p.ws_display_price_precision, 1);

    const auto& eur = m.pairs[1];
    EXPECT_EQ(eur.symbol, "EUR/USD");
    EXPECT_EQ(eur.marginable, false);
    EXPECT_FALSE(eur.margin_initial.has_value());   // marginable pairs only
    EXPECT_FALSE(eur.position_limit_long.has_value());
    EXPECT_EQ(eur.price_precision, 5);
}

// ─────────────────────────────────────────────────────────────────────────────
// ExecutionsMessage
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseExecutionsMessage, DocPendingNew) {
    const auto m = exchange::kraken::ws::ExecutionsMessage::from_json(json::parse(kExecutionsPendingNewDocJson));
    EXPECT_EQ(m.channel, "executions");
    EXPECT_EQ(m.type, "update");
    EXPECT_EQ(m.sequence, 8);
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_EQ(d.order_id, "OK4GJX-KSTLS-7DZZO5");
    EXPECT_EQ(d.order_userref, 3);
    EXPECT_EQ(d.symbol, "BTC/USD");
    EXPECT_DOUBLE_EQ(d.order_qty, 0.005);
    EXPECT_EQ(d.cum_cost, 0.0);
    EXPECT_EQ(d.time_in_force, "GTC");
    EXPECT_EQ(d.exec_type, "pending_new");
    EXPECT_EQ(d.side, "sell");
    EXPECT_EQ(d.order_type, "limit");
    EXPECT_EQ(d.limit_price, 26500.0);
    EXPECT_EQ(d.order_status, "pending_new");
    EXPECT_EQ(d.fee_usd_equiv, 0.0);
    EXPECT_EQ(d.fee_ccy_pref, "fciq");
    EXPECT_EQ(d.timestamp, "2023-09-22T10:33:05.709950Z");
    EXPECT_FALSE(d.fees.has_value());
    EXPECT_FALSE(d.fee.has_value());
    EXPECT_FALSE(d.trade_id.has_value());
}

TEST(ParseExecutionsMessage, DocNew) {
    const auto m = exchange::kraken::ws::ExecutionsMessage::from_json(json::parse(kExecutionsNewDocJson));
    EXPECT_EQ(m.sequence, 9);
    ASSERT_EQ(m.data.size(), 1u);
    EXPECT_EQ(m.data[0].exec_type, "new");
    EXPECT_EQ(m.data[0].order_status, "new");
    EXPECT_EQ(m.data[0].order_userref, 3);
    EXPECT_FALSE(m.data[0].limit_price.has_value());
}

TEST(ParseExecutionsMessage, DocTrade) {
    const auto m = exchange::kraken::ws::ExecutionsMessage::from_json(json::parse(kExecutionsTradeDocJson));
    EXPECT_EQ(m.sequence, 10);
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_EQ(d.exec_id, "TGBB7L-HT5LX-J3BZ4A");
    EXPECT_EQ(d.exec_type, "trade");
    EXPECT_EQ(d.trade_id, 62887576);
    EXPECT_DOUBLE_EQ(d.last_qty, 0.005);
    EXPECT_DOUBLE_EQ(d.last_price, 26599.9);
    EXPECT_EQ(d.liquidity_ind, "t");
    EXPECT_DOUBLE_EQ(d.cost, 132.9995);
    EXPECT_EQ(d.order_status, "partially_filled");
    EXPECT_DOUBLE_EQ(d.cum_qty, 0.005);
    EXPECT_EQ(d.cum_cost, 132.9995);
    EXPECT_DOUBLE_EQ(d.avg_price, 26599.9);
    EXPECT_EQ(d.fee_usd_equiv, 0.3458);
    ASSERT_HAS_VALUE(d.fees);
    ASSERT_EQ(d.fees->size(), 1u);
    EXPECT_EQ((*d.fees)[0].asset, "USD");
    EXPECT_DOUBLE_EQ((*d.fees)[0].qty, 0.3458);
    EXPECT_EQ(d.fee, 0.3458);
    EXPECT_EQ(d.fee_currency, "USD");
}

// The fields of a report that no example of the page carries: each is read under its documented name.
TEST(ParseExecutionsMessage, EveryDocumentedField) {
    const auto m = exchange::kraken::ws::ExecutionsMessage::from_json(json::parse(R"({"channel":"executions",
        "type":"snapshot","sequence":1,"data":[{"order_id":"O1","exec_type":"restated","amended":true,
        "cash_order_qty":10.5,"contingent":{"order_type":"stop-loss-limit","trigger_price":-2.0,"trigger_price_type":"pct",
        "limit_price":-3.0,"limit_price_type":"pct"},"display_qty":0.5,"display_qty_remain":0.25,
        "effective_time":"2026-01-01T00:00:00Z","expire_time":"2026-01-02T00:00:00Z","ext_ord_id":"E-O","ext_exec_id":"E-X",
        "liquidated":false,"margin_borrow":true,"no_mpp":false,"ord_ref_id":"OREF","position_status":"opened","ratecount":7,
        "reduce_only":true,"sender_sub_id":"SUB","triggers":{"reference":"index","price":100.0,"price_type":"static",
        "actual_price":101.0,"peak_price":102.0,"last_price":103.0,"status":"triggered","timestamp":"2026-01-01T00:00:01Z"},
        "user":"AA96N74GCGEFN8KI","reason":"User requested","post_only":true,"margin":false}]})"));
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_EQ(d.amended, true);
    EXPECT_EQ(d.cash_order_qty, 10.5);
    ASSERT_HAS_VALUE(d.contingent);
    EXPECT_EQ(d.contingent->order_type, "stop-loss-limit");
    EXPECT_EQ(d.contingent->trigger_price, -2.0);
    EXPECT_EQ(d.contingent->trigger_price_type, "pct");
    EXPECT_EQ(d.contingent->limit_price, -3.0);
    EXPECT_EQ(d.contingent->limit_price_type, "pct");
    EXPECT_EQ(d.display_qty, 0.5);
    EXPECT_EQ(d.display_qty_remain, 0.25);
    EXPECT_EQ(d.effective_time, "2026-01-01T00:00:00Z");
    EXPECT_EQ(d.expire_time, "2026-01-02T00:00:00Z");
    EXPECT_EQ(d.ext_ord_id, "E-O");
    EXPECT_EQ(d.ext_exec_id, "E-X");
    EXPECT_EQ(d.liquidated, false);
    EXPECT_EQ(d.margin_borrow, true);
    EXPECT_EQ(d.no_mpp, false);
    EXPECT_EQ(d.ord_ref_id, "OREF");
    EXPECT_EQ(d.position_status, "opened");
    EXPECT_EQ(d.ratecount, 7);
    EXPECT_EQ(d.reduce_only, true);
    EXPECT_EQ(d.sender_sub_id, "SUB");
    ASSERT_HAS_VALUE(d.triggers);
    EXPECT_EQ(d.triggers->reference, "index");
    EXPECT_EQ(d.triggers->price, 100.0);
    EXPECT_EQ(d.triggers->price_type, "static");
    EXPECT_EQ(d.triggers->actual_price, 101.0);
    EXPECT_EQ(d.triggers->peak_price, 102.0);
    EXPECT_EQ(d.triggers->last_price, 103.0);
    EXPECT_EQ(d.triggers->status, "triggered");
    EXPECT_EQ(d.triggers->timestamp, "2026-01-01T00:00:01Z");
    EXPECT_EQ(d.user, "AA96N74GCGEFN8KI");
    EXPECT_EQ(d.reason, "User requested");
    EXPECT_EQ(d.post_only, true);
    EXPECT_EQ(d.margin, false);
}

TEST(ParseExecutionsMessage, MultiElementFeesArraySums) {
    // Kraken reports fees as an array; the total is the sum of the element qtys,
    // and fee_currency is the first element's asset.
    constexpr std::string_view jsonStr = R"({"channel":"executions","type":"update","data":[{
        "exec_id":"E1","exec_type":"trade","order_id":"O1","symbol":"BTC/USD",
        "side":"sell","order_type":"limit","last_qty":0.01,"last_price":50000.0,
        "liquidity_ind":"t","fees":[{"asset":"USD","qty":1.5},{"asset":"USD","qty":1.0}]
    }]})";
    auto m = exchange::kraken::ws::ExecutionsMessage::from_json(json::parse(jsonStr));
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    ASSERT_HAS_VALUE(d.fee);
    EXPECT_DOUBLE_EQ(d.fee.value(), 2.5);
    ASSERT_HAS_VALUE(d.fee_currency);
    EXPECT_EQ(d.fee_currency.value(), "USD");
    ASSERT_HAS_VALUE(d.liquidity_ind);
    EXPECT_EQ(d.liquidity_ind.value(), "t");
}

// `fee` and `fee_currency` are not fields of the page: a report that carries them and no `fees` has no fee.
TEST(ParseExecutionsMessage, ASingularFeeIsNotRead) {
    constexpr std::string_view jsonStr = R"({"channel":"executions","type":"update","data":[{
        "exec_id":"E1","exec_type":"trade","order_id":"O1","symbol":"BTC/USD",
        "side":"buy","order_type":"limit","last_qty":0.01,"last_price":50000.0,
        "fee":2.5,"fee_currency":"USD"
    }]})";
    auto m = exchange::kraken::ws::ExecutionsMessage::from_json(json::parse(jsonStr));
    ASSERT_EQ(m.data.size(), 1u);
    EXPECT_FALSE(m.data[0].fee.has_value());
    EXPECT_FALSE(m.data[0].fee_currency.has_value());
    EXPECT_FALSE(m.data[0].fees.has_value());
}

// ─────────────────────────────────────────────────────────────────────────────
// BalancesMessage
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseBalancesMessage, DocSnapshot) {
    const auto m = exchange::kraken::ws::BalancesMessage::from_json(json::parse(kBalancesSnapshotDocJson));
    EXPECT_EQ(m.channel, "balances");
    EXPECT_EQ(m.type, "snapshot");
    EXPECT_EQ(m.sequence, 1);
    ASSERT_EQ(m.data.size(), 3u);
    const auto& matic = m.data[1];
    EXPECT_EQ(matic.asset, "MATIC");
    EXPECT_EQ(matic.asset_class, "currency");
    EXPECT_DOUBLE_EQ(matic.balance, 500.0);
    ASSERT_HAS_VALUE(matic.wallets);
    ASSERT_EQ(matic.wallets->size(), 2u);
    EXPECT_EQ((*matic.wallets)[0].type, "spot");
    EXPECT_EQ((*matic.wallets)[0].id, "main");
    EXPECT_DOUBLE_EQ((*matic.wallets)[0].balance, 300.0);
    EXPECT_EQ((*matic.wallets)[1].type, "earn");
    EXPECT_EQ((*matic.wallets)[1].id, "flex");
    EXPECT_DOUBLE_EQ((*matic.wallets)[1].balance, 200.0);
    EXPECT_FALSE(matic.ledger_id.has_value());
}

TEST(ParseBalancesMessage, DocDepositUpdate) {
    const auto m = exchange::kraken::ws::BalancesMessage::from_json(json::parse(kBalancesUpdateDocJson));
    EXPECT_EQ(m.type, "update");
    EXPECT_EQ(m.sequence, 2);
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_EQ(d.ledger_id, "ADKKFF-WEA5A-CNUBHG");
    EXPECT_EQ(d.ref_id, "AGBWUJRU-LAREZ-W3UFAN");
    EXPECT_EQ(d.timestamp, "2023-09-22T10:23:42.925034Z");
    EXPECT_EQ(d.type, "deposit");
    EXPECT_EQ(d.asset, "BTC");
    EXPECT_EQ(d.asset_class, "currency");
    EXPECT_EQ(d.category, "deposit");
    EXPECT_EQ(d.wallet_type, "spot");
    EXPECT_EQ(d.wallet_id, "main");
    EXPECT_EQ(d.amount, 0.01);
    EXPECT_EQ(d.fee, 0.0);
    EXPECT_DOUBLE_EQ(d.balance, 0.02);
    EXPECT_FALSE(d.wallets.has_value());
    EXPECT_FALSE(d.user.has_value());
}

// ─────────────────────────────────────────────────────────────────────────────
// PongMessage
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParsePongMessage, FieldsFromSampleJson) {
    auto m = exchange::kraken::ws::PongMessage::from_json(json::parse(kPongJson));
    EXPECT_EQ(m.method, "pong");
    ASSERT_HAS_VALUE(m.req_id);
    EXPECT_EQ(m.req_id.value(), 101);
}

// ─────────────────────────────────────────────────────────────────────────────
// AddOrderResponse
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseAddOrderResponse, FieldsFromSampleJson) {
    auto r = exchange::kraken::ws::AddOrderResponse::from_json(json::parse(kAddOrderResponseJson));
    EXPECT_EQ(r.method, "add_order");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.req_id, 123456789);
    EXPECT_EQ(r.order_id, "AA5JGQ-SBMRC-SCJ7J7");
    EXPECT_EQ(r.order_userref, 100054);
    EXPECT_FALSE(r.cl_ord_id.has_value());
    EXPECT_EQ(r.time_in, "2023-09-21T14:15:07.197274Z");
}

TEST(ParseAddOrderResponse, DocError) {
    const auto r = exchange::kraken::ws::AddOrderResponse::from_json(json::parse(kAddOrderErrorResponseJson));
    EXPECT_FALSE(r.success);
    EXPECT_EQ(r.error, "EOrder:Insufficient funds");
    EXPECT_FALSE(r.order_id.has_value());
}

// ─────────────────────────────────────────────────────────────────────────────
// AmendOrderResponse
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseAmendOrderResponse, FieldsFromSampleJson) {
    auto r = exchange::kraken::ws::AmendOrderResponse::from_json(json::parse(kAmendOrderResponseJson));
    EXPECT_EQ(r.method, "amend_order");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.amend_id, "TTW6PD-RC36L-ZZSWNU");
    EXPECT_EQ(r.cl_ord_id, "2c6be801-1f53-4f79-a0bb-4ea1c95dfae9");
    EXPECT_FALSE(r.order_id.has_value());
}

// ─────────────────────────────────────────────────────────────────────────────
// CancelOrderResponse
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseCancelOrderResponse, FieldsFromSampleJson) {
    auto r = exchange::kraken::ws::CancelOrderResponse::from_json(json::parse(kCancelOrderResponseJson));
    EXPECT_EQ(r.method, "cancel_order");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.req_id, 123456789);
    EXPECT_EQ(r.order_id, "OLUMT4-UTEGU-ZYM7E9");
    EXPECT_FALSE(r.cl_ord_id.has_value());
    EXPECT_FALSE(r.warnings.has_value());
}

// ─────────────────────────────────────────────────────────────────────────────
// CancelAllResponse
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseCancelAllResponse, FieldsFromSampleJson) {
    auto r = exchange::kraken::ws::CancelAllResponse::from_json(json::parse(kCancelAllResponseJson));
    EXPECT_EQ(r.method, "cancel_all");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.req_id, 1234567890);
    EXPECT_EQ(r.count, 1);
}

// ─────────────────────────────────────────────────────────────────────────────
// CancelAllOrdersAfterResponse
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseCancelAllOrdersAfterResponse, FieldsFromSampleJson) {
    auto r = exchange::kraken::ws::CancelAllOrdersAfterResponse::from_json(json::parse(kCancelAllOrdersAfterResponseJson));
    EXPECT_EQ(r.method, "cancel_all_orders_after");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.req_id, 1234567890);
    EXPECT_EQ(r.current_time, "2023-09-21T15:49:29Z");
    EXPECT_EQ(r.trigger_time, "2023-09-21T15:51:09Z");
}

// ─────────────────────────────────────────────────────────────────────────────
// BatchAddResponse
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseBatchAddResponse, FieldsFromSampleJson) {
    auto r = exchange::kraken::ws::BatchAddResponse::from_json(json::parse(kBatchAddResponseJson));
    EXPECT_EQ(r.method, "batch_add");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.req_id, 1234567890);
    ASSERT_HAS_VALUE(r.orders);
    ASSERT_EQ(r.orders->size(), 2u);
    EXPECT_EQ((*r.orders)[0].order_id, "ORDERX-IDXXX-XXXXX1");
    EXPECT_EQ((*r.orders)[0].order_userref, 1);
    EXPECT_FALSE((*r.orders)[0].cl_ord_id.has_value());
    EXPECT_EQ((*r.orders)[1].order_id, "ORDERX-IDXXX-XXXXX2");
    EXPECT_EQ((*r.orders)[1].order_userref, 2);
}

// ─────────────────────────────────────────────────────────────────────────────
// BatchCancelResponse
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseBatchCancelResponse, FieldsFromSampleJson) {
    auto r = exchange::kraken::ws::BatchCancelResponse::from_json(json::parse(kBatchCancelResponseJson));
    EXPECT_EQ(r.method, "batch_cancel");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.req_id, 1234567890);
    EXPECT_EQ(r.count, 3);
}

// ─────────────────────────────────────────────────────────────────────────────
// EditOrderResponse
// ─────────────────────────────────────────────────────────────────────────────

TEST(ParseEditOrderResponse, FieldsFromSampleJson) {
    auto r = exchange::kraken::ws::EditOrderResponse::from_json(json::parse(kEditOrderResponseJson));
    EXPECT_EQ(r.method, "edit_order");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.req_id, 1234567890);
    EXPECT_EQ(r.order_id, "ORDERX-IDXXX-XXXXX2");
    EXPECT_EQ(r.original_order_id, "ORDERX-IDXXX-XXXXX1");
}

// ─────────────────────────────────────────────────────────────────────────────
// BookTextMessage::from_frame: each level carries its two numbers as the venue printed them
// ─────────────────────────────────────────────────────────────────────────────

namespace {

using exchange::kraken::ws::BookTextEntry;
using exchange::kraken::ws::BookTextMessage;

// A level of the plain book is its two doubles, as it has always been; one with texts adds the two.
static_assert(sizeof(exchange::kraken::ws::BookEntry) == 16);
static_assert(sizeof(BookTextEntry) == 80);

BookTextMessage book_from_frame(const std::string_view raw) { return BookTextMessage::from_frame(json::parse(raw), raw); }

// The frames of tests/unit/data/kraken_book_large_qty.jsonl, one a line: the snapshot and the 1,887 updates that the public
// endpoint sent for SPELL/USD at depth 10 on 2026-12-26 from 11:17 to 11:21 UTC, as it sent them. The pair prints a
// quantity with 8 decimals and the book held levels above 2^25 units throughout.
const std::vector<std::string>& large_qty_frames() {
    static const std::vector<std::string> frames = [] {
        std::vector<std::string> lines;
        std::ifstream            in(std::string(CRYPTOCOGS_TEST_DATA_DIR) + "/kraken_book_large_qty.jsonl");
        for (std::string line; std::getline(in, line);)
            if (!line.empty()) lines.push_back(line);
        return lines;
    }();
    return frames;
}

// The token after each occurrence of key in raw, in the order of the text. Enough for the fixture, whose frames have no
// space and no string that holds a key.
std::vector<std::string_view> tokens_after(const std::string_view raw, const std::string_view key) {
    std::vector<std::string_view> tokens;
    for (std::size_t at = raw.find(key); at != std::string_view::npos; at = raw.find(key, at + 1)) {
        const std::size_t begin = at + key.size();
        tokens.push_back(raw.substr(begin, raw.find_first_of(",}", begin) - begin));
    }
    return tokens;
}

// What from_frame throws for raw read against the parse of parsed, or "" when it throws nothing.
std::string refusal_of(const std::string_view parsed, const std::string_view raw) {
    try {
        std::ignore = BookTextMessage::from_frame(json::parse(parsed), raw);
    } catch (const std::runtime_error& e) {
        return e.what();
    }
    return "";
}

constexpr std::string_view kOneLevelFrame =
    R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004876,"qty":36430436.79559571}],"asks":[],"checksum":1,"timestamp":"2026-12-26T11:17:44.435490Z"}]})";

} // namespace

// From 2^26 units a double is coarser than the 8 decimals the venue prints: two quantities it prints differently are one
// double, and the text tells them apart.
TEST(BookFromFrame, AQuantityOfSeventeenDigitsKeepsEveryDigitThatItsDoubleDoesNot) {
    const auto one = book_from_frame(
        R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004876,"qty":67108864.00000001}],"asks":[]}]})");
    const auto two = book_from_frame(
        R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004876,"qty":67108864.00000002}],"asks":[]}]})");
    ASSERT_EQ(one.data.size(), 1u);
    ASSERT_EQ(two.data.size(), 1u);
    ASSERT_EQ(one.data[0].bids.size(), 1u);
    ASSERT_EQ(two.data[0].bids.size(), 1u);

    EXPECT_EQ(one.data[0].bids[0].qty, two.data[0].bids[0].qty);
    EXPECT_EQ(one.data[0].bids[0].qty_text.text(), "67108864.00000001");
    EXPECT_EQ(two.data[0].bids[0].qty_text.text(), "67108864.00000002");
    EXPECT_EQ(one.data[0].bids[0].price_text.text(), "0.00004876");

    std::string digits;
    one.data[0].bids[0].qty_text.append_digits(digits);
    EXPECT_EQ(digits, "6710886400000001");
}

TEST(BookFromFrame, EveryLevelOfTheCapturedRunHasBothTextsAndEachParsesToItsDouble) {
    const auto& frames = large_qty_frames();
    ASSERT_EQ(frames.size(), 1888u);
    std::size_t levels = 0;
    double      largest = 0.0;
    for (const std::string& raw : frames) {
        const auto m = book_from_frame(raw);
        ASSERT_EQ(m.data.size(), 1u) << raw;
        // The fixture writes "bids" before "asks", so the tokens of the text are the bids' and then the asks'.
        ASSERT_LT(raw.find("\"bids\""), raw.find("\"asks\"")) << raw;
        const auto prices = tokens_after(raw, "\"price\":");
        const auto qtys   = tokens_after(raw, "\"qty\":");
        std::vector<BookTextEntry> in_order = m.data[0].bids;
        in_order.insert(in_order.end(), m.data[0].asks.begin(), m.data[0].asks.end());
        ASSERT_EQ(prices.size(), in_order.size()) << raw;
        ASSERT_EQ(qtys.size(), in_order.size()) << raw;
        for (std::size_t i = 0; i < in_order.size(); ++i) {
            const BookTextEntry& level = in_order[i];
            ASSERT_EQ(level.price_text.text(), prices[i]) << raw;
            ASSERT_EQ(level.qty_text.text(), qtys[i]) << raw;
            ASSERT_EQ(std::strtod(std::string(level.price_text.text()).c_str(), nullptr), level.price) << raw;
            ASSERT_EQ(std::strtod(std::string(level.qty_text.text()).c_str(), nullptr), level.qty) << raw;
            largest = std::max(largest, level.qty);
            ++levels;
        }
    }
    EXPECT_EQ(levels, 2708u);
    // The run holds what the texts are for: a level above 2^25 units.
    EXPECT_GT(largest, 33554432.0);
}

TEST(BookFromFrame, ANumberPrintedWithoutAPoint) {
    const auto m = book_from_frame(
        R"({"channel":"book","type":"update","data":[{"symbol":"BTC/USD","bids":[],"asks":[{"price":60000,"qty":5}]}]})");
    ASSERT_EQ(m.data.size(), 1u);
    ASSERT_EQ(m.data[0].asks.size(), 1u);
    EXPECT_EQ(m.data[0].asks[0].price_text.text(), "60000");
    EXPECT_EQ(m.data[0].asks[0].qty_text.text(), "5");
    EXPECT_DOUBLE_EQ(m.data[0].asks[0].price, 60000.0);
    EXPECT_DOUBLE_EQ(m.data[0].asks[0].qty, 5.0);
}

// A removal is a level with a zero quantity: its text is the venue's zero, and it has no digits.
TEST(BookFromFrame, ARemovalKeepsItsZero) {
    const auto m = book_from_frame(
        R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004993,"qty":0.00000000}],"asks":[]}]})");
    ASSERT_EQ(m.data.size(), 1u);
    ASSERT_EQ(m.data[0].bids.size(), 1u);
    EXPECT_EQ(m.data[0].bids[0].qty, 0.0);
    EXPECT_EQ(m.data[0].bids[0].qty_text.text(), "0.00000000");
    std::string digits;
    m.data[0].bids[0].qty_text.append_digits(digits);
    EXPECT_EQ(digits, "");
}

// The message with texts reads what the plain one reads, under the same names.
TEST(BookFromFrame, ReadsWhatThePlainMessageReads) {
    const auto plain = exchange::kraken::ws::BookMessage::from_json(json::parse(kBookSnapshotJson));
    const auto text  = book_from_frame(kBookSnapshotJson);
    EXPECT_EQ(text.channel, plain.channel);
    EXPECT_EQ(text.type, plain.type);
    ASSERT_EQ(text.data.size(), 1u);
    ASSERT_EQ(plain.data.size(), 1u);
    EXPECT_EQ(text.data[0].symbol, plain.data[0].symbol);
    EXPECT_EQ(text.data[0].checksum, plain.data[0].checksum);
    EXPECT_EQ(text.data[0].timestamp, plain.data[0].timestamp);
    ASSERT_EQ(text.data[0].bids.size(), plain.data[0].bids.size());
    ASSERT_EQ(text.data[0].asks.size(), plain.data[0].asks.size());
    for (std::size_t i = 0; i < plain.data[0].bids.size(); ++i) {
        EXPECT_EQ(text.data[0].bids[i].price, plain.data[0].bids[i].price);
        EXPECT_EQ(text.data[0].bids[i].qty, plain.data[0].bids[i].qty);
    }
    for (std::size_t i = 0; i < plain.data[0].asks.size(); ++i) {
        EXPECT_EQ(text.data[0].asks[i].price, plain.data[0].asks[i].price);
        EXPECT_EQ(text.data[0].asks[i].qty, plain.data[0].asks[i].qty);
    }
}

// The walk follows the text, not one layout of it: the venue may write the keys in another order, put space around a
// colon, send several books in a frame, and send a string that holds the characters of a key.
TEST(BookFromFrame, ALevelIsPlacedByWhereItStandsInTheText) {
    const auto m = book_from_frame(R"({"data" : [
        {"asks":[{"qty":1.50,"price":10.10},{"qty" : 2.50 , "price" :	10.20}],"checksum":7,
         "bids":[{"price":9.90,"qty":3.50,"note":"\"price\":77,\"qty\":88"}],"symbol":"A/USD"},
        {"symbol":"B \"price\":5 /USD","bids":[],"asks":[{"price":20.10,"qty":4.50}],"extra":[{"price":1,"qty":2}]}
      ], "type":"update", "channel":"book", "other":[[{"price":3,"qty":4}]]})");
    ASSERT_EQ(m.data.size(), 2u);
    ASSERT_EQ(m.data[0].asks.size(), 2u);
    ASSERT_EQ(m.data[0].bids.size(), 1u);
    ASSERT_EQ(m.data[1].asks.size(), 1u);
    EXPECT_EQ(m.data[0].asks[0].price_text.text(), "10.10");
    EXPECT_EQ(m.data[0].asks[0].qty_text.text(), "1.50");
    EXPECT_EQ(m.data[0].asks[1].price_text.text(), "10.20");
    EXPECT_EQ(m.data[0].asks[1].qty_text.text(), "2.50");
    EXPECT_EQ(m.data[0].bids[0].price_text.text(), "9.90");
    EXPECT_EQ(m.data[0].bids[0].qty_text.text(), "3.50");
    EXPECT_EQ(m.data[1].asks[0].price_text.text(), "20.10");
    EXPECT_EQ(m.data[1].asks[0].qty_text.text(), "4.50");
}

// The frames of the other tests were written out again by a JSON library, which prints 0.000051 as 5.1e-05: the text is
// what the frame says, and it parses to the double.
TEST(BookFromFrame, ANumberWithAnExponentIsKeptAsWritten) {
    const auto m = book_from_frame(kBookSnapshotJson);
    ASSERT_EQ(m.data.size(), 1u);
    ASSERT_EQ(m.data[0].asks.size(), 10u);
    EXPECT_EQ(m.data[0].asks[1].qty_text.text(), "5.1e-05");
    EXPECT_DOUBLE_EQ(m.data[0].asks[1].qty, 0.000051);
    EXPECT_EQ(m.data[0].bids[9].price_text.text(), "71756.4");
}

// A level without its "qty": the parse refuses it, as an exception.
TEST(BookFromFrame, ALevelWithoutAQuantityIsRefused) {
    const std::string_view raw =
        R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004876}],"asks":[]}]})";
    EXPECT_THROW(std::ignore = exchange::kraken::ws::BookMessage::from_json(json::parse(raw)), json::out_of_range);
    EXPECT_THROW(std::ignore = book_from_frame(raw), json::out_of_range);
}

// A text that has no "qty" where the parsed frame has one: the level would be left without a text, so the frame is
// refused, naming the symbol.
TEST(BookFromFrame, ATextThatLacksALevelsQuantityIsRefusedNamingTheSymbol) {
    const std::string what = refusal_of(
        kOneLevelFrame,
        R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004876}],"asks":[]}]})");
    EXPECT_NE(what.find("SPELL/USD"), std::string::npos) << what;
    EXPECT_NE(what.find("\"qty\""), std::string::npos) << what;
}

// A text whose number is not the one that was parsed: refused, naming the symbol and the number.
TEST(BookFromFrame, ATextThatDoesNotParseToTheDoubleIsRefusedNamingTheSymbolAndTheNumber) {
    const std::string what = refusal_of(
        kOneLevelFrame,
        R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004876,"qty":36430436.79559572}],"asks":[]}]})");
    EXPECT_NE(what.find("SPELL/USD"), std::string::npos) << what;
    EXPECT_NE(what.find("36430436.79559572"), std::string::npos) << what;
}

// A text with a level that the parsed frame has not: refused, naming the symbol.
TEST(BookFromFrame, ATextWithALevelTooManyIsRefusedNamingTheSymbol) {
    const std::string what = refusal_of(
        kOneLevelFrame,
        R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004876,"qty":36430436.79559571},{"price":0.00004875,"qty":1.00000000}],"asks":[]}]})");
    EXPECT_NE(what.find("SPELL/USD"), std::string::npos) << what;
    EXPECT_NE(what.find("0.00004875"), std::string::npos) << what;
}

// A value that is not a number where a level's quantity should be leaves no text, and is refused the same way.
TEST(BookFromFrame, ATextWhoseQuantityIsNotANumberIsRefused) {
    const std::string what = refusal_of(
        kOneLevelFrame,
        R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004876,"qty":"36430436.79559571"}],"asks":[]}]})");
    EXPECT_NE(what.find("SPELL/USD"), std::string::npos) << what;
}

// A number longer than a WireNumber holds is refused, naming the number.
TEST(BookFromFrame, ANumberOfThirtyTwoCharactersIsRefused) {
    const std::string_view raw =
        R"({"channel":"book","type":"update","data":[{"symbol":"SPELL/USD","bids":[{"price":0.00004876,"qty":12345678901234567890123.12345678}],"asks":[]}]})";
    try {
        std::ignore = book_from_frame(raw);
        FAIL() << "the frame was accepted";
    } catch (const std::length_error& e) {
        EXPECT_NE(std::string_view(e.what()).find("12345678901234567890123.12345678"), std::string_view::npos) << e.what();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// book_checksum: the venue's checksum of a book, from the texts of its levels
// ─────────────────────────────────────────────────────────────────────────────

namespace {

using exchange::kraken::ws::book_checksum;
using exchange::kraken::ws::WireNumber;

// A level with the texts given, and the doubles they parse to.
BookTextEntry level_of(const std::string& price, const std::string& qty) {
    BookTextEntry level;
    level.price      = std::strtod(price.c_str(), nullptr);
    level.qty        = std::strtod(qty.c_str(), nullptr);
    level.price_text = WireNumber(price);
    level.qty_text   = WireNumber(qty);
    return level;
}

// The CRC-32 of IEEE 802.3, a bit at a time: written apart from the library's table, to hold book_checksum to.
std::uint32_t crc32_of(const std::string_view text) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const char c : text) {
        crc ^= static_cast<unsigned char>(c);
        for (int bit = 0; bit < 8; ++bit) crc = (crc & 1U) != 0U ? (crc >> 1U) ^ 0xEDB88320U : crc >> 1U;
    }
    return crc ^ 0xFFFFFFFFU;
}

// The levels of one side of a book, by price.
template<typename Order>
using SideOf = std::map<double, BookTextEntry, Order>;

// Applies the levels of an update to a side: a zero quantity removes the level, any other sets it; then the side is cut
// to depth, its best levels kept.
template<typename Order>
void apply(SideOf<Order>& side, const std::vector<BookTextEntry>& levels, const std::size_t depth) {
    for (const BookTextEntry& level : levels) {
        if (level.qty == 0.0) {
            side.erase(level.price);
        } else {
            side.insert_or_assign(level.price, level);
        }
    }
    while (side.size() > depth) side.erase(std::prev(side.end()));
}

template<typename Order>
std::vector<BookTextEntry> best_first(const SideOf<Order>& side) {
    std::vector<BookTextEntry> levels;
    levels.reserve(side.size());
    for (const auto& [price, level] : side) levels.push_back(level);
    return levels;
}

} // namespace

// The check value of the CRC-32: the digits "123456789" give 0xCBF43926, and no digits give 0.
TEST(BookChecksum, IsTheCrc32OfTheDigits) {
    const std::vector<BookTextEntry> asks = {level_of("12345", "6789")};
    EXPECT_EQ(book_checksum(asks, {}), 0xCBF43926U);
    EXPECT_EQ(book_checksum({}, {}), 0U);
    EXPECT_EQ(crc32_of("123456789"), 0xCBF43926U);
}

// The asks come first, then the bids; a level is its price and then its quantity, each without its point and its leading
// zeros. The quantity here is above 2^26 units, where a double no longer holds the digits.
TEST(BookChecksum, IsOfTheAsksThenTheBidsPriceThenQuantity) {
    const std::vector<BookTextEntry> asks = {level_of("0.00005033", "8734184.22238638"), level_of("0.00005034", "822992.97226000")};
    const std::vector<BookTextEntry> bids = {level_of("0.00004994", "67108864.00000001"), level_of("0.00004993", "5")};
    EXPECT_EQ(book_checksum(asks, bids),
              crc32_of("5033" "873418422238638" "5034" "82299297226000" "4994" "6710886400000001" "4993" "5"));
    // The other quantity that parses to the same double has another checksum.
    const std::vector<BookTextEntry> other = {level_of("0.00004994", "67108864.00000002"), level_of("0.00004993", "5")};
    EXPECT_EQ(other[0].qty, bids[0].qty);
    EXPECT_NE(book_checksum(asks, other), book_checksum(asks, bids));
}

TEST(BookChecksum, UsesTheFirstTenLevelsOfEachSide) {
    std::vector<BookTextEntry> asks;
    std::vector<BookTextEntry> bids;
    for (int i = 0; i < 11; ++i) {
        asks.push_back(level_of(std::to_string(200 + i) + ".5", "1.25"));
        bids.push_back(level_of(std::to_string(100 - i) + ".5", "2.75"));
    }
    const auto eleven = book_checksum(asks, bids);
    ASSERT_HAS_VALUE(eleven);
    asks.pop_back();
    bids.pop_back();
    EXPECT_EQ(book_checksum(asks, bids), eleven);
    asks.pop_back();
    EXPECT_NE(book_checksum(asks, bids), eleven);
}

TEST(BookChecksum, IsNothingWhenALevelHasNoText) {
    const std::vector<BookTextEntry> with_text = {level_of("10.5", "1.25")};
    const std::vector<BookTextEntry> no_text(1);
    EXPECT_EQ(book_checksum(no_text, with_text), std::nullopt);
    EXPECT_EQ(book_checksum(with_text, no_text), std::nullopt);

    BookTextEntry no_qty_text = level_of("10.5", "1.25");
    no_qty_text.qty_text  = WireNumber();
    EXPECT_EQ(book_checksum(std::vector<BookTextEntry>{no_qty_text}, with_text), std::nullopt);

    // A level beyond the tenth is not read, so its missing text does not matter.
    std::vector<BookTextEntry> eleven(10, level_of("10.5", "1.25"));
    eleven.emplace_back();
    EXPECT_NE(book_checksum(eleven, {}), std::nullopt);
}

// The captured run, kept as a book the way a caller keeps one: every message's checksum, the snapshot's included, is the
// checksum of the book after the message, from the texts of its levels alone. No decimals of the pair are known here.
TEST(BookChecksum, ReproducesEveryChecksumOfTheCapturedRun) {
    constexpr std::size_t kDepth = 10;
    SideOf<std::less<>>    asks;   // best ask first: the lowest
    SideOf<std::greater<>> bids;   // best bid first: the highest
    std::size_t checked = 0;
    std::size_t with_a_large_level = 0;
    for (const std::string& raw : large_qty_frames()) {
        const auto m = book_from_frame(raw);
        ASSERT_EQ(m.data.size(), 1u) << raw;
        const auto& d = m.data[0];
        if (m.type == "snapshot") {
            asks.clear();
            bids.clear();
        }
        apply(asks, d.asks, kDepth);
        apply(bids, d.bids, kDepth);
        const auto a = best_first(asks);
        const auto b = best_first(bids);
        ASSERT_HAS_VALUE(d.checksum);
        ASSERT_EQ(book_checksum(a, b), d.checksum) << raw;
        ++checked;
        const auto large = [](const BookTextEntry& level) { return level.qty >= 33554432.0; };
        if (std::ranges::any_of(a, large) || std::ranges::any_of(b, large)) ++with_a_large_level;
    }
    EXPECT_EQ(checked, 1888u);
    // What the run is for: books with a level of 2^25 units or more among the ten.
    EXPECT_GT(with_a_large_level, 500u);
}

// ─────────────────────────────────────────────────────────────────────────────
// Level3TextMessage::from_frame: each order carries its limit price and its quantity as the venue printed them
// ─────────────────────────────────────────────────────────────────────────────

namespace {

using exchange::kraken::ws::Level3TextMessage;

// What Level3TextMessage::from_frame throws for raw read against the parse of parsed, or "" when it throws nothing.
std::string level3_refusal_of(const std::string_view parsed, const std::string_view raw) {
    try {
        std::ignore = Level3TextMessage::from_frame(json::parse(parsed), raw);
    } catch (const std::runtime_error& e) {
        return e.what();
    }
    return "";
}

constexpr std::string_view kOneOrderFrame =
    R"({"channel":"level3","type":"update","data":[{"checksum":1,"symbol":"MATIC/USD","bids":[],"asks":[{"event":"add","order_id":"O2BN53-5RSB2-V3J57T","limit_price":0.564,"order_qty":3500.77668626,"timestamp":"2023-10-06T18:20:27.383408052Z"}]}]})";

} // namespace

TEST(Level3FromFrame, TheTextsOfThePagesSnapshot) {
    const auto m = Level3TextMessage::from_frame(json::parse(kLevel3SnapshotDocJson), kLevel3SnapshotDocJson);
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    ASSERT_EQ(d.bids.size(), 3u);
    ASSERT_EQ(d.asks.size(), 3u);
    EXPECT_EQ(d.bids[0].limit_price_text.text(), "0.5629");
    EXPECT_EQ(d.bids[0].order_qty_text.text(), "111.56125344");
    EXPECT_EQ(d.bids[2].limit_price_text.text(), "0.5625");
    EXPECT_EQ(d.bids[2].order_qty_text.text(), "14084.5");
    EXPECT_EQ(d.asks[0].limit_price_text.text(), "0.563");
    EXPECT_EQ(d.asks[0].order_qty_text.text(), "4422.9978357");
    EXPECT_EQ(d.asks[1].order_qty_text.text(), "420.0");
    // What from_json reads is there as before.
    EXPECT_EQ(d.bids[0].order_id, "O6ZQNQ-BXL4E-5WGINO");
    EXPECT_DOUBLE_EQ(d.bids[0].limit_price, 0.5629);
    EXPECT_DOUBLE_EQ(d.bids[0].order_qty, 111.56125344);
}

TEST(Level3FromFrame, TheTextsOfThePagesUpdate) {
    const auto m = Level3TextMessage::from_frame(json::parse(kLevel3UpdateDocJson), kLevel3UpdateDocJson);
    ASSERT_EQ(m.data.size(), 1u);
    const auto& d = m.data[0];
    EXPECT_TRUE(d.bids.empty());
    ASSERT_EQ(d.asks.size(), 4u);
    EXPECT_EQ(d.asks[0].limit_price_text.text(), "0.5636");
    EXPECT_EQ(d.asks[0].order_qty_text.text(), "302.89736033");
    EXPECT_EQ(d.asks[3].limit_price_text.text(), "0.564");
    EXPECT_EQ(d.asks[3].order_qty_text.text(), "42196.34088652");
    EXPECT_EQ(d.asks[3].event, "add");
}

// A text that has no "order_qty" where the parsed frame has one is refused, naming the symbol.
TEST(Level3FromFrame, ATextThatLacksAnOrdersQuantityIsRefusedNamingTheSymbol) {
    const std::string what = level3_refusal_of(
        kOneOrderFrame,
        R"({"channel":"level3","type":"update","data":[{"checksum":1,"symbol":"MATIC/USD","bids":[],"asks":[{"event":"add","order_id":"O2BN53-5RSB2-V3J57T","limit_price":0.564,"timestamp":"2023-10-06T18:20:27.383408052Z"}]}]})");
    EXPECT_NE(what.find("MATIC/USD"), std::string::npos) << what;
    EXPECT_NE(what.find("\"order_qty\""), std::string::npos) << what;
}

// An order that the venue sends without its quantity is refused the same way: from_json reads 0 for it, and there is no
// text to stand beside that.
TEST(Level3FromFrame, AnOrderWithoutAQuantityIsRefusedNamingTheSymbol) {
    const std::string_view raw =
        R"({"channel":"level3","type":"update","data":[{"checksum":1,"symbol":"MATIC/USD","bids":[],"asks":[{"event":"delete","order_id":"O2BN53-5RSB2-V3J57T","limit_price":0.564,"timestamp":"2023-10-06T18:20:27.383408052Z"}]}]})";
    const std::string what = level3_refusal_of(raw, raw);
    EXPECT_NE(what.find("MATIC/USD"), std::string::npos) << what;
    EXPECT_NE(what.find("\"order_qty\""), std::string::npos) << what;
}

// A text whose number is not the one that was parsed is refused, naming the symbol and the number.
TEST(Level3FromFrame, ATextThatDoesNotParseToTheDoubleIsRefusedNamingTheSymbolAndTheNumber) {
    const std::string what = level3_refusal_of(
        kOneOrderFrame,
        R"({"channel":"level3","type":"update","data":[{"checksum":1,"symbol":"MATIC/USD","bids":[],"asks":[{"event":"add","order_id":"O2BN53-5RSB2-V3J57T","limit_price":0.565,"order_qty":3500.77668626,"timestamp":"2023-10-06T18:20:27.383408052Z"}]}]})");
    EXPECT_NE(what.find("MATIC/USD"), std::string::npos) << what;
    EXPECT_NE(what.find("0.565"), std::string::npos) << what;
    EXPECT_NE(what.find("\"limit_price\""), std::string::npos) << what;
}
