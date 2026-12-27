# Adding a New Exchange — Agent Playbook

This is a self-contained playbook for integrating a **new exchange** into this
library. It assumes no prior context beyond what the user gives you and the four
adapters already in the repo:

- **Binance** (`include/exchange/binance/`, `src/binance/`) — the **primary
  reference**: REST public + private, WebSocket market streams, *and* a
  bidirectional WebSocket trading API. Richest, newest, most complete.
- **Kraken** (`include/exchange/kraken/`, `src/kraken/`) — the **secondary
  reference**, notably for the optional `identify_message`/`MessageKind`
  caller-facing frame classifier.
- **Coinbase** (`include/exchange/coinbase/`, `src/coinbase/`) — the reference
  for a feed with no per-request correlation id: a bespoke `CoinbaseStreamClient`
  over `IWsConnection`, not an `ExchangeWsClient` alias.
- **Crypto.com** (`include/exchange/cryptocom/`, `src/cryptocom/`) — the
  reference for a mandatory keepalive: an `ExchangeWsClient` behind a
  `HeartbeatResponder` connection decorator, and a signature inside the JSON body.
- **Revolut X** (`include/exchange/revolutx/`, `src/revolutx/`) — the reference
  for a venue whose WebSocket has no request id but lets the caller choose a
  subscription id that every answer and push carries: the request writes
  `std::to_string(req_id)` there, so it is still an `ExchangeWsClient`
  (`revolutx_frame_descriptor`). Also the reference for an asymmetric signature
  (Ed25519, a PEM file named by the credentials), a signed WebSocket handshake
  (`IxWsConnection::set_header_provider`), and an error frame that names no
  request (`RevolutXErrorTap`, a connection decorator).

Everything generic lives in `include/exchange/common/` (the `exchange_common`
and `exchange_http` libraries). **You will not modify it.** A new exchange is
built entirely on top of it, the same way the five adapters are.

Where this guide says "follow this pattern", it names a real file and — when the
change is non-obvious — a commit on the `feature/multi-exchange-abstraction`
branch you can `git show`.

---

## 0 — How to use this guide

### The per-item loop

