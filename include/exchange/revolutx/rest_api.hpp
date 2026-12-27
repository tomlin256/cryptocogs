// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/revolutx/rest_api.hpp
// Revolut X REST API: the request bases and the request / response types of
// each endpoint. Bodies are in src/revolutx/rest_api.cpp; the response parser,
// parse_revolutx_response<T>, is in exchange/revolutx/types.hpp.
//
// Namespace: exchange::revolutx::rest
//
// Paths. The base URL is https://revx.revolut.com and every path starts at
// /api, because that is the path the venue signs: /api/1.0/..., and
// /api/2.0/public/order-book/{symbol} for the public order book.
//
// Symbols are passed through, each as the venue prints it: a request names a
// pair with a dash ("BTC-USD"), a response names it with a slash ("BTC/USD").
// Nothing is converted for the caller.
//
// Numbers. Prices, sizes and fees arrive as JSON strings and are parsed with
// std::stod. A field the reference marks optional, or that the venue sends as
// "" when it has no value (the tickers' prices), is a std::optional. Timestamps
// are Unix epoch milliseconds (std::int64_t).
//
// A required field that a response lacks is an exception (nlohmann's
// out_of_range, naming the key), which RevolutXRestClient reports as a response
// that is not ok; it is never read as zero.
//
// Queries. build() percent-encodes every query value (RFC 3986 unreserved
// characters are left as they are), so a comma in a list is %2C and a cursor's
// '=' is %3D, as the venue's own client sends them. The signature is over the
// query as it is sent. A request whose required field (a symbol, an order id) is
// empty throws std::invalid_argument from build(), naming the field.
//
// Regions. The public endpoints take an optional `region` ("EEA", "UK"): the
// venue runs a book per region, and answers for one it chooses when none is
// named. The public responses say which.

#include "exchange/revolutx/types.hpp"
#include "exchange/common/rest.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace exchange::revolutx::rest {

using json = nlohmann::json;
using exchange::rest::HttpRequest;

// ── Request base classes ──────────────────────────────────────────────────────

// A request that needs no authentication.
struct PublicRequest {
    virtual ~PublicRequest() = default;
    virtual HttpRequest build() const = 0;
};

// A request the venue wants signed. build() makes it without the X-Revx-*
// headers; RevolutXRestClient has RevolutXAuth sign what build() returned.
struct PrivateRequest {
    virtual ~PrivateRequest() = default;
    virtual HttpRequest build() const = 0;
};

template<typename R>
struct TypedPublicRequest : PublicRequest {
    using response_type = R;
};

template<typename R>
struct TypedPrivateRequest : PrivateRequest {
    using response_type = R;
};

// ═════════════════════════════════════════════════════════════════════════════
// Types that a public and a private endpoint share
// ═════════════════════════════════════════════════════════════════════════════

// ── Ticker ───────────────────────────────────────────────────────────────────
//
// Every figure is empty when the venue sends "" for it (a pair that has not
// traded, a pair with no index).

struct RevolutXTicker {
    std::string           symbol;            // "BTC/USD"
    std::optional<double> bid;
    std::optional<double> ask;
    std::optional<double> mid;
    std::optional<double> index_price;
    std::optional<double> last_price;
    std::optional<double> low_24h;
    std::optional<double> high_24h;
    std::optional<double> price_change_24h;
    std::optional<double> volume_24h;        // base currency
    std::optional<double> quote_volume_24h;  // quote currency
    std::optional<std::string> region;       // public endpoint only: "EEA", "UK"
    static RevolutXTicker from_json(const json& j);
};

struct RevolutXTickers {
    std::vector<RevolutXTicker> tickers;
    std::int64_t                timestamp{0};
    // {"data": [...], "metadata": {"timestamp": ms}}
    static RevolutXTickers from_json(const json& j);
};

// ── Candle ───────────────────────────────────────────────────────────────────

struct RevolutXCandle {
    std::int64_t start{0};   // start of the interval
    double       open{0.0};
    double       high{0.0};
    double       low{0.0};
    double       close{0.0};
    double       volume{0.0};  // base currency
    static RevolutXCandle from_json(const json& j);
};

