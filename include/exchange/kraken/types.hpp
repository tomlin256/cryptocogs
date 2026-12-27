// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/kraken/types.hpp
// Kraken-specific types: the enumerations, with a converter for each spelling where REST and WebSocket spell a value
// differently (time in force, self-trade prevention, the execution venue); the order of a WebSocket batch (OrderParams);
// the order, trade and ledger structs of the REST account-data results; and the maintenance and incident structs that the
// REST SystemStatus answer and the WebSocket status channel share. Each follows its page as rest_api.hpp and ws_api.hpp
// say.
//
// The canonical exchange-agnostic enums (Side, OrderType, TimeInForce,
// OrderStatus) live in exchange/common/types.hpp and are pulled in here with
// using declarations so callers need only include this header.
//
// Member/function bodies are defined in src/kraken/types.cpp (non-template) and
// kraken/types.inl (template).
//
// Namespace: exchange::kraken

#include "exchange/common/rest.hpp"
#include "exchange/common/types.hpp"
#include "exchange/common/tick_price.hpp"

#include <nlohmann/json.hpp>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace exchange::kraken {

using json = nlohmann::json;

// ── Re-export canonical exchange enums ───────────────────────────────────────

using exchange::Side;
using exchange::OrderType;
using exchange::TimeInForce;
using exchange::OrderStatus;

// Pull in the to_string / from_string helpers for re-exported types.
using exchange::to_string;
using exchange::side_from_string;
using exchange::order_status_from_string;

// ── Kraken-specific enumerations ─────────────────────────────────────────────

enum class PriceType : std::uint8_t { Static, Pct, Quote };

enum class TriggerReference : std::uint8_t { Index, Last };

enum class StpType : std::uint8_t { CancelNewest, CancelOldest, CancelBoth };

enum class FeePreference : std::uint8_t { Base, Quote };

// Where a pair trades. Kraken spells the second value `bitnomial-exchange` on WebSocket (the instrument channel's page, and
// on 2026-11-29 the public endpoint refused `bitnomial_exchange`) and `bitnomial_exchange` in REST (AssetPairs), so each
// transport has its own converter.
enum class ExecutionVenue : std::uint8_t { International, BitnomialExchange };

// How REST shows xStocks (tokenised equities): in terms of the underlying equity (rebased, the default) or of the tokens
// (base).
enum class RebaseMultiplier : std::uint8_t { Rebased, Base };

// The asset classes that REST parameters name. Each endpoint documents its own subset: AssetPairs' aclass_base and the
// funding requests currency and tokenized_asset, Ticker forex and tokenized_asset, OHLC, Depth, Trades and AddOrder
// tokenized_asset, TradesHistory forex, equity_pair, futures_contract, synthetic_pair and external_pair.
enum class AssetClass : std::uint8_t {
    Currency,
    TokenizedAsset,
    Forex,
    EquityPair,
    FuturesContract,
    SyntheticPair,
    ExternalPair
};

// ── to_string / from_string for Kraken-specific enums (src/kraken/types.cpp) ──

std::string      to_string(PriceType v);
PriceType        price_type_from_string(const std::string& s);

std::string      to_string(TriggerReference v);
TriggerReference trigger_ref_from_string(const std::string& s);

std::string      to_string(StpType v);
StpType          stp_type_from_string(const std::string& s);

std::string      to_string(FeePreference v);
FeePreference    fee_preference_from_string(const std::string& s);

// The WebSocket spelling: "international", "bitnomial-exchange".
std::string      kraken_ws_execution_venue_to_string(ExecutionVenue v);
// The REST spelling: "international", "bitnomial_exchange".
std::string      kraken_rest_execution_venue_to_string(ExecutionVenue v);

std::string      to_string(RebaseMultiplier v);   // "rebased", "base"
std::string      to_string(AssetClass v);         // "currency", "tokenized_asset", "forex", "equity_pair", ...

// Kraken wire format uses different strings for OrderType than common/types.hpp.
std::string      kraken_order_type_to_string(OrderType v);
OrderType        kraken_order_type_from_string(const std::string& s);

// The lower-case spelling, which WebSocket requests and REST orders use: "gtc", "gtd", "ioc", "fok".
std::string      kraken_tif_to_string(TimeInForce v);
TimeInForce      kraken_tif_from_string(const std::string& s);

// The REST request spellings: time in force in upper case ("GTC", "IOC", "GTD", "FOK"), and self-trade prevention with
// hyphens ("cancel-newest", "cancel-oldest", "cancel-both"; the WebSocket ones have underscores).
std::string      kraken_rest_tif_to_string(TimeInForce v);
std::string      kraken_rest_stp_type_to_string(StpType v);

