// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/kraken/types.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace exchange::kraken {

namespace {

// The value at `key`, or nothing when the object has no such key or holds null there: Kraken documents some fields as
// nullable, and get<>() throws on null.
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

} // namespace

// ── to_string / from_string for Kraken-specific enums ────────────────────────

std::string to_string(PriceType v) {
    switch (v) {
        case PriceType::Static: return "static";
        case PriceType::Pct:    return "pct";
        case PriceType::Quote:  return "quote";
    }
    throw std::invalid_argument("Unknown PriceType");
}
PriceType price_type_from_string(const std::string& s) {
    if (s == "static") return PriceType::Static;
    if (s == "pct")    return PriceType::Pct;
    if (s == "quote")  return PriceType::Quote;
    throw std::invalid_argument("Unknown price_type: " + s);
}

std::string to_string(TriggerReference v) {
    return v == TriggerReference::Index ? "index" : "last";
}
TriggerReference trigger_ref_from_string(const std::string& s) {
    if (s == "index") return TriggerReference::Index;
    if (s == "last")  return TriggerReference::Last;
    throw std::invalid_argument("Unknown trigger reference: " + s);
}

std::string to_string(StpType v) {
    switch (v) {
        case StpType::CancelNewest: return "cancel_newest";
        case StpType::CancelOldest: return "cancel_oldest";
        case StpType::CancelBoth:   return "cancel_both";
    }
    throw std::invalid_argument("Unknown StpType");
}
StpType stp_type_from_string(const std::string& s) {
    if (s == "cancel_newest") return StpType::CancelNewest;
    if (s == "cancel_oldest") return StpType::CancelOldest;
    if (s == "cancel_both")   return StpType::CancelBoth;
    throw std::invalid_argument("Unknown StpType: " + s);
}

std::string to_string(FeePreference v) {
    return v == FeePreference::Base ? "base" : "quote";
}
FeePreference fee_preference_from_string(const std::string& s) {
    if (s == "base")  return FeePreference::Base;
    if (s == "quote") return FeePreference::Quote;
    throw std::invalid_argument("Unknown FeePreference: " + s);
}

std::string to_string(RebaseMultiplier v) {
    switch (v) {
        case RebaseMultiplier::Rebased: return "rebased";
        case RebaseMultiplier::Base:    return "base";
    }
    throw std::invalid_argument("Unknown RebaseMultiplier");
}

std::string to_string(AssetClass v) {
    switch (v) {
        case AssetClass::Currency:        return "currency";
        case AssetClass::TokenizedAsset:  return "tokenized_asset";
        case AssetClass::Forex:           return "forex";
        case AssetClass::EquityPair:      return "equity_pair";
        case AssetClass::FuturesContract: return "futures_contract";
        case AssetClass::SyntheticPair:   return "synthetic_pair";
        case AssetClass::ExternalPair:    return "external_pair";
    }
    throw std::invalid_argument("Unknown AssetClass");
}

std::string kraken_ws_execution_venue_to_string(ExecutionVenue v) {
    switch (v) {
        case ExecutionVenue::International:     return "international";
        case ExecutionVenue::BitnomialExchange: return "bitnomial-exchange";
    }
    throw std::invalid_argument("Unknown ExecutionVenue");
}

std::string kraken_rest_execution_venue_to_string(ExecutionVenue v) {
    switch (v) {
        case ExecutionVenue::International:     return "international";
        case ExecutionVenue::BitnomialExchange: return "bitnomial_exchange";
    }
    throw std::invalid_argument("Unknown ExecutionVenue");
}

// Kraken wire format uses different strings for OrderType than common/types.hpp.
std::string kraken_order_type_to_string(OrderType v) {
    switch (v) {
        case OrderType::Limit:             return "limit";
        case OrderType::Market:            return "market";
        case OrderType::Iceberg:           return "iceberg";
        case OrderType::StopLoss:          return "stop-loss";
        case OrderType::StopLossLimit:     return "stop-loss-limit";
        case OrderType::TakeProfit:        return "take-profit";
        case OrderType::TakeProfitLimit:   return "take-profit-limit";
        case OrderType::TrailingStop:      return "trailing-stop";
        case OrderType::TrailingStopLimit: return "trailing-stop-limit";
        case OrderType::SettlePosition:    return "settle-position";
    }
    throw std::invalid_argument("Unknown OrderType");
}

