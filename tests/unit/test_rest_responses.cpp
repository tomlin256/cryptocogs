// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/kraken/rest_api.hpp"
#include "exchange/kraken/types.hpp"
#include "assert_has_value.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using namespace exchange::kraken::rest;
using json = nlohmann::json;

// ---------------------------------------------------------------------------
// parse_rest_response envelope
// ---------------------------------------------------------------------------

TEST(RestEnvelope, OkResponseSetsOkTrue) {
    auto j = json::parse(R"({"error":[],"result":{"unixtime":1700000000,"rfc1123":"Mon, 14 Nov 2023 00:00:00 +0000"}})");
    auto resp = exchange::kraken::parse_rest_response<ServerTime>(j);
    EXPECT_TRUE(resp.ok);
    EXPECT_TRUE(resp.errors.empty());
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->unixtime, 1700000000);
}

TEST(RestEnvelope, ErrorResponseSetsOkFalse) {
    auto j = json::parse(R"({"error":["EGeneral:Invalid arguments"],"result":{}})");
    auto resp = exchange::kraken::parse_rest_response<ServerTime>(j);
    EXPECT_FALSE(resp.ok);
    ASSERT_EQ(resp.errors.size(), 1u);
    EXPECT_EQ(resp.errors[0], "EGeneral:Invalid arguments");
    EXPECT_FALSE(resp.result.has_value());
}

TEST(RestEnvelope, MultipleErrorsCollected) {
    auto j = json::parse(R"({"error":["EOrder:Insufficient funds","EOrder:Invalid price"]})");
    auto resp = exchange::kraken::parse_rest_response<ServerTime>(j);
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.errors.size(), 2u);
}

// ---------------------------------------------------------------------------
// ServerTime
// ---------------------------------------------------------------------------

TEST(ServerTime, ParsesFieldsCorrectly) {
    auto j = json::parse(R"({"unixtime":1700000000,"rfc1123":"Mon, 14 Nov 2023 00:00:00 +0000"})");
    auto t = ServerTime::from_json(j);
    EXPECT_EQ(t.unixtime, 1700000000);
    EXPECT_EQ(t.rfc1123, "Mon, 14 Nov 2023 00:00:00 +0000");
}

TEST(ServerTime, DefaultsToZeroWhenMissing) {
    auto t = ServerTime::from_json(json::object());
    EXPECT_EQ(t.unixtime, 0);
    EXPECT_TRUE(t.rfc1123.empty());
}

// ---------------------------------------------------------------------------
// TickerResult
// ---------------------------------------------------------------------------

TEST(TickerResult, ParsesTickerInfo) {
    auto j = json::parse(R"({
        "XXBTZUSD": {
            "a": ["30000.00","1","1.000"],
            "b": ["29999.00","1","1.000"],
            "c": ["30000.50","0.001"],
            "v": ["100.0","200.0"],
            "p": ["30001.0","30002.0"],
            "t": [500, 1000],
            "l": ["29500.0","29000.0"],
            "h": ["30500.0","31000.0"],
            "o": "29800.0"
        }
    })");
    auto r = TickerResult::from_json(j);
    ASSERT_EQ(r.tickers.count("XXBTZUSD"), 1u);
    const auto& t = r.tickers.at("XXBTZUSD");
    EXPECT_DOUBLE_EQ(t.ask,          30000.00);
    EXPECT_DOUBLE_EQ(t.bid,          29999.00);
    EXPECT_DOUBLE_EQ(t.last,         30000.50);
    EXPECT_DOUBLE_EQ(t.volume_today, 100.0);
    EXPECT_DOUBLE_EQ(t.volume_24h,   200.0);
    EXPECT_EQ(t.trades_today,        500);
    EXPECT_EQ(t.trades_24h,          1000);
    EXPECT_DOUBLE_EQ(t.low_today,    29500.0);
    EXPECT_DOUBLE_EQ(t.high_24h,     31000.0);
    EXPECT_DOUBLE_EQ(t.open,         29800.0);
}

TEST(TickerResult, EmptyResultParsesOk) {
    auto r = TickerResult::from_json(json::object());
    EXPECT_TRUE(r.tickers.empty());
}

// ---------------------------------------------------------------------------
// AccountBalanceResult
// ---------------------------------------------------------------------------

TEST(AccountBalanceResult, ParsesBalanceMap) {
    auto j = json::parse(R"({"XXBT":"1.5000000000","ZUSD":"10000.00","ETH":"5.0"})");
    auto r = AccountBalanceResult::from_json(j);
    ASSERT_EQ(r.balances.count("XXBT"), 1u);
    EXPECT_DOUBLE_EQ(r.balances.at("XXBT"), 1.5);
    EXPECT_DOUBLE_EQ(r.balances.at("ZUSD"), 10000.0);
    EXPECT_DOUBLE_EQ(r.balances.at("ETH"),  5.0);
}

