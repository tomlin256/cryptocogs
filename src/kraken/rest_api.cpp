// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/kraken/rest_api.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace exchange::kraken::rest {

namespace {

// A set bool, as a form value.
std::string form_bool(bool v) { return v ? "true" : "false"; }

// A bound of a time range: a timestamp's digits, or the id as it is.
std::string form_bound(const TimeOrId& bound) {
    if (const auto* time = std::get_if<int64_t>(&bound)) return std::to_string(*time);
    return std::get<std::string>(bound);
}

json json_bound(const TimeOrId& bound) {
    if (const auto* time = std::get_if<int64_t>(&bound)) return *time;
    return std::get<std::string>(bound);
}

std::string join_commas(const std::vector<std::string>& items) {
    std::string out;
    for (const auto& item : items) {
        if (!out.empty()) out += ',';
        out += item;
    }
    return out;
}

// The value at `key`, or nothing when it is absent or null (Kraken documents some fields as nullable).
template<typename T>
std::optional<T> get_nullable(const json& j, const std::string_view key) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::nullopt;
    return it->template get<T>();
}

// A decimal that REST sends as a string (the documented form) or as a number, or nothing when it is absent or null.
std::optional<double> get_decimal(const json& j, const std::string_view key) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::nullopt;
    if (it->is_number()) return it->get<double>();
    return std::stod(it->get<std::string>());
}

// Text that the document gives as a string and an answer may carry as a number or a bool: the string, or the JSON text of
// the value. Nothing when it is absent or null.
std::optional<std::string> get_text(const json& j, const std::string_view key) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::nullopt;
    if (it->is_string()) return it->get<std::string>();
    return it->dump();
}

// key=value, after an & when the query has a parameter already.
void append_query(std::string& query, const std::string_view key, const std::string_view value) {
    if (!query.empty()) query += '&';
    query.append(key).append("=").append(value);
}

// The parameters that every market-data request but Time and SystemStatus may add.
void append_asset_version(std::string& query, const std::optional<int32_t>& asset_version) {
    if (asset_version) append_query(query, "assetVersion", std::to_string(*asset_version));
}

void append_asset_class(std::string& query, const std::optional<AssetClass>& asset_class) {
    if (asset_class) append_query(query, "asset_class", to_string(*asset_class));
}

std::optional<PageCursor> read_cursor(const json& j) {
    const auto it = j.find("cursor");
    if (it == j.end() || it->is_null()) return std::nullopt;
    return PageCursor{get_nullable<std::string>(*it, "next")};
}

void sign_with_account(HttpRequest& req, const KrakenCredentials& creds, const std::optional<std::string>& account_id) {
    if (account_id) req.query = "account_id=" + detail::url_encode(*account_id);
    KrakenAuth{creds}.sign(req);
}

} // namespace

// ── Request base helpers ──────────────────────────────────────────────────────

HttpRequest PrivateRequest::make_private_request(const std::string& uri_path,
                                                 std::map<std::string, std::string> params,
                                                 const KrakenCredentials& creds,
                                                 const std::optional<std::string>& account_id) const {
    std::string nonce_str = std::to_string(make_nonce());
    params["nonce"] = nonce_str;
    if (otp) params["otp"] = *otp;
    std::string body = detail::build_form_body(params);

    HttpRequest req;
    req.method = HttpRequest::Method::POST;
    req.path   = uri_path;
    req.body   = body;
    req.headers["Content-Type"] = "application/x-www-form-urlencoded";
    sign_with_account(req, creds, account_id);
    return req;
}

HttpRequest PrivateRequest::make_private_json_request(const std::string& uri_path,
                                                      json body,
                                                      const KrakenCredentials& creds,
                                                      const std::optional<std::string>& account_id) const {
    body["nonce"] = std::to_string(make_nonce());
    if (otp) body["otp"] = *otp;

    HttpRequest req;
    req.method = HttpRequest::Method::POST;
    req.path   = uri_path;
    req.body   = body.dump();
    req.headers["Content-Type"] = "application/json";
    sign_with_account(req, creds, account_id);
    return req;
}

// ── MARKET DATA (public) ──────────────────────────────────────────────────────

HttpRequest GetServerTimeRequest::build() const {
    HttpRequest r;
    r.method = HttpRequest::Method::GET;
    r.path   = "/0/public/Time";
    return r;
}

ServerTime ServerTime::from_json(const json& j) {
    ServerTime t;
    t.unixtime = j.value("unixtime", int64_t{0});
    t.rfc1123  = j.value("rfc1123", "");
    return t;
}

HttpRequest GetSystemStatusRequest::build() const {
    HttpRequest r;
    r.method = HttpRequest::Method::GET;
    r.path   = "/0/public/SystemStatus";
    return r;
}

SystemStatus SystemStatus::from_json(const json& j) {
    SystemStatus s;
    s.status    = j.value("status", "");
    s.timestamp = j.value("timestamp", "");
    if (const auto it = j.find("upcoming_maintenance"); it != j.end() && it->is_array()) {
        s.upcoming_maintenance.reserve(it->size());
        for (const auto& w : *it) s.upcoming_maintenance.push_back(MaintenanceWindow::from_json(w));
    }
    if (const auto it = j.find("emergency"); it != j.end() && it->is_array()) {
        s.emergency.reserve(it->size());
        for (const auto& i : *it) s.emergency.push_back(Incident::from_json(i));
    }
    return s;
}