Work the [§3 checklist](#3--implementation-checklist) **one row at a time**.
For every row:

1. Write the header(s) and/or source named in the row.
2. Write its unit test(s) **in the same step** — tests are required for all
   code, no exceptions.
3. `cmake --build --preset release-macos-arm64` — must compile clean. (Your host's presets are listed by
   `cmake --list-presets`; `docs/dev-recipes.md` "Build trees" says what the names mean.)
4. `ctest --preset release-macos-arm64` — must be **fully green** (the whole
   suite, not just your new test).
5. Checkpoint commit with a `feat: <exchange> — <what>` message. Never batch
   multiple checklist items into one commit.

Do not start a row until the previous row's build + tests are green and
committed. If a test fails — yours or a pre-existing one — **stop and fix it**;
never skip, weaken, or delete a test to move on.

### The build model (Step 9)

Two always-built common libraries and one peer library per adapter:

- `exchange_common` — the generic engine, curl-free, always built. **Never
  edited by an adapter.**
- `exchange_http` — the shared libcurl transport (`CurlHttpClient`), always
  built; every REST adapter links it.
- `kraken`, `binance`, `coinbase`, `cryptocom`, `revolutx` — peers, each linking
  `exchange_common`, `exchange_http` and OpenSSL `PUBLIC`; none links another.

Your new exchange becomes another peer library, `<name>`, behind a
`CRYPTOCOGS_BUILD_<NAME>` flag (default `ON`). When the flag is `OFF`, none of its
targets exist. See [checklist item 8](#3--implementation-checklist) and
reference commits `20c0e18`, `5b7a945`.

---

## 1 — Inputs to collect from the user first

**Ask for all of this before writing any code.** Missing wire-format detail is
the #1 cause of a broken adapter.

| Input | What to ask for |
|---|---|
| Exchange name + namespace slug | e.g. `coinbase` → `exchange::coinbase::`, `src/coinbase/`, `include/exchange/coinbase/` |
| Auth | Signing algorithm (HMAC-SHA256/512, RSA, Ed25519); header names; nonce or timestamp scheme; **the exact string that gets signed** and how it is assembled |
| REST base URL | e.g. `https://api.exchange.com` |
| REST endpoints | At least one **public** and one **private**, each with a sample request and the **raw JSON response** the server returns |
| WebSocket URL(s) | Market-data stream URL and/or trading-API URL |
| WS connection model | Single vs. combined streams; the subscribe/unsubscribe wire format; the **correlation field name** (`id`, `req_id`, …) used to match a reply to its request |
| WS channels | Each channel with **at least one captured push frame** (raw JSON exactly as sent) |
| Quirks | Non-standard error shapes; mandatory keepalives; reconnect rules; per-request vs. session auth; numbers-as-strings vs. numbers-as-JSON-numbers |

Capture every sample frame verbatim — they become your test fixtures
(`tests/unit/<name>_*_example_json.hpp`). Mark any frame you synthesise (because
the docs lacked one) as `synthetic` in a comment.

---

## 2 — Architecture primer

The contracts your adapter must satisfy. All but the REST request bases, which
are each adapter's own (below), live in `include/exchange/common/` (`6bcf22f`,
step 1). Read them once before starting.

### REST: typed request → response binding

Each request type binds its result type at compile time via
`using response_type = …`, and a client templated on the request resolves it
with no casts. The common layer declares no request type: each adapter declares
its own thin `PublicRequest`/`PrivateRequest` bases, and `Typed*` templates over
them, in its `rest_api.hpp`. Its client's two `execute` overloads select on those
bases, so a client takes its own venue's requests and no other's.

```cpp
// exchange/binance/rest_api.hpp — the adapter's bases, and Typed* over them
struct PublicRequest  { virtual ~PublicRequest()  = default; virtual HttpRequest build() const = 0; };
struct PrivateRequest { virtual ~PrivateRequest() = default; virtual HttpRequest build() const = 0; };
template<typename R> struct TypedPublicRequest  : PublicRequest  { using response_type = R; };
template<typename R> struct TypedPrivateRequest : PrivateRequest { using response_type = R; };

struct BinancePingRequest : TypedPublicRequest<BinancePing> {  // rest_api.hpp
    HttpRequest build() const override;                        // path + query
};
```

- **Public** requests implement `build() -> HttpRequest`.
- **Private** requests have no one `build` signature, because venues authenticate in different
  ways. Binance and Coinbase implement `build()` with no argument, and the client signs the
  result before it dispatches it (`BinanceAuth::sign`, `CoinbaseAuth::sign`). Kraken and
  Crypto.com implement `build(const <Name>Credentials&)`, because part of the authentication
  is in the request body (Kraken's nonce, Crypto.com's signature). Take the shape that your
  venue's signing needs.
- `HttpRequest` is the shared struct `exchange::rest::HttpRequest`
  (`exchange/common/rest.hpp`): `{ method, path, query, body, headers }`.

### REST: the response envelope

The exchange wraps results in an envelope; you parse it into
`exchange::rest::RestResponse<T>` (`exchange/common/rest.hpp` — `{ ok, result, errors, http_status, retry_after }`).
Binance does this with a status-aware free function:

```cpp
// exchange/binance/rest_api.hpp (the body is in rest_api.inl)
template<typename T>
exchange::rest::RestResponse<T> parse_binance_response(int http_status, const json& j);
```

Kraken instead keeps its own `exchange::kraken::RestResponse<T>` +
`parse_rest_response<T>` (its `{error[], result}` envelope predates the common
one). **Either is fine** — pick whichever matches your exchange's envelope; just
return a `RestResponse`-shaped type the client can hand back. Always check
`resp.ok` before `resp.result`.

The client does not call that function itself. It calls an overload that takes the whole
`exchange::rest::HttpResponse` (as `parse_revolutx_response(const HttpResponse&)` in
`exchange/revolutx/types.hpp` does), which

- sets `http_status` on every answer, a failure's included;
- sets `retry_after` from `<name>_retry_after(response)`, a one-line function over
  `exchange::rest::retry_after(response, unit)` whose comment says the venue's unit and where its
  documentation says so (seconds if it documents no header: RFC 9110);
- catches what the parse throws for a body that is not the venue's JSON (a proxy's page) and
  answers `ok == false` with `"request failed: <what>"`, the status and the delay still set.

