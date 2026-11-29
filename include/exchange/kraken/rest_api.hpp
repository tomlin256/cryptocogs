// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/kraken/rest_api.hpp
// Kraken Spot REST API – request builders and response parsers.
// All member/function bodies are defined in src/kraken/rest_api.cpp.
//
// Each type follows its endpoint in Kraken's Spot REST OpenAPI document (docs.kraken.com/openapi/spot-rest.yaml, read
// 2026-11-29): a member has the wire name of its parameter or field, an optional member is sent only when it is set, a
// parameter the document marks deprecated is not offered, and a field it documents as nullable reads null as unset. Where
// the document disagrees with itself, the comment at the type says which reading it takes.
//
// Namespace: exchange::kraken::rest

#include "exchange/kraken/auth.hpp"
#include "exchange/kraken/types.hpp"
#include "exchange/common/rest.hpp"

#include <nlohmann/json.hpp>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace exchange::kraken::rest {

using json = nlohmann::json;

// Re-export common scaffold types so callers only need this header.
using exchange::rest::HttpRequest;

// ── Request base classes ──────────────────────────────────────────────────────

// A Kraken public request (no auth needed).
struct PublicRequest {
    virtual ~PublicRequest() = default;
    virtual HttpRequest build() const = 0;
};

// A Kraken private request (signing required).
struct PrivateRequest {
    virtual ~PrivateRequest() = default;
    virtual HttpRequest build(const KrakenCredentials& creds) const = 0;

    // The one-time password, for a key whose action needs two-factor authentication (the authentication guide's "otp
    // payload parameter"; no endpoint of the OpenAPI document lists it). Sent in the body, form or JSON, when it is set.
    std::optional<std::string> otp;

protected:
    // A form-encoded POST of `params` with the next nonce (and the otp, when set), signed. An account_id goes in the query
    // (`?account_id=`), which the signature covers. Defined in src/kraken/rest_api.cpp.
    HttpRequest make_private_request(const std::string& uri_path,
                                     std::map<std::string, std::string> params,
                                     const KrakenCredentials& creds,
                                     const std::optional<std::string>& account_id = std::nullopt) const;

    // The same with a JSON body: for a parameter whose value is a list of objects, which a form cannot carry. The nonce is
    // added as a top-level string, and the otp beside it when set. Defined in src/kraken/rest_api.cpp.
    HttpRequest make_private_json_request(const std::string& uri_path,
                                          json body,
                                          const KrakenCredentials& creds,
                                          const std::optional<std::string>& account_id = std::nullopt) const;
};

// A bound of a time range on ClosedOrders, TradesHistory and Ledgers: a unix timestamp, or the id of an order, a trade or a
// ledger entry ("Starting unix timestamp or order tx ID of results").
using TimeOrId = std::variant<int64_t, std::string>;

// The cursor of a page of results, with with_cursor: next is the token for the next page, and null on the last one.
struct PageCursor {
    std::optional<std::string> next;
};

// Typed bases — link each request type to its response type at compile time.
template<typename R>
struct TypedPublicRequest : PublicRequest {
    using response_type = R;
};

template<typename R>
struct TypedPrivateRequest : PrivateRequest {
    using response_type = R;
};

// ── Forward declarations ──────────────────────────────────────────────────────

struct ServerTime;
struct SystemStatus;
struct AssetInfoResult;
struct AssetPairsResult;
struct TickerResult;
struct OHLCResult;
struct OrderBookResult;
struct RecentTradesResult;
struct AccountBalanceResult;
struct ExtendedBalanceResult;
struct TradeBalance;
struct OpenOrdersResult;
struct ClosedOrdersResult;
struct QueryOrdersResultWrapper;
struct TradesHistoryResult;
struct QueryTradesResultWrapper;
struct OpenPositionsResult;
struct LedgersResult;
struct QueryLedgersResultWrapper;
struct AddOrderResult;
struct AddOrderBatchResult;
struct EditOrderResult;
struct AmendOrderResult;
struct CancelOrderResult;
struct CancelAllResult;
struct CancelAllAfterResult;
struct CancelOrderBatchResult;
struct WebSocketsTokenResult;
struct DepositMethodsResult;
struct DepositAddressesResult;
struct WithdrawResult;
struct CancelWithdrawalResult;
struct CreateSubaccountResult;
struct EarnBoolResult;

