// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/revolutx/rest_api.hpp"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace exchange::revolutx::rest {

namespace {

constexpr std::string_view API_1 = "/api/1.0";
constexpr std::string_view API_2 = "/api/2.0";

// `value` with every character outside RFC 3986's unreserved set (letters, digits, '-', '.', '_', '~') as %XX.
std::string percent_encode(const std::string_view value) {
    constexpr std::string_view hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size());
    for (const char c : value) {
        const auto u = static_cast<unsigned char>(c);
        const bool unreserved = (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9') ||
                                u == '-' || u == '.' || u == '_' || u == '~';
        if (unreserved) {
            out.push_back(c);
        } else {
            out.push_back('%');
            out.push_back(hex[u >> 4U]);
            out.push_back(hex[u & 0x0FU]);
        }
    }
    return out;
}

// A query string made a pair at a time; an unset optional adds nothing.
class Query {
public:
    void add(const std::string_view key, const std::string_view value) {
        if (!text_.empty()) text_.push_back('&');
        text_.append(key).push_back('=');
        text_.append(percent_encode(value));
    }
    void add(const std::string_view key, const std::int64_t value) { add(key, std::string_view(std::to_string(value))); }
    void add(const std::string_view key, const int value) { add(key, static_cast<std::int64_t>(value)); }

    template<typename T>
    void add(const std::string_view key, const std::optional<T>& value) {
        if (value.has_value()) add(key, *value);
    }
    void add(const std::string_view key, const std::optional<std::string>& value) {
        if (value.has_value()) add(key, std::string_view(*value));
    }

    // key=a,b,c (the comma encoded with the values); nothing for an empty list.
    void add_list(const std::string_view key, const std::vector<std::string>& values) {
        if (values.empty()) return;
        std::string joined;
        for (const auto& v : values) {
            if (!joined.empty()) joined.push_back(',');
            joined.append(v);
        }
        add(key, std::string_view(joined));
    }

    std::string take() { return std::move(text_); }

private:
    std::string text_;
};

// `value`, or an exception naming the field of the request type that must be set.
const std::string& required(const std::string& value, const std::string_view request, const std::string_view field) {
    if (value.empty()) {
        std::string msg(request);
        msg.append(": ").append(field).append(" is required and is empty");
        throw std::invalid_argument(msg);
    }
    return value;
}

// prefix + tail, and "/" + segment when one is given.
std::string make_path(const std::string_view prefix, const std::string_view tail, const std::string_view segment = {}) {
    std::string path(prefix);
    path.append(tail);
    if (!segment.empty()) path.append("/").append(segment);
    return path;
}

HttpRequest get(std::string path, std::string query = {}) {
    HttpRequest r;
    r.method = HttpRequest::Method::GET;
    r.path   = std::move(path);
    r.query  = std::move(query);
    return r;
}

// A required decimal string.
double num(const json& j, const std::string_view key) {
    return std::stod(j.at(key).get<std::string>());
}

// A decimal string that may be absent, or "" when the venue has no value.
std::optional<double> opt_num(const json& j, const std::string_view key) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::nullopt;
    const auto& text = it->get_ref<const std::string&>();
    if (text.empty()) return std::nullopt;
    return std::stod(text);
}

std::optional<std::string> opt_text(const json& j, const std::string_view key) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::nullopt;
    return it->get<std::string>();
}

std::optional<std::int64_t> opt_int(const json& j, const std::string_view key) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::nullopt;
    return it->get<std::int64_t>();
}

// The elements of the array j[key], each through T::from_json.
template<typename T>
std::vector<T> list_of(const json& j, const std::string_view key) {
    const json& rows = j.at(key);
    std::vector<T> out;
    out.reserve(rows.size());
    for (const auto& row : rows) out.push_back(T::from_json(row));
    return out;
}

} // namespace

// ── Ticker ───────────────────────────────────────────────────────────────────