TEST(AccountBalanceResult, EmptyBalance) {
    auto r = AccountBalanceResult::from_json(json::object());
    EXPECT_TRUE(r.balances.empty());
}

// ---------------------------------------------------------------------------
// AddOrderResult
// ---------------------------------------------------------------------------

TEST(AddOrderResult, ParsesTxidAndDescription) {
    auto j = json::parse(R"({
        "descr": {"order": "buy 0.001 XBTUSD @ limit 30000"},
        "txid": ["OABC12-DEFG34-HIJKL5"]
    })");
    auto r = AddOrderResult::from_json(j);
    EXPECT_EQ(r.descr_order, "buy 0.001 XBTUSD @ limit 30000");
    ASSERT_EQ(r.txids.size(), 1u);
    EXPECT_EQ(r.txids[0], "OABC12-DEFG34-HIJKL5");
    EXPECT_FALSE(r.descr_close.has_value());
}

TEST(AddOrderResult, ParsesOptionalClose) {
    auto j = json::parse(R"({
        "descr": {"order": "buy 0.001 XBTUSD @ limit 30000", "close": "close position"},
        "txid": ["OABC12-DEFG34-HIJKL5"]
    })");
    auto r = AddOrderResult::from_json(j);
    ASSERT_HAS_VALUE(r.descr_close);
    EXPECT_EQ(*r.descr_close, "close position");
}

// ---------------------------------------------------------------------------
// WebSocketsTokenResult
// ---------------------------------------------------------------------------

TEST(WebSocketsTokenResult, ParsesToken) {
    auto j = json::parse(R"({"token":"abc123","expires":900})");
    auto r = WebSocketsTokenResult::from_json(j);
    EXPECT_EQ(r.token, "abc123");
    EXPECT_EQ(r.expires, 900);
}

// ---------------------------------------------------------------------------
// EarnBoolResult
// ---------------------------------------------------------------------------

TEST(EarnBoolResult, ParsesTrue) {
    auto r = EarnBoolResult::from_json(json(true));
    EXPECT_TRUE(r.result);
}

TEST(EarnBoolResult, ParsesFalse) {
    auto r = EarnBoolResult::from_json(json(false));
    EXPECT_FALSE(r.result);
}

// ---------------------------------------------------------------------------
// CancelOrderResult
// ---------------------------------------------------------------------------

TEST(CancelOrderResult, ParsesCount) {
    auto j = json::parse(R"({"count":1})");
    auto r = CancelOrderResult::from_json(j);
    EXPECT_EQ(r.count, 1);
}

// ---------------------------------------------------------------------------
// stp_type parsing
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// fee_preference parsing
// ---------------------------------------------------------------------------

TEST(FeePreferenceParsing, Base) {
    auto j = json::parse(R"({"fee_preference":"base"})");
    auto p = exchange::kraken::OrderParams::from_json(j);
    ASSERT_HAS_VALUE(p.fee_preference);
    EXPECT_EQ(*p.fee_preference, exchange::kraken::FeePreference::Base);
}

TEST(FeePreferenceParsing, Quote) {
    auto j = json::parse(R"({"fee_preference":"quote"})");
    auto p = exchange::kraken::OrderParams::from_json(j);
    ASSERT_HAS_VALUE(p.fee_preference);
    EXPECT_EQ(*p.fee_preference, exchange::kraken::FeePreference::Quote);
}

TEST(FeePreferenceParsing, AbsentFieldLeavesOptionalEmpty) {
    auto j = json::parse(R"({})");
    auto p = exchange::kraken::OrderParams::from_json(j);
    EXPECT_FALSE(p.fee_preference.has_value());
}

TEST(FeePreferenceParsing, InvalidValueThrows) {
    auto j = json::parse(R"({"fee_preference":"bogus"})");
    EXPECT_THROW(exchange::kraken::OrderParams::from_json(j), std::invalid_argument);
}

// ---------------------------------------------------------------------------
// stp_type parsing
// ---------------------------------------------------------------------------

TEST(StpTypeParsing, CancelNewest) {
    auto j = json::parse(R"({"order_type":"limit","side":"buy","symbol":"BTC/USD","stp_type":"cancel_newest"})");
    auto p = exchange::kraken::OrderParams::from_json(j);
    ASSERT_HAS_VALUE(p.stp_type);
    EXPECT_EQ(*p.stp_type, exchange::kraken::StpType::CancelNewest);
}