// ── MARKET DATA (public) ──────────────────────────────────────────────────────
//
// assetVersion 1 asks for display names: the answer's keys are BTC and BTC/USD where they are XXBT and XXBTZUSD by default,
// and AssetPairs' base, quote and fee_volume_currency follow (altname and wsname do not change). The document supports only
// 1. asset_class is required for a pair that is not a crypto pair: tokenized_asset for xStocks; Ticker takes forex too, and
// with no pair answers every pair of the class.

struct GetServerTimeRequest : TypedPublicRequest<ServerTime> {
    HttpRequest build() const override;
};

struct ServerTime {
    int64_t     unixtime{0};
    std::string rfc1123;
    static ServerTime from_json(const json& j);
};

struct GetSystemStatusRequest : TypedPublicRequest<SystemStatus> {
    HttpRequest build() const override;
};

// The two lists are those of the WebSocket status channel, and are empty when the answer has none.
struct SystemStatus {
    std::string status;      // online, maintenance, cancel_only, post_only
    std::string timestamp;
    std::vector<MaintenanceWindow> upcoming_maintenance;
    std::vector<Incident>          emergency;
    static SystemStatus from_json(const json& j);
};

struct GetAssetInfoRequest : TypedPublicRequest<AssetInfoResult> {
    std::optional<std::vector<std::string>> assets;
    std::optional<std::string>              aclass;         // currency (the default) or tokenized_asset
    std::optional<int32_t>                  assetVersion;

    HttpRequest build() const override;
};

// margin_rate is a number in the document and a string in the answers of 2026-11-29: either is read. status is the venue's
// string (enabled, deposit_only, withdrawal_only, funding_temporarily_disabled).
struct AssetInfo {
    std::string aclass;
    std::string altname;
    int         decimals{0};
    int         display_decimals{0};
    std::optional<double>      collateral_value;
    std::optional<std::string> status;
    std::optional<double>      margin_rate;
    static AssetInfo from_json(const json& j);
};

struct AssetInfoResult {
    std::map<std::string, AssetInfo> assets;
    static AssetInfoResult from_json(const json& j);
};

// execution_venues is sent as execution_venue, a comma list in the REST spelling (bitnomial_exchange; the venue refuses the
// WebSocket's bitnomial-exchange). country_code, an ISO 3166-1 alpha-2 code, keeps the pairs available there. aclass_base is
// currency by default, so an xStock's pair is found only with tokenized_asset.
struct GetAssetPairsRequest : TypedPublicRequest<AssetPairsResult> {
    std::optional<std::vector<std::string>> pairs;
    std::optional<std::string>              info;           // info (the default), leverage, fees or margin
    std::optional<int32_t>                  assetVersion;
    std::optional<AssetClass>               aclass_base;    // currency (the default) or tokenized_asset
    std::optional<std::string>              country_code;
    std::optional<std::vector<ExecutionVenue>> execution_venues;

    HttpRequest build() const override;
};

// The document's fields, less lot, fees and fees_maker (deprecated; fees and fees_maker are always empty). The enumerations
// are the venue's strings, so that a value added later does not make the whole answer unreadable: aclass_base and
// aclass_quote (currency, tokenized_asset), execution_venue (international, bitnomial_exchange), status (online,
// cancel_only, post_only, limit_only, reduce_only). info=leverage, fees or margin answers a subset of the fields, so each
// field added here is optional.
struct AssetPairInfo {
    std::string altname;
    std::string wsname;
    std::string base;
    std::string quote;
    int         pair_decimals{0};
    int         lot_decimals{0};
    double      ordermin{0.0};
    double      costmin{0.0};
    std::optional<std::string>      aclass_base;
    std::optional<std::string>      aclass_quote;
    std::optional<std::string>      execution_venue;
    std::optional<int>              cost_decimals;
    std::optional<int>              lot_multiplier;
    std::optional<std::vector<int>> leverage_buy;
    std::optional<std::vector<int>> leverage_sell;
    std::optional<std::string>      fee_volume_currency;
    std::optional<int>              margin_call;
    std::optional<int>              margin_stop;
    std::optional<double>           tick_size;
    std::optional<std::string>      status;
    std::optional<int>              long_position_limit;
    std::optional<int>              short_position_limit;