RevolutXTicker RevolutXTicker::from_json(const json& j) {
    RevolutXTicker t;
    t.symbol           = j.at("symbol").get<std::string>();
    t.bid              = opt_num(j, "bid");
    t.ask              = opt_num(j, "ask");
    t.mid              = opt_num(j, "mid");
    t.index_price      = opt_num(j, "index_price");
    t.last_price       = opt_num(j, "last_price");
    t.low_24h          = opt_num(j, "low_24h");
    t.high_24h         = opt_num(j, "high_24h");
    t.price_change_24h = opt_num(j, "price_change_24h");
    t.volume_24h       = opt_num(j, "volume_24h");
    t.quote_volume_24h = opt_num(j, "quote_volume_24h");
    t.region           = opt_text(j, "region");
    return t;
}

RevolutXTickers RevolutXTickers::from_json(const json& j) {
    RevolutXTickers r;
    r.tickers   = list_of<RevolutXTicker>(j, "data");
    r.timestamp = j.at("metadata").at("timestamp").get<std::int64_t>();
    return r;
}

// ── Candle ───────────────────────────────────────────────────────────────────

RevolutXCandle RevolutXCandle::from_json(const json& j) {
    RevolutXCandle c;
    c.start  = j.at("start").get<std::int64_t>();
    c.open   = num(j, "open");
    c.high   = num(j, "high");
    c.low    = num(j, "low");
    c.close  = num(j, "close");
    c.volume = num(j, "volume");
    return c;
}

RevolutXCandles RevolutXCandles::from_json(const json& j) {
    RevolutXCandles r;
    r.candles = list_of<RevolutXCandle>(j, "data");
    if (const auto meta = j.find("metadata"); meta != j.end()) {
        r.region    = opt_text(*meta, "region");
        r.timestamp = opt_int(*meta, "timestamp");
    }
    return r;
}

// ── Currency ─────────────────────────────────────────────────────────────────

RevolutXCurrency RevolutXCurrency::from_json(const std::string& code, const json& j) {
    RevolutXCurrency c;
    c.code       = code;
    c.symbol     = j.at("symbol").get<std::string>();
    c.name       = j.at("name").get<std::string>();
    c.scale      = j.at("scale").get<int>();
    c.asset_type = j.at("asset_type").get<std::string>();
    c.status     = j.at("status").get<std::string>();
    return c;
}

RevolutXCurrencies RevolutXCurrencies::from_json(const json& j) {
    if (!j.is_object()) throw std::invalid_argument("Revolut X currencies: the body is not a JSON object");
    RevolutXCurrencies r;
    r.currencies.reserve(j.size());
    for (const auto& [code, value] : j.items()) r.currencies.push_back(RevolutXCurrency::from_json(code, value));
    return r;
}

// ── Currency pair ────────────────────────────────────────────────────────────

RevolutXPair RevolutXPair::from_json(const std::string& pair, const json& j) {
    RevolutXPair p;
    p.pair                 = pair;
    p.base                 = j.at("base").get<std::string>();
    p.quote                = j.at("quote").get<std::string>();
    p.base_step            = num(j, "base_step");
    p.quote_step           = num(j, "quote_step");
    p.min_order_size       = num(j, "min_order_size");
    p.max_order_size       = num(j, "max_order_size");
    p.min_order_size_quote = num(j, "min_order_size_quote");
    p.max_order_size_quote = opt_num(j, "max_order_size_quote");
    if (const auto it = j.find("slippage"); it != j.end() && !it->is_null()) p.slippage = it->get<double>();
    p.status = j.at("status").get<std::string>();
    return p;
}

RevolutXPairs RevolutXPairs::from_json(const json& j) {
    if (!j.is_object()) throw std::invalid_argument("Revolut X pairs: the body is not a JSON object");
    RevolutXPairs r;
    r.pairs.reserve(j.size());
    for (const auto& [pair, value] : j.items()) r.pairs.push_back(RevolutXPair::from_json(pair, value));
    return r;
}