HttpRequest GetAssetInfoRequest::build() const {
    HttpRequest r;
    r.method = HttpRequest::Method::GET;
    r.path   = "/0/public/Assets";
    if (assets && !assets->empty()) append_query(r.query, "asset", join_commas(*assets));
    if (aclass) append_query(r.query, "aclass", *aclass);
    append_asset_version(r.query, assetVersion);
    return r;
}

AssetInfo AssetInfo::from_json(const json& j) {
    AssetInfo a;
    a.aclass           = j.value("aclass", "");
    a.altname          = j.value("altname", "");
    a.decimals         = j.value("decimals", 0);
    a.display_decimals = j.value("display_decimals", 0);
    a.collateral_value = get_decimal(j, "collateral_value");
    a.status           = get_nullable<std::string>(j, "status");
    a.margin_rate      = get_decimal(j, "margin_rate");
    return a;
}

AssetInfoResult AssetInfoResult::from_json(const json& j) {
    AssetInfoResult r;
    for (const auto& [k, v] : j.items())
        r.assets[k] = AssetInfo::from_json(v);
    return r;
}

HttpRequest GetAssetPairsRequest::build() const {
    HttpRequest r;
    r.method = HttpRequest::Method::GET;
    r.path   = "/0/public/AssetPairs";
    if (pairs && !pairs->empty()) append_query(r.query, "pair", join_commas(*pairs));
    if (info) append_query(r.query, "info", *info);
    append_asset_version(r.query, assetVersion);
    if (aclass_base)  append_query(r.query, "aclass_base", to_string(*aclass_base));
    if (country_code) append_query(r.query, "country_code", detail::url_encode(*country_code));
    if (execution_venues && !execution_venues->empty()) {
        std::vector<std::string> venues;
        venues.reserve(execution_venues->size());
        for (const auto v : *execution_venues) venues.push_back(kraken_rest_execution_venue_to_string(v));
        append_query(r.query, "execution_venue", join_commas(venues));
    }
    return r;
}

AssetPairInfo AssetPairInfo::from_json(const json& j) {
    AssetPairInfo p;
    p.altname       = j.value("altname", "");
    p.wsname        = j.value("wsname", "");
    p.base          = j.value("base", "");
    p.quote         = j.value("quote", "");
    p.pair_decimals = j.value("pair_decimals", 0);
    p.lot_decimals  = j.value("lot_decimals", 0);
    if (j.contains("ordermin")) p.ordermin = std::stod(j["ordermin"].get<std::string>());
    if (j.contains("costmin"))  p.costmin  = std::stod(j["costmin"].get<std::string>());
    p.aclass_base          = get_nullable<std::string>(j, "aclass_base");
    p.aclass_quote         = get_nullable<std::string>(j, "aclass_quote");
    p.execution_venue      = get_nullable<std::string>(j, "execution_venue");
    p.cost_decimals        = get_nullable<int>(j, "cost_decimals");
    p.lot_multiplier       = get_nullable<int>(j, "lot_multiplier");
    p.leverage_buy         = get_nullable<std::vector<int>>(j, "leverage_buy");
    p.leverage_sell        = get_nullable<std::vector<int>>(j, "leverage_sell");
    p.fee_volume_currency  = get_nullable<std::string>(j, "fee_volume_currency");
    p.margin_call          = get_nullable<int>(j, "margin_call");
    p.margin_stop          = get_nullable<int>(j, "margin_stop");
    p.tick_size            = get_decimal(j, "tick_size");
    p.status               = get_nullable<std::string>(j, "status");
    p.long_position_limit  = get_nullable<int>(j, "long_position_limit");
    p.short_position_limit = get_nullable<int>(j, "short_position_limit");
    return p;
}

AssetPairsResult AssetPairsResult::from_json(const json& j) {
    AssetPairsResult r;
    for (const auto& [k, v] : j.items())
        r.pairs[k] = AssetPairInfo::from_json(v);
    return r;
}

HttpRequest GetTickerRequest::build() const {
    HttpRequest r;
    r.method = HttpRequest::Method::GET;
    r.path   = "/0/public/Ticker";
    if (pairs && !pairs->empty()) append_query(r.query, "pair", join_commas(*pairs));
    append_asset_version(r.query, assetVersion);
    append_asset_class(r.query, asset_class);
    return r;
}

TickerInfo TickerInfo::from_json(const json& j) {
    TickerInfo t;
    if (j.contains("a")) t.ask          = std::stod(j["a"][0].get<std::string>());
    if (j.contains("b")) t.bid          = std::stod(j["b"][0].get<std::string>());
    if (j.contains("c")) t.last         = std::stod(j["c"][0].get<std::string>());
    if (j.contains("v")) { t.volume_today = std::stod(j["v"][0].get<std::string>()); t.volume_24h = std::stod(j["v"][1].get<std::string>()); }
    if (j.contains("p")) { t.vwap_today   = std::stod(j["p"][0].get<std::string>()); t.vwap_24h   = std::stod(j["p"][1].get<std::string>()); }
    if (j.contains("t")) { t.trades_today = j["t"][0].get<int64_t>();                t.trades_24h = j["t"][1].get<int64_t>(); }
    if (j.contains("l")) { t.low_today    = std::stod(j["l"][0].get<std::string>()); t.low_24h    = std::stod(j["l"][1].get<std::string>()); }
    if (j.contains("h")) { t.high_today   = std::stod(j["h"][0].get<std::string>()); t.high_24h   = std::stod(j["h"][1].get<std::string>()); }
    if (j.contains("o")) t.open          = std::stod(j["o"].get<std::string>());
    if (j.contains("a") && j["a"].size() > 2) {
        t.ask_whole_lot_volume = std::stod(j["a"][1].get<std::string>());
        t.ask_lot_volume       = std::stod(j["a"][2].get<std::string>());
    }
    if (j.contains("b") && j["b"].size() > 2) {
        t.bid_whole_lot_volume = std::stod(j["b"][1].get<std::string>());
        t.bid_lot_volume       = std::stod(j["b"][2].get<std::string>());
    }
    if (j.contains("c") && j["c"].size() > 1) t.last_lot_volume = std::stod(j["c"][1].get<std::string>());
    return t;
}