    static AssetPairInfo from_json(const json& j);
};

struct AssetPairsResult {
    std::map<std::string, AssetPairInfo> pairs;
    static AssetPairsResult from_json(const json& j);
};

struct GetTickerRequest : TypedPublicRequest<TickerResult> {
    std::optional<std::vector<std::string>> pairs;
    std::optional<int32_t>                  assetVersion;
    std::optional<AssetClass>               asset_class;    // tokenized_asset or forex

    HttpRequest build() const override;
};

// a and b are [price, whole lot volume, lot volume], c is [price, lot volume].
struct TickerInfo {
    double ask{0.0};
    double ask_whole_lot_volume{0.0};
    double ask_lot_volume{0.0};
    double bid{0.0};
    double bid_whole_lot_volume{0.0};
    double bid_lot_volume{0.0};
    double last{0.0};
    double last_lot_volume{0.0};
    double volume_today{0.0};
    double volume_24h{0.0};
    double vwap_today{0.0};
    double vwap_24h{0.0};
    int64_t trades_today{0};
    int64_t trades_24h{0};
    double  low_today{0.0};
    double  low_24h{0.0};
    double  high_today{0.0};
    double  high_24h{0.0};
    double  open{0.0};

    static TickerInfo from_json(const json& j);
};

struct TickerResult {
    std::map<std::string, TickerInfo> tickers;
    static TickerResult from_json(const json& j);
};

struct GetOHLCRequest : TypedPublicRequest<OHLCResult> {
    std::string pair;
    std::optional<int32_t>  interval;
    std::optional<int64_t>  since;
    std::optional<int32_t>    assetVersion;
    std::optional<AssetClass> asset_class;   // tokenized_asset

    HttpRequest build() const override;
};

struct OHLCCandle {
    int64_t time{0};
    double  open{0.0};
    double  high{0.0};
    double  low{0.0};
    double  close{0.0};
    double  vwap{0.0};
    double  volume{0.0};
    int64_t count{0};
};

struct OHLCResult {
    std::string              pair;
    std::vector<OHLCCandle>  candles;
    int64_t                  last{0};

    static OHLCResult from_json(const json& j);
};

struct GetOrderBookRequest : TypedPublicRequest<OrderBookResult> {
    std::string pair;
    std::optional<int32_t> count;
    std::optional<int32_t>    assetVersion;
    std::optional<AssetClass> asset_class;   // tokenized_asset

    HttpRequest build() const override;
};

struct RestBookEntry { double price{0.0}; double volume{0.0}; int64_t timestamp{0}; };

struct OrderBookResult {
    std::string                 pair;
    std::vector<RestBookEntry>  asks;
    std::vector<RestBookEntry>  bids;

    static OrderBookResult from_json(const json& j);
};

struct GetRecentTradesRequest : TypedPublicRequest<RecentTradesResult> {
    std::string pair;
    std::optional<int64_t>  since;
    std::optional<int32_t>  count;
    std::optional<int32_t>    assetVersion;
    std::optional<AssetClass> asset_class;   // tokenized_asset

    HttpRequest build() const override;
};

// [price, volume, time, buy/sell, market/limit, miscellaneous, trade_id]
struct PublicTrade {
    double      price{0.0};
    double      volume{0.0};
    double      time{0.0};
    Side        side{Side::Buy};
    std::string order_type;
    std::string misc;
    int64_t     trade_id{0};
};

struct RecentTradesResult {
    std::string              pair;
    std::vector<PublicTrade> trades;
    std::string              last;

    static RecentTradesResult from_json(const json& j);
};