TEST(StpTypeParsing, CancelOldest) {
    auto j = json::parse(R"({"order_type":"limit","side":"buy","symbol":"BTC/USD","stp_type":"cancel_oldest"})");
    auto p = exchange::kraken::OrderParams::from_json(j);
    ASSERT_HAS_VALUE(p.stp_type);
    EXPECT_EQ(*p.stp_type, exchange::kraken::StpType::CancelOldest);
}

TEST(StpTypeParsing, CancelBoth) {
    auto j = json::parse(R"({"order_type":"limit","side":"buy","symbol":"BTC/USD","stp_type":"cancel_both"})");
    auto p = exchange::kraken::OrderParams::from_json(j);
    ASSERT_HAS_VALUE(p.stp_type);
    EXPECT_EQ(*p.stp_type, exchange::kraken::StpType::CancelBoth);
}

TEST(StpTypeParsing, AbsentFieldLeavesOptionalEmpty) {
    auto j = json::parse(R"({"order_type":"limit","side":"buy","symbol":"BTC/USD"})");
    auto p = exchange::kraken::OrderParams::from_json(j);
    EXPECT_FALSE(p.stp_type.has_value());
}

TEST(StpTypeParsing, InvalidValueThrows) {
    auto j = json::parse(R"({"order_type":"limit","side":"buy","symbol":"BTC/USD","stp_type":"bogus"})");
    EXPECT_THROW(exchange::kraken::OrderParams::from_json(j), std::invalid_argument);
}


// ---------------------------------------------------------------------------
// Account data — the response example of each endpoint in the Spot REST OpenAPI document (read 2026-11-29), and the
// fields that no example carries.
// ---------------------------------------------------------------------------

namespace {

template<typename T>
T parse_ok(const char* text) {
    auto resp = exchange::kraken::parse_rest_response<T>(json::parse(text));
    EXPECT_TRUE(resp.ok);
    EXPECT_TRUE(resp.result.has_value());
    return resp.result.value_or(T{});
}

} // namespace

TEST(KrakenRestAccountResults, OpenOrdersDocExample) {
    const auto r = parse_ok<OpenOrdersResult>(R"({"error":[],"result":{"open":{"OQCLML-BW3P3-BUCMWZ":{"refid":"None","userref":0,"status":"open","opentm":1688666559.8974,"starttm":0,"expiretm":0,"descr":{"pair":"XBTUSD","type":"buy","ordertype":"limit","price":"30010.0","price2":"0","leverage":"none","order":"buy 1.25000000 XBTUSD @ limit 30010.0","close":""},"vol":"1.25000000","vol_exec":"0.37500000","cost":"11253.7","fee":"0.00000","price":"30010.0","stopprice":"0.00000","limitprice":"0.00000","misc":"","oflags":"fciq","trades":["TCCCTY-WE2O6-P3NB37"]},"OB5VMB-B4U2U-DK2WRW":{"refid":"None","userref":45326,"status":"open","opentm":1688665899.5699,"starttm":0,"expiretm":0,"descr":{"pair":"XBTUSD","type":"buy","ordertype":"limit","price":"14500.0","price2":"0","leverage":"5:1","order":"buy 0.27500000 XBTUSD @ limit 14500.0 with 5:1 leverage","close":""},"vol":"0.27500000","vol_exec":"0.00000000","cost":"0.00000","fee":"0.00000","price":"0.00000","stopprice":"0.00000","limitprice":"0.00000","misc":"","oflags":"fciq"}}}})");
    ASSERT_EQ(r.open.size(), 2u);
    const auto& o = r.open.at("OQCLML-BW3P3-BUCMWZ");
    EXPECT_EQ(o.txid, "OQCLML-BW3P3-BUCMWZ");
    EXPECT_EQ(o.refid, "None");
    EXPECT_EQ(o.userref, 0);
    EXPECT_EQ(o.status, exchange::OrderStatus::New);
    EXPECT_EQ(o.opentm, 1688666559.8974);
    EXPECT_EQ(o.descr.pair, "XBTUSD");
    EXPECT_EQ(o.descr.order_type, exchange::OrderType::Limit);
    EXPECT_DOUBLE_EQ(o.vol, 1.25);
    EXPECT_DOUBLE_EQ(o.vol_exec, 0.375);
    EXPECT_DOUBLE_EQ(o.cost, 11253.7);
    EXPECT_EQ(o.oflags, "fciq");
    EXPECT_EQ(o.trades, std::vector<std::string>{"TCCCTY-WE2O6-P3NB37"});
    EXPECT_EQ(r.open.at("OB5VMB-B4U2U-DK2WRW").descr.leverage, "5:1");
    EXPECT_FALSE(r.cursor.has_value());
}