TickerResult TickerResult::from_json(const json& j) {
    TickerResult r;
    for (const auto& [k, v] : j.items())
        r.tickers[k] = TickerInfo::from_json(v);
    return r;
}

HttpRequest GetOHLCRequest::build() const {
    HttpRequest r;
    r.method = HttpRequest::Method::GET;
    r.path   = "/0/public/OHLC";
    r.query  = "pair=" + pair;
    if (interval) r.query += "&interval=" + std::to_string(*interval);
    if (since)    r.query += "&since=" + std::to_string(*since);
    append_asset_version(r.query, assetVersion);
    append_asset_class(r.query, asset_class);
    return r;
}

OHLCResult OHLCResult::from_json(const json& j) {
    OHLCResult r;
    for (const auto& [k, v] : j.items()) {
        if (k == "last") { r.last = v.get<int64_t>(); continue; }
        r.pair = k;
        r.candles.reserve(v.size());
        for (const auto& c : v) {
            OHLCCandle candle;
            candle.time   = c[0].get<int64_t>();
            candle.open   = std::stod(c[1].get<std::string>());
            candle.high   = std::stod(c[2].get<std::string>());
            candle.low    = std::stod(c[3].get<std::string>());
            candle.close  = std::stod(c[4].get<std::string>());
            candle.vwap   = std::stod(c[5].get<std::string>());
            candle.volume = std::stod(c[6].get<std::string>());
            candle.count  = c[7].get<int64_t>();
            r.candles.push_back(candle);
        }
    }
    return r;
}

HttpRequest GetOrderBookRequest::build() const {
    HttpRequest r;
    r.method = HttpRequest::Method::GET;
    r.path   = "/0/public/Depth";
    r.query  = "pair=" + pair;
    if (count) r.query += "&count=" + std::to_string(*count);
    append_asset_version(r.query, assetVersion);
    append_asset_class(r.query, asset_class);
    return r;
}

OrderBookResult OrderBookResult::from_json(const json& j) {
    OrderBookResult r;
    for (const auto& [k, v] : j.items()) {
        r.pair = k;
        auto parse = [](const json& arr) {
            std::vector<RestBookEntry> entries;
            entries.reserve(arr.size());
            for (const auto& e : arr)
                entries.push_back({std::stod(e[0].get<std::string>()),
                                   std::stod(e[1].get<std::string>()),
                                   e[2].get<int64_t>()});
            return entries;
        };
        r.asks = parse(v["asks"]);
        r.bids = parse(v["bids"]);
    }
    return r;
}

HttpRequest GetRecentTradesRequest::build() const {
    HttpRequest r;
    r.method = HttpRequest::Method::GET;
    r.path   = "/0/public/Trades";
    r.query  = "pair=" + pair;
    if (since) r.query += "&since=" + std::to_string(*since);
    if (count) r.query += "&count=" + std::to_string(*count);
    append_asset_version(r.query, assetVersion);
    append_asset_class(r.query, asset_class);
    return r;
}

RecentTradesResult RecentTradesResult::from_json(const json& j) {
    RecentTradesResult r;
    for (const auto& [k, v] : j.items()) {
        if (k == "last") { r.last = v.get<std::string>(); continue; }
        r.pair = k;
        r.trades.reserve(v.size());
        for (const auto& t : v) {
            PublicTrade pt;
            pt.price      = std::stod(t[0].get<std::string>());
            pt.volume     = std::stod(t[1].get<std::string>());
            pt.time       = t[2].get<double>();
            pt.side       = (t[3].get<std::string>() == "b") ? Side::Buy : Side::Sell;
            pt.order_type = t[4].get<std::string>();
            pt.misc       = t[5].get<std::string>();
            if (t.size() > 6) pt.trade_id = t[6].get<int64_t>();
            r.trades.push_back(pt);
        }
    }
    return r;
}

// ── ACCOUNT DATA (private) ────────────────────────────────────────────────────

HttpRequest GetAccountBalanceRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    if (rebase_multiplier) p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/Balance", p, creds, account_id);
}

AccountBalanceResult AccountBalanceResult::from_json(const json& j) {
    AccountBalanceResult r;
    for (const auto& [k, v] : j.items())
        r.balances[k] = std::stod(v.get<std::string>());
    return r;
}

HttpRequest GetExtendedBalanceRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    if (rebase_multiplier) p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/BalanceEx", p, creds, account_id);
}

ExtendedBalanceResult ExtendedBalanceResult::from_json(const json& j) {
    ExtendedBalanceResult r;
    for (const auto& [k, v] : j.items()) {
        ExtendedBalance b;
        b.balance     = get_decimal(v, "balance").value_or(0.0);
        b.hold_trade  = get_decimal(v, "hold_trade").value_or(0.0);
        b.credit      = get_decimal(v, "credit").value_or(0.0);
        b.credit_used = get_decimal(v, "credit_used").value_or(0.0);
        r.balances[k] = b;
    }
    return r;
}