OrderType kraken_order_type_from_string(const std::string& s) {
    if (s == "limit")               return OrderType::Limit;
    if (s == "market")              return OrderType::Market;
    if (s == "iceberg")             return OrderType::Iceberg;
    if (s == "stop-loss")           return OrderType::StopLoss;
    if (s == "stop-loss-limit")     return OrderType::StopLossLimit;
    if (s == "take-profit")         return OrderType::TakeProfit;
    if (s == "take-profit-limit")   return OrderType::TakeProfitLimit;
    if (s == "trailing-stop")       return OrderType::TrailingStop;
    if (s == "trailing-stop-limit") return OrderType::TrailingStopLimit;
    if (s == "settle-position")     return OrderType::SettlePosition;
    throw std::invalid_argument("Unknown order_type: " + s);
}

std::string kraken_tif_to_string(TimeInForce v) {
    switch (v) {
        case TimeInForce::GTC: return "gtc";
        case TimeInForce::GTD: return "gtd";
        case TimeInForce::IOC: return "ioc";
        case TimeInForce::FOK: return "fok";   // add_order: "Available for limit orders only"
    }
    throw std::invalid_argument("Unknown TimeInForce");
}

TimeInForce kraken_tif_from_string(const std::string& s) {
    if (s == "gtc") return TimeInForce::GTC;
    if (s == "gtd") return TimeInForce::GTD;
    if (s == "ioc") return TimeInForce::IOC;
    if (s == "fok") return TimeInForce::FOK;
    throw std::invalid_argument("Unknown time_in_force: " + s);
}

std::string kraken_rest_tif_to_string(TimeInForce v) {
    switch (v) {
        case TimeInForce::GTC: return "GTC";
        case TimeInForce::GTD: return "GTD";
        case TimeInForce::IOC: return "IOC";
        case TimeInForce::FOK: return "FOK";
    }
    throw std::invalid_argument("Unknown TimeInForce");
}

std::string kraken_rest_stp_type_to_string(StpType v) {
    switch (v) {
        case StpType::CancelNewest: return "cancel-newest";
        case StpType::CancelOldest: return "cancel-oldest";
        case StpType::CancelBoth:   return "cancel-both";
    }
    throw std::invalid_argument("Unknown StpType");
}

// ── Triggers ─────────────────────────────────────────────────────────────────

json Triggers::to_json() const {
    json j;
    j["price"] = price.to_json();
    if (reference)  j["reference"]  = to_string(*reference);
    if (price_type) j["price_type"] = to_string(*price_type);
    return j;
}
Triggers Triggers::from_json(const json& j) {
    Triggers t;
    t.price = TickPrice::from_json(j.at("price"));
    if (j.contains("reference"))  t.reference  = trigger_ref_from_string(j["reference"].get<std::string>());
    if (j.contains("price_type")) t.price_type = price_type_from_string(j["price_type"].get<std::string>());
    return t;
}

// ── Conditional ──────────────────────────────────────────────────────────────

json Conditional::to_json() const {
    json j;
    if (order_type)         j["order_type"]         = kraken_order_type_to_string(*order_type);
    if (limit_price)        j["limit_price"]        = limit_price->to_json();
    if (limit_price_type)   j["limit_price_type"]   = to_string(*limit_price_type);
    if (trigger_price)      j["trigger_price"]      = trigger_price->to_json();
    if (trigger_price_type) j["trigger_price_type"] = to_string(*trigger_price_type);
    return j;
}
Conditional Conditional::from_json(const json& j) {
    Conditional c;
    if (j.contains("order_type"))         c.order_type         = kraken_order_type_from_string(j["order_type"].get<std::string>());
    if (j.contains("limit_price"))        c.limit_price        = TickPrice::from_json(j["limit_price"]);
    if (j.contains("limit_price_type"))   c.limit_price_type   = price_type_from_string(j["limit_price_type"].get<std::string>());
    if (j.contains("trigger_price"))      c.trigger_price      = TickPrice::from_json(j["trigger_price"]);
    if (j.contains("trigger_price_type")) c.trigger_price_type = price_type_from_string(j["trigger_price_type"].get<std::string>());
    return c;
}