// ── ACCOUNT DATA (private) ────────────────────────────────────────────────────
//
// Each request sends what its endpoint documents (the Spot REST OpenAPI document, read 2026-11-29). account_id names a
// wallet account other than the default one, and goes in the query; rebase_multiplier is for xStocks. A set bool is sent as
// "true" or "false". ofs is deprecated in favour of cursor paging (with_cursor, cursor, and the result's cursor), and is
// not offered.

struct GetAccountBalanceRequest : TypedPrivateRequest<AccountBalanceResult> {
    std::optional<RebaseMultiplier> rebase_multiplier;
    std::optional<std::string>      account_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct AccountBalanceResult {
    std::map<std::string, double> balances;
    static AccountBalanceResult from_json(const json& j);
};

struct GetExtendedBalanceRequest : TypedPrivateRequest<ExtendedBalanceResult> {
    std::optional<RebaseMultiplier> rebase_multiplier;
    std::optional<std::string>      account_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

// The document's schema has these as strings and its example as numbers: either is read.
struct ExtendedBalance {
    double balance{0.0};
    double hold_trade{0.0};
    double credit{0.0};
    double credit_used{0.0};
};

struct ExtendedBalanceResult {
    std::map<std::string, ExtendedBalance> balances;
    static ExtendedBalanceResult from_json(const json& j);
};

struct GetTradeBalanceRequest : TypedPrivateRequest<TradeBalance> {
    std::optional<std::string>      asset;
    std::optional<RebaseMultiplier> rebase_multiplier;
    std::optional<std::string>      account_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct TradeBalance {
    double eb{0.0};
    double tb{0.0};
    double m{0.0};
    double n{0.0};
    double c{0.0};
    double v{0.0};
    double e{0.0};
    double mf{0.0};
    std::optional<double> ml;    // nullable: only with margin positions open
    std::optional<double> mfo;   // margin free for orders
    std::optional<double> uv;    // unexecuted value of open orders

    static TradeBalance from_json(const json& j);
};

struct GetOpenOrdersRequest : TypedPrivateRequest<OpenOrdersResult> {
    std::optional<bool>             trades;
    std::optional<int64_t>          userref;
    std::optional<std::string>      cl_ord_id;
    std::optional<bool>             consolidate_taker;
    std::optional<bool>             with_cursor;
    std::optional<int32_t>          limit;       // with with_cursor: 50 by default, at most 100; without: at most 1000
    std::optional<std::string>      cursor;
    std::optional<RebaseMultiplier> rebase_multiplier;
    std::optional<std::string>      account_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct OpenOrdersResult {
    std::map<std::string, exchange::kraken::OrderInfo> open;
    std::optional<PageCursor> cursor;
    static OpenOrdersResult from_json(const json& j);
};

struct GetClosedOrdersRequest : TypedPrivateRequest<ClosedOrdersResult> {
    std::optional<bool>             trades;
    std::optional<int64_t>          userref;
    std::optional<std::string>      cl_ord_id;
    std::optional<TimeOrId>         start;       // exclusive
    std::optional<TimeOrId>         end;         // inclusive
    std::optional<bool>             with_cursor;
    std::optional<std::string>      cursor;
    std::optional<std::string>      closetime;   // open, close, both
    std::optional<bool>             consolidate_taker;
    std::optional<bool>             without_count;
    std::optional<RebaseMultiplier> rebase_multiplier;
    std::optional<std::string>      account_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct ClosedOrdersResult {
    std::map<std::string, exchange::kraken::OrderInfo> closed;
    int32_t count{0};    // 0 with with_cursor or without_count
    std::optional<PageCursor> cursor;
    static ClosedOrdersResult from_json(const json& j);
};

struct QueryOrdersRequest : TypedPrivateRequest<QueryOrdersResultWrapper> {
    std::vector<std::string>        txids;       // required: up to 50
    std::optional<bool>             trades;
    std::optional<int64_t>          userref;
    std::optional<std::string>      cl_ord_id;
    std::optional<bool>             consolidate_taker;
    std::optional<RebaseMultiplier> rebase_multiplier;
    std::optional<std::string>      account_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct QueryOrdersResultWrapper {
    std::map<std::string, exchange::kraken::OrderInfo> orders;
    static QueryOrdersResultWrapper from_json(const json& j);
};

struct GetTradesHistoryRequest : TypedPrivateRequest<TradesHistoryResult> {
    std::optional<std::string>      type;        // all, any position, closed position, closing position, no position
    std::optional<bool>             trades;
    std::optional<TimeOrId>         start;       // exclusive
    std::optional<TimeOrId>         end;         // inclusive
    std::optional<bool>             without_count;
    std::optional<bool>             consolidate_taker;
    std::optional<bool>             ledgers;
    std::optional<RebaseMultiplier> rebase_multiplier;
    std::optional<AssetClass>       aclass;      // of the pair filter
    std::optional<std::string>      pair;
    std::optional<int32_t>          limit;       // 1 to 100 per page
    std::optional<bool>             with_cursor;
    std::optional<std::string>      cursor;
    std::optional<std::string>      account_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct TradesHistoryResult {
    std::map<std::string, exchange::kraken::TradeInfo> trades;
    int32_t count{0};
    std::optional<PageCursor> cursor;
    static TradesHistoryResult from_json(const json& j);
};

struct QueryTradesRequest : TypedPrivateRequest<QueryTradesResultWrapper> {
    std::vector<std::string>        txids;
    std::optional<bool>             trades;
    std::optional<bool>             ledgers;
    std::optional<RebaseMultiplier> rebase_multiplier;
    std::optional<std::string>      account_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct QueryTradesResultWrapper {
    std::map<std::string, exchange::kraken::TradeInfo> trades;
    static QueryTradesResultWrapper from_json(const json& j);
};

struct GetOpenPositionsRequest : TypedPrivateRequest<OpenPositionsResult> {
    std::optional<std::vector<std::string>> txids;
    std::optional<bool> docalcs;
    std::optional<bool> consolidation;
    std::optional<RebaseMultiplier> rebase_multiplier;
    std::optional<std::string>      account_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct PositionInfo {
    std::string ordertxid;
    std::string pair;
    double      time{0.0};
    Side        type{Side::Buy};
    OrderType   ordertype{OrderType::Market};
    double      cost{0.0};
    double      fee{0.0};
    double      vol{0.0};
    double      vol_closed{0.0};
    double      margin{0.0};
    double      value{0.0};
    double      net{0.0};
    std::string terms;
    std::string rollovertm;
    std::string misc;
    std::string oflags;
    std::optional<std::string> posstatus;
    std::optional<std::string> class_;    // wire name "class", a keyword

    static PositionInfo from_json(const json& j);
};

struct OpenPositionsResult {
    std::map<std::string, PositionInfo> positions;
    static OpenPositionsResult from_json(const json& j);
};

// One entry of the list form of the Ledgers `asset`: an asset of a given class (an xStock is tokenized_asset).
struct LedgerAssetFilter {
    std::string asset;
    AssetClass  aclass{};
};

// `asset` has two forms: a comma list of names (assets) or a list of {asset, aclass} (assets_by_class), which replaces the
// deprecated aclass and needs a JSON body; build() throws std::invalid_argument when both are set.
struct GetLedgersRequest : TypedPrivateRequest<LedgersResult> {
    std::optional<std::vector<std::string>>       assets;
    std::optional<std::vector<LedgerAssetFilter>> assets_by_class;
    std::optional<std::string>      type;        // all, trade, deposit, withdrawal, transfer, margin, ...
    std::optional<TimeOrId>         start;       // exclusive
    std::optional<TimeOrId>         end;         // inclusive
    std::optional<bool>             with_cursor;
    std::optional<std::string>      cursor;
    std::optional<bool>             without_count;
    std::optional<RebaseMultiplier> rebase_multiplier;
    std::optional<std::string>      account_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct LedgersResult {
    std::map<std::string, exchange::kraken::LedgerEntry> ledger;
    std::optional<int32_t> count;    // null with without_count
    std::optional<PageCursor> cursor;
    static LedgersResult from_json(const json& j);
};

// The endpoint's `trades` is deprecated ("do not rely on this parameter") and is not offered.
struct QueryLedgersRequest : TypedPrivateRequest<QueryLedgersResultWrapper> {
    std::vector<std::string>        ids;
    std::optional<RebaseMultiplier> rebase_multiplier;
    std::optional<std::string>      account_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct QueryLedgersResultWrapper {
    std::map<std::string, exchange::kraken::LedgerEntry> ledger;
    static QueryLedgersResultWrapper from_json(const json& j);
};

// ── TRADING (private) ─────────────────────────────────────────────────────────
//
// The REST order has the AddOrder names and meanings (RestOrder), not those of the WebSocket order (OrderParams): the two
// transports name and place the same fields differently (price and price2, oflags, leverage, the time-in-force spelling).
// Sizes and prices are exact decimals (TickPrice), never a formatted double.

// A REST price: an absolute price, or an offset from a reference price. Offset: "+" adds to it and "-" subtracts from it;
// "#" adds or subtracts by the order's direction and type; percent makes the offset a percentage ("%"). A trailing stop must
// use one. value is the magnitude: str() throws std::invalid_argument for a negative value with an offset.
struct RestPrice {
    enum class Offset : std::uint8_t { None, Plus, Minus, Either };