HttpRequest GetTradeBalanceRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    if (asset)             p["asset"]             = *asset;
    if (rebase_multiplier) p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/TradeBalance", p, creds, account_id);
}

TradeBalance TradeBalance::from_json(const json& j) {
    auto d = [&](const std::string_view k) { return j.contains(k) ? std::stod(j[k].get<std::string>()) : 0.0; };
    TradeBalance t;
    t.eb = d("eb"); t.tb = d("tb"); t.m = d("m"); t.n = d("n");
    t.c  = d("c");  t.v  = d("v"); t.e = d("e"); t.mf = d("mf");
    t.ml  = get_decimal(j, "ml");
    t.mfo = get_decimal(j, "mfo");
    t.uv  = get_decimal(j, "uv");
    return t;
}

HttpRequest GetOpenOrdersRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    if (trades.has_value())            p["trades"]            = form_bool(*trades);
    if (userref)                       p["userref"]           = std::to_string(*userref);
    if (cl_ord_id)                     p["cl_ord_id"]         = *cl_ord_id;
    if (consolidate_taker.has_value()) p["consolidate_taker"] = form_bool(*consolidate_taker);
    if (with_cursor.has_value())       p["with_cursor"]       = form_bool(*with_cursor);
    if (limit)                         p["limit"]             = std::to_string(*limit);
    if (cursor)                        p["cursor"]            = *cursor;
    if (rebase_multiplier)             p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/OpenOrders", p, creds, account_id);
}

OpenOrdersResult OpenOrdersResult::from_json(const json& j) {
    OpenOrdersResult r;
    if (j.contains("open"))
        for (const auto& [k, v] : j["open"].items())
            r.open[k] = exchange::kraken::OrderInfo::from_json(v, k);
    r.cursor = read_cursor(j);
    return r;
}

HttpRequest GetClosedOrdersRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    if (trades.has_value())            p["trades"]            = form_bool(*trades);
    if (userref)                       p["userref"]           = std::to_string(*userref);
    if (cl_ord_id)                     p["cl_ord_id"]         = *cl_ord_id;
    if (start)                         p["start"]             = form_bound(*start);
    if (end)                           p["end"]               = form_bound(*end);
    if (with_cursor.has_value())       p["with_cursor"]       = form_bool(*with_cursor);
    if (cursor)                        p["cursor"]            = *cursor;
    if (closetime)                     p["closetime"]         = *closetime;
    if (consolidate_taker.has_value()) p["consolidate_taker"] = form_bool(*consolidate_taker);
    if (without_count.has_value())     p["without_count"]     = form_bool(*without_count);
    if (rebase_multiplier)             p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/ClosedOrders", p, creds, account_id);
}

ClosedOrdersResult ClosedOrdersResult::from_json(const json& j) {
    ClosedOrdersResult r;
    if (j.contains("closed"))
        for (const auto& [k, v] : j["closed"].items())
            r.closed[k] = exchange::kraken::OrderInfo::from_json(v, k);
    if (j.contains("count")) r.count = j["count"].get<int32_t>();
    r.cursor = read_cursor(j);
    return r;
}

HttpRequest QueryOrdersRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    p["txid"] = join_commas(txids);
    if (trades.has_value())            p["trades"]            = form_bool(*trades);
    if (userref)                       p["userref"]           = std::to_string(*userref);
    if (cl_ord_id)                     p["cl_ord_id"]         = *cl_ord_id;
    if (consolidate_taker.has_value()) p["consolidate_taker"] = form_bool(*consolidate_taker);
    if (rebase_multiplier)             p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/QueryOrders", p, creds, account_id);
}

QueryOrdersResultWrapper QueryOrdersResultWrapper::from_json(const json& j) {
    QueryOrdersResultWrapper r;
    for (const auto& [k, v] : j.items())
        r.orders[k] = exchange::kraken::OrderInfo::from_json(v, k);
    return r;
}

HttpRequest GetTradesHistoryRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    if (type)                          p["type"]              = *type;
    if (trades.has_value())            p["trades"]            = form_bool(*trades);
    if (start)                         p["start"]             = form_bound(*start);
    if (end)                           p["end"]               = form_bound(*end);
    if (without_count.has_value())     p["without_count"]     = form_bool(*without_count);
    if (consolidate_taker.has_value()) p["consolidate_taker"] = form_bool(*consolidate_taker);
    if (ledgers.has_value())           p["ledgers"]           = form_bool(*ledgers);
    if (rebase_multiplier)             p["rebase_multiplier"] = to_string(*rebase_multiplier);
    if (aclass)                        p["aclass"]            = to_string(*aclass);
    if (pair)                          p["pair"]              = *pair;
    if (limit)                         p["limit"]             = std::to_string(*limit);
    if (with_cursor.has_value())       p["with_cursor"]       = form_bool(*with_cursor);
    if (cursor)                        p["cursor"]            = *cursor;
    return make_private_request("/0/private/TradesHistory", p, creds, account_id);
}

TradesHistoryResult TradesHistoryResult::from_json(const json& j) {
    TradesHistoryResult r;
    if (j.contains("trades"))
        for (const auto& [k, v] : j["trades"].items())
            r.trades[k] = exchange::kraken::TradeInfo::from_json(v, k);
    if (j.contains("count")) r.count = j["count"].get<int32_t>();
    r.cursor = read_cursor(j);
    return r;
}

