# cryptocogs

A type-safe C++ library for the [Kraken](https://kraken.com), [Binance](https://binance.com),
[Coinbase](https://exchange.coinbase.com), [Crypto.com](https://crypto.com/exchange) and
[Revolut X](https://exchange.revolut.com) Spot REST and WebSocket APIs.

The compiler links each request type to its exact response type — no casts, no
stringly-typed keys. The five exchanges are built on one shared, exchange-agnostic
engine; each is an independent static library you can enable or disable at
configure time (`CRYPTOCOGS_BUILD_KRAKEN`, `CRYPTOCOGS_BUILD_BINANCE`,
`CRYPTOCOGS_BUILD_COINBASE`, `CRYPTOCOGS_BUILD_CRYPTOCOM` and `CRYPTOCOGS_BUILD_REVOLUTX`, all `ON` by default).
Adding another exchange follows a documented [playbook](docs/agent-add-exchange.md).

---

## Quick start

```bash
# 1. Install system dependencies (Debian/Ubuntu)
sudo apt install libssl-dev libcurl4-openssl-dev zlib1g-dev

# 2. Clone and build
git clone https://github.com/tomlin256/cryptocogs.git
cd cryptocogs
cmake -B build && cmake --build build

# 3. Run an example — Kraken
./build/bin/rest_client_example time
./build/bin/rest_client_example ticker --pairs XXBTZUSD
./build/bin/ws_client_example ticker BTC/USD

# ...or Binance
./build/bin/binance_rest_client_example ticker --symbol BTCUSDT
./build/bin/binance_ws_client_example aggtrade BTCUSDT
```

All other dependencies are fetched automatically by CMake; [Dependencies](#dependencies) lists them with their versions.
Building needs a C++23 compiler and CMake 4.0 or later.

`build/` above is the tree this snippet makes, and the examples below run from it. A checkout that is built on more
than one platform, as the maintainers' is, keeps one tree per kind of build and platform under `build/` instead
(`build/release-macos-arm64`, `build/debug-linux-arm64`), named by `CMakePresets.json`: `cmake --list-presets` lists
them for your host, and `docs/dev-recipes.md` "Build trees" says what the names mean.

---

## Examples

The fastest way to understand the library is to read and run the examples in [`tests/examples/`](tests/examples/). Each one is a complete, buildable program.

### `rest_client_example` — all public REST endpoints

```bash
./build/bin/rest_client_example time
./build/bin/rest_client_example status
./build/bin/rest_client_example assets   --assets XBT,ETH
./build/bin/rest_client_example pairs    --pairs XBTUSD,ETHUSD
./build/bin/rest_client_example ticker   --pairs XXBTZUSD,XETHZUSD
./build/bin/rest_client_example ohlc     XXBTZUSD --interval 60
./build/bin/rest_client_example depth    XXBTZUSD --count 10
./build/bin/rest_client_example trades   XXBTZUSD --count 5
```

Covers every public REST endpoint in a single binary. Each subcommand maps to one typed request/response pair — no raw JSON, no casts.
Source: [tests/examples/rest_client_example.cpp](tests/examples/rest_client_example.cpp)

<!-- snippet: tests/readme_snippets/kraken_rest_client_example.cpp -->
```cpp
#include "exchange/kraken/rest_client.hpp"
#include "exchange/kraken/rest_api.hpp"
#include <spdlog/spdlog.h>

curl_global_init(CURL_GLOBAL_ALL);
exchange::kraken::rest::KrakenRestClient client;

// Server time
auto time_resp = client.execute(exchange::kraken::rest::GetServerTimeRequest{});
// time_resp is RestResponse<ServerTime>
if (time_resp.ok && time_resp.result)
    spdlog::info("unixtime={} rfc1123={}", time_resp.result->unixtime,
                 time_resp.result->rfc1123);

// OHLC candles
exchange::kraken::rest::GetOHLCRequest ohlc_req;
ohlc_req.pair     = "XXBTZUSD";
ohlc_req.interval = 60;  // 1-hour candles

auto ohlc_resp = client.execute(ohlc_req);  // RestResponse<OHLCResult>
if (ohlc_resp.ok && ohlc_resp.result)
    for (const auto& c : ohlc_resp.result->candles)
        spdlog::info("ts={} O={:.4f} H={:.4f} L={:.4f} C={:.4f}",
                     c.time, c.open, c.high, c.low, c.close);

// Order book
exchange::kraken::rest::GetOrderBookRequest depth_req;
depth_req.pair  = "XXBTZUSD";
depth_req.count = 10;

auto depth_resp = client.execute(depth_req);  // RestResponse<OrderBookResult>
if (depth_resp.ok && depth_resp.result) {
    for (const auto& ask : depth_resp.result->asks)
        spdlog::info("ask price={:.4f} vol={:.6f}", ask.price, ask.volume);
}
```

---

### `public_rest` — fetch recent trades (no credentials)

```bash
./build/bin/public_rest
```

Calls `GET /0/public/Trades` and prints each trade's price, volume, and side.
Source: [tests/examples/public_rest.cpp](tests/examples/public_rest.cpp)

<!-- snippet: tests/readme_snippets/kraken_public_rest.cpp -->
```cpp
#include "exchange/kraken/rest_client.hpp"
#include "exchange/kraken/rest_api.hpp"
#include <spdlog/spdlog.h>

curl_global_init(CURL_GLOBAL_ALL);
exchange::kraken::rest::KrakenRestClient client;

exchange::kraken::rest::GetRecentTradesRequest req;
req.pair = "XXBTZEUR";

auto resp = client.execute(req);  // RestResponse<RecentTradesResult>
if (resp.ok && resp.result) {
    for (const auto& t : resp.result->trades)
        spdlog::info("price={} volume={} side={}", t.price, t.volume,
                     t.side == exchange::kraken::Side::Buy ? "buy" : "sell");
}
```

---

### `private_rest` — authenticated REST call

```bash
./build/bin/private_rest   # requires ~/.kraken/default
```

Loads credentials from `~/.kraken/default` and calls `POST /0/private/GetWebSocketsToken`.
Source: [tests/examples/private_rest.cpp](tests/examples/private_rest.cpp)

<!-- snippet: tests/readme_snippets/kraken_private_rest.cpp -->
```cpp
#include "exchange/kraken/rest_client.hpp"
#include "exchange/kraken/rest_api.hpp"
#include <spdlog/spdlog.h>

exchange::kraken::rest::KrakenRestClient client;
auto creds = exchange::kraken::rest::KrakenCredentials::from_file("default");

auto resp = client.execute(exchange::kraken::rest::GetWebSocketsTokenRequest{}, creds);
if (resp.ok && resp.result)
    spdlog::info("token={} expires={}", resp.result->token, resp.result->expires);
```

---

### `ws_client_example` — typed WebSocket subscriptions via `KrakenWsClient`

```bash
./build/bin/ws_client_example ticker     BTC/USD
./build/bin/ws_client_example book       BTC/USD --depth 10
./build/bin/ws_client_example trade      ETH/USD
./build/bin/ws_client_example ohlc       BTC/USD --interval 5
./build/bin/ws_client_example instrument
```

Uses `KrakenWsClient` — the high-level WebSocket wrapper — to subscribe to any public channel. Demonstrates typed subscribe/unsubscribe and connection reuse.
Source: [tests/examples/ws_client_example.cpp](tests/examples/ws_client_example.cpp)

<!-- snippet: tests/readme_snippets/kraken_ws_client_example.cpp -->
```cpp
#include "exchange/kraken/ws_client.hpp"
#include "exchange/common/ix_ws_connection.hpp"  // real ixwebsocket transport
#include <spdlog/spdlog.h>
#include <chrono>
#include <thread>
#include <utility>

auto client = exchange::ws::make_exchange_ws_client(std::string(exchange::kraken::ws::PUBLIC_WS_URL), exchange::kraken::ws::kraken_frame_descriptor);

exchange::kraken::ws::TickerSubscribeRequest req;
req.symbols = {"BTC/USD"};

auto [ack, handle] = client->subscribe(
    std::move(req),
    [](const exchange::kraken::ws::TickerMessage& msg) {
        spdlog::info("{} last={}", msg.data[0].symbol, msg.data[0].last);
    }
);

if (!ack.ok)
    spdlog::error("subscribe failed: {}", ack.error.value_or("unknown"));

std::this_thread::sleep_for(std::chrono::seconds(10));
handle.cancel();  // unsubscribe; safe to call from any thread
```

---

### `public_ws` — low-level WebSocket (raw ixwebsocket)

```bash
./build/bin/public_ws ticker BTC/EUR
```

Builds and sends a `SubscribeRequest` manually using raw ixwebsocket callbacks, then dispatches inbound frames with `identify_message()`. Useful if you already have a WebSocket transport layer.
Source: [tests/examples/public_ws.cpp](tests/examples/public_ws.cpp)

<!-- snippet: tests/readme_snippets/kraken_public_ws.cpp -->
```cpp
#include "exchange/kraken/ws_api.hpp"
#include <ixwebsocket/IXWebSocket.h>
#include <spdlog/spdlog.h>

// On WebSocket open:
exchange::kraken::ws::SubscribeRequest req;
req.channel = exchange::kraken::ws::SubscribeChannel::Ticker;
req.symbols = {"BTC/USD"};
webSocket.send(req.to_json().dump());

// On each inbound message:
auto j = nlohmann::json::parse(msg->str);
switch (exchange::kraken::ws::identify_message(j)) {
    case exchange::kraken::ws::MessageKind::Ticker: {
        auto m = exchange::kraken::ws::TickerMessage::from_json(j);
        spdlog::info("{} last={}", m.data[0].symbol, m.data[0].last);
        break;
    }
    default: break;
}
```

---

### `private_ws` — authenticated WebSocket (balances stream)

```bash
./build/bin/private_ws   # requires ~/.kraken/default
```

Fetches a WebSocket token via REST, connects to the private endpoint, and subscribes to the `Balances` channel.
Source: [tests/examples/private_ws.cpp](tests/examples/private_ws.cpp)

<!-- snippet: tests/readme_snippets/kraken_private_ws.cpp -->
```cpp
// 1. Get token via REST
auto resp = client.execute(exchange::kraken::rest::GetWebSocketsTokenRequest{}, creds);
if (!resp.ok || !resp.result)
    return;  // resp.errors says why
const std::string token = resp.result->token;

// 2. Subscribe to private channel
exchange::kraken::ws::SubscribeRequest req;
req.channel = exchange::kraken::ws::SubscribeChannel::Balances;
req.token   = token;
webSocket.send(req.to_json().dump());

// 3. Dispatch inbound messages
switch (exchange::kraken::ws::identify_message(j)) {
    case exchange::kraken::ws::MessageKind::Balances: {
        auto m = exchange::kraken::ws::BalancesMessage::from_json(j);
        // m.data contains balance updates per asset
        break;
    }
    default: break;
}
```

---

### `kraken_example` — REST + WebSocket combined demo

Source: [tests/examples/kraken_example.cpp](tests/examples/kraken_example.cpp)

Shows the REST and WebSocket layers side by side. They share the enums of `exchange/kraken/types.hpp` (`Side`, `OrderType`), and each has its own order: the REST `rest::RestOrder` has AddOrder's names and meanings (`price` and `price2`, `oflags`, `leverage`), the WebSocket `OrderParams` and `ws::AddOrderRequest` those of `add_order`.

---

## Binance

The Binance adapter (`exchange::binance::*`, library `cryptocogs::binance`)
covers Spot **REST** (public market data + private account/trading), **WebSocket
market streams**, and a bidirectional **WebSocket trading API** — all on the same
typed engine as Kraken. Three example programs (all public, no credentials):

```bash
# Every public REST endpoint (try --help)
./build/bin/binance_rest_client_example ticker --symbol BTCUSDT
./build/bin/binance_rest_client_example book BTCUSDT --limit 10

# Market-data streams — one of 8 subcommands (aggtrade/trade/kline/ticker/…)
./build/bin/binance_ws_client_example aggtrade BTCUSDT
./build/bin/binance_ws_client_example multi BTCUSDT     # aggTrade + bookTicker, one socket

# Trading WebSocket API heartbeat
./build/bin/binance_ws_api_example ping
```

**REST** — `execute(req)` for a public request:

<!-- snippet: tests/readme_snippets/binance_rest.cpp -->
```cpp
#include "exchange/binance/rest_client.hpp"
#include "exchange/binance/rest_api.hpp"
using namespace exchange::binance::rest;

curl_global_init(CURL_GLOBAL_ALL);
BinanceRestClient client;                          // https://api.binance.com
auto resp = client.execute(BinanceServerTimeRequest{});
if (resp.ok) { /* resp.result->server_time */ }
```

and `execute(req, auth)` for a private one, which the client signs with the `BinanceAuth` before it sends it:

<!-- snippet: tests/readme_snippets/binance_rest_private.cpp -->
```cpp
const BinanceAuth auth(BinanceCredentials::from_file("default"));  // ~/.binance/default
auto account = client.execute(BinanceAccountRequest{}, auth);      // RestResponse<BinanceAccount>
```

**WebSocket streams** — subscribe via `BinanceStreamClient`:

<!-- snippet: tests/readme_snippets/binance_ws_streams.cpp -->
```cpp
#include "exchange/binance/ws_streams.hpp"
#include "exchange/common/ix_ws_connection.hpp"
#include <spdlog/spdlog.h>
#include <chrono>
#include <thread>
using namespace exchange::binance::ws;

auto client = exchange::ws::make_exchange_ws_client(
    std::string(STREAM_URL), binance_stream_frame_descriptor);

BinanceAggTradeSubscribe req;
req.stream = agg_trade_stream("BTCUSDT");
auto [ack, handle] = client->subscribe(req, [](const BinanceAggTradeEvent& e) {
    spdlog::info("{} {} x {}", e.symbol, e.price, e.qty);  // e.agg_trade_id, e.is_buyer_maker, …
});

std::this_thread::sleep_for(std::chrono::seconds(10));
handle.cancel();
```

The full Binance type/endpoint/channel reference — including the trading WS API
(`order.place` / `order.cancel`) and how it signs each request — is in the comments of the
headers in [`include/exchange/binance/`](include/exchange/binance/) (`auth.hpp`, `rest_api.hpp`,
`ws_streams.hpp`, `ws_api.hpp`): the block at the top of each says what it holds, and the comment
above a type or a function says how it is used. The captured wire formats are in
[docs/plans/appendix-binance-message-formats.md](docs/plans/appendix-binance-message-formats.md).

---

## Coinbase

The Coinbase adapter (`exchange::coinbase::*`, library `cryptocogs::coinbase`) covers the Coinbase Exchange API
(once Coinbase Pro): **REST** public market data (8 requests) and private accounts, orders and fills (8), and the
**WebSocket feed**. Orders are placed over REST only; FIX order entry is not implemented. The feed is pub/sub with no
per-request id, so it has a client of its own, `CoinbaseStreamClient`, over the same `IWsConnection` transport as the
other adapters, instead of an `ExchangeWsClient`: a subscription takes effect when it is sent, and the feed's `error` and
`subscriptions` frames go to callbacks of their own. Two example programs (public, no credentials):

```bash
# Every public REST endpoint: time, products, product, book, ticker, trades, candles, stats
./build/bin/coinbase_rest_client_example ticker BTC-USD
./build/bin/coinbase_rest_client_example book BTC-USD --level 2

# The feed: ticker, level2, matches, heartbeat, or ticker + matches on one socket
./build/bin/coinbase_ws_client_example ticker BTC-USD
./build/bin/coinbase_ws_client_example multi BTC-USD
```

Coinbase refuses an unsigned subscription to the `level2` channel, so the example's `level2` uses `level2_batch`, the
public channel with the same frames (`subscribe_level2_batch`).

**REST** — `execute(req)` for a public request:

<!-- snippet: tests/readme_snippets/coinbase_rest.cpp -->
```cpp
#include "exchange/coinbase/rest_client.hpp"
#include <spdlog/spdlog.h>
using namespace exchange::coinbase::rest;

curl_global_init(CURL_GLOBAL_ALL);                 // once, before the first client
CoinbaseRestClient client;                         // https://api.exchange.coinbase.com

CoinbaseTickerRequest req;
req.product_id = "BTC-USD";
auto resp = client.execute(req);                   // RestResponse<CoinbaseTicker>
if (resp.ok && resp.result)
    spdlog::info("price={} bid={} ask={}", resp.result->price, resp.result->bid, resp.result->ask);
```

and `execute(req, creds)` for a private one, which the client signs (the four `CB-ACCESS-*` headers) before it sends it:

<!-- snippet: tests/readme_snippets/coinbase_rest_private.cpp -->
```cpp
auto creds    = CoinbaseCredentials::from_file("default");         // ~/.coinbase/default
auto accounts = client.execute(CoinbaseAccountsRequest{}, creds);  // RestResponse<CoinbaseAccountsResult>
```

**WebSocket feed** — `CoinbaseStreamClient` over the real transport:

<!-- snippet: tests/readme_snippets/coinbase_ws.cpp -->
```cpp
#include "exchange/coinbase/ws_streams.hpp"
#include "exchange/common/ix_ws_connection.hpp"
#include <spdlog/spdlog.h>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
using namespace exchange::coinbase::ws;

auto client = make_coinbase_stream_client(
    std::make_shared<exchange::ws::IxWsConnection>(std::string(STREAM_URL)));
client->set_on_error([](const CoinbaseErrorEvent& e) { spdlog::error("{}", e.message); });

auto handle = client->subscribe_ticker({"BTC-USD"}, [](const CoinbaseTickerEvent& e) {
    spdlog::info("{} price={} bid={} ask={}", e.product_id, e.price, e.best_bid, e.best_ask);
});
client->connect();  // the subscribe frame waits for the socket to open

std::this_thread::sleep_for(std::chrono::seconds(10));
handle.cancel();
client->disconnect();
```

The signed `user` channel is `subscribe_user(creds, product_ids, callback)`, with the same `CoinbaseCredentials`. The
wire formats, the signing and the venue's quirks are in the comments of the headers in
[`include/exchange/coinbase/`](include/exchange/coinbase/) (`auth.hpp`, `rest_api.hpp`, `rest_client.hpp`, `types.hpp`,
`ws_streams.hpp`): the block at the top of each says what it holds, and the comment above a type or a function says how
it is used.

---

## Crypto.com

The Crypto.com adapter (`exchange::cryptocom::*`, library `cryptocogs::cryptocom`) covers the Crypto.com Exchange v1
API: **REST** public market data (5 requests) and private balance, orders and trades (8), and the **WebSocket** market
and user endpoints. Orders are placed over REST only; advanced orders, bots, staking, fiat and margin are not covered. A
private request signs itself: its signature is a field of its JSON body. The WebSocket client is the generic
`ExchangeWsClient`, behind a `HeartbeatResponder` that answers the venue's heartbeats (Crypto.com disconnects a client
that does not). Two example programs (public, no credentials):

```bash
# Every public REST endpoint: instruments, tickers, book, candlestick, trades
./build/bin/cryptocom_rest_client_example tickers BTC_USD
./build/bin/cryptocom_rest_client_example book BTC_USD --depth 10

# The market endpoint: ticker, trade, book, candlestick, or ticker + trade on one socket
./build/bin/cryptocom_ws_client_example ticker BTC_USD
./build/bin/cryptocom_ws_client_example book BTC_USD --depth 10 --seconds 35   # spans a heartbeat
```

**REST** — `execute(req)` for a public request:

<!-- snippet: tests/readme_snippets/cryptocom_rest.cpp -->
```cpp
#include "exchange/cryptocom/rest_client.hpp"
#include <spdlog/spdlog.h>
using namespace exchange::cryptocom::rest;

curl_global_init(CURL_GLOBAL_ALL);                 // once, before the first client
CryptoComRestClient client;                        // https://api.crypto.com

CryptoComTickersRequest req;
req.instrument_name = "BTC_USD";                   // leave it out for every instrument
auto resp = client.execute(req);                   // RestResponse<CryptoComTickersResult>
if (resp.ok && resp.result)
    for (const auto& t : resp.result->tickers)
        spdlog::info("{} last={} bid={} ask={}", t.instrument_name, t.last, t.bid, t.ask);
```

and `execute(req, creds)` for a private one, which builds and signs its own envelope:

<!-- snippet: tests/readme_snippets/cryptocom_rest_private.cpp -->
```cpp
auto creds   = CryptoComCredentials::from_file("default");          // ~/.cryptocom/default
auto balance = client.execute(CryptoComUserBalanceRequest{}, creds); // RestResponse<CryptoComUserBalanceResult>
```

**WebSocket** — the market endpoint:

<!-- snippet: tests/readme_snippets/cryptocom_ws.cpp -->
```cpp
#include "exchange/cryptocom/ws.hpp"
#include "exchange/common/ix_ws_connection.hpp"
#include <spdlog/spdlog.h>
#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
using namespace exchange::cryptocom::ws;

// The Host header has no port: Crypto.com refuses the ":443" that ixwebsocket would send.
auto conn = std::make_shared<exchange::ws::IxWsConnection>(
    std::string(MARKET_WS_URL), std::map<std::string, std::string>{{"Host", std::string(WS_HOST)}});
auto client = make_cryptocom_market_client(conn);  // answers the heartbeats
conn->connect();                                   // the subscribe frame waits for the socket to open

CryptoComTickerSubscribe req;
req.channel = ticker_channel("BTC_USD");
auto [ack, handle] = client->subscribe(std::move(req), [](const CryptoComTickerEvent& e) {
    spdlog::info("{} last={} bid={} ask={}", e.instrument_name, e.last, e.bid, e.ask);
});
if (!ack.ok)
    spdlog::error("subscribe failed: {}", ack.error.value_or("unknown"));

std::this_thread::sleep_for(std::chrono::seconds(12));
handle.cancel();
conn->disconnect();
```

The user endpoint is `USER_WS_URL` with `make_cryptocom_user_client`: a `CryptoComAuthRequest` goes through `execute()`
before any `user.*` subscription (`user_order_channel(instrument)`, `USER_BALANCE_CHANNEL`). The wire formats, the
signing and the venue's quirks are in the comments of the headers in
[`include/exchange/cryptocom/`](include/exchange/cryptocom/) (`auth.hpp`, `heartbeat_connection.hpp`, `rest_api.hpp`,
`rest_client.hpp`, `types.hpp`, `ws.hpp`): the block at the top of each says what it holds, and the comment above a type
or a function says how it is used.

---

## Revolut X

The Revolut X adapter (`exchange::revolutx::*`, library `cryptocogs::revolutx`) covers the Revolut X crypto exchange:
**REST** public market data (6 requests), private market data, own trades, balances and configuration (9), and orders
(8: place, replace, read, list active and historical, fills, cancel one and cancel all), and the **WebSocket** market
data channels (`order_book` and `tickers`). Orders are placed over REST only, and the venue's WebSocket has no private
channel. `RevolutXReplaceOrderRequest` replaces an order in one call; the venue gives a replaced limit order a new id,
which is the one in the answer. A request is signed with an Ed25519 key, not an HMAC secret: the credentials name the
key's PEM file. There is one host and no test environment. A request names a pair `BTC-USD`, and a response names it
`BTC/USD`. Two example programs:

```bash
# Every public REST endpoint (no credentials): order-book, tickers, candles, trades, currencies, pairs
./build/bin/revolutx_rest_client_example order-book BTC-USD --limit 5
./build/bin/revolutx_rest_client_example tickers BTC-USD ETH-USD

# Two private ones that only read
./build/bin/revolutx_rest_client_example balances --credentials default

# The WebSocket, which the venue signs for market data too: book, or tickers
./build/bin/revolutx_ws_client_example book BTC-USD --credentials default --limit 10
./build/bin/revolutx_ws_client_example tickers BTC-USD ETH-USD --credentials default --seconds 45   # outlasts the 20 s idle limit
```

**REST** — `execute(req)` for a public request:

<!-- snippet: tests/readme_snippets/revolutx_rest.cpp -->
```cpp
#include "exchange/revolutx/rest_client.hpp"
#include <spdlog/spdlog.h>
using namespace exchange::revolutx::rest;

curl_global_init(CURL_GLOBAL_ALL);                 // once, before the first client
RevolutXRestClient client;                         // https://revx.revolut.com

RevolutXPublicOrderBookRequest req;
req.symbol = "BTC-USD";                            // a request says BTC-USD; a response says BTC/USD
req.limit  = 10;
auto resp = client.execute(req);                   // RestResponse<RevolutXPublicOrderBook>
if (!resp.ok)
    spdlog::error("{}", resp.first_error());       // the venue's message first: "No such pair: BTC-BTC"
else if (resp.result && !resp.result->bids.empty())
    spdlog::info("best bid {} x {}", resp.result->bids[0].price, resp.result->bids[0].quantity);
```

and `execute(req, creds)` for a private one, which the client signs (the three `X-Revx-*` headers) before it sends it:

<!-- snippet: tests/readme_snippets/revolutx_rest_private.cpp -->
```cpp
auto creds    = RevolutXCredentials::from_file("default");        // ~/.revolutx/default
auto balances = client.execute(RevolutXBalancesRequest{}, creds); // RestResponse<RevolutXBalances>
```

Every venue's response carries the HTTP status and the delay that the venue asked for, so a rate-limit refusal is read as
fields and no error text is matched. `retry_after` is the response's `Retry-After` header in milliseconds, converted from the
venue's unit (Revolut X sends milliseconds, the others are read as seconds; Binance's is not converted), and is empty when
the response had none:

<!-- snippet: tests/readme_snippets/revolutx_rest_rate_limit.cpp -->
```cpp
auto resp = client.execute(RevolutXBalancesRequest{}, creds);
std::chrono::milliseconds wait{0};
if (resp.http_status == 429) {                                  // refused for the rate limit: 0 means no HTTP response came
    wait = resp.retry_after.value_or(std::chrono::seconds{1});  // the venue's Retry-After, when it sent one
    spdlog::warn("rate limited, next request in {} ms", wait.count());
}
```

**WebSocket** — the order book of one pair:

<!-- snippet: tests/readme_snippets/revolutx_ws.cpp -->
```cpp
#include "exchange/revolutx/ws.hpp"
#include "exchange/common/ix_ws_connection.hpp"
#include <spdlog/spdlog.h>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <utility>
using namespace exchange::revolutx::ws;

auto creds = RevolutXCredentials::from_file("default");  // the venue signs every connection, market data too
auto conn  = std::make_shared<exchange::ws::IxWsConnection>(std::string(WS_URL));
conn->set_header_provider([creds] { return revolutx_ws_headers(creds); });  // signed afresh for each handshake
conn->set_ping_interval(WS_PING_INTERVAL);               // the venue closes a connection silent for 20 s
auto client = make_revolutx_ws_client(conn, [](const RevolutXWsError& e) {  // every error frame of the venue
    spdlog::error("venue error {}: {}", e.code, e.message);
});
conn->connect();                                         // the subscribe frame waits for the socket to open

RevolutXOrderBookSubscribe req;
req.symbol = "BTC-USD";
req.limit  = 10;                                         // levels a side, 1 to 50
auto [ack, handle] = client->subscribe(std::move(req), [](const RevolutXOrderBookEvent& e) {
    if (e.kind == RevolutXWsEventKind::Resync)
        return;                                          // apply no delta until the next snapshot
    spdlog::info("{} {} seq={} bids={} asks={}", e.symbol, to_string(e.kind), e.seq.value_or(0), e.bids.size(),
                 e.asks.size());
});
if (!ack.ok)
    spdlog::error("subscribe failed: {}", ack.error.value_or("unknown"));

std::this_thread::sleep_for(std::chrono::seconds(12));
handle.cancel();
conn->disconnect();
```

An order book subscription delivers a snapshot and then deltas: each delta's `seq` is the one before plus one, a
level whose quantity is `0` has left the book, and on a gap the caller cancels the subscription and subscribes again.
`RevolutXTickersSubscribe` takes a list of symbols. A subscription ends with its connection, so a caller subscribes
again after a reconnect. The wire formats, the signing and the venue's quirks are in the comments of the headers in
[`include/exchange/revolutx/`](include/exchange/revolutx/) (`auth.hpp`, `rest_api.hpp`, `rest_client.hpp`, `types.hpp`,
`ws.hpp`): the block at the top of each says what it holds, and the comment above a type or a function says how it is
used.

---

## Building your own project

The build produces up to seven static libraries: two that are always built, `exchange_common`
(the generic WebSocket-client engine, which needs no libcurl) and `exchange_http` (the shared
libcurl transport), and one adapter per exchange, each linking both: `cryptocogs::kraken`,
`cryptocogs::binance`, `cryptocogs::coinbase`, `cryptocogs::cryptocom` and `cryptocogs::revolutx`. Link
whichever adapter(s) you use — each one transitively pulls in `exchange_common`,
`exchange_http`, OpenSSL, and libcurl, so you do not name those yourself.

| CMake option | Default | Effect |
|---|---|---|
| `CRYPTOCOGS_BUILD_KRAKEN` | `ON` | Build the Kraken adapter + its tests/examples |
| `CRYPTOCOGS_BUILD_BINANCE` | `ON` | Build the Binance adapter + its tests/examples |
| `CRYPTOCOGS_BUILD_COINBASE` | `ON` | Build the Coinbase adapter + its tests/examples |
| `CRYPTOCOGS_BUILD_CRYPTOCOM` | `ON` | Build the Crypto.com adapter + its tests/examples |
| `CRYPTOCOGS_BUILD_REVOLUTX` | `ON` | Build the Revolut X adapter + its tests/examples |
| `CRYPTOCOGS_BUILD_TESTS` | `ON` | Build unit tests and example programs |
| `CRYPTOCOGS_WARNINGS_AS_ERRORS` | `ON` (top level only) | `-Werror` on cryptocogs's own targets, on top of `-Wall -Wextra -Wpedantic`; a project that fetches cryptocogs keeps its own flags |

The five exchange flags are independent: each one drops only its own adapter, tests and
examples, so `-DCRYPTOCOGS_BUILD_KRAKEN=OFF` builds the other four, and turning off all
but one builds a tree of a single exchange. `exchange_common` and `exchange_http` are
always built, and with all five flags `OFF` CMake warns that nothing will be built.

A build of cryptocogs itself is strict: its own targets compile with `-Wall -Wextra -Wpedantic` and `-Werror` on GCC and Clang, and
none of it reaches a dependency or a project that fetches it. `-DCRYPTOCOGS_WARNINGS_AS_ERRORS=OFF` takes `-Werror` off, for a build
where a newer compiler's new warning would otherwise stop you before it is fixed. A build tree keeps the value it was configured
with; `cmake --preset <tree> -UCRYPTOCOGS_WARNINGS_AS_ERRORS` sets it back to the default.

### CMake (FetchContent)

```cmake
include(FetchContent)
FetchContent_Declare(cryptocogs
    GIT_REPOSITORY https://github.com/tomlin256/cryptocogs.git
    GIT_TAG        v6.1.0
)
FetchContent_MakeAvailable(cryptocogs)

target_link_libraries(my_app PRIVATE cryptocogs::kraken)   # and/or cryptocogs::binance, ::coinbase, ::cryptocom, ::revolutx
```

v1.0.0 is the first release that is C++23 and needs CMake 4.0; v0.6.0 and the tags before it are C++17 and CMake 3.15.
v2.0.0 gave the 14 public enums an underlying type of `std::uint8_t`, which changes the layout of the structs that hold
them: moving from 1.x, rebuild everything that includes the headers. v3.0.0 holds the Kraken types to Kraken's documentation,
which removes, renames and retypes members and changes the layout of most of the types: moving from 2.x, rebuild everything
that includes the Kraken headers, and change the code that names a member that the
[release notes](https://github.com/tomlin256/cryptocogs/releases/tag/v3.0.0) list. v4.0.0 makes Crypto.com's `API_PREFIX` a
`std::string_view` and `CryptoComCreateOrderRequest::exec_inst` a list of `ExecInst`, and removes `EXEC_INST_POST_ONLY`; no
type's layout changes: moving from 3.x, change the Crypto.com code that the
[release notes](https://github.com/tomlin256/cryptocogs/releases/tag/v4.0.0) list. v5.0.0 makes
`IWsConnection::send` name the connection that a frame is for, adds `connection()`, removes the two request templates of
`common/rest.hpp`, and changes the layout of `ExchangeWsClient` and `IxWsConnection`: moving from 4.x, rebuild everything
that includes their headers, and change a transport of your own, or a call of `send`, as the
[release notes](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.0) say. v6.0.0 gives a WebSocket close callback a
`WsClose` and an error callback a `WsError` in place of their text, moves `HttpResponse` to `common/rest.hpp` with the response
headers in it, and adds `http_status` and `retry_after` to `RestResponse<T>`, which changes the layout of all three: moving
from 5.x, rebuild everything that includes the headers, and change a close or error callback, or a transport of your own, as
the [release notes](https://github.com/tomlin256/cryptocogs/releases/tag/v6.0.0) say.

The library is C++23. Linking a `cryptocogs::` target asks CMake for `cxx_std_23`, so your target is compiled as C++23
(a higher standard of your own is left alone), and a header included below C++23 stops with `cryptocogs requires C++23`;
a build outside CMake must pass `-std=c++23` itself. Adding the library with `FetchContent` needs CMake 4.0 or later in
your project too, because the library's own `CMakeLists.txt` asks for it.

### Installing & `find_package`

```bash
cmake -B build -DCRYPTOCOGS_BUILD_TESTS=OFF
cmake --build build
cmake --install build --prefix /your/prefix
```

This installs the static libraries (six, with every exchange flag on), the public headers,
and a CMake package config. A downstream project then just:

```cmake
find_package(cryptocogs 6 REQUIRED)      # add -DCMAKE_PREFIX_PATH=/your/prefix
target_link_libraries(my_app PRIVATE cryptocogs::kraken)   # and/or cryptocogs::binance, ::coinbase, ::cryptocom, ::revolutx
```

`find_package(cryptocogs 6)` accepts any 6.y.z release and nothing older or newer (`SameMajorVersion`), so a project
that still asks for 5 is refused rather than handed a library that its code may no longer compile against.

The install is **self-contained**: OpenSSL and libcurl are resolved via
`find_dependency`, and the header-only `nlohmann_json` is vendored into the
prefix — a consumer needs no separate `nlohmann_json` (if you already use your
own, note that the bundled copy sits on cryptocogs's include path). `IxWsConnection`
(the real WebSocket transport) still needs `ixwebsocket` linked separately, as it
is not part of the installed package. The install rules are gated by
`CRYPTOCOGS_INSTALL` (on for a top-level build, off when cryptocogs is pulled in via
`FetchContent`).

An installed package does not need CMake 4: it asks for `cxx_std_23` and nothing newer, and CMake 3.31.12 configured,
built and ran a consumer against one (compiling it as `-std=gnu++2b`, CMake 3's spelling of C++23). `cxx_std_23` needs
CMake 3.20 or later, and a release that knows your compiler's C++23 flag: CMake 3.20.6 does not know Apple Clang 21's.

### Linker flags (manual)

```
-L/path/to/cryptocogs/build/src -lkraken -lexchange_common -lexchange_http -lcurl -lssl -lcrypto
```

For WebSocket support, also link against ixwebsocket:

```
-lixwebsocket -lz
```

> **Upgrading from a pre-`exchange::`-refactor checkout?** The deprecated
> `kraken_*.hpp` headers and the `kraken::` namespace shim were **removed in
> v0.1.1**. Use the `exchange::kraken::*` surface shown throughout this README;
> the [migration guide](docs/plans/appendix-migration-guide.md) maps every
> old name to its replacement.

---

## Usage patterns

### Credentials

Each exchange's credentials type reads them with `from_file(name)` from a TOML file of top-level string keys:

| Exchange | Credentials | File | Keys |
|---|---|---|---|
| Kraken | `exchange::kraken::rest::KrakenCredentials` | `~/.kraken/<name>` | `api_key`, `api_secret` (base64) |
| Binance | `exchange::binance::rest::BinanceCredentials` | `~/.binance/<name>` | `api_key`, `api_secret` (read into `secret_key`) |
| Coinbase | `exchange::coinbase::rest::CoinbaseCredentials` | `~/.coinbase/<name>` | `api_key`, `api_secret` (base64), `passphrase` |
| Crypto.com | `exchange::cryptocom::rest::CryptoComCredentials` | `~/.cryptocom/<name>` | `api_key`, `api_secret` |
| Revolut X | `exchange::revolutx::rest::RevolutXCredentials` | `~/.revolutx/<name>` | `api_key`, `private_key_file` (the path of the Ed25519 private key's PEM; a relative path is read from the file's directory) |

`from_file(name, location)` reads `<location>/<name>` instead. A file that is missing or malformed, or a key that is
absent, empty or not a string, throws `std::runtime_error`. A private call takes the credentials, or for Binance a
`BinanceAuth` made from them (see [Binance](#binance)). With Kraken's:

<!-- snippet: tests/readme_snippets/kraken_credentials.cpp -->
```cpp
// From ~/.kraken/default, a TOML file: api_key = "..." and api_secret = "..." (base64)
auto creds = exchange::kraken::rest::KrakenCredentials::from_file("default");

// Inline
const exchange::kraken::rest::KrakenCredentials inline_creds{ .api_key = "...", .api_secret = "..." };
```

### REST — public endpoint

<!-- snippet: tests/readme_snippets/kraken_rest_public.cpp -->
```cpp
curl_global_init(CURL_GLOBAL_ALL);  // once, before the first client
{
    exchange::kraken::rest::KrakenRestClient client;

    exchange::kraken::rest::GetTickerRequest req;
    req.pairs = {"XXBTZUSD"};

    auto resp = client.execute(req);   // RestResponse<TickerResult>
    if (resp.ok && resp.result) {
        // use resp.result->...
    }
}
curl_global_cleanup();              // once, after the last client is gone
```

### REST — private endpoint

<!-- snippet: tests/readme_snippets/kraken_rest_private.cpp -->
```cpp
auto resp = client.execute(exchange::kraken::rest::GetAccountBalanceRequest{}, creds);
// resp is RestResponse<AccountBalanceResult>
```

Always check `resp.ok` before dereferencing `resp.result`:

<!-- snippet: tests/readme_snippets/kraken_rest_errors.cpp -->
```cpp
if (resp.ok && resp.result) {
    // safe to use resp.result->...
} else {
    for (const auto& e : resp.errors)
        spdlog::error("{}", e);
}
```

### REST — placing an order

<!-- snippet: tests/readme_snippets/kraken_rest_add_order.cpp -->
```cpp
exchange::kraken::rest::AddOrderRequest req;
req.pair            = "XBTUSD";
req.order.ordertype = exchange::kraken::OrderType::Limit;
req.order.type      = exchange::kraken::Side::Buy;
req.order.volume    = exchange::TickPrice::from(0.001, 8);                // exact decimals: 8 places
req.order.price     = exchange::kraken::rest::RestPrice::absolute(
    exchange::TickPrice::from(26500.0, 1));                            // and 1

auto resp = client.execute(req, creds);  // RestResponse<AddOrderResult>
if (resp.ok && resp.result)
    spdlog::info("txid: {}", resp.result->txids[0]);
```

### REST — timeouts

Every REST client bounds each call. By default it gives up on a connection that is not made within 10 s, and on a call that has not
finished within 30 s. To change either limit, pass `exchange::rest::HttpTimeouts` as the second constructor argument. Both limits must
be positive (`std::invalid_argument` otherwise):

<!-- snippet: tests/readme_snippets/kraken_rest_timeouts.cpp -->
```cpp
using namespace std::chrono_literals;

exchange::kraken::rest::KrakenRestClient client(
    "https://api.kraken.com", exchange::rest::HttpTimeouts{.connect = 5s, .total = 15s});
```

`BinanceRestClient`, `CoinbaseRestClient` and `CryptoComRestClient` take the same argument.

A call that runs out of time comes back with `resp.ok == false` and one line in `resp.errors` that gives both limits and says whether
the request was sent:

```
request failed: curl_easy_perform failed: Timeout was reached (connect limit 5000 ms, total limit 15000 ms). The request was not sent.
request failed: curl_easy_perform failed: Timeout was reached (connect limit 5000 ms, total limit 15000 ms). The request may have been received and acted on: its outcome is unknown, so check the exchange before sending it again.
```

After the first, nothing reached the server and the call can be repeated. After the second, an order may be live at the exchange: check
your open orders before you send it again, or you may place it twice. The second text is also the one used when libcurl cannot say how
far the call got. The shared transport, `exchange::rest::CurlHttpClient`, throws a `std::runtime_error` with the same text; the four
clients catch it and put it in `resp.errors`.

### REST — connections

Every request reuses an open connection when there is one, whatever its method: `exchange::rest::CurlHttpClient` keeps its connections
between calls, so a call pays for a TCP connect, and a TLS handshake for `https`, only when the client has none open.

A POST, a PUT or a DELETE is written at most once. When an attempt gets no reply (the server closed or reset a connection that an earlier
request had used, or refused an HTTP/2 stream), libcurl cannot tell a request that the server never read from one that it read and
acted on, and it writes the request again on another connection: for an order, that would be an order placed twice. The transport stops
the second write, and the call comes back with `resp.ok == false` and this line in `resp.errors`:

```
request failed: curl_easy_perform failed: no reply came to the first attempt, and the request was not sent a second time. The request may have been received and acted on: its outcome is unknown, so check the exchange before sending it again.
```

The request went out once and may have been acted on: check your open orders before you send an order again, or you may place it
twice. A POST, a PUT or a DELETE can fail after it went out in other ways (a new connection that closes without a reply, a reply that is cut
short), and the same is true of those, though their text is libcurl's and does not say so yet
([#57](https://github.com/tomlin256/cryptocogs/issues/57)).

A GET is safe to repeat, so libcurl's second attempt is left to run and the call returns its reply.

The rule rests on an option that an older libcurl does not have. The build refuses one (see [Dependencies](#dependencies)), and if the
libcurl in use at run time lacks the option, a POST, a PUT or a DELETE fails before anything is sent, with a text that names both libcurls.

### WebSocket — `KrakenWsClient` (recommended)

`KrakenWsClient` is the high-level wrapper. It handles connection lifecycle, auto-assigns request IDs, matches responses to pending handlers, and exposes typed callbacks.

<!-- snippet: tests/readme_snippets/kraken_ws_client.cpp -->
```cpp
#include "exchange/kraken/ws_client.hpp"
#include "exchange/common/ix_ws_connection.hpp"
#include <spdlog/spdlog.h>
#include <utility>

// Connect
auto client = exchange::ws::make_exchange_ws_client(std::string(exchange::kraken::ws::PUBLIC_WS_URL), exchange::kraken::ws::kraken_frame_descriptor);

// Ping (single request → single response)
auto pong = client->execute(exchange::kraken::ws::PingRequest{});  // WsResponse<PongMessage>

// Subscribe (request → ack + continuous push)
exchange::kraken::ws::BookSubscribeRequest sub;
sub.symbols = {"BTC/USD"};
sub.depth   = 10;

auto [ack, handle] = client->subscribe(
    std::move(sub),
    [](const exchange::kraken::ws::BookMessage& msg) {
        // called for every book update
        spdlog::info("{} bids={} asks={}", msg.data[0].symbol, msg.data[0].bids.size(), msg.data[0].asks.size());
    }
);

handle.cancel();  // stop receiving updates
```

### WebSocket — async variants

<!-- snippet: tests/readme_snippets/kraken_ws_async.cpp -->
```cpp
// Returns at once, with a std::future of the response
auto fut  = client->execute_async(exchange::kraken::ws::PingRequest{});
auto pong = fut.get();  // WsResponse<PongMessage>, once it has come

auto sub_fut = client->subscribe_async(sub, callback);  // a std::future of the (ack, handle) pair
auto [ack, handle] = sub_fut.get();
```

### WebSocket — the transport

`exchange::ws::IxWsConnection` (`exchange/common/ix_ws_connection.hpp`) is the transport over ixwebsocket. When a connection
closes, it opens the next of its own accord (unless told not to: `set_reconnect_after_close(false)`), with ixwebsocket's
retry policy, each with an `ix::WebSocket` of its own, so that
nothing written for one connection goes out on the next. A transport of your own implements `exchange::ws::IWsConnection`
(`exchange/common/ws.hpp`, whose comments give the contract): it numbers its connections (`connection()`), and
`send(msg, connection)` sends a frame on the connection it names, or returns `false` having sent nothing once that connection
is no longer open.

A close reaches the close callback (`IWsConnection::set_on_close`, `ExchangeWsClient::set_on_disconnect`) as a `WsClose`: the
close frame's `code` as a number (empty for a drop with no close frame), its `reason`, and whether it was the peer's;
`to_string(close)` is one line for a log. An error reaches the error callback as a `WsError`, whose `http_status` is set when
the server refused the upgrade, and an `IWsErrorHandler` hears of that through `on_handshake_refused(status, reason)`. A
caller of `WsReconnectSession` that reads a code which a prompt reconnect would only repeat, such as Revolut X's
`WS_CLOSE_CONNECTION_LIMIT`, gives `scheduleReconnect(reason, atLeast)` the least time to wait first. It also
calls `set_reconnect_after_close(false)` on its `IxWsConnection` before `connect()`: otherwise the transport opens the next
connection as soon as the close callback returns, whatever the session waits.

### WebSocket — subscription channels

| Channel | Request type | Push message | Auth required |
|---|---|---|---|
| `Ticker` | `TickerSubscribeRequest` | `TickerMessage` | No |
| `Book` | `BookSubscribeRequest` | `BookMessage` | No |
| `Book`, with each number as printed | `BookTextSubscribeRequest` | `BookTextMessage` | No |
| `Level3` | `Level3SubscribeRequest` | `Level3Message` | Yes |
| `Level3`, with each number as printed | `Level3TextSubscribeRequest` | `Level3TextMessage` | Yes |
| `Trade` | `TradeSubscribeRequest` | `TradeMessage` | No |
| `OHLC` | `OHLCSubscribeRequest` | `OHLCMessage` | No |
| `Instrument` | `InstrumentSubscribeRequest` | `InstrumentMessage` | No |
| `Executions` | `ExecutionsSubscribeRequest` | `ExecutionsMessage` | Yes |
| `Balances` | `BalancesSubscribeRequest` | `BalancesMessage` | Yes |

Private channels need a token obtained via `GetWebSocketsTokenRequest` over REST. Pass it in the subscribe request's `token` field.
`Executions` and `Balances` are on `PRIVATE_WS_URL`, and `Level3` is on an endpoint of its own, `LEVEL3_WS_URL`.

A request has the parameters of its channel's page, under the page's names: `depth` (book, level3), `interval` (ohlc),
`event_trigger` (ticker), `include_tokenized_assets` and `execution_venue` (instrument), `snap_orders`, `snap_trades`,
`order_status` and `ratecounter` (executions), `rebased` and `users` (executions, balances). The executions page deprecates
`snapshot` on that channel, so a request that sets it there is refused ([#66](https://github.com/tomlin256/cryptocogs/issues/66)).
`handle.cancel()` sends the unsubscribe with the subscription's parameters, which the venue needs to find the subscription.

Kraken sends a `checksum` with every book message, made of the digits of the top ten levels as the venue printed them, and a
double does not hold those digits for every quantity. A caller that checks it subscribes with `BookTextSubscribeRequest` in
place of `BookSubscribeRequest`: the same subscription, whose `BookTextMessage` gives each level `price_text` and `qty_text`
(the two numbers as printed, trailing zeros included: `"36430436.79559571"`) beside `price` and `qty`.
`book_checksum(asks, bids)` gives the checksum of a book the caller keeps (best level first on each side), to compare with the
message's `checksum`. The texts cost a second read of every frame, so the plain request does not pay for them; use one request
type or the other for a channel on a client. `Level3TextSubscribeRequest` is the same for `level3` (`limit_price_text`,
`order_qty_text`).

### WebSocket — trading methods

Each goes through `execute()` on `PRIVATE_WS_URL`, with the token in the request's `token` field.

| Method | Request type | Response |
|---|---|---|
| `add_order` | `AddOrderRequest` | `AddOrderResponse` |
| `amend_order` | `AmendOrderRequest` | `AmendOrderResponse` |
| `edit_order` | `EditOrderRequest` | `EditOrderResponse` |
| `cancel_order` | `CancelOrderRequest` | `CancelOrderResponse` |
| `cancel_all` | `CancelAllRequest` | `CancelAllResponse` |
| `cancel_all_orders_after` | `CancelAllOrdersAfterRequest` | `CancelAllOrdersAfterResponse` |
| `batch_add` | `BatchAddRequest` | `BatchAddResponse` |
| `batch_cancel` | `BatchCancelRequest` | `BatchCancelResponse` |

A `CancelOrderRequest` names one order. Kraken answers each order of a cancel separately, and the client resolves a request with its
first answer ([#83](https://github.com/tomlin256/cryptocogs/issues/83)), so several orders go in a `BatchCancelRequest`.
`CancelAllOrdersAfterRequest` is the dead man's switch: every order is cancelled when `timeout` seconds pass without another such
request, and a `timeout` of 0 turns it off.

---

## REST endpoint reference

Each request has the parameters of its endpoint in Kraken's Spot REST OpenAPI document, under the document's names, and each result
reads the fields that the document gives it; what the document deprecates is not offered. Every private request has `otp`, the
one-time password of a key with two-factor authentication. The account-data requests have `account_id`, for a wallet account other
than the default one, which is sent in the query. For xStocks, Ticker, OHLC, Depth and Trades need `asset_class` set to
`tokenized_asset`, and AssetPairs `aclass_base`; `rebase_multiplier` says whether their amounts are in terms of the equity or of the
tokens.

### Public

| Request | Path | Response |
|---|---|---|
| `GetServerTimeRequest` | `/0/public/Time` | `ServerTime` |
| `GetSystemStatusRequest` | `/0/public/SystemStatus` | `SystemStatus` |
| `GetAssetInfoRequest` | `/0/public/Assets` | `AssetInfoResult` |
| `GetAssetPairsRequest` | `/0/public/AssetPairs` | `AssetPairsResult` |
| `GetTickerRequest` | `/0/public/Ticker` | `TickerResult` |
| `GetOHLCRequest` | `/0/public/OHLC` | `OHLCResult` |
| `GetOrderBookRequest` | `/0/public/Depth` | `OrderBookResult` |
| `GetRecentTradesRequest` | `/0/public/Trades` | `RecentTradesResult` |

### Private — account

| Request | Response |
|---|---|
| `GetAccountBalanceRequest` | `AccountBalanceResult` |
| `GetExtendedBalanceRequest` | `ExtendedBalanceResult` |
| `GetTradeBalanceRequest` | `TradeBalance` |
| `GetOpenOrdersRequest` | `OpenOrdersResult` |
| `GetClosedOrdersRequest` | `ClosedOrdersResult` |
| `QueryOrdersRequest` | `QueryOrdersResultWrapper` |
| `GetTradesHistoryRequest` | `TradesHistoryResult` |
| `QueryTradesRequest` | `QueryTradesResultWrapper` |
| `GetOpenPositionsRequest` | `OpenPositionsResult` |
| `GetLedgersRequest` | `LedgersResult` |
| `QueryLedgersRequest` | `QueryLedgersResultWrapper` |

### Private — trading

| Request | Response |
|---|---|
| `AddOrderRequest` | `AddOrderResult` |
| `AddOrderBatchRequest` | `AddOrderBatchResult` |
| `EditOrderRequest` | `EditOrderResult` |
| `AmendOrderRequest` | `AmendOrderResult` |
| `CancelOrderRequest` | `CancelOrderResult` |
| `CancelAllOrdersRequest` | `CancelAllResult` |
| `CancelAllOrdersAfterRequest` | `CancelAllAfterResult` |
| `CancelOrderBatchRequest` | `CancelOrderBatchResult` |

### Private — other

| Request | Response |
|---|---|
| `GetWebSocketsTokenRequest` | `WebSocketsTokenResult` |
| `GetDepositMethodsRequest` | `DepositMethodsResult` |
| `GetDepositAddressesRequest` | `DepositAddressesResult` |
| `WithdrawRequest` | `WithdrawResult` |
| `CancelWithdrawalRequest` | `CancelWithdrawalResult` |
| `CreateSubaccountRequest` | `CreateSubaccountResult` |
| `AllocateEarnRequest` | `EarnBoolResult` |
| `DeallocateEarnRequest` | `EarnBoolResult` |

---

## Running the tests

```bash
ctest --preset release-macos-arm64                     # a tree made with the presets; `cmake --list-presets` lists yours
ctest --test-dir build --output-on-failure                # the tree the quick start made
```

clang-tidy runs as tests too, off until a configure names the tool. It is LLVM 23: `brew install llvm` on a Mac (keg-only, so link
its `clang-tidy` and `clangd` into a directory on your `PATH`), `clang-tidy-23` from [apt.llvm.org](https://apt.llvm.org) on Ubuntu.
The tests are green ([plan clear-clang-tidy-findings](docs/plans/clear-clang-tidy-findings.md), [#46](https://github.com/tomlin256/cryptocogs/issues/46)), so a new finding turns its unit red; [`build_tools_clang_tidy.cmake`](cmake/shared/modules/build_tools_clang_tidy.cmake), the copy of build-tools' gate, says what each one proves. CI runs them on every push and pull request that changes more than documentation ([`clang-tidy.yml`](.github/workflows/clang-tidy.yml), [plan clang-tidy-ci-job](docs/plans/clang-tidy-ci-job.md)).

```bash
cmake --preset debug-macos-arm64 -DCRYPTOCOGS_CLANG_TIDY=clang-tidy
ctest --preset debug-macos-arm64 -R '^clang_tidy_' -j8
```

Tests require no network access or credentials: all I/O is mocked, except tests that talk to a
server of their own on `127.0.0.1`. `ctest --preset <tree> -N` lists what a tree runs, which is:

- each exchange's unit tests: request signing, request building, JSON parsing, the REST client
  against a mock HTTP performer, and the WebSocket client against `MockWsConnection`;
- the exchange-agnostic unit tests (`TickPrice`, the credentials file, the HTTP client, the
  WebSocket transports), which build with any one exchange on;
- the repository's checks, `cmake -P` scripts in `tests/*_checks/`, which hold what the build
  files, the workflows, `CLAUDE.md` and this README say to the build and to one another (the
  libcurl floor, the warning and sanitizer wiring, the plan docs, and the Dependencies table
  below), and fifteen from [build-tools](https://github.com/tomlin256/build-tools), a copy of
  which is in `cmake/shared/` (the copy itself, the build-tree guard and the presets, the CMake
  floor, the package version, the headers' C++23 guard, the paths that CI ignores, the size of
  `CLAUDE.md`, the directives that no CMake file may call, the warning flags of every compile
  unit, the option that no workflow may turn off, the clang-tidy configuration and workflow,
  and, in a sanitizer tree, its canaries and the options of every compile unit and link line);
- clang-tidy, when a configure names the tool (above).

Each exchange flag drops only its own unit tests: a tree configured with
`-DCRYPTOCOGS_BUILD_KRAKEN=OFF` runs the other three exchanges' tests and the
exchange-agnostic ones.

---

## Dependencies

CMake fetches these libraries at configure time, at the versions below. The pins are in
[`CMakeLists.txt`](CMakeLists.txt) and [`tests/CMakeLists.txt`](tests/CMakeLists.txt), and
`test_readme_dependencies` holds this table to them. nlohmann/json and toml++ are always
fetched; the others only when the option named in the last column is on.

| Library | Version | Needed by |
|---|---|---|
| [nlohmann/json](https://github.com/nlohmann/json) | v3.12.0 | the library: its public headers include it, so an install carries a copy |
| [toml++](https://github.com/marzer/tomlplusplus) | v3.4.0 | the library, at build time only: the credentials-file loader |
| [IXWebSocket](https://github.com/machinezone/IXWebSocket) | v13.0.0 | the examples and tests (`CRYPTOCOGS_BUILD_TESTS`): `IxWsConnection`, the real WebSocket transport |
| [Google Test](https://github.com/google/googletest) | v1.18.0 | the unit tests (`CRYPTOCOGS_BUILD_TESTS`) |
| [spdlog](https://github.com/gabime/spdlog) | v1.17.0 | the examples (`CRYPTOCOGS_BUILD_TESTS`) |
| [CLI11](https://github.com/CLIUtils/CLI11) | v2.7.2 | the examples (`CRYPTOCOGS_BUILD_TESTS`) |
| [backward-cpp](https://github.com/bombela/backward-cpp) | v1.6 | the examples (`CRYPTOCOGS_BUILD_TESTS`) |
| [Google Benchmark](https://github.com/google/benchmark) | v1.9.5 | the benchmarks (`CRYPTOCOGS_BUILD_BENCHMARKS`, `OFF` by default) |
| OpenSSL | system | the library: `sudo apt install libssl-dev` |
| libcurl | system (libcurl 7.80.0 or later) | the REST clients: `sudo apt install libcurl4-openssl-dev` |
| zlib | system | IXWebSocket, so the examples and tests: `sudo apt install zlib1g-dev` |

---

## License

MIT