TEST(KrakenRestAccountResults, ClosedOrdersDocExample) {
    const auto r = parse_ok<ClosedOrdersResult>(R"({"error":[],"result":{"closed":{"O37652-RJWRT-IMO74O":{"refid":"None","userref":1,"status":"canceled","reason":"User requested","opentm":1688148493.7708,"closetm":1688148610.0482,"starttm":0,"expiretm":0,"descr":{"pair":"XBTGBP","type":"buy","ordertype":"stop-loss-limit","price":"23667.0","price2":"0","leverage":"none","order":"buy 0.00100000 XBTGBP @ limit 23667.0","close":""},"vol":"0.00100000","vol_exec":"0.00000000","cost":"0.00000","fee":"0.00000","price":"0.00000","stopprice":"0.00000","limitprice":"0.00000","misc":"","oflags":"fciq","trigger":"index"},"O6YDQ5-LOMWU-37YKEE":{"refid":"None","userref":36493663,"status":"canceled","reason":"User requested","opentm":1688148493.7708,"closetm":1688148610.0477,"starttm":0,"expiretm":0,"descr":{"pair":"XBTEUR","type":"buy","ordertype":"take-profit-limit","price":"27743.0","price2":"0","leverage":"none","order":"buy 0.00100000 XBTEUR @ limit 27743.0","close":""},"vol":"0.00100000","vol_exec":"0.00000000","cost":"0.00000","fee":"0.00000","price":"0.00000","stopprice":"0.00000","limitprice":"0.00000","misc":"","oflags":"fciq","trigger":"index"}},"count":2}})");
    EXPECT_EQ(r.count, 2);
    const auto& o = r.closed.at("O37652-RJWRT-IMO74O");
    EXPECT_EQ(o.status, exchange::OrderStatus::Canceled);
    EXPECT_EQ(o.reason, "User requested");
    EXPECT_EQ(o.closetm, 1688148610.0482);
    EXPECT_EQ(o.trigger, exchange::kraken::TriggerReference::Index);
    EXPECT_EQ(o.descr.order_type, exchange::OrderType::StopLossLimit);
}

// The example's "reason" is null, which the schema does not say it may be: it reads as unset.
TEST(KrakenRestAccountResults, QueryOrdersDocExampleWithANullReason) {
    const auto r = parse_ok<QueryOrdersResultWrapper>(R"({"error":[],"result":{"OBCMZD-JIEE7-77TH3F":{"refid":"None","userref":0,"status":"closed","reason":null,"opentm":1688665496.7808,"closetm":1688665499.1922,"starttm":0,"expiretm":0,"descr":{"pair":"XBTUSD","type":"buy","ordertype":"stop-loss-limit","price":"27500.0","price2":"0","leverage":"none","order":"buy 1.25000000 XBTUSD @ limit 27500.0","close":""},"vol":"1.25000000","vol_exec":"1.25000000","cost":"27526.2","fee":"26.2","price":"27500.0","stopprice":"0.00000","limitprice":"0.00000","misc":"","oflags":"fciq","trigger":"index","trades":["TZX2WP-XSEOP-FP7WYR"]},"OMMDB2-FSB6Z-7W3HPO":{"refid":"None","userref":0,"status":"closed","reason":null,"opentm":1688592012.2317,"closetm":1688592012.2335,"starttm":0,"expiretm":0,"descr":{"pair":"XBTUSD","type":"sell","ordertype":"market","price":"0","price2":"0","leverage":"none","order":"sell 0.25000000 XBTUSD @ market","close":""},"vol":"0.25000000","vol_exec":"0.25000000","cost":"7500.0","fee":"7.5","price":"30000.0","stopprice":"0.00000","limitprice":"0.00000","misc":"","oflags":"fcib","trades":["TJUW2K-FLX2N-AR2FLU"]}}})");
    const auto& o = r.orders.at("OBCMZD-JIEE7-77TH3F");
    EXPECT_EQ(o.status, exchange::OrderStatus::Filled);
    EXPECT_FALSE(o.reason.has_value());
    EXPECT_EQ(o.trigger, exchange::kraken::TriggerReference::Index);
    EXPECT_EQ(o.trades, std::vector<std::string>{"TZX2WP-XSEOP-FP7WYR"});
}