    TickPrice value{};
    Offset    offset{Offset::None};
    bool      percent{false};

    static RestPrice absolute(TickPrice v);
    static RestPrice plus(TickPrice v, bool percent = false);
    static RestPrice minus(TickPrice v, bool percent = false);
    static RestPrice either(TickPrice v, bool percent = false);

    std::string str() const;
};

// The order flags of oflags, sent as a comma list. fcib and fciq exclude each other; nompp is deprecated (accepted and
// ignored) and not offered.
enum class OrderFlag : std::uint8_t { Post, Fcib, Fciq, Viqc };

std::string to_string(OrderFlag f);   // "post", "fcib", "fciq", "viqc"

// One order of AddOrder or AddOrderBatch. price is the limit price of limit and iceberg orders and the trigger price of the
// triggered types; price2 is the limit price of stop-loss-limit, take-profit-limit and trailing-stop-limit. userref and
// cl_ord_id exclude each other. starttm and expiretm are "0", a unix time, or "+<seconds>" from now.
struct RestOrder {
    OrderType  ordertype{};
    Side       type{};
    TickPrice  volume{};
    std::optional<TickPrice>        displayvol;    // iceberg: the quantity shown
    std::optional<RestPrice>        price;
    std::optional<RestPrice>        price2;
    std::optional<TriggerReference> trigger;
    std::optional<std::string>      leverage;
    std::optional<bool>             reduce_only;
    std::optional<StpType>          stptype;
    std::vector<OrderFlag>          oflags;
    std::optional<TimeInForce>      timeinforce;   // written GTC, IOC, GTD, FOK; a batch order has no FOK
    std::optional<std::string>      starttm;
    std::optional<std::string>      expiretm;
    std::optional<int64_t>          userref;
    std::optional<std::string>      cl_ord_id;
};

// The conditional close order (close[ordertype], close[price], close[price2]), placed when the primary order fills.
struct RestClose {
    OrderType ordertype{};
    std::optional<RestPrice> price;
    std::optional<RestPrice> price2;
};

struct AddOrderRequest : TypedPrivateRequest<AddOrderResult> {
    std::string pair;
    RestOrder   order;
    std::optional<RestClose>   close;
    std::optional<AssetClass>  asset_class;   // tokenized_asset for an xStock
    std::optional<std::string> deadline;      // RFC 3339: now + 2 s to now + 60 s
    std::optional<bool>        validate;
    std::optional<std::string> broker;        // the partner's IIBAN

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct AddOrderResult {
    std::string              descr_order;
    std::optional<std::string> descr_close;
    std::vector<std::string> txids;

    static AddOrderResult from_json(const json& j);
};

// A JSON body: the orders are objects. Up to 15 orders, all of one pair.
struct AddOrderBatchRequest : TypedPrivateRequest<AddOrderBatchResult> {
    std::string pair;
    std::vector<RestOrder> orders;
    std::optional<AssetClass>  asset_class;
    std::optional<bool>        validate;
    std::optional<std::string> deadline;
    std::optional<std::string> broker;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

// One order's answer: its txid is a string here (AddOrder's is a list).
struct BatchOrderResult {
    std::string                descr_order;
    std::optional<std::string> descr_close;
    std::optional<std::string> txid;
    std::optional<std::string> error;
};

struct AddOrderBatchResult {
    std::vector<BatchOrderResult> orders;
    static AddOrderBatchResult from_json(const json& j);
};

// txid is the order's txid or its userref. post_only is the one flag an edit can change (oflags=post).
struct EditOrderRequest : TypedPrivateRequest<EditOrderResult> {
    std::string txid;
    std::string pair;
    std::optional<TickPrice>   volume;
    std::optional<RestPrice>   price;
    std::optional<RestPrice>   price2;
    std::optional<TickPrice>   display_vol;
    std::optional<bool>        post_only;
    std::optional<std::string> deadline;
    std::optional<int64_t>     userref;
    std::optional<bool>        validate;
    std::optional<bool>        cancel_response;
    std::optional<AssetClass>  asset_class;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

// The new order's txid is a string. status is "ok" or "err".
struct EditOrderResult {
    std::string                descr_order;
    std::optional<std::string> txid;
    std::optional<std::string> orig_txid;
    std::optional<std::string> status;
    std::optional<double>      volume;
    std::optional<double>      price;
    std::optional<double>      price2;
    std::optional<int32_t>     orders_cancelled;
    std::optional<std::string> error_message;
    std::optional<std::string> newuserref;
    std::optional<std::string> olduserref;