// ── OrderParams ──────────────────────────────────────────────────────────────

json OrderParams::to_json() const {
    json j;
    j["order_type"] = kraken_order_type_to_string(order_type);
    j["side"]       = to_string(side);
    j["order_qty"]  = order_qty;

    if (limit_price)      j["limit_price"]      = limit_price->to_json();
    if (limit_price_type) j["limit_price_type"] = to_string(*limit_price_type);
    if (triggers)         j["triggers"]         = triggers->to_json();
    if (conditional)      j["conditional"]      = conditional->to_json();
    if (time_in_force)    j["time_in_force"]    = kraken_tif_to_string(*time_in_force);
    if (margin)           j["margin"]           = *margin;
    if (post_only)        j["post_only"]        = *post_only;
    if (reduce_only)      j["reduce_only"]      = *reduce_only;
    if (effective_time)   j["effective_time"]   = *effective_time;
    if (expire_time)      j["expire_time"]      = *expire_time;
    if (cl_ord_id)        j["cl_ord_id"]        = *cl_ord_id;
    if (order_userref)    j["order_userref"]    = *order_userref;
    if (display_qty)      j["display_qty"]      = *display_qty;
    if (fee_preference)   j["fee_preference"]   = to_string(*fee_preference);
    if (stp_type)         j["stp_type"]         = to_string(*stp_type);
    if (cash_order_qty)   j["cash_order_qty"]   = *cash_order_qty;
    if (sender_sub_id)    j["sender_sub_id"]    = *sender_sub_id;
    return j;
}

OrderParams OrderParams::from_json(const json& j) {
    OrderParams p;
    if (j.contains("order_type"))  p.order_type = kraken_order_type_from_string(j["order_type"].get<std::string>());
    if (j.contains("side"))        p.side       = side_from_string(j["side"].get<std::string>());
    if (j.contains("order_qty"))   p.order_qty  = j["order_qty"].get<double>();

    if (j.contains("limit_price"))      p.limit_price      = TickPrice::from_json(j["limit_price"]);
    if (j.contains("limit_price_type")) p.limit_price_type = price_type_from_string(j["limit_price_type"].get<std::string>());
    if (j.contains("triggers"))         p.triggers         = Triggers::from_json(j["triggers"]);
    if (j.contains("conditional"))      p.conditional      = Conditional::from_json(j["conditional"]);
    if (j.contains("time_in_force"))    p.time_in_force    = kraken_tif_from_string(j["time_in_force"].get<std::string>());
    if (j.contains("margin"))           p.margin           = j["margin"].get<bool>();
    if (j.contains("post_only"))        p.post_only        = j["post_only"].get<bool>();
    if (j.contains("reduce_only"))      p.reduce_only      = j["reduce_only"].get<bool>();
    if (j.contains("effective_time"))   p.effective_time   = j["effective_time"].get<std::string>();
    if (j.contains("expire_time"))      p.expire_time      = j["expire_time"].get<std::string>();
    if (j.contains("cl_ord_id"))        p.cl_ord_id        = j["cl_ord_id"].get<std::string>();
    if (j.contains("order_userref"))    p.order_userref    = j["order_userref"].get<int64_t>();
    if (j.contains("display_qty"))      p.display_qty      = j["display_qty"].get<double>();
    if (j.contains("fee_preference"))   p.fee_preference   = fee_preference_from_string(j["fee_preference"].get<std::string>());
    if (j.contains("stp_type"))         p.stp_type         = stp_type_from_string(j["stp_type"].get<std::string>());
    if (j.contains("cash_order_qty"))   p.cash_order_qty   = j["cash_order_qty"].get<double>();
    if (j.contains("sender_sub_id"))    p.sender_sub_id    = j["sender_sub_id"].get<std::string>();
    return p;
}

// ── OrderDescription ─────────────────────────────────────────────────────────