struct RevolutXCandles {
    std::vector<RevolutXCandle> candles;
    std::optional<std::string>  region;     // public endpoint only
    std::optional<std::int64_t> timestamp;  // public endpoint only
    // {"data": [...]}, and "metadata": {"region", "timestamp"} on the public endpoint.
    static RevolutXCandles from_json(const json& j);
};

// ── Currency ─────────────────────────────────────────────────────────────────

struct RevolutXCurrency {
    std::string code;        // the key of the venue's map: "BTC"
    std::string symbol;      // the venue's display symbol: "BTC", and "$" for USD
    std::string name;        // "Bitcoin"
    int         scale{0};    // decimal places
    std::string asset_type;  // "crypto", "fiat"
    std::string status;      // "active", "inactive"
    static RevolutXCurrency from_json(const std::string& code, const json& j);
};

struct RevolutXCurrencies {
    std::vector<RevolutXCurrency> currencies;  // in the order of their codes
    // A bare map: {"BTC": {...}, "ETH": {...}}.
    static RevolutXCurrencies from_json(const json& j);
};

// ── Currency pair ────────────────────────────────────────────────────────────

struct RevolutXPair {
    std::string           pair;                    // the key of the venue's map: "BTC/USD"
    std::string           base;
    std::string           quote;
    double                base_step{0.0};          // quantity step, base currency
    double                quote_step{0.0};         // amount step, quote currency
    double                min_order_size{0.0};     // base currency
    double                max_order_size{0.0};     // base currency
    double                min_order_size_quote{0.0};
    std::optional<double> max_order_size_quote;    // sent by the venue, absent from its reference
    std::optional<double> slippage;                // sent by the venue, absent from its reference; a JSON number
    std::string           status;                  // "active", "inactive"
    static RevolutXPair from_json(const std::string& pair, const json& j);
};

struct RevolutXPairs {
    std::vector<RevolutXPair> pairs;  // in the order of their keys
    // A bare map: {"BTC/USD": {...}, "ETH/EUR": {...}}.
    static RevolutXPairs from_json(const json& j);
};

// ═════════════════════════════════════════════════════════════════════════════
// Public endpoints (no authentication; about one request a second)
// ═════════════════════════════════════════════════════════════════════════════

// ── GET /api/2.0/public/order-book/{symbol} ──────────────────────────────────

struct RevolutXPublicBookLevel {
    double       price{0.0};
    double       quantity{0.0};  // the sum of the orders at this price
    std::int64_t count{0};       // how many orders
    static RevolutXPublicBookLevel from_json(const json& j);
};

struct RevolutXPublicOrderBook {
    std::vector<RevolutXPublicBookLevel> asks;  // ascending: asks[0] is the best
    std::vector<RevolutXPublicBookLevel> bids;  // descending: bids[0] is the best
    std::string                          region;
    std::int64_t                         timestamp{0};
    static RevolutXPublicOrderBook from_json(const json& j);
};

struct RevolutXPublicOrderBookRequest : TypedPublicRequest<RevolutXPublicOrderBook> {
    std::string                symbol;  // required: "BTC-USD"
    std::optional<int>         limit;   // levels a side, 1 to 192; the venue's default is 50
    std::optional<std::string> region;
    HttpRequest build() const override;
};

// ── GET /api/1.0/public/tickers ──────────────────────────────────────────────

struct RevolutXPublicTickersRequest : TypedPublicRequest<RevolutXTickers> {
    std::vector<std::string>   symbols;  // "BTC-USD", ...; empty asks for every pair
    std::optional<std::string> region;
    HttpRequest build() const override;
};

// ── GET /api/1.0/public/candles/{symbol} ─────────────────────────────────────

struct RevolutXPublicCandlesRequest : TypedPublicRequest<RevolutXCandles> {
    std::string                 symbol;    // required
    std::optional<int>          interval;  // minutes: 1, 5 (the default), 15, 30, 60, 240, 1440, 2880, 5760, 10080, 20160, 40320
    std::optional<std::int64_t> since;     // ms
    std::optional<std::int64_t> until;     // ms; the venue's default is now
    std::optional<std::string>  region;
    HttpRequest build() const override;
};

