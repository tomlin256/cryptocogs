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

} // namespace exchange::revolutx::rest