    static EditOrderResult from_json(const json& j);
};

// Names its order by txid or by cl_ord_id; build() throws std::invalid_argument when neither is set. The prices may be
// relative with + and - and %, but not with # (the endpoint lists the first three).
struct AmendOrderRequest : TypedPrivateRequest<AmendOrderResult> {
    std::optional<std::string> txid;
    std::optional<std::string> cl_ord_id;
    std::optional<TickPrice>   order_qty;
    std::optional<TickPrice>   display_qty;
    std::optional<RestPrice>   limit_price;
    std::optional<RestPrice>   trigger_price;
    std::optional<std::string> pair;          // required for non-crypto pairs (xStocks)
    std::optional<bool>        post_only;
    std::optional<std::string> deadline;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct AmendOrderResult {
    std::string amend_id;
    static AmendOrderResult from_json(const json& j);
};

// Cancels one order, by txid (a txid or a userref) or by cl_ord_id; build() throws std::invalid_argument for none or both.
struct CancelOrderRequest : TypedPrivateRequest<CancelOrderResult> {
    std::optional<std::string> txid;
    std::optional<std::string> cl_ord_id;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct CancelOrderResult {
    int32_t count{0};
    bool    pending{false};
    static CancelOrderResult from_json(const json& j);
};

struct CancelAllOrdersRequest : TypedPrivateRequest<CancelAllResult> {
    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct CancelAllResult {
    int32_t count{0};
    bool    pending{false};
    static CancelAllResult from_json(const json& j);
};

struct CancelAllOrdersAfterRequest : TypedPrivateRequest<CancelAllAfterResult> {
    int32_t timeout{0};

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct CancelAllAfterResult {
    std::string current_time;
    std::string trigger_time;
    static CancelAllAfterResult from_json(const json& j);
};

// A JSON body: orders is sent as a list of {"txid": ...} and cl_ord_ids as a list of {"cl_ord_id": ...}; 50 at most in all.
struct CancelOrderBatchRequest : TypedPrivateRequest<CancelOrderBatchResult> {
    std::vector<std::string>                orders;       // txids or userrefs
    std::optional<std::vector<std::string>> cl_ord_ids;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct CancelOrderBatchResult {
    int32_t count{0};
    static CancelOrderBatchResult from_json(const json& j);
};

struct GetWebSocketsTokenRequest : TypedPrivateRequest<WebSocketsTokenResult> {
    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct WebSocketsTokenResult {
    std::string token;
    int64_t     expires{0};
    static WebSocketsTokenResult from_json(const json& j);
};

// ── FUNDING (private) ─────────────────────────────────────────────────────────
//
// aclass is currency (the default) or tokenized_asset, the asset class of the asset; rebase_multiplier is for xStocks, as in
// the account-data requests.

struct GetDepositMethodsRequest : TypedPrivateRequest<DepositMethodsResult> {
    std::string asset;
    std::optional<AssetClass>       aclass;
    std::optional<RebaseMultiplier> rebase_multiplier;
    HttpRequest build(const KrakenCredentials& creds) const override;
};

// limit is "the maximum net amount that can be deposited right now, or false if no limit": false reads as unset. The fields
// keep the venue's strings, as fee does.
struct DepositMethod {
    std::string method;
    std::optional<std::string> limit;
    std::string fee;
    bool        gen_address{false};
    std::optional<std::string> fee_percentage;      // fee-percentage, used instead of fee by some methods (Lightning)
    std::optional<std::string> address_setup_fee;   // address-setup-fee
    std::optional<std::string> minimum;
    static DepositMethod from_json(const json& j);
};

struct DepositMethodsResult {
    std::vector<DepositMethod> methods;
    static DepositMethodsResult from_json(const json& j);
};

// amount is required for method "Bitcoin Lightning" only.
struct GetDepositAddressesRequest : TypedPrivateRequest<DepositAddressesResult> {
    std::string asset;
    std::string method;
    std::optional<bool> new_address;   // sent as new
    std::optional<AssetClass> aclass;
    std::optional<TickPrice>  amount;
    HttpRequest build(const KrakenCredentials& creds) const override;
};

// The document's schema has tag, for "tags for XRP deposit addresses and memos for STX", and its example has an address with
// memo instead: both are read.
struct DepositAddress {
    std::string address;
    std::string expiretm;
    bool        new_addr{false};
    std::optional<std::string> tag;
    std::optional<std::string> memo;
    static DepositAddress from_json(const json& j);
};

struct DepositAddressesResult {
    std::vector<DepositAddress> addresses;
    static DepositAddressesResult from_json(const json& j);
};

struct WithdrawRequest : TypedPrivateRequest<WithdrawResult> {
    std::string asset;
    std::string key;
    std::string amount;
    std::optional<std::string> address;
    std::optional<std::string> max_fee;
    std::optional<AssetClass>       aclass;
    std::optional<RebaseMultiplier> rebase_multiplier;

    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct WithdrawResult {
    std::string refid;
    static WithdrawResult from_json(const json& j);
};

struct CancelWithdrawalRequest : TypedPrivateRequest<CancelWithdrawalResult> {
    std::string asset;
    std::string refid;
    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct CancelWithdrawalResult {
    bool result{false};
    static CancelWithdrawalResult from_json(const json& j);
};

// ── SUBACCOUNTS (private) ─────────────────────────────────────────────────────

struct CreateSubaccountRequest : TypedPrivateRequest<CreateSubaccountResult> {
    std::string username;
    std::string email;
    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct CreateSubaccountResult {
    bool result{false};
    static CreateSubaccountResult from_json(const json& j);
};

// ── EARN (private) ────────────────────────────────────────────────────────────

struct AllocateEarnRequest : TypedPrivateRequest<EarnBoolResult> {
    std::string strategy_id;
    std::string amount;
    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct DeallocateEarnRequest : TypedPrivateRequest<EarnBoolResult> {
    std::string strategy_id;
    std::string amount;
    HttpRequest build(const KrakenCredentials& creds) const override;
};

struct EarnBoolResult {
    bool result{false};
    static EarnBoolResult from_json(const json& j);
};

} // namespace exchange::kraken::rest