// ── GET /api/1.0/public/trades/all ───────────────────────────────────────────

struct RevolutXPublicTrade {
    std::string  id;
    std::string  symbol;         // "BTC/EUR"
    double       price{0.0};
    double       quantity{0.0};
    Side         side{};         // the side of the order that took
    std::int64_t timestamp{0};
    std::string  region;
    static RevolutXPublicTrade from_json(const json& j);
};

struct RevolutXPublicTrades {
    std::vector<RevolutXPublicTrade> trades;
    std::int64_t                     timestamp{0};
    std::optional<std::string>       next_cursor;  // pass as `cursor` for the next page
    static RevolutXPublicTrades from_json(const json& j);
};

struct RevolutXPublicTradesRequest : TypedPublicRequest<RevolutXPublicTrades> {
    std::optional<std::string>  symbol;      // one pair; unset asks for every pair
    std::optional<std::int64_t> start_date;  // ms
    std::optional<std::int64_t> end_date;    // ms
    std::optional<std::string>  cursor;
    std::optional<int>          limit;       // 1 to 100 (the default)
    std::optional<std::string>  region;      // unset asks for every region
    HttpRequest build() const override;
};

// ── GET /api/1.0/public/configuration/currencies and .../pairs ───────────────

struct RevolutXPublicCurrenciesRequest : TypedPublicRequest<RevolutXCurrencies> {
    std::optional<std::string> region;
    HttpRequest build() const override;
};

struct RevolutXPublicPairsRequest : TypedPublicRequest<RevolutXPairs> {
    std::optional<std::string> region;
    HttpRequest build() const override;
};

// ═════════════════════════════════════════════════════════════════════════════
// Private endpoints: account, configuration and market data (signed)
// ═════════════════════════════════════════════════════════════════════════════

// ── GET /api/1.0/balances ────────────────────────────────────────────────────

struct RevolutXBalance {
    std::string           currency;
    double                available{0.0};
    double                reserved{0.0};   // locked by open orders
    double                total{0.0};      // available + reserved
    std::optional<double> staked;          // sent only for a currency that has a staked amount
    static RevolutXBalance from_json(const json& j);
};

struct RevolutXBalances {
    std::vector<RevolutXBalance> balances;
    // A bare array.
    static RevolutXBalances from_json(const json& j);
};

struct RevolutXBalancesRequest : TypedPrivateRequest<RevolutXBalances> {
    HttpRequest build() const override;
};

// ── GET /api/1.0/configuration/currencies and .../pairs ──────────────────────

struct RevolutXCurrenciesRequest : TypedPrivateRequest<RevolutXCurrencies> {
    HttpRequest build() const override;
};

struct RevolutXPairsRequest : TypedPrivateRequest<RevolutXPairs> {
    HttpRequest build() const override;
};

// ── GET /api/1.0/configuration/fees/tiers ────────────────────────────────────
//
// One group per product the account can trade ("spot" always). A fee is a rate:
// 0.0009 is nine basis points.

struct RevolutXFeeTier {
    int                   tier{0};          // from zero
    double                volume_from{0.0}; // 30-day volume the band starts at (inclusive)
    std::optional<double> volume_to;        // where it ends (exclusive); absent on the top tier
    double                maker_fee{0.0};
    double                taker_fee{0.0};
    static RevolutXFeeTier from_json(const json& j);
};

struct RevolutXFeeTierGroup {
    std::string                  type;          // "spot", "futures"
    std::optional<int>           current_tier;  // empty (the venue's null) when no volume is on record
    std::string                  currency;      // of the volume thresholds
    std::vector<RevolutXFeeTier> tiers;         // ascending by volume_from
    static RevolutXFeeTierGroup from_json(const json& j);
};

struct RevolutXFeeTiers {
    std::vector<RevolutXFeeTierGroup> groups;
    std::int64_t                      timestamp{0};
    static RevolutXFeeTiers from_json(const json& j);
};

struct RevolutXFeeTiersRequest : TypedPrivateRequest<RevolutXFeeTiers> {
    HttpRequest build() const override;
};