OrderDescription OrderDescription::from_json(const json& j) {
    OrderDescription d;
    d.pair     = j.value("pair", "");
    d.price    = j.value("price", "");
    d.price2   = j.value("price2", "");
    d.leverage = j.value("leverage", "");
    d.order    = j.value("order", "");
    d.close    = j.value("close", "");
    if (j.contains("type"))      d.side       = side_from_string(j["type"].get<std::string>());
    if (j.contains("ordertype")) d.order_type = kraken_order_type_from_string(j["ordertype"].get<std::string>());
    d.aclass = get_nullable<std::string>(j, "aclass");
    return d;
}

// ── OrderInfo ────────────────────────────────────────────────────────────────

OrderInfo OrderInfo::from_json(const json& j, const std::string& id) {
    OrderInfo o;
    o.txid      = id;
    o.vol       = std::stod(j.value("vol", "0"));
    o.vol_exec  = std::stod(j.value("vol_exec", "0"));
    o.cost      = std::stod(j.value("cost", "0"));
    o.fee       = std::stod(j.value("fee", "0"));
    o.price     = std::stod(j.value("price", "0"));
    o.stopprice = std::stod(j.value("stopprice", "0"));
    o.limitprice= std::stod(j.value("limitprice", "0"));
    o.misc      = j.value("misc", "");
    o.oflags    = j.value("oflags", "");
    if (j.contains("status"))   o.status  = order_status_from_string(j["status"].get<std::string>());
    if (j.contains("descr"))    o.descr   = OrderDescription::from_json(j["descr"]);
    o.userref = get_nullable<int64_t>(j, "userref");
    if (j.contains("opentm"))   o.opentm  = j["opentm"].get<double>();
    if (j.contains("closetm"))  o.closetm = j["closetm"].get<double>();
    if (j.contains("starttm"))  o.starttm = j["starttm"].get<double>();
    if (j.contains("expiretm")) o.expiretm= j["expiretm"].get<double>();
    o.reason  = get_nullable<std::string>(j, "reason");
    if (j.contains("trades"))   o.trades  = j["trades"].get<std::vector<std::string>>();
    o.refid            = get_nullable<std::string>(j, "refid");
    o.cl_ord_id        = get_nullable<std::string>(j, "cl_ord_id");
    if (const auto tif = get_nullable<std::string>(j, "time_in_force")) {
        std::string lower = *tif;
        std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        o.time_in_force = kraken_tif_from_string(lower);
    }
    o.displayvol       = get_decimal(j, "displayvol");
    o.displayvolremain = get_decimal(j, "displayvolremain");
    o.ext_ord_id       = get_nullable<std::string>(j, "ext_ord_id");
    o.link_id          = get_nullable<std::string>(j, "link_id");
    o.reduce_only      = get_nullable<bool>(j, "reduce_only");
    if (const auto trigger = get_nullable<std::string>(j, "trigger")) o.trigger = trigger_ref_from_string(*trigger);
    o.margin           = get_nullable<bool>(j, "margin");
    o.sender_sub_id    = get_nullable<std::string>(j, "sender_sub_id");
    return o;
}

// ── TradeInfo ────────────────────────────────────────────────────────────────