// ── TickPrice — exact decimal price representation ───────────────────────────
//
// TickPrice is exchange-agnostic and now lives in exchange:: (see
// exchange/common/tick_price.hpp). Re-exported here so existing call sites that
// name exchange::kraken::TickPrice — and the kraken::TickPrice compat alias —
// keep resolving unchanged.

using exchange::TickPrice;

// ── Sub-objects shared between REST and WebSocket ─────────────────────────────

struct Triggers {
    TickPrice price{};
    std::optional<TriggerReference> reference;
    std::optional<PriceType>        price_type;

    json            to_json() const;
    static Triggers from_json(const json& j);
};

struct Conditional {
    std::optional<OrderType>  order_type;
    std::optional<TickPrice>  limit_price;
    std::optional<PriceType>  limit_price_type;
    std::optional<TickPrice>  trigger_price;
    std::optional<PriceType>  trigger_price_type;

    json               to_json() const;
    static Conditional from_json(const json& j);
};

// ── Core order parameter block ────────────────────────────────────────────────
//
// One order of a WebSocket batch_add. The batch's symbol, deadline and validate are BatchAddRequest's, at the top level; the
// REST order is rest::RestOrder.

struct OrderParams {
    // Required
    OrderType   order_type{OrderType::Market};
    Side        side{Side::Buy};
    double      order_qty{0.0};

    // Optional pricing
    std::optional<TickPrice> limit_price;
    std::optional<PriceType> limit_price_type;

    // Trigger section
    std::optional<Triggers>   triggers;

    // OTO conditional close
    std::optional<Conditional> conditional;

    // Execution controls
    std::optional<TimeInForce>   time_in_force;
    std::optional<bool>          margin;
    std::optional<bool>          post_only;
    std::optional<bool>          reduce_only;
    std::optional<std::string>   effective_time;
    std::optional<std::string>   expire_time;
    std::optional<std::string>   cl_ord_id;
    std::optional<int64_t>       order_userref;
    std::optional<double>        display_qty;
    std::optional<FeePreference> fee_preference;
    std::optional<StpType>       stp_type;
    std::optional<double>        cash_order_qty;
    std::optional<std::string>   sender_sub_id;

    json               to_json() const;
    static OrderParams from_json(const json& j);
};

// ── Order description ─────────────────────────────────────────────────────────

struct OrderDescription {
    std::string pair;
    Side        side{Side::Buy};
    OrderType   order_type{OrderType::Market};
    std::string price;
    std::string price2;
    std::string leverage;
    std::string order;
    std::string close;
    std::optional<std::string> aclass;

    static OrderDescription from_json(const json& j);
};

// ── Full order info ───────────────────────────────────────────────────────────

// An order of OpenOrders, ClosedOrders or QueryOrders. refid, userref, cl_ord_id and sender_sub_id are documented as
// nullable, and reason is null in the QueryOrders example: each reads null as unset. time_in_force is read in either case
// (REST documents lower case, the executions channel upper case).
struct OrderInfo {
    std::string       txid;
    OrderStatus       status{OrderStatus::Unknown};
    OrderDescription  descr;
    double            vol{0.0};
    double            vol_exec{0.0};
    double            cost{0.0};
    double            fee{0.0};
    double            price{0.0};
    double            stopprice{0.0};
    double            limitprice{0.0};
    std::string       misc;
    std::string       oflags;
    std::optional<int64_t>     userref;
    std::optional<double>      opentm;
    std::optional<double>      closetm;
    std::optional<double>      starttm;
    std::optional<double>      expiretm;
    std::optional<std::string> reason;
    std::optional<std::vector<std::string>> trades;
    std::optional<std::string>      refid;
    std::optional<std::string>      cl_ord_id;
    std::optional<TimeInForce>      time_in_force;
    std::optional<double>           displayvol;
    std::optional<double>           displayvolremain;
    std::optional<std::string>      ext_ord_id;
    std::optional<std::string>      link_id;
    std::optional<bool>             reduce_only;
    std::optional<TriggerReference> trigger;
    std::optional<bool>             margin;
    std::optional<std::string>      sender_sub_id;

    static OrderInfo from_json(const json& j, const std::string& id = "");
};

// ── Trade info ────────────────────────────────────────────────────────────────

struct TradeInfo {
    std::string txid;
    std::string ordertxid;
    std::string pair;
    double      time{0.0};
    Side        type{Side::Buy};
    OrderType   ordertype{OrderType::Market};
    double      price{0.0};
    double      cost{0.0};
    double      fee{0.0};
    double      vol{0.0};
    double      margin{0.0};
    std::string misc;
    std::optional<std::string> posstatus;
    std::optional<double>      cprice;
    std::optional<double>      ccost;
    std::optional<double>      cfee;
    std::optional<double>      cvol;
    std::optional<double>      cmargin;
    std::optional<double>      net;
    std::optional<std::string> postxid;
    std::optional<std::string> leverage;
    std::optional<std::vector<std::string>> ledgers;   // with ledgers=true on the request
    std::optional<int64_t>     trade_id;
    std::optional<bool>        maker;
    std::optional<std::string> aclass;
    std::optional<std::string> ext_exec_id;
    std::optional<std::string> tradeordertype;
    std::optional<std::vector<std::string>> trades;    // the closing trades of a position