// ── GET /api/2.0/public/order-book/{symbol} ──────────────────────────────────

RevolutXPublicBookLevel RevolutXPublicBookLevel::from_json(const json& j) {
    RevolutXPublicBookLevel l;
    l.price    = num(j, "price");
    l.quantity = num(j, "quantity");
    l.count    = j.at("count").get<std::int64_t>();
    return l;
}

RevolutXPublicOrderBook RevolutXPublicOrderBook::from_json(const json& j) {
    const json& data = j.at("data");
    const json& meta = j.at("metadata");
    RevolutXPublicOrderBook b;
    b.asks      = list_of<RevolutXPublicBookLevel>(data, "asks");
    b.bids      = list_of<RevolutXPublicBookLevel>(data, "bids");
    b.region    = meta.at("region").get<std::string>();
    b.timestamp = meta.at("timestamp").get<std::int64_t>();
    return b;
}

HttpRequest RevolutXPublicOrderBookRequest::build() const {
    Query q;
    q.add("limit", limit);
    q.add("region", region);
    return get(make_path(API_2, "/public/order-book", required(symbol, "RevolutXPublicOrderBookRequest", "symbol")),
               q.take());
}

// ── GET /api/1.0/public/tickers ──────────────────────────────────────────────

HttpRequest RevolutXPublicTickersRequest::build() const {
    Query q;
    q.add_list("symbols", symbols);
    q.add("region", region);
    return get(make_path(API_1, "/public/tickers"), q.take());
}

// ── GET /api/1.0/public/candles/{symbol} ─────────────────────────────────────

HttpRequest RevolutXPublicCandlesRequest::build() const {
    Query q;
    q.add("interval", interval);
    q.add("since", since);
    q.add("until", until);
    q.add("region", region);
    return get(make_path(API_1, "/public/candles", required(symbol, "RevolutXPublicCandlesRequest", "symbol")), q.take());
}

// ── GET /api/1.0/public/trades/all ───────────────────────────────────────────

RevolutXPublicTrade RevolutXPublicTrade::from_json(const json& j) {
    RevolutXPublicTrade t;
    t.id        = j.at("id").get<std::string>();
    t.symbol    = j.at("symbol").get<std::string>();
    t.price     = num(j, "price");
    t.quantity  = num(j, "quantity");
    t.side      = revolutx_side_from_string(j.at("side").get_ref<const std::string&>());
    t.timestamp = j.at("timestamp").get<std::int64_t>();
    t.region    = j.at("region").get<std::string>();
    return t;
}

RevolutXPublicTrades RevolutXPublicTrades::from_json(const json& j) {
    const json& meta = j.at("metadata");
    RevolutXPublicTrades r;
    r.trades      = list_of<RevolutXPublicTrade>(j, "data");
    r.timestamp   = meta.at("timestamp").get<std::int64_t>();
    r.next_cursor = opt_text(meta, "next_cursor");
    return r;
}

HttpRequest RevolutXPublicTradesRequest::build() const {
    Query q;
    q.add("symbol", symbol);
    q.add("start_date", start_date);
    q.add("end_date", end_date);
    q.add("cursor", cursor);
    q.add("limit", limit);
    q.add("region", region);
    return get(make_path(API_1, "/public/trades/all"), q.take());
}

// ── GET /api/1.0/public/configuration/currencies and .../pairs ───────────────

HttpRequest RevolutXPublicCurrenciesRequest::build() const {
    Query q;
    q.add("region", region);
    return get(make_path(API_1, "/public/configuration/currencies"), q.take());
}

HttpRequest RevolutXPublicPairsRequest::build() const {
    Query q;
    q.add("region", region);
    return get(make_path(API_1, "/public/configuration/pairs"), q.take());
}

} // namespace exchange::revolutx::rest