// ── GET /api/1.0/order-book/{symbol} ─────────────────────────────────────────
//
// The private book's level is the venue's regulatory record, with two-letter
// keys; each member says which key it is read from. The venue writes the buy
// side of a level as "BUYI" (and the sell side "SELL"); it is read into Side.

struct RevolutXOrderBookLevel {
    std::string  asset_id;            // aid: "ETH"
    std::string  asset_name;          // anm: "Ethereum"
    Side         side{};              // s:   "SELL" / "BUYI"
    double       price{0.0};          // p
    std::string  price_currency;      // pc:  "USD"
    std::string  price_notation;      // pn:  "MONE"
    double       quantity{0.0};       // q:   the sum of the orders at this price
    std::string  quantity_currency;   // qc:  "ETH"
    std::string  quantity_notation;   // qn:  "UNIT"
    std::string  venue;               // ve:  "REVX"
    std::int64_t orders{0};           // no:  how many orders (the venue sends it as a string)
    std::string  trading_system;      // ts:  "CLOB"
    std::int64_t published{0};        // pdt: ms
    static RevolutXOrderBookLevel from_json(const json& j);
};

struct RevolutXOrderBook {
    std::vector<RevolutXOrderBookLevel> asks;  // ascending: asks[0] is the best
    std::vector<RevolutXOrderBookLevel> bids;  // descending: bids[0] is the best
    std::int64_t                        timestamp{0};
    static RevolutXOrderBook from_json(const json& j);
};

struct RevolutXOrderBookRequest : TypedPrivateRequest<RevolutXOrderBook> {
    std::string        symbol;  // required: "BTC-USD"
    std::optional<int> limit;   // levels a side, 1 to 192 (the venue refuses another value); its default is 20
    HttpRequest build() const override;
};

// ── GET /api/1.0/tickers ─────────────────────────────────────────────────────

struct RevolutXTickersRequest : TypedPrivateRequest<RevolutXTickers> {
    std::vector<std::string> symbols;  // "BTC-USD", ...; empty asks for every pair
    HttpRequest build() const override;
};

// ── GET /api/1.0/candles/{symbol} ────────────────────────────────────────────

struct RevolutXCandlesRequest : TypedPrivateRequest<RevolutXCandles> {
    std::string                 symbol;    // required
    std::optional<int>          interval;  // minutes, as RevolutXPublicCandlesRequest
    std::optional<std::int64_t> since;     // ms
    std::optional<std::int64_t> until;     // ms; the venue's default is now
    HttpRequest build() const override;
};

// ── GET /api/1.0/trades/all/{symbol} ─────────────────────────────────────────
//
// Every trade of a pair, not only the account's. The trade is the venue's
// regulatory record, with two- and three-letter keys, as the private book's
// level is. RevolutXTrades is also the answer of the account's own trades and of
// an order's fills.

struct RevolutXTrade {
    std::int64_t traded{0};           // tdt: ms
    std::string  asset_id;            // aid: "BTC"
    std::string  asset_name;          // anm: "Bitcoin"
    double       price{0.0};          // p
    std::string  price_currency;      // pc:  "USD"
    std::string  price_notation;      // pn:  "MONE"
    double       quantity{0.0};       // q
    std::string  quantity_currency;   // qc:  "BTC"
    std::string  quantity_notation;   // qn:  "UNIT"
    std::string  venue;               // ve:  "REVX"
    std::int64_t published{0};        // pdt: ms
    std::string  publication_venue;   // vp:  "REVX"
    std::string  id;                  // tid
    static RevolutXTrade from_json(const json& j);
};

struct RevolutXTrades {
    std::vector<RevolutXTrade>  trades;
    std::optional<std::int64_t> timestamp;    // absent from an order's fills
    std::optional<std::string>  next_cursor;  // pass as `cursor` for the next page
    static RevolutXTrades from_json(const json& j);
};

struct RevolutXAllTradesRequest : TypedPrivateRequest<RevolutXTrades> {
    std::string                 symbol;      // required
    std::optional<std::int64_t> start_date;  // ms; the venue's default is end_date less a week
    std::optional<std::int64_t> end_date;    // ms; at most a week after start_date
    std::optional<std::string>  cursor;
    std::optional<int>          limit;       // 1 to 100 (the default)
    HttpRequest build() const override;
};

