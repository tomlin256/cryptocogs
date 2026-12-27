// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// CLI demo of the Revolut X REST API via RevolutXRestClient: every public endpoint, which needs no credentials, and two
// private ones that only read. Nothing here places or cancels an order.
//
// Usage:
//   revolutx_rest_client_example order-book <symbol> [--limit N] [--region R]
//   revolutx_rest_client_example tickers    [<symbol>...] [--region R]
//   revolutx_rest_client_example candles    <symbol> [--interval MINUTES] [--region R]
//   revolutx_rest_client_example trades     [--symbol S] [--limit N] [--region R]
//   revolutx_rest_client_example currencies [--region R]
//   revolutx_rest_client_example pairs      [--region R]
//   revolutx_rest_client_example balances      --credentials <name>
//   revolutx_rest_client_example active-orders --credentials <name>
//
// --credentials <name> reads ~/.revolutx/<name>: a TOML file with api_key and private_key_file, the path of the Ed25519
// private key's PEM (exchange/revolutx/auth.hpp).
//
// Examples:
//   revolutx_rest_client_example order-book BTC-USD --limit 5
//   revolutx_rest_client_example tickers BTC-USD ETH-USD
//   revolutx_rest_client_example candles BTC-USD --interval 60

#include "exchange/revolutx/rest_client.hpp"

#include <CLI/CLI.hpp>
#include <curl/curl.h>
#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>

#include <cstddef>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

using namespace exchange::revolutx::rest;
using exchange::revolutx::revolutx_order_status_to_string;
using exchange::revolutx::revolutx_order_type_to_string;
using exchange::revolutx::revolutx_side_to_string;

