// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Demonstrates the Revolut X market data WebSocket via RevolutXWsClient (ExchangeWsClient + revolutx_frame_descriptor behind
// a RevolutXErrorTap) over the real IxWsConnection. The venue signs every connection, market data included, so each
// subcommand needs credentials: the connection is given a header provider, which signs each handshake afresh, and a 10 s
// ping, without which the venue closes a quiet connection after 20 s.
//
// Usage:
//   revolutx_ws_client_example book    <symbol> --credentials <name> [--limit N] [--seconds N]
//   revolutx_ws_client_example tickers <symbol>... --credentials <name> [--seconds N]
//
// --credentials <name> reads ~/.revolutx/<name>: a TOML file with api_key and private_key_file, the path of the Ed25519
// private key's PEM (exchange/revolutx/auth.hpp). The key needs the ws.md.read scope.
//
// Tip: run tickers with --seconds 45 on a quiet pair to watch the pings keep the connection open past the venue's 20 s.
//
// Examples:
//   revolutx_ws_client_example book BTC-USD --credentials default --limit 10
//   revolutx_ws_client_example tickers BTC-USD ETH-USD --credentials default

#include "exchange/revolutx/ws.hpp"
#include "exchange/common/ix_ws_connection.hpp"

#include <CLI/CLI.hpp>
#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>

#include <chrono>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace exchange::revolutx::ws;
using exchange::ws::IxWsConnection;

namespace {

constexpr auto ACK_TIMEOUT = std::chrono::milliseconds{10000};

// Reports a refused handshake (the venue answers 400, 401, 403 or 409) and any other failure to connect.
class LoggingErrorHandler : public IWsErrorHandler {
public:
    void on_malformed_frame(const std::string& raw, const std::exception& e) override {
        spdlog::error("a frame could not be read: {} ({})", e.what(), raw);
    }
    void on_connection_error(const std::string& reason) override { spdlog::error("connection error: {}", reason); }
    void on_handshake_refused(const int http_status, const std::string& reason) override {
        spdlog::error("the handshake was refused with HTTP {}: {}", http_status, reason);
    }
};

// A connection that signs each handshake and pings, and a client on it. The caller connects.
std::pair<std::shared_ptr<RevolutXWsClient>, std::shared_ptr<IxWsConnection>> make_client(RevolutXCredentials creds) {
    auto conn = std::make_shared<IxWsConnection>(std::string(WS_URL));
    conn->set_header_provider([creds = std::move(creds)] { return revolutx_ws_headers(creds); });
    conn->set_ping_interval(WS_PING_INTERVAL);
    auto client = make_revolutx_ws_client(
        conn,
        [](const RevolutXWsError& e) {
            spdlog::error("venue error {}: {} (channel {}, subscription {}, error_id {})", e.code, e.message, e.channel,
                          e.subscription_id.value_or("-"), e.error_id);
            for (const auto& v : e.violations)
                spdlog::error("  {} at {} {}", v.message, v.location, v.pointer);
        },
        std::make_shared<LoggingErrorHandler>());
    return {client, conn};
}

// Subscribes, streams for `seconds`, then cancels. Returns false when the subscription was refused or not acknowledged.
template<typename Req, typename Callback>
bool stream_for_a_while(const RevolutXCredentials& creds, Req req, Callback cb, const int seconds) {
    auto [client, conn] = make_client(creds);
    conn->connect();  // asynchronous: the subscribe is queued until the connection opens

    auto [ack, handle] = client->subscribe(std::move(req), std::move(cb), ACK_TIMEOUT);
    if (!ack.ok) {
        spdlog::error("subscription failed: {}", ack.error.value_or("unknown"));
        conn->disconnect();
        return false;
    }
    spdlog::info("subscribed (subscription {}): streaming for {} s", ack.result ? ack.result->subscription_id : "?", seconds);
    std::this_thread::sleep_for(std::chrono::seconds{seconds});
    handle.cancel();
    conn->disconnect();
    return true;
}

std::string shown(const std::optional<double>& value) { return value ? fmt::format("{}", *value) : std::string("-"); }

bool run_book(const RevolutXCredentials& creds, const std::string& symbol, const int limit, const int seconds) {
    RevolutXOrderBookSubscribe req;
    req.symbol = symbol;
    req.limit  = limit;
    return stream_for_a_while(creds, req, [](const RevolutXOrderBookEvent& e) {
        if (e.kind == RevolutXWsEventKind::Resync) {
            spdlog::warn("[book] {} resync ({}): waiting for the next snapshot", e.symbol, e.reason);
            return;
        }
        const std::string best_bid = e.bids.empty() ? "-" : e.bids.front().price_text + " x " + e.bids.front().quantity_text;
        const std::string best_ask = e.asks.empty() ? "-" : e.asks.front().price_text + " x " + e.asks.front().quantity_text;
        spdlog::info("[book] {} {} seq={} bids={} asks={} first bid {} | first ask {}", e.symbol, to_string(e.kind),
                     e.seq.value_or(0), e.bids.size(), e.asks.size(), best_bid, best_ask);
    }, seconds);
}

bool run_tickers(const RevolutXCredentials& creds, const std::vector<std::string>& symbols, const int seconds) {
    RevolutXTickersSubscribe req;
    req.symbols = symbols;
    return stream_for_a_while(creds, req, [](const RevolutXTickerEvent& e) {
        if (e.kind == RevolutXWsEventKind::Resync) {
            spdlog::warn("[ticker] {} resync ({}): waiting for the next snapshot", e.symbol, e.reason);
            return;
        }
        spdlog::info("[ticker] {} last={} bid={} ask={} mid={}", e.symbol, shown(e.last_price), shown(e.bid), shown(e.ask),
                     shown(e.mid));
    }, seconds);
}

int run(int argc, char** argv) {
    CLI::App app{"Revolut X market data WebSocket demo"};
    app.require_subcommand(1);

    std::string              symbol;
    std::vector<std::string> symbols;
    std::string              credentials;
    int                      limit   = 10;
    int                      seconds = 12;

    const auto common = [&](CLI::App* sub) {
        sub->add_option("--credentials", credentials, "Name of the file in ~/.revolutx")->required();
        sub->add_option("--seconds", seconds, "Stream duration (default 12)");
        return sub;
    };
    auto* book = common(app.add_subcommand("book", "Order book channel: a snapshot, then deltas"));
    book->add_option("symbol", symbol, "e.g. BTC-USD")->required();
    book->add_option("--limit", limit, "Levels a side, 1 to 50 (default 10)");
    auto* tickers = common(app.add_subcommand("tickers", "Tickers channel"));
    tickers->add_option("symbols", symbols, "e.g. BTC-USD ETH-USD")->required();

    CLI11_PARSE(app, argc, argv);

    const RevolutXCredentials creds = RevolutXCredentials::from_file(credentials);
    bool                      ok    = false;
    if (*book)         ok = run_book(creds, symbol, limit, seconds);
    else if (*tickers) ok = run_tickers(creds, symbols, seconds);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "fatal: " << e.what() << '\n';
        return EXIT_FAILURE;
    } catch (...) {
        std::cerr << "fatal: unknown exception\n";
        return EXIT_FAILURE;
    }
}