TradeInfo TradeInfo::from_json(const json& j, const std::string& id) {
    TradeInfo t;
    t.txid      = id;
    t.ordertxid = j.value("ordertxid", "");
    t.pair      = j.value("pair", "");
    t.time      = j.value("time", 0.0);
    t.price     = std::stod(j.value("price", "0"));
    t.cost      = std::stod(j.value("cost", "0"));
    t.fee       = std::stod(j.value("fee", "0"));
    t.vol       = std::stod(j.value("vol", "0"));
    t.margin    = std::stod(j.value("margin", "0"));
    t.misc      = j.value("misc", "");
    if (j.contains("type"))      t.type      = side_from_string(j["type"].get<std::string>());
    if (j.contains("ordertype")) t.ordertype = kraken_order_type_from_string(j["ordertype"].get<std::string>());
    if (j.contains("posstatus")) t.posstatus = j["posstatus"].get<std::string>();
    if (j.contains("cprice"))    t.cprice    = std::stod(j["cprice"].get<std::string>());
    if (j.contains("ccost"))     t.ccost     = std::stod(j["ccost"].get<std::string>());
    if (j.contains("cfee"))      t.cfee      = std::stod(j["cfee"].get<std::string>());
    if (j.contains("cvol"))      t.cvol      = std::stod(j["cvol"].get<std::string>());
    if (j.contains("cmargin"))   t.cmargin   = std::stod(j["cmargin"].get<std::string>());
    if (j.contains("net"))       t.net       = std::stod(j["net"].get<std::string>());
    t.postxid        = get_nullable<std::string>(j, "postxid");
    t.leverage       = get_nullable<std::string>(j, "leverage");
    t.ledgers        = get_nullable<std::vector<std::string>>(j, "ledgers");
    t.trade_id       = get_nullable<int64_t>(j, "trade_id");
    t.maker          = get_nullable<bool>(j, "maker");
    t.aclass         = get_nullable<std::string>(j, "aclass");
    t.ext_exec_id    = get_nullable<std::string>(j, "ext_exec_id");
    t.tradeordertype = get_nullable<std::string>(j, "tradeordertype");
    t.trades         = get_nullable<std::vector<std::string>>(j, "trades");
    return t;
}

// ── LedgerEntry ──────────────────────────────────────────────────────────────

LedgerEntry LedgerEntry::from_json(const json& j, const std::string& id) {
    LedgerEntry e;
    e.txid    = id;
    e.refid   = j.value("refid", "");
    e.time    = j.value("time", 0.0);
    e.type    = j.value("type", "");
    e.subtype = j.value("subtype", "");
    e.aclass  = j.value("aclass", "");
    e.asset   = j.value("asset", "");
    e.amount  = std::stod(j.value("amount", "0"));
    e.fee     = std::stod(j.value("fee", "0"));
    e.balance = std::stod(j.value("balance", "0"));
    e.amount_token = get_nullable<std::string>(j, "amount_token");
    return e;
}

// ── Maintenance windows and incidents ───────────────────────────────────────

MaintenanceWindow MaintenanceWindow::from_json(const json& j) {
    MaintenanceWindow w;
    w.event_id           = j.value("event_id", int64_t{0});
    w.title              = j.value("title", "");
    w.expected_start_utc = j.value("expected_start_utc", "");
    w.expected_end_utc   = get_nullable<std::string>(j, "expected_end_utc");
    w.time_to_start_s    = j.value("time_to_start_s", int64_t{0});
    w.phase              = j.value("phase", "");
    if (j.contains("affected_services")) w.affected_services = j["affected_services"].get<std::vector<std::string>>();
    w.order_submission   = j.value("order_submission", "");
    w.recommended_action = j.value("recommended_action", "");
    w.cancel_before_utc  = get_nullable<std::string>(j, "cancel_before_utc");
    w.source_url         = j.value("source_url", "");
    return w;
}

IncidentStep IncidentStep::from_json(const json& j) {
    IncidentStep s;
    if (j.contains("applies_to")) s.applies_to = j["applies_to"].get<std::vector<std::string>>();
    s.type            = j.value("type", "");
    s.expected_at_utc = j.value("expected_at_utc", "");
    return s;
}

Incident Incident::from_json(const json& j) {
    Incident i;
    i.event_id        = j.value("event_id", int64_t{0});
    i.title           = j.value("title", "");
    i.incident_status = j.value("incident_status", "");
    i.impact          = j.value("impact", "");
    if (j.contains("affected_services")) i.affected_services = j["affected_services"].get<std::vector<std::string>>();
    i.started_at_utc  = j.value("started_at_utc", "");
    if (j.contains("next_steps")) {
        i.next_steps.reserve(j["next_steps"].size());
        for (const auto& step : j["next_steps"]) i.next_steps.push_back(IncidentStep::from_json(step));
    }
    i.source_url      = j.value("source_url", "");
    return i;
}

std::optional<std::chrono::milliseconds> kraken_retry_after(const exchange::rest::HttpResponse& response) {
    return exchange::rest::retry_after(response, std::chrono::seconds{1});
}

} // namespace exchange::kraken