TEST(KrakenRestAccountResults, TradesHistoryDocExample) {
    const auto r = parse_ok<TradesHistoryResult>(R"({"error":[],"result":{"trades":{"THVRQM-33VKH-UCI7BS":{"ordertxid":"OQCLML-BW3P3-BUCMWZ","postxid":"TKH2SE-M7IF5-CFI7LT","pair":"XXBTZUSD","time":1688667796.8802,"type":"buy","ordertype":"limit","price":"30010.00000","cost":"600.20000","fee":"0.00000","vol":"0.02000000","margin":"0.00000","misc":"","trade_id":40274859,"maker":true},"TCWJEG-FL4SZ-3FKGH6":{"ordertxid":"OQCLML-BW3P3-BUCMWZ","postxid":"TKH2SE-M7IF5-CFI7LT","pair":"XXBTZUSD","time":1688667769.6396,"type":"buy","ordertype":"limit","price":"30010.00000","cost":"300.10000","fee":"0.00000","vol":"0.01000000","margin":"0.00000","misc":"","trade_id":39482674,"maker":true}}}})");
    const auto& t = r.trades.at("THVRQM-33VKH-UCI7BS");
    EXPECT_EQ(t.ordertxid, "OQCLML-BW3P3-BUCMWZ");
    EXPECT_EQ(t.postxid, "TKH2SE-M7IF5-CFI7LT");
    EXPECT_EQ(t.trade_id, 40274859);
    EXPECT_EQ(t.maker, true);
    EXPECT_DOUBLE_EQ(t.price, 30010.0);
}

TEST(KrakenRestAccountResults, QueryTradesDocExample) {
    const auto r = parse_ok<QueryTradesResultWrapper>(R"({"error":[],"result":{"THVRQM-33VKH-UCI7BS":{"ordertxid":"OQCLML-BW3P3-BUCMWZ","postxid":"TKH2SE-M7IF5-CFI7LT","pair":"XXBTZUSD","time":1688667796.8802,"type":"buy","ordertype":"limit","price":"30010.00000","cost":"600.20000","fee":"0.00000","vol":"0.02000000","margin":"0.00000","misc":"","trade_id":93748276,"maker":true},"TTEUX3-HDAAA-RC2RUO":{"ordertxid":"OH76VO-UKWAD-PSBDX6","postxid":"TKH2SE-M7IF5-CFI7LT","pair":"XXBTZEUR","time":1688082549.3138,"type":"buy","ordertype":"limit","price":"27732.00000","cost":"0.20020","fee":"0.00000","vol":"0.00020000","margin":"0.00000","misc":"","trade_id":74625834,"maker":true}}})");
    EXPECT_EQ(r.trades.at("THVRQM-33VKH-UCI7BS").trade_id, 93748276);
}

TEST(KrakenRestAccountResults, OpenPositionsDocExample) {
    const auto r = parse_ok<OpenPositionsResult>(R"({"error":[],"result":{"TF5GVO-T7ZZ2-6NBKBI":{"ordertxid":"OLWNFG-LLH4R-D6SFFP","posstatus":"open","pair":"XXBTZUSD","time":1605280097.8294,"type":"buy","ordertype":"limit","cost":"104610.52842","fee":"289.06565","vol":"8.82412861","vol_closed":"0.20200000","margin":"20922.10568","value":"258797.5","net":"+154186.9728","terms":"0.0100% per 4 hours","rollovertm":"1616672637","misc":"","oflags":""},"T24DOR-TAFLM-ID3NYP":{"ordertxid":"OIVYGZ-M5EHU-ZRUQXX","posstatus":"open","pair":"XXBTZUSD","time":1607943827.3172,"type":"buy","ordertype":"limit","cost":"145756.76856","fee":"335.24057","vol":"8.00000000","vol_closed":"0.00000000","margin":"29151.35371","value":"240124.0","net":"+94367.2314","terms":"0.0100% per 4 hours","rollovertm":"1616672637","misc":"","oflags":""},"TYMRFG-URRG5-2ZTQSD":{"ordertxid":"OF5WFH-V57DP-QANDAC","posstatus":"open","pair":"XXBTZUSD","time":1610448039.8374,"type":"buy","ordertype":"limit","cost":"0.00240","fee":"0.00000","vol":"0.00000010","vol_closed":"0.00000000","margin":"0.00048","value":"0","net":"+0.0006","terms":"0.0100% per 4 hours","rollovertm":"1616672637","misc":"","oflags":""},"TAFGBN-TZNFC-7CCYIM":{"ordertxid":"OF5WFH-V57DP-QANDAC","posstatus":"open","pair":"XXBTZUSD","time":1610448039.8448,"type":"buy","ordertype":"limit","cost":"2.40000","fee":"0.00264","vol":"0.00010000","vol_closed":"0.00000000","margin":"0.48000","value":"3.0","net":"+0.6015","terms":"0.0100% per 4 hours","rollovertm":"1616672637","misc":"","oflags":""},"T4O5L3-4VGS4-IRU2UL":{"ordertxid":"OF5WFH-V57DP-QANDAC","posstatus":"open","pair":"XXBTZUSD","time":1610448040.7722,"type":"buy","ordertype":"limit","cost":"21.59760","fee":"0.02376","vol":"0.00089990","vol_closed":"0.00000000","margin":"4.31952","value":"27.0","net":"+5.4133","terms":"0.0100% per 4 hours","rollovertm":"1616672637","misc":"","oflags":""}}})");
    const auto& p = r.positions.at("TF5GVO-T7ZZ2-6NBKBI");
    EXPECT_EQ(p.posstatus, "open");
    EXPECT_DOUBLE_EQ(p.net, 154186.9728);
    EXPECT_FALSE(p.class_.has_value());
}