// ── GET /api/1.0/trades/private/{symbol} ─────────────────────────────────────
//
// The account's own trades of a pair.

struct RevolutXOwnTradesRequest : TypedPrivateRequest<RevolutXTrades> {
    std::string                 symbol;      // required
    std::optional<std::int64_t> start_date;  // ms; the venue's default is end_date less a week
    std::optional<std::int64_t> end_date;    // ms; at most a week after start_date
    std::optional<std::string>  cursor;
    std::optional<int>          limit;       // 1 to 100 (the default)
    HttpRequest build() const override;
};

// ═════════════════════════════════════════════════════════════════════════════
// Orders (signed)
// ═════════════════════════════════════════════════════════════════════════════

// ── POST /api/1.0/orders ─────────────────────────────────────────────────────
//
// An order has exactly one configuration, so the request holds a std::variant of
// the four. A price or a size is an exact decimal string, as the venue reads it:
// make one with TickPrice::str() (exchange/common/tick_price.hpp).
//
// client_order_id is the venue's idempotency key, a UUID of the caller's making:
// the library does not invent one, so that a caller who sends an order again
// after a failure sends the same key.
//
// build() throws std::invalid_argument, naming the field, for a request the
// venue would refuse on its face: an empty client_order_id, symbol, price or
// trigger_price; a size given as neither or as both of base_size and
// quote_size; a tpsl order with neither leg; a limit order's time_in_force that
// is not GTC or IOC.

// Rests at `price`. The venue's defaults: good till cancelled, and allowed to take.
struct RevolutXLimitOrder {
    std::string                price;       // required
    std::optional<std::string> base_size;   // exactly one of the two sizes
    std::optional<std::string> quote_size;
    std::optional<TimeInForce> time_in_force;  // GTC or IOC
    // Unset sends no field (the venue then applies ["allow_taker"]); an empty list sends [].
    std::optional<std::vector<RevolutXExecutionInstruction>> execution_instructions;
};

// Trades at once against the book; always immediate-or-cancel.
struct RevolutXMarketOrder {
    std::optional<std::string> base_size;   // exactly one of the two sizes
    std::optional<std::string> quote_size;
};

// Rests until the market reaches trigger_price, then places a limit order at
// limit_price, or a market order when limit_price is unset.
struct RevolutXConditionalOrder {
    std::optional<std::string> base_size;   // exactly one of the two sizes
    std::optional<std::string> quote_size;
    std::string                trigger_price;  // required
    std::optional<std::string> limit_price;
};

struct RevolutXTpslLeg {
    std::string                trigger_price;  // required
    std::optional<std::string> limit_price;    // unset: a market order on trigger
};

// Take profit and / or stop loss; at least one leg. The venue takes the trigger
// directions from the side: a sell takes profit at or above and stops at or
// below, a buy the reverse.
struct RevolutXTpslOrder {
    std::string                    base_size;  // required; the venue takes no quote size here
    std::optional<RevolutXTpslLeg> take_profit;
    std::optional<RevolutXTpslLeg> stop_loss;
};

using RevolutXOrderConfiguration =
    std::variant<RevolutXLimitOrder, RevolutXMarketOrder, RevolutXConditionalOrder, RevolutXTpslOrder>;

struct RevolutXOrderPlacement {
    // The id the other order endpoints take. After a replace it is the replacement's: the venue gives a
    // replaced limit order a new id, and the order then reports the old one as previous_order_id.
    std::string         venue_order_id;
    std::string         client_order_id;
    RevolutXOrderStatus state{};
    // {"data": {...}}
    static RevolutXOrderPlacement from_json(const json& j);
};

struct RevolutXPlaceOrderRequest : TypedPrivateRequest<RevolutXOrderPlacement> {
    std::string                client_order_id;  // required: a UUID
    std::string                symbol;           // required: "BTC-USD"
    Side                       side{};
    RevolutXOrderConfiguration configuration;    // a limit order when nothing is assigned

    // The JSON body; throws as described above.
    json to_json() const;

    HttpRequest build() const override;
};