HttpRequest QueryTradesRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    p["txid"] = join_commas(txids);
    if (trades.has_value())  p["trades"]            = form_bool(*trades);
    if (ledgers.has_value()) p["ledgers"]           = form_bool(*ledgers);
    if (rebase_multiplier)   p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/QueryTrades", p, creds, account_id);
}

QueryTradesResultWrapper QueryTradesResultWrapper::from_json(const json& j) {
    QueryTradesResultWrapper r;
    for (const auto& [k, v] : j.items())
        r.trades[k] = exchange::kraken::TradeInfo::from_json(v, k);
    return r;
}

// consolidation has one documented value, "market": the bool asks for it.
HttpRequest GetOpenPositionsRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    if (txids && !txids->empty())        p["txid"]              = join_commas(*txids);
    if (docalcs.has_value())             p["docalcs"]           = form_bool(*docalcs);
    if (consolidation && *consolidation) p["consolidation"]     = "market";
    if (rebase_multiplier)               p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/OpenPositions", p, creds, account_id);
}

PositionInfo PositionInfo::from_json(const json& j) {
    PositionInfo p;
    p.ordertxid  = j.value("ordertxid", "");
    p.pair       = j.value("pair", "");
    p.time       = j.value("time", 0.0);
    p.cost       = std::stod(j.value("cost", "0"));
    p.fee        = std::stod(j.value("fee", "0"));
    p.vol        = std::stod(j.value("vol", "0"));
    p.vol_closed = std::stod(j.value("vol_closed", "0"));
    p.margin     = std::stod(j.value("margin", "0"));
    p.terms      = j.value("terms", "");
    p.rollovertm = j.value("rollovertm", "");
    p.misc       = j.value("misc", "");
    p.oflags     = j.value("oflags", "");
    if (j.contains("type"))      p.type      = side_from_string(j["type"].get<std::string>());
    if (j.contains("ordertype")) p.ordertype = kraken_order_type_from_string(j["ordertype"].get<std::string>());
    if (j.contains("value"))     p.value     = std::stod(j["value"].get<std::string>());
    if (j.contains("net"))       p.net       = std::stod(j["net"].get<std::string>());
    p.posstatus = get_nullable<std::string>(j, "posstatus");
    p.class_    = get_nullable<std::string>(j, "class");
    return p;
}

OpenPositionsResult OpenPositionsResult::from_json(const json& j) {
    OpenPositionsResult r;
    for (const auto& [k, v] : j.items())
        r.positions[k] = PositionInfo::from_json(v);
    return r;
}

HttpRequest GetLedgersRequest::build(const KrakenCredentials& creds) const {
    if (assets && assets_by_class)
        throw std::invalid_argument("GetLedgersRequest: set assets or assets_by_class, not both (two forms of `asset`)");

    if (assets_by_class) {
        json body;
        json asset_list = json::array();
        for (const auto& filter : *assets_by_class)
            asset_list.push_back({{"asset", filter.asset}, {"aclass", to_string(filter.aclass)}});
        body["asset"] = asset_list;
        if (type)                      body["type"]              = *type;
        if (start)                     body["start"]             = json_bound(*start);
        if (end)                       body["end"]               = json_bound(*end);
        if (with_cursor.has_value())   body["with_cursor"]       = *with_cursor;
        if (cursor)                    body["cursor"]            = *cursor;
        if (without_count.has_value()) body["without_count"]     = *without_count;
        if (rebase_multiplier)         body["rebase_multiplier"] = to_string(*rebase_multiplier);
        return make_private_json_request("/0/private/Ledgers", std::move(body), creds, account_id);
    }

    std::map<std::string, std::string> p;
    if (assets && !assets->empty())  p["asset"]             = join_commas(*assets);
    if (type)                        p["type"]              = *type;
    if (start)                       p["start"]             = form_bound(*start);
    if (end)                         p["end"]               = form_bound(*end);
    if (with_cursor.has_value())     p["with_cursor"]       = form_bool(*with_cursor);
    if (cursor)                      p["cursor"]            = *cursor;
    if (without_count.has_value())   p["without_count"]     = form_bool(*without_count);
    if (rebase_multiplier)           p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/Ledgers", p, creds, account_id);
}

LedgersResult LedgersResult::from_json(const json& j) {
    LedgersResult r;
    if (j.contains("ledger"))
        for (const auto& [k, v] : j["ledger"].items())
            r.ledger[k] = exchange::kraken::LedgerEntry::from_json(v, k);
    r.count  = get_nullable<int32_t>(j, "count");
    r.cursor = read_cursor(j);
    return r;
}

HttpRequest QueryLedgersRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    p["id"] = join_commas(ids);
    if (rebase_multiplier) p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/QueryLedgers", p, creds, account_id);
}

QueryLedgersResultWrapper QueryLedgersResultWrapper::from_json(const json& j) {
    QueryLedgersResultWrapper r;
    for (const auto& [k, v] : j.items())
        r.ledger[k] = exchange::kraken::LedgerEntry::from_json(v, k);
    return r;
}

// ── TRADING (private) ─────────────────────────────────────────────────────────

RestPrice RestPrice::absolute(TickPrice v)              { return RestPrice{v, Offset::None, false}; }
RestPrice RestPrice::plus(TickPrice v, bool percent)    { return RestPrice{v, Offset::Plus, percent}; }
RestPrice RestPrice::minus(TickPrice v, bool percent)   { return RestPrice{v, Offset::Minus, percent}; }
RestPrice RestPrice::either(TickPrice v, bool percent)  { return RestPrice{v, Offset::Either, percent}; }