TEST(KrakenRestAccountResults, LedgersDocExample) {
    const auto r = parse_ok<LedgersResult>(R"({"error":[],"result":{"ledger":{"L4UESK-KG3EQ-UFO4T5":{"refid":"TJKLXF-PGMUI-4NTLXU","time":1688464484.1787,"type":"trade","subtype":"","aclass":"currency","asset":"ZGBP","amount":"-24.5000","fee":"0.0490","balance":"459567.9171"},"LMKZCZ-Z3GVL-CXKK4H":{"refid":"TBZIP2-F6QOU-TMB6FY","time":1688444262.8888,"type":"trade","subtype":"","aclass":"currency","asset":"ZUSD","amount":"0.9852","fee":"0.0010","balance":"52732.1132"}},"count":2}})");
    EXPECT_EQ(r.count, 2);
    const auto& e = r.ledger.at("L4UESK-KG3EQ-UFO4T5");
    EXPECT_EQ(e.refid, "TJKLXF-PGMUI-4NTLXU");
    EXPECT_DOUBLE_EQ(e.amount, -24.5);
    EXPECT_FALSE(e.amount_token.has_value());
}

TEST(KrakenRestAccountResults, QueryLedgersDocExample) {
    const auto r = parse_ok<QueryLedgersResultWrapper>(R"({"error":[],"result":{"L4UESK-KG3EQ-UFO4T5":{"refid":"TJKLXF-PGMUI-4NTLXU","time":1688464484.1787,"type":"trade","subtype":"","aclass":"currency","asset":"ZGBP","amount":"-24.5000","fee":"0.0490","balance":"459567.9171"}}})");
    EXPECT_EQ(r.ledger.at("L4UESK-KG3EQ-UFO4T5").asset, "ZGBP");
}

TEST(KrakenRestAccountResults, TradeBalanceDocExample) {
    const auto r = parse_ok<TradeBalance>(R"({"error":[],"result":{"eb":"1101.3425","tb":"392.2264","m":"7.0354","n":"-10.0232","c":"21.1063","v":"31.1297","e":"382.2032","mf":"375.1678","ml":"5432.57"}})");
    EXPECT_DOUBLE_EQ(r.eb, 1101.3425);
    EXPECT_EQ(r.ml, 5432.57);
    EXPECT_FALSE(r.mfo.has_value());
}

// The schema gives these as strings and the example as numbers: both are read.
TEST(KrakenRestAccountResults, ExtendedBalanceDocExampleHasNumbers) {
    const auto r = parse_ok<ExtendedBalanceResult>(R"({"error":[],"result":{"ZUSD":{"balance":25435.21,"hold_trade":8249.76},"XXBT":{"balance":1.2435,"hold_trade":0.8423}}})");
    EXPECT_DOUBLE_EQ(r.balances.at("ZUSD").balance, 25435.21);
    EXPECT_DOUBLE_EQ(r.balances.at("ZUSD").hold_trade, 8249.76);
    const auto s = ExtendedBalanceResult::from_json(json::parse(R"({"XXBT":{"balance":"1.2435","hold_trade":"0.8423"}})"));
    EXPECT_DOUBLE_EQ(s.balances.at("XXBT").balance, 1.2435);
}

// The documented-nullable fields: each null reads as unset, and the whole answer is kept.
TEST(KrakenRestAccountResults, NullableFieldsReadNullAsUnset) {
    const auto order = exchange::kraken::OrderInfo::from_json(json::parse(
        R"({"refid":null,"userref":null,"cl_ord_id":null,"sender_sub_id":null,"status":"open","vol":"1"})"), "O1");
    EXPECT_FALSE(order.refid.has_value());
    EXPECT_FALSE(order.userref.has_value());
    EXPECT_FALSE(order.cl_ord_id.has_value());
    EXPECT_FALSE(order.sender_sub_id.has_value());

    const auto balance = TradeBalance::from_json(json::parse(R"({"eb":"1.0","ml":null})"));
    EXPECT_FALSE(balance.ml.has_value());

    const auto ledgers = LedgersResult::from_json(json::parse(R"({"ledger":{},"count":null})"));
    EXPECT_FALSE(ledgers.count.has_value());
}