// ── PUT /api/1.0/orders/{venue_order_id} ─────────────────────────────────────
//
// Replaces an active order in one call: the venue cancels the original and
// places the replacement atomically. A field left unset is not sent, and the
// replacement inherits it from the original, except that with only `price` set
// the venue recalculates one size (a buy's base size, a sell's quote size).
//
// Which fields the venue takes depends on the type of the original, which the
// request does not know and so does not check:
//   limit        base_size, quote_size, price, time_in_force, execution_instructions
//   conditional  base_size, quote_size, conditional (the trigger cannot be removed)
//   tpsl         base_size, take_profit, stop_loss (not both removed at once)
//
// client_order_id is the idempotency key of the replacement, a new UUID of the
// caller's making and not the original's: sent again with the same key, the
// replacement is not made twice. A price or a size is an exact decimal string
// (TickPrice::str()).
//
// The answer is a RevolutXOrderPlacement. The venue answers 404 for an order it
// does not know; like every error, that is ok == false with its message.
//
// build() throws std::invalid_argument, naming the field, for an empty
// venue_order_id or client_order_id; a size, a price, a trigger_price or a
// limit_price set to ""; a time_in_force that is not GTC or IOC; and both legs
// removed.

struct RevolutXKeepLeg {};    // sends no field: the leg stays as it is
struct RevolutXRemoveLeg {};  // sends null: the leg is removed

using RevolutXLegChange = std::variant<RevolutXKeepLeg, RevolutXRemoveLeg, RevolutXTpslLeg>;

struct RevolutXReplaceOrderRequest : TypedPrivateRequest<RevolutXOrderPlacement> {
    std::string                venue_order_id;   // required: the order to replace
    std::string                client_order_id;  // required: a new UUID
    std::optional<std::string> base_size;
    std::optional<std::string> quote_size;
    std::optional<std::string> price;
    std::optional<TimeInForce> time_in_force;    // GTC or IOC
    // Unset keeps the original's; an empty list sends [], which clears them.
    std::optional<std::vector<RevolutXExecutionInstruction>> execution_instructions;
    std::optional<RevolutXTpslLeg> conditional;  // the new trigger of a conditional order
    RevolutXLegChange          take_profit;      // RevolutXKeepLeg when nothing is assigned
    RevolutXLegChange          stop_loss;

    // The JSON body; throws as described above (venue_order_id is build()'s to check).
    json to_json() const;

    HttpRequest build() const override;
};

// ── An order, as the venue reports it ────────────────────────────────────────
//
// quantity, leaves_quantity and price are optional because the venue's two
// descriptions of an order disagree on them (its reference requires the two
// quantities; its client's types do not, and a price is "present on market and
// limit orders only"). A twap order (the venue places none through this API, but
// reports one) is parsed as its type, without its slice details.

struct RevolutXOrderTrigger {
    double                                    trigger_price{0.0};
    RevolutXOrderType                         type{};               // Market or Limit: the order placed on trigger
    RevolutXTriggerDirection                  trigger_direction{};
    std::optional<double>                     limit_price;          // when type is Limit
    TimeInForce                               time_in_force{};
    std::vector<RevolutXExecutionInstruction> execution_instructions;
    static RevolutXOrderTrigger from_json(const json& j);
};

// Why this order exists: the trigger that placed it.
struct RevolutXTriggeredBy {
    std::string                         reason;  // "conditional", "take_profit", "stop_loss", "twap"
    std::optional<RevolutXOrderTrigger> conditional;
    std::optional<RevolutXOrderTrigger> take_profit;
    std::optional<RevolutXOrderTrigger> stop_loss;
    static RevolutXTriggeredBy from_json(const json& j);
};

// The exit that is attached to this order.
struct RevolutXOnFill {
    std::optional<std::string>          id;  // the linked order, once this one has filled
    std::optional<RevolutXOrderTrigger> take_profit;
    std::optional<RevolutXOrderTrigger> stop_loss;
    static RevolutXOnFill from_json(const json& j);
};