std::string RestPrice::str() const {
    if (offset != Offset::None && value.ticks < 0)
        throw std::invalid_argument("RestPrice: an offset takes a non-negative value; the sign is the offset's");
    std::string out;
    switch (offset) {
        case Offset::None:   break;
        case Offset::Plus:   out = "+"; break;
        case Offset::Minus:  out = "-"; break;
        case Offset::Either: out = "#"; break;
    }
    out += value.str();
    if (percent) out += '%';
    return out;
}

std::string to_string(OrderFlag f) {
    switch (f) {
        case OrderFlag::Post: return "post";
        case OrderFlag::Fcib: return "fcib";
        case OrderFlag::Fciq: return "fciq";
        case OrderFlag::Viqc: return "viqc";
    }
    throw std::invalid_argument("Unknown OrderFlag");
}

namespace {

void check_order(const RestOrder& o) {
    if (o.userref && o.cl_ord_id)
        throw std::invalid_argument("RestOrder: set userref or cl_ord_id, not both (the endpoint: mutually exclusive)");
    if (std::ranges::contains(o.oflags, OrderFlag::Fcib) && std::ranges::contains(o.oflags, OrderFlag::Fciq))
        throw std::invalid_argument("RestOrder: oflags fcib and fciq exclude each other");
}

std::string join_flags(const std::vector<OrderFlag>& flags) {
    std::string out;
    for (const auto f : flags) {
        if (!out.empty()) out += ',';
        out += to_string(f);
    }
    return out;
}

// The fields of one order, in the form of AddOrder.
void put_order(std::map<std::string, std::string>& p, const RestOrder& o) {
    check_order(o);
    p["ordertype"] = kraken_order_type_to_string(o.ordertype);
    p["type"]      = to_string(o.type);
    p["volume"]    = o.volume.str();
    if (o.displayvol)              p["displayvol"]  = o.displayvol->str();
    if (o.price)                   p["price"]       = o.price->str();
    if (o.price2)                  p["price2"]      = o.price2->str();
    if (o.trigger)                 p["trigger"]     = to_string(*o.trigger);
    if (o.leverage)                p["leverage"]    = *o.leverage;
    if (o.reduce_only.has_value()) p["reduce_only"] = form_bool(*o.reduce_only);
    if (o.stptype)                 p["stptype"]     = kraken_rest_stp_type_to_string(*o.stptype);
    if (!o.oflags.empty())         p["oflags"]      = join_flags(o.oflags);
    if (o.timeinforce)             p["timeinforce"] = kraken_rest_tif_to_string(*o.timeinforce);
    if (o.starttm)                 p["starttm"]     = *o.starttm;
    if (o.expiretm)                p["expiretm"]    = *o.expiretm;
    if (o.userref)                 p["userref"]     = std::to_string(*o.userref);
    if (o.cl_ord_id)               p["cl_ord_id"]   = *o.cl_ord_id;
}

// One order of AddOrderBatch, an object of the JSON body. Its timeinforce is GTC, IOC or GTD: the batch documents no FOK.
json order_json(const RestOrder& o) {
    check_order(o);
    if (o.timeinforce == TimeInForce::FOK)
        throw std::invalid_argument("AddOrderBatchRequest: an order's timeinforce is GTC, IOC or GTD (the batch has no FOK)");
    json j;
    j["ordertype"] = kraken_order_type_to_string(o.ordertype);
    j["type"]      = to_string(o.type);
    j["volume"]    = o.volume.str();
    if (o.displayvol)              j["displayvol"]  = o.displayvol->str();
    if (o.price)                   j["price"]       = o.price->str();
    if (o.price2)                  j["price2"]      = o.price2->str();
    if (o.trigger)                 j["trigger"]     = to_string(*o.trigger);
    if (o.leverage)                j["leverage"]    = *o.leverage;
    if (o.reduce_only.has_value()) j["reduce_only"] = *o.reduce_only;
    if (o.stptype)                 j["stptype"]     = kraken_rest_stp_type_to_string(*o.stptype);
    if (!o.oflags.empty())         j["oflags"]      = join_flags(o.oflags);
    if (o.timeinforce)             j["timeinforce"] = kraken_rest_tif_to_string(*o.timeinforce);
    if (o.starttm)                 j["starttm"]     = *o.starttm;
    if (o.expiretm)                j["expiretm"]    = *o.expiretm;
    if (o.userref)                 j["userref"]     = *o.userref;
    if (o.cl_ord_id)               j["cl_ord_id"]   = *o.cl_ord_id;
    return j;
}

// AmendOrder takes + and - and %, but not #.
void check_amend_price(const std::optional<RestPrice>& price, const std::string_view name) {
    if (price && price->offset == RestPrice::Offset::Either)
        throw std::invalid_argument(std::string("AmendOrderRequest: ").append(name).append(" takes + or - (and %), not #"));
}

} // namespace

HttpRequest AddOrderRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    p["pair"] = pair;
    put_order(p, order);
    if (close) {
        p["close[ordertype]"] = kraken_order_type_to_string(close->ordertype);
        if (close->price)  p["close[price]"]  = close->price->str();
        if (close->price2) p["close[price2]"] = close->price2->str();
    }
    if (asset_class)          p["asset_class"] = to_string(*asset_class);
    if (deadline)             p["deadline"]    = *deadline;
    if (validate.has_value()) p["validate"]    = form_bool(*validate);
    if (broker)               p["broker"]      = *broker;
    return make_private_request("/0/private/AddOrder", p, creds);
}