TEST(KrakenRestAccountResults, CursorAndItsNext) {
    const auto more = ClosedOrdersResult::from_json(json::parse(R"({"closed":{},"count":0,"cursor":{"next":"abc"}})"));
    ASSERT_HAS_VALUE(more.cursor);
    EXPECT_EQ(more.cursor->next, "abc");

    const auto last = TradesHistoryResult::from_json(json::parse(R"({"trades":{},"count":0,"cursor":{"next":null}})"));
    ASSERT_HAS_VALUE(last.cursor);
    EXPECT_FALSE(last.cursor->next.has_value());

    const auto none = LedgersResult::from_json(json::parse(R"({"ledger":{},"cursor":null})"));
    EXPECT_FALSE(none.cursor.has_value());

    const auto open = OpenOrdersResult::from_json(json::parse(R"({"open":{},"cursor":{"next":"p2"}})"));
    ASSERT_HAS_VALUE(open.cursor);
    EXPECT_EQ(open.cursor->next, "p2");
}

// The order fields that no example carries, each under its documented name. time_in_force is read in either case.
TEST(KrakenRestAccountResults, EveryDocumentedOrderField) {
    const auto o = exchange::kraken::OrderInfo::from_json(json::parse(R"({"status":"open","cl_ord_id":"c-1",
        "time_in_force":"gtc","displayvol":"0.5","displayvolremain":"0.25","ext_ord_id":"E1","link_id":"L1",
        "reduce_only":true,"trigger":"last","margin":false,"sender_sub_id":"S1","descr":{"pair":"XBTUSD","type":"sell",
        "ordertype":"iceberg","aclass":"forex"}})"), "O1");
    EXPECT_EQ(o.cl_ord_id, "c-1");
    EXPECT_EQ(o.time_in_force, exchange::TimeInForce::GTC);
    EXPECT_EQ(o.displayvol, 0.5);
    EXPECT_EQ(o.displayvolremain, 0.25);
    EXPECT_EQ(o.ext_ord_id, "E1");
    EXPECT_EQ(o.link_id, "L1");
    EXPECT_EQ(o.reduce_only, true);
    EXPECT_EQ(o.trigger, exchange::kraken::TriggerReference::Last);
    EXPECT_EQ(o.margin, false);
    EXPECT_EQ(o.sender_sub_id, "S1");
    EXPECT_EQ(o.descr.aclass, "forex");

    const auto fok = exchange::kraken::OrderInfo::from_json(json::parse(R"({"time_in_force":"FOK"})"), "O2");
    EXPECT_EQ(fok.time_in_force, exchange::TimeInForce::FOK);
}

TEST(KrakenRestAccountResults, EveryDocumentedTradePositionAndLedgerField) {
    const auto t = exchange::kraken::TradeInfo::from_json(json::parse(R"({"type":"buy","ordertype":"limit",
        "leverage":"2","ledgers":["L1","L2"],"aclass":"forex","ext_exec_id":"X1","tradeordertype":"limit",
        "trades":["T1"]})"), "T0");
    EXPECT_EQ(t.leverage, "2");
    EXPECT_EQ(t.ledgers, (std::vector<std::string>{"L1", "L2"}));
    EXPECT_EQ(t.aclass, "forex");
    EXPECT_EQ(t.ext_exec_id, "X1");
    EXPECT_EQ(t.tradeordertype, "limit");
    EXPECT_EQ(t.trades, std::vector<std::string>{"T1"});

    const auto p = PositionInfo::from_json(json::parse(R"({"type":"buy","ordertype":"limit","class":"margin"})"));
    EXPECT_EQ(p.class_, "margin");

    const auto e = exchange::kraken::LedgerEntry::from_json(json::parse(R"({"amount":"1","amount_token":"100000000"})"), "L1");
    EXPECT_EQ(e.amount_token, "100000000");
}


// ---------------------------------------------------------------------------
// Trading — the response examples of the endpoints in the Spot REST OpenAPI document (read 2026-11-29).
// ---------------------------------------------------------------------------