    static TradeInfo from_json(const json& j, const std::string& id = "");
};

// ── Ledger entry ──────────────────────────────────────────────────────────────

struct LedgerEntry {
    std::string txid;
    std::string refid;
    double      time{0.0};
    std::string type;
    std::string subtype;
    std::string aclass;
    std::string asset;
    double      amount{0.0};
    double      fee{0.0};
    double      balance{0.0};
    std::optional<std::string> amount_token;   // tokenised assets only: the amount in the token's raw base units

    static LedgerEntry from_json(const json& j, const std::string& id = "");
};

// ── Maintenance windows and incidents ───────────────────────────────────────
//
// The WebSocket status channel and the REST SystemStatus answer document the same two lists, so both read these. Each
// enumeration (a phase, an impact, a service) is kept as the venue's string: the pages list the values, and a value added
// later must not make the whole status unreadable.

// A scheduled maintenance window that is announced or approaching.
struct MaintenanceWindow {
    int64_t                    event_id{0};
    std::string                title;
    std::string                expected_start_utc;   // RFC 3339
    std::optional<std::string> expected_end_utc;     // null until known
    int64_t                    time_to_start_s{0};   // counts down, 0 once the window has started
    std::string                phase;                // announced, reminder_24h, approaching_30m, imminent_5m, ...
    std::vector<std::string>   affected_services;    // spot_ws, spot_rest, spot_fix, spot_trading, futures_ws, ...
    std::string                order_submission;     // allowed, discouraged, blocked, unspecified
    std::string                recommended_action;   // continue, reduce_activity, cancel_open_orders, ...
    std::optional<std::string> cancel_before_utc;    // null when not applicable
    std::string                source_url;           // empty when none was provided

    static MaintenanceWindow from_json(const json& j);
};

// One expected recovery step of an incident.
struct IncidentStep {
    std::vector<std::string> applies_to;
    std::string              type;               // expected_restart, expected_cancel_only, expected_post_only, ...
    std::string              expected_at_utc;    // RFC 3339

    static IncidentStep from_json(const json& j);
};

// An unplanned incident that affects one or more services.
struct Incident {
    int64_t                   event_id{0};
    std::string               title;
    std::string               incident_status;    // investigating, identified, monitoring, unspecified
    std::string               impact;             // none, minor, major, critical, unspecified
    std::vector<std::string>  affected_services;
    std::string               started_at_utc;     // RFC 3339
    std::vector<IncidentStep> next_steps;
    std::string               source_url;         // empty when none was provided

    static Incident from_json(const json& j);
};

// ── Generic REST response envelope ───────────────────────────────────────────

template<typename T>
struct RestResponse {
    std::vector<std::string> errors;
    bool                     ok{false};
    std::optional<T>         result;
    // The status of the HTTP response that this was parsed from, a failure's
    // included. 0 when there was none: the transport threw.
    int http_status{0};
    // How long the venue asked the caller to wait before the next request:
    // the response's Retry-After header, read as seconds. Empty when the
    // response had no such header, or one that is not a number.
    std::optional<std::chrono::milliseconds> retry_after;

    bool               has_error() const;    // defined in kraken/types.inl
    const std::string& first_error() const;  // defined in kraken/types.inl
};

// Helper: parse the outer envelope and call T::from_json(result_node).
// Defined in kraken/types.inl. It is given no HTTP response, so http_status
// stays 0 and retry_after empty.
template<typename T>
RestResponse<T> parse_rest_response(const json& j);

// The delay that a response's Retry-After header asks for. Kraken documents
// no such header (it reports a rate limit as an error text in a 200), so one
// that arrives, from the venue or from a proxy in front of it, is read as
// RFC 9110 has it: a whole number of seconds. Empty when the response has no
// such header, or one that is not a number.
std::optional<std::chrono::milliseconds> kraken_retry_after(const exchange::rest::HttpResponse& response);

// The whole of one HTTP response as a RestResponse<T>, which is what
// KrakenRestClient answers with: the envelope of the body, whatever the
// status, with http_status and retry_after from the response. It does not
// throw for a body that cannot be parsed (a proxy's page): that is a response
// that is not ok, whose one error is "request failed: " and what the parse
// threw, with http_status and retry_after still set. Defined in
// kraken/types.inl.
template<typename T>
RestResponse<T> parse_rest_response(const exchange::rest::HttpResponse& response);

} // namespace exchange::kraken

#include "exchange/kraken/types.inl"