namespace {

constexpr std::size_t SHOWN = 5;  // rows printed of a long list

// Logs the error list of a failed response and returns nullptr; on success returns the result. Callers read the result only
// through that pointer, and `r != nullptr` is the success flag. An ok response with no result, which the client never
// produces, is logged as a failure too instead of being read.
template<typename Resp>
const Resp* report(const exchange::rest::RestResponse<Resp>& resp) {
    if (!resp.ok) {
        std::string all;
        for (const std::string& e : resp.errors) {
            if (!all.empty())
                all.append("; ");
            all.append(e);
        }
        spdlog::error("request failed: {}", all.empty() ? "unknown" : all);
        return nullptr;
    }
    if (!resp.result.has_value()) {
        spdlog::error("request failed: response has no result");
        return nullptr;
    }
    return &*resp.result;
}

// A figure the venue may leave out: its value, or "-".
std::string shown(const std::optional<double>& value) { return value ? fmt::format("{}", *value) : std::string("-"); }

bool show_order_book(RevolutXRestClient& client, const std::string& symbol, const int limit,
                     const std::optional<std::string>& region) {
    RevolutXPublicOrderBookRequest req;
    req.symbol = symbol;
    req.region = region;
    if (limit > 0)
        req.limit = limit;
    const auto        resp = client.execute(req);
    const auto* const r    = report(resp);
    if (r == nullptr)
        return false;
    spdlog::info("{} ({}): {} bids, {} asks, t={}", symbol, r->region, r->bids.size(), r->asks.size(), r->timestamp);
    for (std::size_t i = 0; i < r->asks.size() && i < SHOWN; ++i)
        spdlog::info("  ask {} x {} ({} orders)", r->asks[i].price, r->asks[i].quantity, r->asks[i].count);
    for (std::size_t i = 0; i < r->bids.size() && i < SHOWN; ++i)
        spdlog::info("  bid {} x {} ({} orders)", r->bids[i].price, r->bids[i].quantity, r->bids[i].count);
    return true;
}

bool show_tickers(RevolutXRestClient& client, const std::vector<std::string>& symbols,
                  const std::optional<std::string>& region) {
    RevolutXPublicTickersRequest req;
    req.symbols = symbols;
    req.region  = region;
    const auto        resp = client.execute(req);
    const auto* const r    = report(resp);
    if (r == nullptr)
        return false;
    spdlog::info("{} tickers, t={}", r->tickers.size(), r->timestamp);
    for (std::size_t i = 0; i < r->tickers.size() && i < SHOWN; ++i) {
        const auto& t = r->tickers[i];
        spdlog::info("  {} ({}): last={} bid={} ask={} mid={} vol24h={}", t.symbol, t.region.value_or("-"),
                     shown(t.last_price), shown(t.bid), shown(t.ask), shown(t.mid), shown(t.volume_24h));
    }
    return true;
}

bool show_candles(RevolutXRestClient& client, const std::string& symbol, const int interval,
                  const std::optional<std::string>& region) {
    RevolutXPublicCandlesRequest req;
    req.symbol = symbol;
    req.region = region;
    if (interval > 0)
        req.interval = interval;
    const auto        resp = client.execute(req);
    const auto* const r    = report(resp);
    if (r == nullptr)
        return false;
    spdlog::info("{} ({}): {} candles", symbol, r->region.value_or("-"), r->candles.size());
    for (std::size_t i = 0; i < r->candles.size() && i < SHOWN; ++i) {
        const auto& c = r->candles[i];
        spdlog::info("  start={} o={} h={} l={} c={} v={}", c.start, c.open, c.high, c.low, c.close, c.volume);
    }
    return true;
}

bool show_trades(RevolutXRestClient& client, const std::string& symbol, const int limit,
                 const std::optional<std::string>& region) {
    RevolutXPublicTradesRequest req;
    req.region = region;
    if (!symbol.empty())
        req.symbol = symbol;
    if (limit > 0)
        req.limit = limit;
    const auto        resp = client.execute(req);
    const auto* const r    = report(resp);
    if (r == nullptr)
        return false;
    spdlog::info("{} trades, t={}, next page: {}", r->trades.size(), r->timestamp, r->next_cursor ? "yes" : "no");
    for (std::size_t i = 0; i < r->trades.size() && i < SHOWN; ++i) {
        const auto& t = r->trades[i];
        spdlog::info("  {} ({}) {} {} x {} @ {}", t.symbol, t.region, revolutx_side_to_string(t.side), t.price, t.quantity,
                     t.timestamp);
    }
    return true;
}

bool show_currencies(RevolutXRestClient& client, const std::optional<std::string>& region) {
    RevolutXPublicCurrenciesRequest req;
    req.region = region;
    const auto        resp = client.execute(req);
    const auto* const r    = report(resp);
    if (r == nullptr)
        return false;
    spdlog::info("{} currencies", r->currencies.size());
    for (std::size_t i = 0; i < r->currencies.size() && i < SHOWN; ++i) {
        const auto& c = r->currencies[i];
        spdlog::info("  {}: {} ({}), scale {}, {}", c.code, c.name, c.asset_type, c.scale, c.status);
    }
    return true;
}

bool show_pairs(RevolutXRestClient& client, const std::optional<std::string>& region) {
    RevolutXPublicPairsRequest req;
    req.region = region;
    const auto        resp = client.execute(req);
    const auto* const r    = report(resp);
    if (r == nullptr)
        return false;
    spdlog::info("{} pairs", r->pairs.size());
    for (std::size_t i = 0; i < r->pairs.size() && i < SHOWN; ++i) {
        const auto& p = r->pairs[i];
        spdlog::info("  {}: base step {}, quote step {}, order size {} to {} {}, {}", p.pair, p.base_step, p.quote_step,
                     p.min_order_size, p.max_order_size, p.base, p.status);
    }
    return true;
}

bool show_balances(RevolutXRestClient& client, const RevolutXCredentials& creds) {
    const auto        resp = client.execute(RevolutXBalancesRequest{}, creds);
    const auto* const r    = report(resp);
    if (r == nullptr)
        return false;
    spdlog::info("{} balances", r->balances.size());
    for (const auto& b : r->balances)
        spdlog::info("  {}: available={} reserved={} total={} staked={}", b.currency, b.available, b.reserved, b.total,
                     shown(b.staked));
    return true;
}

bool show_active_orders(RevolutXRestClient& client, const RevolutXCredentials& creds) {
    const auto        resp = client.execute(RevolutXActiveOrdersRequest{}, creds);
    const auto* const r    = report(resp);
    if (r == nullptr)
        return false;
    spdlog::info("{} active orders", r->orders.size());
    for (const auto& o : r->orders)
        spdlog::info("  {} {} {} {} qty={} filled={} price={} {}", o.id, o.symbol, revolutx_side_to_string(o.side),
                     revolutx_order_type_to_string(o.type), shown(o.quantity), o.filled_quantity, shown(o.price),
                     revolutx_order_status_to_string(o.status));
    return true;
}

int run(int argc, char** argv) {
    CLI::App app{"Revolut X REST demo: the public endpoints, and two private ones that only read"};
    app.require_subcommand(1);

    std::string              symbol;
    std::vector<std::string> symbols;
    std::string              region_name;
    std::string              credentials;
    int                      limit    = 0;
    int                      interval = 0;

    const auto with_region = [&region_name](CLI::App* sub) {
        sub->add_option("--region", region_name, "Market region, e.g. EEA or UK (the venue's default when unset)");
        return sub;
    };

    auto* book = with_region(app.add_subcommand("order-book", "Public order book"));
    book->add_option("symbol", symbol, "e.g. BTC-USD")->required();
    book->add_option("--limit", limit, "Levels a side, 1 to 192");

    auto* tickers = with_region(app.add_subcommand("tickers", "Public tickers (all pairs, or the ones named)"));
    tickers->add_option("symbols", symbols, "e.g. BTC-USD ETH-USD");

    auto* candles = with_region(app.add_subcommand("candles", "Public OHLC candles"));
    candles->add_option("symbol", symbol, "e.g. BTC-USD")->required();
    candles->add_option("--interval", interval, "Minutes: 1, 5, 15, 30, 60, 240, 1440, ...");

    auto* trades = with_region(app.add_subcommand("trades", "Recent public trades"));
    trades->add_option("--symbol", symbol, "One pair, e.g. BTC-USD (every pair when unset)");
    trades->add_option("--limit", limit, "1 to 100");

    auto* currencies = with_region(app.add_subcommand("currencies", "Currencies"));
    auto* pairs      = with_region(app.add_subcommand("pairs", "Trading pairs"));

    auto* balances = app.add_subcommand("balances", "Account balances (private)");
    balances->add_option("--credentials", credentials, "Name of the file in ~/.revolutx")->required();
    auto* active = app.add_subcommand("active-orders", "Active orders (private)");
    active->add_option("--credentials", credentials, "Name of the file in ~/.revolutx")->required();

    CLI11_PARSE(app, argc, argv);

    const std::optional<std::string> region = region_name.empty() ? std::nullopt : std::optional<std::string>(region_name);

    RevolutXRestClient client;
    bool               ok = false;
    if (*book)            ok = show_order_book(client, symbol, limit, region);
    else if (*tickers)    ok = show_tickers(client, symbols, region);
    else if (*candles)    ok = show_candles(client, symbol, interval, region);
    else if (*trades)     ok = show_trades(client, symbol, limit, region);
    else if (*currencies) ok = show_currencies(client, region);
    else if (*pairs)      ok = show_pairs(client, region);
    else if (*balances)   ok = show_balances(client, RevolutXCredentials::from_file(credentials));
    else if (*active)     ok = show_active_orders(client, RevolutXCredentials::from_file(credentials));
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

} // namespace

int main(int argc, char** argv) {
    curl_global_init(CURL_GLOBAL_ALL);
    int status = EXIT_FAILURE;
    try {
        status = run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "fatal: " << e.what() << '\n';
    } catch (...) {
        std::cerr << "fatal: unknown exception\n";
    }
    curl_global_cleanup();
    return status;
}