Test the venue's unit, a 429 without the header, a value that is not a number, a proxy's page and
a transport that throws (`http_status == 0`), as `test_revolutx_client.cpp` does.

### Auth

`BinanceAuth : exchange::rest::IRestAuth` (`auth.hpp`) implements the
`IRestAuth` interface (`rest.hpp`). Headers are declarative (plan declarative-headers):
`auth.hpp` declares the crypto helpers (`hmac_sha256`, `to_hex`, …) under a
`detail::` namespace, and `src/<name>/auth.cpp` defines them
(`src/binance/auth.cpp`). Credentials are a plain struct:

```cpp
struct BinanceCredentials { std::string api_key, secret_key; int recv_window_ms{5000}; };  // auth.hpp
```

Reference: `020809c` (step 4) introduced both the auth header and the REST
client infra together.

### Enums: re-export the canonical four

`Side`, `OrderType`, `TimeInForce`, `OrderStatus` are canonical in
`exchange/common/types.hpp`. Re-export them into your namespace so adapter code
uses bare names, and add **per-exchange string converters** (wire formats differ):

```cpp
// exchange/binance/types.hpp
using exchange::Side; using exchange::OrderType;
using exchange::TimeInForce; using exchange::OrderStatus;
// then: binance_side_to_string(...), binance_order_type_to_string(...), etc.
```

`OrderType` is the one enum whose wire string almost always differs per exchange
— give it a dedicated `<name>_order_type_{to,from}_string` pair. Reference:
`e525034` (step 6.1).

### WebSocket: the one contract that matters — `MessageIdentifier`

`ExchangeWsClient` (the generic client, `exchange/common/ws_client.hpp`) is **not
subclassed** — you alias it and parameterise it at construction with one
function:

```cpp
using MessageIdentifier = std::function<FrameDescriptor(const json&)>;   // ws.hpp
struct FrameDescriptor {
    FrameKind                  kind;            // MethodResponse | PushMessage | Unknown
    std::optional<std::string> correlation_id;  // MethodResponse: matches a pending request
    std::string                route_key;       // PushMessage: matches an active subscription
};
```

You write **one free function**, `<name>_frame_descriptor(const json&) ->
FrameDescriptor`, that classifies every inbound frame:

- **Reply to a request** → `MethodResponse`, `correlation_id =
  stringify(<the correlation field>)`. The client keys pending requests by
  `std::to_string(req_id)`, so your `correlation_id` must match that exactly
  (stringify ints; pass strings through).
- **Push/stream frame** → `PushMessage`, `route_key = <channel/stream name>`
  (matches what `route_key()` on the subscribe request returns).
- Otherwise → `Unknown`.

Two worked examples, two shapes:
- `binance_ws_api_frame_descriptor` (`ws_api.hpp`, `e4ca21a`) — *every* reply is
  a `MethodResponse` by `id`; no push concept on the trading endpoint.
- `binance_stream_frame_descriptor` (`ws_streams.hpp`, `722c5d5`) — `"stream"`
  key → `PushMessage` by stream name; `"id"`+`result`/`error` → `MethodResponse`.

> **Optional, not required**: a richer caller-facing classifier like Kraken's
> `identify_message(json) -> MessageKind` (`exchange/kraken/ws_api.hpp`, `da85792`)
> is for code that bypasses the typed client and handles raw frames. It is
> **separate from** `<name>_frame_descriptor` (which is what the client needs).
> Binance ships none. Add one only if your callers want fine-grained manual
> dispatch.

### WebSocket: request types

- **Method calls** (request → one reply): derive
  `exchange::ws::TypedWsRequest<R>` (brings `response_type` and the `req_id`
  slot from `WsRequestBase`); implement `to_json()` writing `req_id` into your
  correlation field. Responses that carry `success`/`error` derive
  `exchange::ws::BaseWsResponse` so `WsResponse::ok` is derived for free.
  A request that the venue's docs forbid may be refused by throwing from
  `to_json()`: the caller gets the exception, and the client sends nothing and
  keeps nothing.
  Reference: `BinanceWsPingRequest`/`BinanceWsNewOrderRequest` (`ws_api.hpp`,
  `e4ca21a`, `daac95c`).