AddOrderResult AddOrderResult::from_json(const json& j) {
    AddOrderResult r;
    if (j.contains("descr")) {
        r.descr_order = j["descr"].value("order", "");
        if (j["descr"].contains("close")) r.descr_close = j["descr"]["close"].get<std::string>();
    }
    if (j.contains("txid"))
        r.txids = j["txid"].get<std::vector<std::string>>();
    return r;
}

HttpRequest AddOrderBatchRequest::build(const KrakenCredentials& creds) const {
    json body;
    body["pair"] = pair;
    json list = json::array();
    for (const auto& o : orders) list.push_back(order_json(o));
    body["orders"] = std::move(list);
    if (asset_class)          body["asset_class"] = to_string(*asset_class);
    if (validate.has_value()) body["validate"]    = *validate;
    if (deadline)             body["deadline"]    = *deadline;
    if (broker)               body["broker"]      = *broker;
    return make_private_json_request("/0/private/AddOrderBatch", std::move(body), creds);
}

AddOrderBatchResult AddOrderBatchResult::from_json(const json& j) {
    AddOrderBatchResult r;
    if (j.contains("orders")) {
        r.orders.reserve(j["orders"].size());
        for (const auto& o : j["orders"]) {
            BatchOrderResult br;
            if (o.contains("descr")) {
                br.descr_order = o["descr"].value("order", "");
                br.descr_close = get_nullable<std::string>(o["descr"], "close");
            }
            br.txid  = get_nullable<std::string>(o, "txid");
            br.error = get_nullable<std::string>(o, "error");
            r.orders.push_back(std::move(br));
        }
    }
    return r;
}

HttpRequest EditOrderRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p;
    p["txid"] = txid;
    p["pair"] = pair;
    if (volume)                      p["volume"]          = volume->str();
    if (display_vol)                 p["displayvol"]      = display_vol->str();
    if (price)                       p["price"]           = price->str();
    if (price2)                      p["price2"]          = price2->str();
    if (post_only && *post_only)     p["oflags"]          = "post";
    if (deadline)                    p["deadline"]        = *deadline;
    if (userref)                     p["userref"]         = std::to_string(*userref);
    if (validate.has_value())        p["validate"]        = form_bool(*validate);
    if (cancel_response.has_value()) p["cancel_response"] = form_bool(*cancel_response);
    if (asset_class)                 p["asset_class"]     = to_string(*asset_class);
    return make_private_request("/0/private/EditOrder", p, creds);
}

EditOrderResult EditOrderResult::from_json(const json& j) {
    EditOrderResult r;
    if (j.contains("descr")) r.descr_order = j["descr"].value("order", "");
    r.txid             = get_nullable<std::string>(j, "txid");
    r.orig_txid        = get_nullable<std::string>(j, "originaltxid");
    r.status           = get_nullable<std::string>(j, "status");
    r.volume           = get_decimal(j, "volume");
    r.price            = get_decimal(j, "price");
    r.price2           = get_decimal(j, "price2");
    r.orders_cancelled = get_nullable<int32_t>(j, "orders_cancelled");
    r.error_message    = get_nullable<std::string>(j, "error_message");
    r.newuserref       = get_nullable<std::string>(j, "newuserref");
    r.olduserref       = get_nullable<std::string>(j, "olduserref");
    return r;
}

HttpRequest AmendOrderRequest::build(const KrakenCredentials& creds) const {
    if (!txid && !cl_ord_id)
        throw std::invalid_argument("AmendOrderRequest: set txid or cl_ord_id (the order to amend)");
    check_amend_price(limit_price, "limit_price");
    check_amend_price(trigger_price, "trigger_price");
    std::map<std::string, std::string> p;
    if (txid)                  p["txid"]          = *txid;
    if (cl_ord_id)             p["cl_ord_id"]     = *cl_ord_id;
    if (order_qty)             p["order_qty"]     = order_qty->str();
    if (display_qty)           p["display_qty"]   = display_qty->str();
    if (limit_price)           p["limit_price"]   = limit_price->str();
    if (trigger_price)         p["trigger_price"] = trigger_price->str();
    if (pair)                  p["pair"]          = *pair;
    if (post_only.has_value()) p["post_only"]     = form_bool(*post_only);
    if (deadline)              p["deadline"]      = *deadline;
    return make_private_request("/0/private/AmendOrder", p, creds);
}

AmendOrderResult AmendOrderResult::from_json(const json& j) {
    return { j.value("amend_id", "") };
}

HttpRequest CancelOrderRequest::build(const KrakenCredentials& creds) const {
    if (txid.has_value() == cl_ord_id.has_value())
        throw std::invalid_argument("CancelOrderRequest: set exactly one of txid and cl_ord_id");
    std::map<std::string, std::string> p;
    if (txid)      p["txid"]      = *txid;
    if (cl_ord_id) p["cl_ord_id"] = *cl_ord_id;
    return make_private_request("/0/private/CancelOrder", p, creds);
}

CancelOrderResult CancelOrderResult::from_json(const json& j) {
    return { j.value("count", 0), j.value("pending", false) };
}

HttpRequest CancelAllOrdersRequest::build(const KrakenCredentials& creds) const {
    return make_private_request("/0/private/CancelAll", {}, creds);
}

CancelAllResult CancelAllResult::from_json(const json& j) {
    return { j.value("count", 0), j.value("pending", false) };
}