struct RevolutXOrder {
    std::string                id;
    std::optional<std::string> previous_order_id;  // the order this one replaced
    std::string                client_order_id;
    std::string                symbol;             // "BTC/USD"
    Side                       side{};
    RevolutXOrderType          type{};
    std::optional<double>      quantity;           // base currency
    double                     filled_quantity{0.0};
    std::optional<double>      leaves_quantity;    // not yet executed, or cancelled
    std::optional<double>      amount;             // quote currency
    std::optional<double>      filled_amount;
    // For a market order that has traded this may be the average execution
    // price and not the submitted one; average_fill_price is the realised average.
    std::optional<double>      price;
    std::optional<double>      average_fill_price;
    RevolutXOrderStatus        status{};
    std::optional<std::string> reject_reason;      // when status is Rejected
    TimeInForce                time_in_force{};
    std::vector<RevolutXExecutionInstruction> execution_instructions;
    std::optional<RevolutXOrderTrigger> conditional;  // when type is Conditional
    std::optional<RevolutXOrderTrigger> take_profit;  // when type is Tpsl
    std::optional<RevolutXOrderTrigger> stop_loss;    // when type is Tpsl
    // The next four are sent by GET /orders/{id} only.
    std::optional<double>              total_fee;
    std::optional<std::string>         fee_currency;
    std::optional<RevolutXTriggeredBy> triggered_by;  // never together with on_fill
    std::optional<RevolutXOnFill>      on_fill;
    std::int64_t               created_date{0};
    std::int64_t               updated_date{0};
    static RevolutXOrder from_json(const json& j);
};

// ── GET /api/1.0/orders/{venue_order_id} ─────────────────────────────────────

struct RevolutXOrderDetails {
    RevolutXOrder order;
    // {"data": {...}}
    static RevolutXOrderDetails from_json(const json& j);
};

struct RevolutXGetOrderRequest : TypedPrivateRequest<RevolutXOrderDetails> {
    std::string venue_order_id;  // required
    HttpRequest build() const override;
};

// ── GET /api/1.0/orders/active and /orders/historical ────────────────────────
//
// An empty filter list asks for everything. The venue takes pending_new, new and
// partially_filled for active orders and the other states for historical ones;
// a state it does not take for the endpoint is its to refuse.

struct RevolutXOrders {
    std::vector<RevolutXOrder> orders;
    std::int64_t               timestamp{0};
    std::optional<std::string> next_cursor;  // pass as `cursor` for the next page
    static RevolutXOrders from_json(const json& j);
};

struct RevolutXActiveOrdersRequest : TypedPrivateRequest<RevolutXOrders> {
    std::vector<std::string>         symbols;       // "BTC-USD", ...
    std::vector<RevolutXOrderStatus> order_states;
    std::vector<RevolutXOrderType>   order_types;
    std::optional<Side>              side;
    std::optional<std::string>       cursor;
    std::optional<int>               limit;
    HttpRequest build() const override;
};

struct RevolutXHistoricalOrdersRequest : TypedPrivateRequest<RevolutXOrders> {
    std::vector<std::string>         symbols;
    std::vector<RevolutXOrderStatus> order_states;
    std::vector<RevolutXOrderType>   order_types;
    std::optional<std::int64_t>      start_date;  // ms; the venue's default is end_date less a week
    std::optional<std::int64_t>      end_date;    // ms; at most a week after start_date
    std::optional<std::string>       cursor;
    std::optional<int>               limit;
    HttpRequest build() const override;
};

// ── GET /api/1.0/orders/fills/{venue_order_id} ───────────────────────────────

struct RevolutXOrderFillsRequest : TypedPrivateRequest<RevolutXTrades> {
    std::string venue_order_id;  // required
    HttpRequest build() const override;
};

// ── DELETE /api/1.0/orders/{venue_order_id} and DELETE /api/1.0/orders ───────
//
// The venue answers 204 with no body, so the result has nothing in it: ok on the
// response is the whole answer. Cancel-all cancels every active order of the
// account, of every type.

struct RevolutXCancelResult {
    static RevolutXCancelResult from_json(const json& j);
};

struct RevolutXCancelOrderRequest : TypedPrivateRequest<RevolutXCancelResult> {
    std::string venue_order_id;  // required
    HttpRequest build() const override;
};

struct RevolutXCancelAllOrdersRequest : TypedPrivateRequest<RevolutXCancelResult> {
    HttpRequest build() const override;
};

} // namespace exchange::revolutx::rest