- **Subscriptions** (request → ack + continuous pushes): your subscribe request
  supplies `route_key()` and `unsubscribe_json()` — the two members the generic
  `subscribe_async` calls. Reference: `TypedStreamSubscribeRequest` in
  `ws_streams.hpp` (`e262b99`).

### WebSocket: the client is a bare alias + a one-line factory

There is **no `src/binance/ws_client.cpp`**: the WS client is an alias, and the
factory declared beside it binds your descriptor once. The alias and the
factory's declaration are in the header (`ws_api.hpp`); since plan declarative-headers the
factory's body is in `src/binance/ws_api.cpp`, with the request and event
bodies:

```cpp
// ws_api.hpp
using BinanceWsApiClient = exchange::ws::ExchangeWsClient;
std::shared_ptr<BinanceWsApiClient>
make_binance_ws_api_client(std::shared_ptr<IWsConnection>  conn,
                           std::shared_ptr<IWsErrorHandler> error_handler = nullptr);

// src/binance/ws_api.cpp
std::shared_ptr<BinanceWsApiClient>
make_binance_ws_api_client(std::shared_ptr<IWsConnection>  conn,
                           std::shared_ptr<IWsErrorHandler> error_handler) {
    return exchange::ws::make_exchange_ws_client(
        std::move(conn), binance_ws_api_frame_descriptor, std::move(error_handler));
}
```

Your adapter has no WS client class of its own, as Binance and Kraken have none.
The factory binds your descriptor once; everything else is inherited from
`ExchangeWsClient`.

---

## 3 — Implementation checklist

Work top to bottom. Each row → files to create + the Binance file to copy the
pattern from (and a commit for the non-obvious ones). `<name>` is your slug.

| # | Implement | Create | Reference (file · commit) |
|---|---|---|---|
| 1 | **Auth** | `include/exchange/<name>/auth.hpp`, `src/<name>/auth.cpp` | `exchange/binance/auth.hpp`, `src/binance/auth.cpp` · `020809c` |
| 2 | **Exchange types + enum converters** | `include/exchange/<name>/types.hpp` | `exchange/binance/types.hpp` · `e525034` |
| 3 | **REST request/response structs** (`+ parse_<name>_response`) | `include/exchange/<name>/rest_api.hpp` | `exchange/binance/rest_api.hpp` · `ffa1f98`, `0139a3a` |
| 4 | **REST client** | `include/exchange/<name>/rest_client.hpp`, `src/<name>/rest_client.cpp` | `exchange/binance/rest_client.hpp`, `src/binance/rest_client.cpp` · `020809c` |
| 5 | **REST fixtures + tests** | `tests/unit/<name>_rest_example_json.hpp`, `test_<name>_auth.cpp`, `test_<name>_rest_requests.cpp`, `test_<name>_rest_responses.cpp`, `test_<name>_client.cpp` | `binance_rest_example_json.hpp`, `binance_account_example_json.hpp`, `test_binance_auth.cpp`, `test_binance_rest_*.cpp`, `test_binance_client.cpp` · `ffa1f98`, `675028d` |
| 6 | **WS structs + `<name>_frame_descriptor`** *(+ separate `ws_streams.hpp` if the exchange splits stream vs. trading protocols)* | `include/exchange/<name>/ws_api.hpp`, `src/<name>/ws_api.cpp` *(`ws_streams.hpp`, `ws_streams.cpp`)* | `exchange/binance/ws_api.hpp`, `exchange/binance/ws_streams.hpp` (bodies in `src/binance/`) · `722c5d5`, `e4ca21a` |
| 7 | **WS client alias + factory** | in `ws_api.hpp` / `ws_streams.hpp` — bare `using` alias + the `make_<name>_*_client` declaration; the body is in `src/<name>/ws_api.cpp` / `ws_streams.cpp` | factories in `exchange/binance/ws_api.hpp` + `ws_streams.hpp`; separate-header style: `exchange/kraken/ws_client.hpp` + `src/kraken/ws_client.cpp` |
| — | **WS source** — *almost never needed*; only if you have genuinely non-template WS code beyond the bodies above | `src/<name>/ws_client.cpp` | *(Binance has none: its WS bodies are in `ws_api.cpp` and `ws_streams.cpp`)* |
| 8 | **CMake wiring** | `CRYPTOCOGS_BUILD_<NAME>` option, the flag in the two "all venues OFF" conditions, and the header install rule, all in `CMakeLists.txt`; `<name>` target and its install-list entry in `src/CMakeLists.txt`; test + example targets behind the guard in `tests/CMakeLists.txt` + `tests/unit/CMakeLists.txt` (details below) | Binance blocks in each · `20c0e18`, `5b7a945` |
| 9 | **WS fixtures + tests** | `tests/unit/<name>_ws_example_json.hpp`, `test_<name>_ws_client.cpp` | `binance_ws_stream_example_json.hpp`, `binance_ws_api_example_json.hpp`, `test_binance_ws_client.cpp` · `e262b99`, `daac95c` |
| 10 | **REST CLI example** | `tests/examples/<name>/<name>_rest_client_example.cpp` | `tests/examples/binance/binance_rest_client_example.cpp` |
| 11 | **WS CLI example** | `tests/examples/<name>/<name>_ws_client_example.cpp` | `tests/examples/binance/binance_ws_client_example.cpp`, `binance_ws_api_example.cpp` |
| 12 | **README section** | `## <Name>` in `README.md` (what the adapter covers and what it does not, a command line for each example, a public REST, a private REST and a WebSocket block, a pointer to the header comments), and a `tests/readme_snippets/<name>_*.cpp` file for each C++ block, which the build compiles and `test_readme_snippets` holds the block to | the `## Binance`, `## Coinbase` and `## Crypto.com` sections; `tests/readme_snippets/binance_*.cpp` |