// An order's txid is a string in a batch's answer (AddOrder's is a list), and the second example's first order has a close.
TEST(KrakenRestTradingResults, AddOrderBatchDocExamples) {
    auto r = exchange::kraken::parse_rest_response<AddOrderBatchResult>(json::parse(R"({"error":[],"result":{"orders":[{"txid":"65LRD3-AHGRA-YAH8E5","descr":{"order":"buy 1.02010000 XBTUSD @ limit 29000.0"}},{"txid":"OK8HFF-5J2PL-XLR17S","descr":{"order":"sell 0.14000000 XBTUSD @ limit 40000.0"}}]}})"));
    ASSERT_TRUE(r.ok);
    ASSERT_HAS_VALUE(r.result);
    ASSERT_EQ(r.result->orders.size(), 2u);
    EXPECT_EQ(r.result->orders[0].txid, "65LRD3-AHGRA-YAH8E5");
    EXPECT_EQ(r.result->orders[0].descr_order, "buy 1.02010000 XBTUSD @ limit 29000.0");
    EXPECT_FALSE(r.result->orders[0].error.has_value());

    auto with_close = exchange::kraken::parse_rest_response<AddOrderBatchResult>(json::parse(R"({"error":[],"result":{"orders":[{"txid":"O5OR23-ADFAD-Y2G61C","descr":{"order":"buy 0.80300000 XBTUSD @ limit 28300.0","close":"close position @ stop loss 27000.0 -> limit 26000.0"}},{"txid":"9K6KFS-5H3PL-XBRC7A","descr":{"order":"sell 0.10500000 XBTUSD @ limit 36000.0"}}]}})"));
    ASSERT_HAS_VALUE(with_close.result);
    EXPECT_EQ(with_close.result->orders[0].descr_close, "close position @ stop loss 27000.0 -> limit 26000.0");
    EXPECT_FALSE(with_close.result->orders[1].descr_close.has_value());
}

// The new order's txid is a string.
TEST(KrakenRestTradingResults, EditOrderDocExamples) {
    auto plain = exchange::kraken::parse_rest_response<EditOrderResult>(json::parse(R"({"error":[],"result":{"descr":{"order":"buy 1.25000000 XBTUSD @ limit 27500.0"},"txid":"OU22CG-KLAF2-FWUDD7"}})"));
    ASSERT_HAS_VALUE(plain.result);
    EXPECT_EQ(plain.result->txid, "OU22CG-KLAF2-FWUDD7");
    EXPECT_EQ(plain.result->descr_order, "buy 1.25000000 XBTUSD @ limit 27500.0");

    auto full = exchange::kraken::parse_rest_response<EditOrderResult>(json::parse(R"({"error":[],"result":{"status":"ok","txid":"OFVXHJ-KPQ3B-VS7ELA","originaltxid":"OHYO67-6LP66-HMQ437","volume":"0.00030000","price":"19500.0","price2":"32500.0","orders_cancelled":1,"descr":{"order":"buy 0.00030000 XXBTZGBP @ limit 19500.0"}}})"));
    ASSERT_HAS_VALUE(full.result);
    const auto& e = *full.result;
    EXPECT_EQ(e.status, "ok");
    EXPECT_EQ(e.txid, "OFVXHJ-KPQ3B-VS7ELA");
    EXPECT_EQ(e.orig_txid, "OHYO67-6LP66-HMQ437");
    EXPECT_EQ(e.volume, 0.0003);
    EXPECT_EQ(e.price, 19500.0);
    EXPECT_EQ(e.price2, 32500.0);
    EXPECT_EQ(e.orders_cancelled, 1);
    EXPECT_FALSE(e.error_message.has_value());

    const auto users = EditOrderResult::from_json(json::parse(R"({"txid":"O2","status":"err","error_message":"no",
        "newuserref":"2","olduserref":"1"})"));
    EXPECT_EQ(users.error_message, "no");
    EXPECT_EQ(users.newuserref, "2");
    EXPECT_EQ(users.olduserref, "1");
}

TEST(KrakenRestTradingResults, AmendCancelAllAndBatchCancelDocExamples) {
    auto amend = exchange::kraken::parse_rest_response<AmendOrderResult>(json::parse(R"({"error":[],"result":{"amend_id":"TEZA4R-DSDGT-IJBOJK"}})"));
    ASSERT_HAS_VALUE(amend.result);
    EXPECT_EQ(amend.result->amend_id, "TEZA4R-DSDGT-IJBOJK");

    auto all = exchange::kraken::parse_rest_response<CancelAllResult>(json::parse(R"({"error":[],"result":{"count":1}})"));
    ASSERT_HAS_VALUE(all.result);
    EXPECT_EQ(all.result->count, 1);
    EXPECT_FALSE(all.result->pending);
    EXPECT_TRUE(CancelAllResult::from_json(json::parse(R"({"count":4,"pending":true})")).pending);

    auto batch = exchange::kraken::parse_rest_response<CancelOrderBatchResult>(json::parse(R"({"error":[],"result":{"count":2}})"));
    ASSERT_HAS_VALUE(batch.result);
    EXPECT_EQ(batch.result->count, 2);

    auto after = exchange::kraken::parse_rest_response<CancelAllAfterResult>(json::parse(R"({"error":[],"result":{"currentTime":"2023-03-24T17:41:56Z","triggerTime":"2023-03-24T17:42:56Z"}})"));
    ASSERT_HAS_VALUE(after.result);
    EXPECT_EQ(after.result->current_time, "2023-03-24T17:41:56Z");
    EXPECT_EQ(after.result->trigger_time, "2023-03-24T17:42:56Z");
}