HttpRequest CancelAllOrdersAfterRequest::build(const KrakenCredentials& creds) const {
    return make_private_request("/0/private/CancelAllOrdersAfter",
                                {{"timeout", std::to_string(timeout)}}, creds);
}

CancelAllAfterResult CancelAllAfterResult::from_json(const json& j) {
    return { j.value("currentTime", ""), j.value("triggerTime", "") };
}

HttpRequest CancelOrderBatchRequest::build(const KrakenCredentials& creds) const {
    json body;
    json list = json::array();
    for (const auto& txid : orders) list.push_back({{"txid", txid}});
    body["orders"] = std::move(list);
    if (cl_ord_ids) {
        json ids = json::array();
        for (const auto& id : *cl_ord_ids) ids.push_back({{"cl_ord_id", id}});
        body["cl_ord_ids"] = std::move(ids);
    }
    return make_private_json_request("/0/private/CancelOrderBatch", std::move(body), creds);
}

CancelOrderBatchResult CancelOrderBatchResult::from_json(const json& j) {
    return { j.value("count", 0) };
}

HttpRequest GetWebSocketsTokenRequest::build(const KrakenCredentials& creds) const {
    return make_private_request("/0/private/GetWebSocketsToken", {}, creds);
}

WebSocketsTokenResult WebSocketsTokenResult::from_json(const json& j) {
    return { j.value("token", ""), j.value("expires", int64_t{0}) };
}

// ── FUNDING (private) ─────────────────────────────────────────────────────────

HttpRequest GetDepositMethodsRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p = {{"asset", asset}};
    if (aclass)            p["aclass"]            = to_string(*aclass);
    if (rebase_multiplier) p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/DepositMethods", p, creds);
}

DepositMethod DepositMethod::from_json(const json& j) {
    DepositMethod m;
    m.method = j.value("method", "");
    // An amount, or false when the method has no limit.
    if (const auto it = j.find("limit"); it != j.end() && !it->is_boolean()) m.limit = get_text(j, "limit");
    m.fee               = get_text(j, "fee").value_or("");
    m.gen_address       = j.value("gen-address", false);
    m.fee_percentage    = get_text(j, "fee-percentage");
    m.address_setup_fee = get_text(j, "address-setup-fee");
    m.minimum           = get_text(j, "minimum");
    return m;
}

DepositMethodsResult DepositMethodsResult::from_json(const json& j) {
    DepositMethodsResult r;
    r.methods.reserve(j.size());
    for (const auto& m : j) r.methods.push_back(DepositMethod::from_json(m));
    return r;
}

HttpRequest GetDepositAddressesRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p = {{"asset", asset}, {"method", method}};
    if (new_address.has_value()) p["new"]    = form_bool(*new_address);
    if (aclass)                  p["aclass"] = to_string(*aclass);
    if (amount)                  p["amount"] = amount->str();
    return make_private_request("/0/private/DepositAddresses", p, creds);
}

DepositAddress DepositAddress::from_json(const json& j) {
    DepositAddress a;
    a.address  = j.value("address", "");
    a.expiretm = j.value("expiretm", "");
    a.new_addr = j.value("new", false);
    a.tag      = get_nullable<std::string>(j, "tag");
    a.memo     = get_nullable<std::string>(j, "memo");
    return a;
}

DepositAddressesResult DepositAddressesResult::from_json(const json& j) {
    DepositAddressesResult r;
    r.addresses.reserve(j.size());
    for (const auto& a : j) r.addresses.push_back(DepositAddress::from_json(a));
    return r;
}

HttpRequest WithdrawRequest::build(const KrakenCredentials& creds) const {
    std::map<std::string, std::string> p = {{"asset", asset}, {"key", key}, {"amount", amount}};
    if (address)           p["address"]           = *address;
    if (max_fee)           p["max_fee"]           = *max_fee;
    if (aclass)            p["aclass"]            = to_string(*aclass);
    if (rebase_multiplier) p["rebase_multiplier"] = to_string(*rebase_multiplier);
    return make_private_request("/0/private/Withdraw", p, creds);
}

WithdrawResult WithdrawResult::from_json(const json& j) { return { j.value("refid", "") }; }

HttpRequest CancelWithdrawalRequest::build(const KrakenCredentials& creds) const {
    return make_private_request("/0/private/WithdrawCancel",
                                {{"asset", asset}, {"refid", refid}}, creds);
}

CancelWithdrawalResult CancelWithdrawalResult::from_json(const json& j) { return { j.get<bool>() }; }

// ── SUBACCOUNTS (private) ─────────────────────────────────────────────────────

HttpRequest CreateSubaccountRequest::build(const KrakenCredentials& creds) const {
    return make_private_request("/0/private/CreateSubaccount",
                                {{"username", username}, {"email", email}}, creds);
}

CreateSubaccountResult CreateSubaccountResult::from_json(const json& j) { return { j.get<bool>() }; }

// ── EARN (private) ────────────────────────────────────────────────────────────

HttpRequest AllocateEarnRequest::build(const KrakenCredentials& creds) const {
    return make_private_request("/0/private/Earn/Allocate",
                                {{"strategy_id", strategy_id}, {"amount", amount}}, creds);
}

HttpRequest DeallocateEarnRequest::build(const KrakenCredentials& creds) const {
    return make_private_request("/0/private/Earn/Deallocate",
                                {{"strategy_id", strategy_id}, {"amount", amount}}, creds);
}

EarnBoolResult EarnBoolResult::from_json(const json& j) { return { j.get<bool>() }; }

} // namespace exchange::kraken::rest