### CMake specifics (item 8)

- `CMakeLists.txt` (root): `option(CRYPTOCOGS_BUILD_<NAME> "Build the <Name> exchange adapter" ON)`;
  the flag in the two conditions that test whether every venue flag is `OFF` (the
  configure-time warning, and the benchmarks' one: both name every flag); and the header
  install rule, `install(DIRECTORY include/exchange/<name> DESTINATION
  ${CMAKE_INSTALL_INCLUDEDIR}/exchange)` inside `if(CRYPTOCOGS_BUILD_<NAME>)`, beside the other
  venues'. No test reads the install rules: a venue that leaves its rule out builds and passes
  every test, and the installed package ships none of its headers.
- `src/CMakeLists.txt`: `add_library(<name> STATIC <name>/types.cpp
  <name>/auth.cpp <name>/rest_api.cpp <name>/rest_client.cpp …)` (every `.cpp` of
  the adapter) inside `if(CRYPTOCOGS_BUILD_<NAME>)`; link
  `PUBLIC exchange_common exchange_http OpenSSL::SSL OpenSSL::Crypto`
  (OpenSSL is **PUBLIC** because `auth.hpp` declares HMAC helpers in a public
  header; libcurl reaches consumers through `exchange_http`; see `20c0e18`).
  Give the library `target_compile_features(<name> PUBLIC
  cxx_std_23)` like the others: the install export hands it to a `find_package`
  consumer, and `test_standard_requirement` fails for a library in `src/` that
  would compile its consumers at any other standard. Add the library to the install list
  at the end of the file (`if(TARGET <name>) list(APPEND _cryptocogs_targets <name>)`),
  or `find_package(cryptocogs)` hands a consumer no `cryptocogs::<name>`.
- `tests/*`: wrap your test/example targets in `if(CRYPTOCOGS_BUILD_<NAME>)`.
  Link tests `<name> GTest::gtest_main`. WS tests/examples need **only**
  `<name>` (it reaches the engine via `exchange_common` — do **not** add
  `kraken`). WS examples also link `ixwebsocket spdlog::spdlog CLI11::CLI11
  example_backward`. A benchmark is optional: `tests/benchmarks/CMakeLists.txt` has one block
  per venue behind its flag.

### Test patterns (no network — ever)

- **REST**: inject a mock HTTP performer via the adapter's `make_<name>_test_client(fn)`
  factory (`make_binance_test_client`, `make_coinbase_test_client`,
  `make_cryptocom_test_client`: `fn` takes an `HttpRequest` and returns an `HttpResponse`;
  Kraken's is `make_test_client`, with no venue in its name, and returns the body as a
  string); assert `http.path`/`method`/`body` on the way out and feed canned
  JSON back. See `test_binance_client.cpp` (`675028d`).
- **WS**: drive `MockWsConnection` (`tests/unit/mock_ws_connection.hpp`, shared):
  `fire_open()`, inspect `sent()` (a copy of the outbound messages, taken under a lock), `inject_message(raw)`, `fire_close()`.
  Like a real transport, it refuses a frame for a connection that is not open (`refused()` lists them), so a test that sends
  on it directly calls `fire_open()` first. See `test_binance_ws_client.cpp` (`e262b99`, `daac95c`).
- **Signing**: if no official signature vector exists, recompute the expectation
  with the same primitives and pin the *construction* (the `test_binance_client`
  precedent) — and say so in a comment.

---

## 4 — Conventions to enforce

These apply to every adapter and are easy to miss:
- **File banner** on every `.hpp`/`.inl`/`.cpp` — the exact MIT block that every existing file
  begins with, before `#pragma once`. (Markdown docs are exempt.)
  `CLAUDE.md`, before `#pragma once`. (Markdown docs are exempt.)
- **`CRYPTOCOGS_BUILD_<NAME>` defaults `ON`**, and is added wherever the root
  `CMakeLists.txt` lists every venue flag (item 8).
- **REST numbers arrive as JSON strings** — deserialise monetary/qty fields with
  `std::stod(j.value("field", "0"))`, never `.get<double>()`. For prices that
  must round-trip to an exact decimal, use `TickPrice` (`exchange/common/tick_price.hpp`).
- **Optional fields are `std::optional<T>`** and must **not** be serialised in
  `to_json()` when unset.
- **JSON goes through `to_json()` / `from_json()` static methods on each struct.**
  Prefer `j.value("key", default)` over `j.at("key")` for fields that may be
  absent in a response.
- **A WS push type that needs the frame's text declares `from_frame`.** A push is built by
  `PushMsg::from_json(j)`; a type that declares `static PushMsg from_frame(const json& j, std::string_view raw)`
  is built by that instead, with the text the connection delivered (`exchange/common/ws_client.hpp`). Use it
  when the parse loses what a caller needs, as the digits of a number: Kraken's `BookTextMessage` does, for the
  venue's checksum. Check what is read from the text against the parsed frame and throw when they disagree.
- **All WS tests use `MockWsConnection`** — no sockets, no sleeps. Drive timing
  with synchronous step injection (a real wall-clock wait is acceptable *only*
  in a live CLI example, never a test).
- **A connection decorator forwards all of `IWsConnection`**, as `HeartbeatResponder`
  does, `connection()` and `send(msg, connection)` included; a frame of its own (a
  heartbeat's answer) names the connection that `connection()` gives in the message
  callback.
- **Both CLI examples build when the flag is `ON` and vanish when it is `OFF`.**
- **`ctest --output-on-failure` is green before any checklist item is "done".**
- **Don't touch `exchange_common` or the other adapters.** A new exchange is
  purely additive.

---

## 5 — Done criteria

Declare the integration complete only when **all** hold:

1. `cmake --preset release-macos-arm64 && cmake --build --preset release-macos-arm64` succeeds from a clean
   tree (`rm -rf build/release-macos-arm64` first) with every exchange flag `ON`.
2. `ctest --preset release-macos-arm64` passes **every** test, including your exchange's
   auth, REST, and WS suites.
3. Both CLI examples run against the **live** exchange and print parsed output
   (public endpoints need no credentials).
4. `cmake -S . -B build/decoupled-macos-arm64 -DCRYPTOCOGS_BUILD_<NAME>=OFF && cmake --build build/decoupled-macos-arm64`
   (a hand-made tree: any kind word) succeeds
   with **no trace** of your exchange's targets — the decoupling proof, exactly
   as Step 9's matrix cell 3 proved for Binance.
5. The README section of item 12 exists, each of its command lines ran against the live exchange, and
   `test_readme_snippets` passes.

When all five pass, you have a working, tested, independently-buildable adapter —
the same bar Binance clears today.
