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
#include <variant>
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

// A copy of `value`, or an exception naming the field of the request type that must be set.
std::string required(const std::string& value, const std::string_view request, const std::string_view field) {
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

// The side of a private order-book level: the venue writes a bid as "BUYI".
Side level_side(const std::string_view s) {
    if (s == "BUYI") return Side::Buy;
    if (s == "SELL") return Side::Sell;
    std::string msg = "Unknown Revolut X order-book side: ";
    msg.append(s);
    throw std::invalid_argument(msg);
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

// j[key] through T::from_json when it is present and not null.
template<typename T>
std::optional<T> opt_object(const json& j, const std::string_view key) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::nullopt;
    return T::from_json(*it);
}

std::vector<RevolutXExecutionInstruction> instructions_of(const json& j) {
    const json& rows = j.at("execution_instructions");
    std::vector<RevolutXExecutionInstruction> out;
    out.reserve(rows.size());
    for (const auto& row : rows)
        out.push_back(revolutx_execution_instruction_from_string(row.get_ref<const std::string&>()));
    return out;
}

// The wire strings of `values`, for a comma-separated filter.
template<typename T, typename ToString>
std::vector<std::string> wire_strings(const std::vector<T>& values, ToString to_string) {
    std::vector<std::string> out;
    out.reserve(values.size());
    for (const T v : values) out.emplace_back(to_string(v));
    return out;
}

[[noreturn]] void refuse(const std::string_view field, const std::string_view why) {
    std::string msg = "RevolutXPlaceOrderRequest: ";
    msg.append(field).append(" ").append(why);
    throw std::invalid_argument(msg);
}

// base_size or quote_size into `config`: exactly one must be set, and not to "".
void put_size(json& config, const std::string_view configuration,
              const std::optional<std::string>& base_size, const std::optional<std::string>& quote_size) {
    if (base_size.has_value() == quote_size.has_value()) {
        std::string field(configuration);
        field.append(".base_size / ").append(configuration).append(".quote_size:");
        refuse(field, base_size.has_value() ? "both are set, and the venue takes exactly one"
                                            : "neither is set, and the venue takes exactly one");
    }
    const bool         base  = base_size.has_value();
    const std::string& value = base ? *base_size : *quote_size;
    if (value.empty()) {
        std::string field(configuration);
        field.append(base ? ".base_size" : ".quote_size");
        refuse(field, "is empty");
    }
    config[base ? "base_size" : "quote_size"] = value;
}

// A copy of a required decimal string of the order: not "".
std::string order_text(const std::string& value, const std::string_view field) {
    if (value.empty()) refuse(field, "is required and is empty");
    return value;
}

json leg_json(const RevolutXTpslLeg& leg, const std::string_view field) {
    json j;
    std::string trigger(field);
    trigger.append(".trigger_price");
    j["trigger_price"] = order_text(leg.trigger_price, trigger);
    if (leg.limit_price.has_value()) j["limit_price"] = *leg.limit_price;
    return j;
}

// {"limit": {...}} and its three siblings: one function per alternative of the variant.
struct ConfigurationJson {
    json operator()(const RevolutXLimitOrder& o) const {
        json c;
        c["price"] = order_text(o.price, "limit.price");
        put_size(c, "limit", o.base_size, o.quote_size);
        if (o.time_in_force.has_value()) {
            if (*o.time_in_force != TimeInForce::GTC && *o.time_in_force != TimeInForce::IOC)
                refuse("limit.time_in_force", "must be GTC or IOC");
            c["time_in_force"] = revolutx_tif_to_string(*o.time_in_force);
        }
        if (o.execution_instructions.has_value()) {
            json list = json::array();
            for (const auto i : *o.execution_instructions) list.push_back(revolutx_execution_instruction_to_string(i));
            c["execution_instructions"] = std::move(list);
        }
        return json{{"limit", std::move(c)}};
    }
    json operator()(const RevolutXMarketOrder& o) const {
        json c;
        put_size(c, "market", o.base_size, o.quote_size);
        return json{{"market", std::move(c)}};
    }
    json operator()(const RevolutXConditionalOrder& o) const {
        json c;
        put_size(c, "conditional", o.base_size, o.quote_size);
        c["trigger_price"] = order_text(o.trigger_price, "conditional.trigger_price");
        if (o.limit_price.has_value()) c["limit_price"] = *o.limit_price;
        return json{{"conditional", std::move(c)}};
    }
    json operator()(const RevolutXTpslOrder& o) const {
        if (!o.take_profit.has_value() && !o.stop_loss.has_value())
            refuse("tpsl.take_profit / tpsl.stop_loss:", "neither is set, and the venue takes at least one");
        json c;
        c["base_size"] = order_text(o.base_size, "tpsl.base_size");
        if (o.take_profit.has_value()) c["take_profit"] = leg_json(*o.take_profit, "tpsl.take_profit");
        if (o.stop_loss.has_value()) c["stop_loss"] = leg_json(*o.stop_loss, "tpsl.stop_loss");
        return json{{"tpsl", std::move(c)}};
    }
};

HttpRequest del(std::string path) {
    HttpRequest r;
    r.method = HttpRequest::Method::DELETE;
    r.path   = std::move(path);
    return r;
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

// ── GET /api/1.0/balances ────────────────────────────────────────────────────

RevolutXBalance RevolutXBalance::from_json(const json& j) {
    RevolutXBalance b;
    b.currency  = j.at("currency").get<std::string>();
    b.available = num(j, "available");
    b.reserved  = num(j, "reserved");
    b.total     = num(j, "total");
    b.staked    = opt_num(j, "staked");
    return b;
}

RevolutXBalances RevolutXBalances::from_json(const json& j) {
    if (!j.is_array()) throw std::invalid_argument("Revolut X balances: the body is not a JSON array");
    RevolutXBalances r;
    r.balances.reserve(j.size());
    for (const auto& row : j) r.balances.push_back(RevolutXBalance::from_json(row));
    return r;
}

HttpRequest RevolutXBalancesRequest::build() const {
    return get(make_path(API_1, "/balances"));
}

// ── GET /api/1.0/configuration/currencies and .../pairs ──────────────────────

HttpRequest RevolutXCurrenciesRequest::build() const {
    return get(make_path(API_1, "/configuration/currencies"));
}

HttpRequest RevolutXPairsRequest::build() const {
    return get(make_path(API_1, "/configuration/pairs"));
}

// ── GET /api/1.0/configuration/fees/tiers ────────────────────────────────────

RevolutXFeeTier RevolutXFeeTier::from_json(const json& j) {
    RevolutXFeeTier t;
    t.tier        = j.at("tier").get<int>();
    t.volume_from = num(j, "volume_from");
    t.volume_to   = opt_num(j, "volume_to");
    t.maker_fee   = num(j, "maker_fee");
    t.taker_fee   = num(j, "taker_fee");
    return t;
}

RevolutXFeeTierGroup RevolutXFeeTierGroup::from_json(const json& j) {
    RevolutXFeeTierGroup g;
    g.type = j.at("type").get<std::string>();
    if (const json& tier = j.at("current_tier"); !tier.is_null()) g.current_tier = tier.get<int>();
    g.currency = j.at("currency").get<std::string>();
    g.tiers    = list_of<RevolutXFeeTier>(j, "tiers");
    return g;
}

RevolutXFeeTiers RevolutXFeeTiers::from_json(const json& j) {
    RevolutXFeeTiers r;
    r.groups    = list_of<RevolutXFeeTierGroup>(j, "data");
    r.timestamp = j.at("metadata").at("timestamp").get<std::int64_t>();
    return r;
}

HttpRequest RevolutXFeeTiersRequest::build() const {
    return get(make_path(API_1, "/configuration/fees/tiers"));
}

// ── GET /api/1.0/order-book/{symbol} ─────────────────────────────────────────

RevolutXOrderBookLevel RevolutXOrderBookLevel::from_json(const json& j) {
    RevolutXOrderBookLevel l;
    l.asset_id          = j.at("aid").get<std::string>();
    l.asset_name        = j.at("anm").get<std::string>();
    l.side              = level_side(j.at("s").get_ref<const std::string&>());
    l.price             = num(j, "p");
    l.price_currency    = j.at("pc").get<std::string>();
    l.price_notation    = j.at("pn").get<std::string>();
    l.quantity          = num(j, "q");
    l.quantity_currency = j.at("qc").get<std::string>();
    l.quantity_notation = j.at("qn").get<std::string>();
    l.venue             = j.at("ve").get<std::string>();
    l.orders            = std::stoll(j.at("no").get<std::string>());
    l.trading_system    = j.at("ts").get<std::string>();
    l.published         = j.at("pdt").get<std::int64_t>();
    return l;
}

RevolutXOrderBook RevolutXOrderBook::from_json(const json& j) {
    const json& data = j.at("data");
    RevolutXOrderBook b;
    b.asks      = list_of<RevolutXOrderBookLevel>(data, "asks");
    b.bids      = list_of<RevolutXOrderBookLevel>(data, "bids");
    b.timestamp = j.at("metadata").at("timestamp").get<std::int64_t>();
    return b;
}

HttpRequest RevolutXOrderBookRequest::build() const {
    Query q;
    q.add("limit", limit);
    return get(make_path(API_1, "/order-book", required(symbol, "RevolutXOrderBookRequest", "symbol")), q.take());
}

// ── GET /api/1.0/tickers ─────────────────────────────────────────────────────

HttpRequest RevolutXTickersRequest::build() const {
    Query q;
    q.add_list("symbols", symbols);
    return get(make_path(API_1, "/tickers"), q.take());
}

// ── GET /api/1.0/candles/{symbol} ────────────────────────────────────────────

HttpRequest RevolutXCandlesRequest::build() const {
    Query q;
    q.add("interval", interval);
    q.add("since", since);
    q.add("until", until);
    return get(make_path(API_1, "/candles", required(symbol, "RevolutXCandlesRequest", "symbol")), q.take());
}

// ── GET /api/1.0/trades/all/{symbol} ─────────────────────────────────────────

RevolutXTrade RevolutXTrade::from_json(const json& j) {
    RevolutXTrade t;
    t.traded            = j.at("tdt").get<std::int64_t>();
    t.asset_id          = j.at("aid").get<std::string>();
    t.asset_name        = j.at("anm").get<std::string>();
    t.price             = num(j, "p");
    t.price_currency    = j.at("pc").get<std::string>();
    t.price_notation    = j.at("pn").get<std::string>();
    t.quantity          = num(j, "q");
    t.quantity_currency = j.at("qc").get<std::string>();
    t.quantity_notation = j.at("qn").get<std::string>();
    t.venue             = j.at("ve").get<std::string>();
    t.published         = j.at("pdt").get<std::int64_t>();
    t.publication_venue = j.at("vp").get<std::string>();
    t.id                = j.at("tid").get<std::string>();
    return t;
}

RevolutXTrades RevolutXTrades::from_json(const json& j) {
    RevolutXTrades r;
    r.trades = list_of<RevolutXTrade>(j, "data");
    if (const auto meta = j.find("metadata"); meta != j.end()) {
        r.timestamp   = opt_int(*meta, "timestamp");
        r.next_cursor = opt_text(*meta, "next_cursor");
    }
    return r;
}

HttpRequest RevolutXAllTradesRequest::build() const {
    Query q;
    q.add("start_date", start_date);
    q.add("end_date", end_date);
    q.add("cursor", cursor);
    q.add("limit", limit);
    return get(make_path(API_1, "/trades/all", required(symbol, "RevolutXAllTradesRequest", "symbol")), q.take());
}

// ── GET /api/1.0/trades/private/{symbol} ─────────────────────────────────────

HttpRequest RevolutXOwnTradesRequest::build() const {
    Query q;
    q.add("start_date", start_date);
    q.add("end_date", end_date);
    q.add("cursor", cursor);
    q.add("limit", limit);
    return get(make_path(API_1, "/trades/private", required(symbol, "RevolutXOwnTradesRequest", "symbol")), q.take());
}

// ── POST /api/1.0/orders ─────────────────────────────────────────────────────

RevolutXOrderPlacement RevolutXOrderPlacement::from_json(const json& j) {
    const json& data = j.at("data");
    RevolutXOrderPlacement p;
    p.venue_order_id  = data.at("venue_order_id").get<std::string>();
    p.client_order_id = data.at("client_order_id").get<std::string>();
    p.state           = revolutx_order_status_from_string(data.at("state").get_ref<const std::string&>());
    return p;
}

json RevolutXPlaceOrderRequest::to_json() const {
    json j;
    j["client_order_id"]     = order_text(client_order_id, "client_order_id");
    j["symbol"]              = order_text(symbol, "symbol");
    j["side"]                = revolutx_side_to_string(side);
    j["order_configuration"] = std::visit(ConfigurationJson{}, configuration);
    return j;
}

HttpRequest RevolutXPlaceOrderRequest::build() const {
    HttpRequest r;
    r.method = HttpRequest::Method::POST;
    r.path   = make_path(API_1, "/orders");
    r.body   = to_json().dump();
    return r;
}

// ── PUT /api/1.0/orders/{venue_order_id} ─────────────────────────────────────

namespace {

constexpr std::string_view REPLACE_REQUEST = "RevolutXReplaceOrderRequest";

[[noreturn]] void refuse_replacement(const std::string_view field, const std::string_view why) {
    std::string msg(REPLACE_REQUEST);
    msg.append(": ").append(field).append(" ").append(why);
    throw std::invalid_argument(msg);
}

// j[key] = *value when a value is set, which must not be "".
void put_decimal(json& j, const std::string_view key, const std::string_view field, const std::optional<std::string>& value) {
    if (!value.has_value()) return;
    if (value->empty()) refuse_replacement(field, "is set and is empty");
    j[std::string(key)] = *value;
}

// {"trigger_price": ..., "limit_price": ...}: the venue's trigger, for `conditional` and for a leg.
json trigger_json(const RevolutXTpslLeg& trigger, const std::string_view field) {
    std::string name(field);
    name.append(".trigger_price");
    if (trigger.trigger_price.empty()) refuse_replacement(name, "is required and is empty");
    json j;
    j["trigger_price"] = trigger.trigger_price;
    name.assign(field).append(".limit_price");
    put_decimal(j, "limit_price", name, trigger.limit_price);
    return j;
}

// One leg into `body`: no field, null, or the new trigger.
struct LegChangeInto {
    json&            body;
    std::string_view key;
    void operator()(const RevolutXKeepLeg& /*keep*/) const {}
    void operator()(const RevolutXRemoveLeg& /*remove*/) const { body[std::string(key)] = nullptr; }
    void operator()(const RevolutXTpslLeg& leg) const { body[std::string(key)] = trigger_json(leg, key); }
};

} // namespace

json RevolutXReplaceOrderRequest::to_json() const {
    json j;
    j["client_order_id"] = required(client_order_id, REPLACE_REQUEST, "client_order_id");
    put_decimal(j, "base_size", "base_size", base_size);
    put_decimal(j, "quote_size", "quote_size", quote_size);
    put_decimal(j, "price", "price", price);
    if (time_in_force.has_value()) {
        if (*time_in_force != TimeInForce::GTC && *time_in_force != TimeInForce::IOC)
            refuse_replacement("time_in_force", "must be GTC or IOC");
        j["time_in_force"] = revolutx_tif_to_string(*time_in_force);
    }
    if (execution_instructions.has_value()) {
        json list = json::array();
        for (const auto i : *execution_instructions) list.push_back(revolutx_execution_instruction_to_string(i));
        j["execution_instructions"] = std::move(list);
    }
    if (conditional.has_value()) j["conditional"] = trigger_json(*conditional, "conditional");
    if (std::holds_alternative<RevolutXRemoveLeg>(take_profit) && std::holds_alternative<RevolutXRemoveLeg>(stop_loss))
        refuse_replacement("take_profit / stop_loss:", "both are removed, and the venue removes at most one in a request");
    std::visit(LegChangeInto{j, "take_profit"}, take_profit);
    std::visit(LegChangeInto{j, "stop_loss"}, stop_loss);
    return j;
}

HttpRequest RevolutXReplaceOrderRequest::build() const {
    HttpRequest r;
    r.method = HttpRequest::Method::PUT;
    r.path   = make_path(API_1, "/orders", required(venue_order_id, REPLACE_REQUEST, "venue_order_id"));
    r.body   = to_json().dump();
    return r;
}

// ── An order ─────────────────────────────────────────────────────────────────

RevolutXOrderTrigger RevolutXOrderTrigger::from_json(const json& j) {
    RevolutXOrderTrigger t;
    t.trigger_price          = num(j, "trigger_price");
    t.type                   = revolutx_order_type_from_string(j.at("type").get_ref<const std::string&>());
    t.trigger_direction      = revolutx_trigger_direction_from_string(j.at("trigger_direction").get_ref<const std::string&>());
    t.limit_price            = opt_num(j, "limit_price");
    t.time_in_force          = revolutx_tif_from_string(j.at("time_in_force").get_ref<const std::string&>());
    t.execution_instructions = instructions_of(j);
    return t;
}

RevolutXTriggeredBy RevolutXTriggeredBy::from_json(const json& j) {
    RevolutXTriggeredBy t;
    t.reason      = j.at("reason").get<std::string>();
    t.conditional = opt_object<RevolutXOrderTrigger>(j, "conditional");
    t.take_profit = opt_object<RevolutXOrderTrigger>(j, "take_profit");
    t.stop_loss   = opt_object<RevolutXOrderTrigger>(j, "stop_loss");
    return t;
}

RevolutXOnFill RevolutXOnFill::from_json(const json& j) {
    RevolutXOnFill f;
    f.id          = opt_text(j, "id");
    f.take_profit = opt_object<RevolutXOrderTrigger>(j, "take_profit");
    f.stop_loss   = opt_object<RevolutXOrderTrigger>(j, "stop_loss");
    return f;
}

RevolutXOrder RevolutXOrder::from_json(const json& j) {
    RevolutXOrder o;
    o.id                     = j.at("id").get<std::string>();
    o.previous_order_id      = opt_text(j, "previous_order_id");
    o.client_order_id        = j.at("client_order_id").get<std::string>();
    o.symbol                 = j.at("symbol").get<std::string>();
    o.side                   = revolutx_side_from_string(j.at("side").get_ref<const std::string&>());
    o.type                   = revolutx_order_type_from_string(j.at("type").get_ref<const std::string&>());
    o.quantity               = opt_num(j, "quantity");
    o.filled_quantity        = num(j, "filled_quantity");
    o.leaves_quantity        = opt_num(j, "leaves_quantity");
    o.amount                 = opt_num(j, "amount");
    o.filled_amount          = opt_num(j, "filled_amount");
    o.price                  = opt_num(j, "price");
    o.average_fill_price     = opt_num(j, "average_fill_price");
    o.status                 = revolutx_order_status_from_string(j.at("status").get_ref<const std::string&>());
    o.reject_reason          = opt_text(j, "reject_reason");
    o.time_in_force          = revolutx_tif_from_string(j.at("time_in_force").get_ref<const std::string&>());
    o.execution_instructions = instructions_of(j);
    o.conditional            = opt_object<RevolutXOrderTrigger>(j, "conditional");
    o.take_profit            = opt_object<RevolutXOrderTrigger>(j, "take_profit");
    o.stop_loss              = opt_object<RevolutXOrderTrigger>(j, "stop_loss");
    o.total_fee              = opt_num(j, "total_fee");
    o.fee_currency           = opt_text(j, "fee_currency");
    o.triggered_by           = opt_object<RevolutXTriggeredBy>(j, "triggered_by");
    o.on_fill                = opt_object<RevolutXOnFill>(j, "on_fill");
    o.created_date           = j.at("created_date").get<std::int64_t>();
    o.updated_date           = j.at("updated_date").get<std::int64_t>();
    return o;
}

// ── GET /api/1.0/orders/{venue_order_id} ─────────────────────────────────────

RevolutXOrderDetails RevolutXOrderDetails::from_json(const json& j) {
    return RevolutXOrderDetails{RevolutXOrder::from_json(j.at("data"))};
}

HttpRequest RevolutXGetOrderRequest::build() const {
    return get(make_path(API_1, "/orders", required(venue_order_id, "RevolutXGetOrderRequest", "venue_order_id")));
}

// ── GET /api/1.0/orders/active and /orders/historical ────────────────────────

RevolutXOrders RevolutXOrders::from_json(const json& j) {
    const json& meta = j.at("metadata");
    RevolutXOrders r;
    r.orders      = list_of<RevolutXOrder>(j, "data");
    r.timestamp   = meta.at("timestamp").get<std::int64_t>();
    r.next_cursor = opt_text(meta, "next_cursor");
    return r;
}

HttpRequest RevolutXActiveOrdersRequest::build() const {
    Query q;
    q.add_list("symbols", symbols);
    q.add_list("order_states", wire_strings(order_states, revolutx_order_status_to_string));
    q.add_list("order_types", wire_strings(order_types, revolutx_order_type_to_string));
    if (side.has_value()) q.add("side", revolutx_side_to_string(*side));
    q.add("cursor", cursor);
    q.add("limit", limit);
    return get(make_path(API_1, "/orders/active"), q.take());
}

HttpRequest RevolutXHistoricalOrdersRequest::build() const {
    Query q;
    q.add_list("symbols", symbols);
    q.add_list("order_states", wire_strings(order_states, revolutx_order_status_to_string));
    q.add_list("order_types", wire_strings(order_types, revolutx_order_type_to_string));
    q.add("start_date", start_date);
    q.add("end_date", end_date);
    q.add("cursor", cursor);
    q.add("limit", limit);
    return get(make_path(API_1, "/orders/historical"), q.take());
}

// ── GET /api/1.0/orders/fills/{venue_order_id} ───────────────────────────────

HttpRequest RevolutXOrderFillsRequest::build() const {
    return get(make_path(API_1, "/orders/fills", required(venue_order_id, "RevolutXOrderFillsRequest", "venue_order_id")));
}

// ── DELETE /api/1.0/orders/{venue_order_id} and DELETE /api/1.0/orders ───────

RevolutXCancelResult RevolutXCancelResult::from_json(const json& /*j*/) {
    return {};
}

HttpRequest RevolutXCancelOrderRequest::build() const {
    return del(make_path(API_1, "/orders", required(venue_order_id, "RevolutXCancelOrderRequest", "venue_order_id")));
}

HttpRequest RevolutXCancelAllOrdersRequest::build() const {
    return del(make_path(API_1, "/orders"));
}

} // namespace exchange::revolutx::rest
