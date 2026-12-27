# Revolut X adapter (REST and WebSocket market data)

**Status:** done (2026-12-27), and released in v5.3.0: steps 1 to 10. Not run against the venue: the private REST requests and the WebSocket
(no key). See section 6.

Closes [#123](https://github.com/tomlin256/cryptocogs/issues/123).

**Follows:** the [add-an-exchange playbook](../agent-add-exchange.md), with Coinbase as the worked reference (headers
signed by the client over `timestamp + method + path + body`).

**Sources** (read 2026-12-27):

- The venue's REST reference, <https://developer.revolut.com/docs/x-api/revolut-x-crypto-exchange-rest-api>. Only part of
  it could be read: the page was cut off after `DELETE /1.0/orders`, and the signing guide it points to could not be
  fetched.
- The venue's own client, <https://github.com/revolut-engineering/revolut-x-api> (MIT): `api/src/auth/signer.ts`,
  `api/src/client.ts`, `api/src/types/orders.ts` and its reference `revolut-x-api-for-llm.md`. The signing rule, the
  error body, the order schema and the enums below come from here.
- The venue's WebSocket guide, <https://developer.revolut.com/docs/guides/crypto-exchange/websocket-api/introduction>
  (introduction, authentication, get-started, protocol, ticker-channel, order-book-channel, recovery, errors), and its
  AsyncAPI contract, <https://developer.revolut.com/assets/asyncapi/revolut-x-api/websocket.yaml>. Both read in full.

## 1. Goal

A fifth peer adapter, `exchange::revolutx::*` (library `revolutx`, `cryptocogs::revolutx`), behind
`CRYPTOCOGS_BUILD_REVOLUTX` (default `ON`), for the Revolut X crypto exchange REST API: public market data,
authenticated market data, balances, configuration and orders; and for its WebSocket API, which is market data only
(the `order_book` and `tickers` channels). Orders go over REST: the WebSocket has no order entry and no private
channel, and the venue documents no FIX API.

### What the venue does

| Aspect | Value |
|---|---|
| Base URL | `https://revx.revolut.com`; paths are `/api/1.0/...`, and the public order book is `/api/2.0/public/order-book/{symbol}` |
| Test environment | None documented for API keys. Live checks use the public endpoints of production |
| Headers of a private request | `X-Revx-API-Key` (64 characters), `X-Revx-Timestamp` (Unix milliseconds), `X-Revx-Signature` |
| Signature | base64 of the Ed25519 signature of `timestamp + METHOD + path + query + body`, no separators. `path` starts at `/api`, `query` has no `?`, `body` is the JSON as sent |
| The venue's example message | `1765360896219POST/api/1.0/orders{"client_order_id":"3b364427-...","symbol":"BTC-USD","side":"BUY","order_configuration":{"limit":{"base_size":"0.1","price":"90000.1"}}}` |
| Key | The caller makes an Ed25519 key pair (`openssl genpkey -algorithm ed25519`), uploads the public key in the venue's web app and receives the API key |
| Numbers | Prices, sizes and fees are JSON strings. Timestamps are integers (Unix milliseconds) on private endpoints and ISO-8601 strings on public ones |
| Symbols | A request says `BTC-USD`; a response says `BTC/USD` |
| Success bodies | Three shapes: `{data, metadata}`, a bare array (`/balances`), a bare map keyed by code (`/configuration/currencies`, `/pairs`). A cancel answers 204 with no body |
| Error | A non-2xx status with `{"error_id": uuid, "message": text, "timestamp": ms}`. 409 is a timestamp out of range. 429 carries `Retry-After` in milliseconds |
| Pagination | `cursor` and `limit` in; `metadata.next_cursor` out. `start_date` and `end_date` span one week at most |
| Order | `client_order_id` (a UUID, required, the venue's idempotency key), `symbol`, `side` (`buy`, `sell`), and `order_configuration` holding exactly one of `limit`, `market`, `conditional`, `tpsl` |
| Sizes | `base_size` or `quote_size`, exactly one (`tpsl` takes `base_size` only) |
| Time in force | Not settable in the reference: a limit order is `gtc`, a market order `ioc`. Responses say `gtc`, `ioc` or `fok` |
| Execution instructions | `allow_taker` (the default), `post_only` |
| Order status | `pending_new`, `new`, `partially_filled`, `filled`, `cancelled`, `rejected`, `replaced` |
| Order type | `market`, `limit`, `conditional`, `tpsl`, `twap` |
| Rate limits | Place order: 10 a second and 1,000 a day. Most private reads: 100 a second, 1,000 a minute. Public: about 1 a second |

### What the WebSocket does

| Aspect | Value |
|---|---|
| URL | `wss://revx.revolut.com/api/ws/1.0`, one endpoint, no test host |
| Authentication | On the HTTP upgrade, for market data too: the three `X-Revx-*` headers, signature over `timestamp + "GET" + "/api/ws/1.0"`. The key needs the `ws.md.read` scope. The timestamp must be at most 30 s old and 5 s ahead. Refusals: 400, 401, 403, 409 |
| Request | `{"action": "subscribe" / "unsubscribe" / "list_subscriptions", "args": {...}}`. There is no request id |
| Subscribe | `{"action":"subscribe","args":{"channel":"order_book","symbol":"BTC-USD","limit":10,"subscription_id":"book-btc-usd"}}`; tickers take `"symbols":"BTC-USD,ETH-USD"`. `subscription_id` is the caller's (the venue makes a UUID when it is absent), unique per channel on a connection |
| Acknowledgement | `{"data":{"status":"accepted" / "unsubscribed","symbol":...,"subscription_id":...},"metadata":{"channel":...,"type":"subscription_ack","sent_at":...}}` |
| Error | Flat: `code`, `message`, `error_id`, `channel`, and optionally `subscription_id` and `violations`. Twelve codes (`invalid_symbol`, `invalid_limit`, `subscription_conflict`, `server_busy`, ...); a client is told to tolerate new ones |
| Push | `{"data": {...}, "metadata": {"channel", "type": "snapshot" / "delta" / "resync", ...}}`; every push carries `data.subscription_id` and `data.symbol` (`BTC-USD`, the request's form) |
| Order book | Snapshot and deltas with `seq` (int64, each delta is the last plus one), `bids` and `asks` of `{price, quantity, count}` (decimal strings and an integer); quantity `"0"` removes a level; a delta with no change has no `bids` or `asks`. `limit` is 1 to 50. No checksum |
| Tickers | Snapshots per symbol: `last_price`, and `bid`, `ask`, `mid` when there are any. No sequence number |
| Resync | `type: "resync"` with a `reason`: stop applying deltas and wait for the next snapshot. On a sequence gap the client unsubscribes and subscribes again |
| Keepalive | The client sends WebSocket Ping frames (10 s is suggested); the venue closes a connection that is silent for 20 s, and any connection after 24 hours |
| Limits | 30 subscriptions and 50 streams a connection; 2 connections per API client and per IP (close code 1008 beyond that) |

### Endpoints in scope

Public (no headers):

| Request | Path |
|---|---|
| Order book | `GET /api/2.0/public/order-book/{symbol}` |
| Tickers | `GET /api/1.0/public/tickers` |
| Candles | `GET /api/1.0/public/candles/{symbol}` |
| Trades | `GET /api/1.0/public/trades/all` (step 3: the deprecated `last-trades` and 1.0 order book are left out) |
| Currencies, pairs | `GET /api/1.0/public/configuration/currencies`, `.../pairs` |

The venue's client also names `GET /api/1.0/public/last-trades` and a 1.0 public order book, and the reference has a
"Deprecated" section that could not be read. Step 3 calls each public path live: one that answers and is not marked
deprecated gets a request type, and the plan doc records which did not.

Private (signed):

| Request | Path |
|---|---|
| Balances | `GET /balances` |
| Currencies, pairs, fee tiers | `GET /configuration/currencies`, `/configuration/pairs`, `/configuration/fees/tiers` |
| Order book, tickers, candles | `GET /order-book/{symbol}`, `/tickers`, `/candles/{symbol}` |
| All trades, own trades | `GET /trades/all/{symbol}`, `/trades/private/{symbol}` |
| Place order | `POST /orders` (limit, market, conditional, tpsl) |
| Order, active, historical, fills | `GET /orders/{id}`, `/orders/active`, `/orders/historical`, `/orders/fills/{id}` |
| Cancel one, cancel all | `DELETE /orders/{id}`, `DELETE /orders` |

### Out of scope

- **Replace an order** (`PUT /orders/{id}`). `exchange::rest::HttpRequest::Method` has `GET`, `POST` and `DELETE`, and
  an adapter does not edit the scaffold. Step 8 opens an issue for `PUT` in the shared transport (labels
  `enhancement`, `transport`, `revolutx`); the request type follows it. Both came with plan
  [put-and-revolutx-replace-order](put-and-revolutx-replace-order.md).
- `list_subscriptions` over the WebSocket: its answer carries nothing that ties it to a request, so it does not fit
  `execute()`, and the client's own handles already say what is subscribed.
- Keeping a book: the adapter delivers snapshots, deltas and resyncs as typed events with their `seq`; applying them
  and resubscribing on a gap is the caller's, as with the other venues' book channels.
- TWAP placement (the reference documents no request for it; a TWAP order in a response is parsed as type `twap`,
  without its slice details), RFQ, sub-accounts, trading volume, transactions, futures.
- Retrying on 429: the adapter reports the status and the venue's message, as the other four do.

## 2. Design

- **D1. Slug `revolutx`**: `exchange::revolutx::rest`, `include/exchange/revolutx/`, `src/revolutx/`, types prefixed
  `RevolutX`, credentials file `~/.revolutx/<name>`.
- **D2. Credentials** are `RevolutXCredentials{api_key, private_key_pem}`: the PEM text of the PKCS#8 private key, as
  `openssl genpkey` writes it. `from_file(name)` reads `api_key` and `private_key_file` (a path to the PEM) through
  `read_toml_credentials`, so the key is never pasted into a TOML string. A PEM that does not parse, or a key that is
  not Ed25519, is an exception that names the file and the key type found.
- **D3. Signing** is OpenSSL's `EVP_DigestSign` with no digest (pure Ed25519), in `src/revolutx/auth.cpp`;
  `detail::ed25519_sign_base64(pem, message)` and `detail::revolutx_prehash(timestamp, method, path, query, body)` are
  declared in `auth.hpp`. The library already links OpenSSL; nothing is added to the dependencies.
- **D4. The client signs**, as Binance's and Coinbase's do: a private request implements `build()` with no argument,
  and `RevolutXAuth::sign(HttpRequest&)` adds the three headers over the exact `path`, `query` and `body` that will be
  sent. The clock is a `std::function` member with a default, so a test fixes the timestamp.
- **D5. One response parser**, `parse_revolutx_response<T>(int http_status, std::string_view body)` (the body's text,
  not a parsed `json`: a 204 has no body and a proxy's error page is not JSON, and both are this function's to
  report) returning
  `exchange::rest::RestResponse<T>`: a 2xx hands the whole body to `T::from_json` (each type reads its own shape:
  `data`, a bare array or a bare map); anything else puts `message` (and the status) into `errors`. A 204 with an
  empty body is a success with a default `T` (`RevolutXCancelResult`, an empty struct). A non-2xx body that is not
  the documented error object is reported with its status and its text, not parsed as a result. `errors` of a
  documented error is the venue's `message`, then `HTTP <status>`, then `error_id <uuid>`.
- **D6. Enums.** `Side` and `TimeInForce` are the canonical ones with `revolutx_*` converters. The canonical
  `OrderType` has no `conditional`, `tpsl` or `twap`, and the canonical `OrderStatus` has no `rejected` or `replaced`,
  so the adapter declares `RevolutXOrderType` and `RevolutXOrderStatus` (`enum class : std::uint8_t`, each with a
  `static_assert` in `test_revolutx_types`), plus `RevolutXExecutionInstruction` and `RevolutXTriggerDirection`. A
  wire string that no enumerator has is an exception naming the string, never a guessed value.
- **D7. The order request** holds one `std::variant` of `RevolutXLimitOrder`, `RevolutXMarketOrder`,
  `RevolutXConditionalOrder` and `RevolutXTpslOrder`, so "exactly one configuration" holds by construction. Prices
  and sizes are text made from `TickPrice`, as the other adapters send them. `build()` throws, naming the field, when
  neither or both of `base_size` and `quote_size` are set, when a `tpsl` has neither leg, and when `client_order_id`
  is empty: the library does not invent an idempotency key.
- **D8. Symbols are passed through.** A request field takes `BTC-USD` and a response field holds `BTC/USD`, each as
  the venue prints it; the header comment says so. No conversion is made for the caller.
- **D9. Optional response fields** (`staked`, `amount`, `filled_amount`, `price`, `average_fill_price`, `total_fee`,
  `fee_currency`, `reject_reason`, `previous_order_id`, the trigger objects, `volume_to`, `next_cursor`) are
  `std::optional`. A ticker field the venue sends as `""` is an empty optional, not zero.

- **D10. The WebSocket client is `ExchangeWsClient`**, not a bespoke one. The venue has no request id, but the
  caller-chosen `subscription_id` does the same work: a subscribe request writes `std::to_string(req_id)` as its
  `subscription_id`, the acknowledgement echoes it, and every push carries it. So `revolutx_frame_descriptor` reads
  `metadata.type == "subscription_ack"` as a `MethodResponse` correlated by `data.subscription_id`, a frame with a
  `code` and a `subscription_id` as the `MethodResponse` of that subscribe (its ack type parses the error into
  `ok == false`), and a `snapshot`, `delta` or `resync` as a `PushMessage` routed by `<channel>:<subscription_id>`.
  The cost: a caller cannot name its own `subscription_id`.
- **D10a. An error that names no subscription is not lost.** `ExchangeWsClient` drops a frame its descriptor calls
  `Unknown`, and the contract allows an error frame with no `subscription_id`. So `make_revolutx_ws_client` puts the
  connection behind `RevolutXErrorTap`, an `IWsConnection` decorator in `ws.hpp` (as Crypto.com's
  `HeartbeatResponder` is): it forwards every frame and every member, and hands a frame that has a `code` and no
  `subscription_id` to the caller's `std::function<void(const RevolutXWsError&)>`, given to the factory. With no
  callback given the factory throws: an error with nowhere to go is the fault this decision closes.
- **D11. One event type per channel.** `RevolutXOrderBookEvent` and `RevolutXTickerEvent` each carry a `kind`
  (`Snapshot`, `Delta`, `Resync`) and the fields of that kind, because a subscription has one callback and the
  three arrive on it. `seq` is a `std::int64_t`; a level's price and quantity are kept as the venue's text beside
  their `double`, so a caller can hold an exact book.
- **D12. The handshake is signed by `revolutx_ws_headers(credentials, clock)`**, which returns the three headers for
  `GET /api/ws/1.0`.
- **D13. Two additions to `IxWsConnection`** (the shared transport, so this is the plan's one change outside the
  adapter; both are additive and default to today's behaviour):
  - *A header provider.* Today the handshake headers are fixed at construction, and ixwebsocket retries a failed
    connect with the same ones. A signature older than 30 s is refused with 409, so a connection that takes longer
    than that to open, and every reconnect of a long-lived object, would never open. A constructor overload takes a
    `std::function<std::map<std::string, std::string>()>` that is called for each handshake, and with one set a
    failed attempt is reported and ended instead of retried inside ixwebsocket, so that the next attempt asks again.
  - *A ping interval.* `IxWsConnection` never enables ixwebsocket's pings, and the venue closes a connection silent
    for 20 s. An option sets `ix::WebSocket::setPingInterval`.
  Step 6 writes them with their tests in `test_ix_ws_connection` (a `RawWsServer` that records each handshake's
  headers and each Ping it receives).

### Files

```
include/exchange/revolutx/  auth.hpp  types.hpp  rest_api.hpp  rest_api.inl  rest_client.hpp  rest_client.inl  ws.hpp
src/revolutx/               auth.cpp  types.cpp  rest_api.cpp  rest_client.cpp  ws.cpp
tests/unit/                 revolutx_rest_example_json.hpp     (public, captured live)
                            revolutx_account_example_json.hpp  (private, the venue's documented examples, marked so)
                            test_revolutx_auth.cpp  test_revolutx_types.cpp  test_revolutx_rest_requests.cpp
                            test_revolutx_rest_responses.cpp  test_revolutx_client.cpp
                            revolutx_ws_example_json.hpp  test_revolutx_ws_client.cpp
tests/examples/revolutx/    revolutx_rest_client_example.cpp  revolutx_ws_client_example.cpp
tests/readme_snippets/      revolutx_rest.cpp  revolutx_rest_private.cpp  revolutx_ws.cpp
```

Outside the adapter, `include/exchange/common/ix_ws_connection.hpp` and its test change (D13), and base64 moves to
`include/exchange/common/base64.hpp` (step 2a).

## 3. Steps

Each step is one checkpoint commit, `feat(#123): ... (plan revolutx-exchange-adapter, step N)`, pushed. Done for every
step: `cmake --build --preset debug-macos-arm64` is clean and `ctest --preset debug-macos-arm64` passes in full, and
the `release-linux-arm64` tree builds and passes under GCC in the `ubuntu-dev` container before the push.

1. **Library, option and auth.** `CRYPTOCOGS_BUILD_REVOLUTX` in the root (the option, both "all venues OFF"
   conditions, the header install rule), the `revolutx` target in `src/CMakeLists.txt` with its install-list entry,
   the test block in `tests/unit/CMakeLists.txt`; `auth.hpp` and `auth.cpp` (D2, D3, D4).
   Tests, `test_revolutx_auth.cpp`: RFC 8032 test vector 1 through a PEM of its key (the signature bytes are known);
   the prehash of the venue's example message, character for character; `sign()` sets the three headers and signs
   the path, query and body of the request it is given; a verification with the public key of a signature the
   adapter made; a PEM that does not parse, an RSA key and an empty API key each throw with a message naming the
   fault; `from_file` reads a credentials file in a `tempfile`-style temporary directory and names a missing key.
2. **Types.** `types.hpp`, `types.cpp` (D6), `parse_revolutx_response` (D5).
   Tests, `test_revolutx_types.cpp`: every enumerator to its wire string and back; an unknown string throws; the
   `static_assert`s; the parser on a `data` body, a bare array, a bare map, a 204, each documented error status, and
   a non-JSON error body.
2a. **One base64 for every adapter** (Rob, 2026-12-27, during step 3: "base64_encode ... is clearly not revolut
   specific ... move common base64 utils to common place"). Step 1 had written a third copy of `base64_encode`
   beside Kraken's and Coinbase's (each of those also had the same `base64_decode`). `exchange::base64_encode` and
   `exchange::base64_decode` (`exchange/common/base64.hpp`, in `exchange_common`, taking `std::string_view`) replace
   all three; `detail::base64_encode` and `detail::base64_decode` leave Kraken's and Coinbase's `auth.hpp`.
   Tests: the known-answer tests of the two venue files move to one `test_base64.cpp` (RFC 4648's vectors, the
   high-bit bytes, the 88-character secret, the round trip), registered outside the venue guards, with three new
   ones for what the decoder does with a character outside the alphabet, with text after padding and with leftover
   bits; the venues' signature known-answer tests are unchanged and still pass through both functions.
3. **Public REST.** Request and response types for the public endpoints; fixtures captured live from production and
   stored verbatim. The endpoints that answered, and the deprecated ones left out, are recorded here.
   Tests: `test_revolutx_rest_requests.cpp` (method, path, query of each, optional parameters absent when unset) and
   `test_revolutx_rest_responses.cpp` (each fixture parsed field by field).

   What the live calls and a second reading of the reference settled (2026-12-27, one call per path):
   - All eight public paths answer 200. The six of the reference's "Public market data" section have request types.
     `GET /api/1.0/public/last-trades` and `GET /api/1.0/public/order-book/{symbol}` are left out: the venue's
     OpenAPI file marks both deprecated in favour of `trades/all` and the 2.0 order book (read through a summary,
     not verbatim; the reference's own navigation lists only the six).
   - The six carry Unix-millisecond timestamps, not ISO-8601 text: only the two deprecated paths answer in ISO-8601.
     So no public response type keeps a timestamp as text, and section 1's "ISO-8601 strings on public ones" holds
     for the deprecated pair only.
   - Every public endpoint takes an optional `region` (`EEA`, `UK`), and the order book, candles, tickers and trades
     say which region they are for; the same pair has a ticker per region. The request types take it and the
     response types carry it.
   - A public order-book level is `{price, quantity, count}`. A pair carries `max_order_size_quote` and `slippage`,
     which the reference does not list: both are optional fields. A ticker's figures are `""` when the venue has
     none (822 tickers, 8 of the 10 figures seen empty), so all ten are optional.
   - **R3 is settled the other way:** the reference's limit configuration does take `time_in_force` (`gtc`, `ioc`),
     so step 5's limit order has it as an optional field, unset by default.
   - **R5:** `build()` percent-encodes every query value outside RFC 3986's unreserved set, as the venue's own client
     does (`encodeURIComponent`): a list's comma is `%2C`, and a cursor, which is base64 and ends in `==`, is safe in
     a query. The signature is over that encoded text.
   - A required field that a response lacks is an exception (`nlohmann::json::out_of_range`), not a zero; a required
     request field left empty (`symbol`) is `std::invalid_argument` from `build()`, naming it.
4. **Private market data, balances and configuration.** The types for the private reads other than orders.
   Tests: the same two files; fixtures are the venue's documented examples; the `BUYI` side of a book level, a
   balance without `staked`, a top fee tier without `volume_to`, a ticker with `""` fields.
5. **Orders.** Place (D7), get, active, historical, fills, own trades, cancel one, cancel all.
   Tests: the JSON body of each of the four configurations against the venue's examples, key for key; unset
   optionals absent; each `build()` refusal of D7; list filters joined with commas; every documented order example
   parsed (limit, market, tpsl, conditional, `triggered_by`, `on_fill`), a `twap` order parsed as its type.

   As built: a limit order takes an optional `time_in_force` (step 3, R3), and `build()` refuses one that is not
   GTC or IOC, an empty `symbol`, `price` or `trigger_price`, and a size given as `""`, beside the refusals of D7.
   An order's `quantity`, `leaves_quantity` and `price` are optional: the venue's reference requires the two
   quantities and its client's types do not. `triggered_by.reason` is kept as text (the client's types add `twap`
   to the reference's three). Two fixtures are synthetic and say so: a `twap` order, and an order with the four
   fields the reference names and prints no example of (`reject_reason`, `previous_order_id`, `total_fee`,
   `fee_currency`).
6. **Client.** `RevolutXRestClient` with both `execute` overloads, `make_revolutx_test_client(fn)`, `HttpTimeouts`.
   Tests, `test_revolutx_client.cpp`: a public request goes out with no auth header; a private one carries the three
   headers and its signature verifies against the prehash of what was sent; the signed body is the body sent, byte
   for byte; a 204 cancel is `ok`; a 400 with the error object is not `ok` and carries its message; a 429 and a 500;
   the production client against a `SilentListener` (the timeouts reach the transport).
7. **Transport: header provider and ping interval** (D13), in `ix_ws_connection.hpp`.
   Tests, `test_ix_ws_connection.cpp`, against a server on 127.0.0.1 and stepped, with no sleeps: the provider is
   called once per handshake and the server sees what it returned; after a refused handshake the next attempt
   carries the provider's next value; a provider that throws fails the connect with its message; with an interval
   set the server receives a Ping; with neither set the handshake and the frames are what they are today.

   As built, and what the source of ixwebsocket says (R10):
   - `ix::WebSocket::run` calls `checkConnection`, which loops until the socket opens: it calls `connect`, and on a
     failure reports an Error message to the callback, on the I/O thread, *before* it waits the backoff (100 ms,
     doubling, 10 s at most) and connects again. `connect` copies `_extraHeaders` under the config lock at its start.
     With automatic reconnection off before the first open, the loop makes its one attempt and the thread ends with
     the socket closed and no Close message: nothing would start the next attempt.
   - So D13's "ended instead of retried" is not what was built. ixwebsocket's own retry is kept, and the provider is
     asked again from the Error message, for the attempt that follows: a retry's headers are as old as its backoff
     (10 s at most) and its TCP and TLS connect, against the venue's 30 s. An attempt whose connect takes the rest of
     the 30 s (ixwebsocket's limit for the whole handshake is 60 s) is refused with 409, and the attempt after it
     has headers of its own, so a slow connect costs one attempt and does not stick. Ending the attempt instead
     would have needed a restart loop and a backoff of our own on top of the transport's, for headers at most 10 s
     newer. The test of a refused handshake holds it: attempts 1, 2 and 3 carry the provider's values 1, 2 and 3.
   - The two options are setters (`set_header_provider`, `set_ping_interval`), not a constructor overload: a venue's
     connection sets either or both, and the constructor keeps its one shape. The provider's headers go on top of
     the constructor's, so a fixed `Host` override and a signed header can be used together.
   - A provider that throws on the I/O thread (before a retry) cannot fail a `connect()` that has returned: the
     error callback is told, and the retry keeps the headers it had. A test holds that too.
   - `RawWsServer` keeps each handshake's request head and can refuse the first N handshakes with a 409. The eight
     new tests ran 100 times over on the Mac with no failure.
8. **WebSocket.** `ws.hpp`, `ws.cpp`: the subscribe requests (`RevolutXOrderBookSubscribe`,
   `RevolutXTickersSubscribe`), the ack, the events (D11), `revolutx_frame_descriptor` (D10), `revolutx_ws_headers`
   (D12), the `RevolutXWsClient` alias and `make_revolutx_ws_client`.
   Tests, `test_revolutx_ws_client.cpp`, on `MockWsConnection`: each subscribe frame against the venue's example, the
   `subscription_id` being the request's id; an `accepted` ack settles the subscribe and installs the callback; an
   error frame with the `subscription_id` settles it `ok == false` with the code and message; a snapshot, a delta
   (with and without levels, with a zero quantity), and a resync reach the callback as their kinds; two
   subscriptions of one channel each get their own pushes; cancelling sends the venue's unsubscribe frame and the
   `unsubscribed` ack disturbs nothing; an error with no `subscription_id` reaches the factory's error callback with
   its code, message and violations, and a frame that is not JSON passes the tap untouched; the tap forwards every
   member of `IWsConnection`; a factory given no error callback throws; a `seq` above 2^53 survives; the descriptor on every fixture; the handshake headers verify
   against `timestamp + "GET/api/ws/1.0"`. Fixtures are the guide's examples; the subscribe ack, which the guide
   does not print, is made from the contract's schema and marked synthetic.
   Also here: `asan-` and `tsan-linux-arm64` in the container with CI's options, and the clang-tidy gate
   (`ctest -R '^clang_tidy_'`) on the Mac.

   As built:
   - **The tap reports every error frame, not only one with no `subscription_id`** (D10a widened). Reading
     `ExchangeWsClient::on_raw_message` showed a second way to lose one: an error that names a subscription is a
     `MethodResponse`, and the client drops a `MethodResponse` that no request waits for, which is what the answer
     to a refused unsubscribe (`subscription_not_found`) is, and an error that arrives after its subscribe timed
     out. So an error that answers a subscribe still waiting both settles it `ok == false` and reaches the error
     callback; `RevolutXWsError::subscription_id` tells the two apart. A test holds each case.
   - An exception from the caller's error callback, on the transport's thread, is given to the `IWsErrorHandler`
     with the frame, and the frame is still forwarded; the factory makes the default handler when given none, so the
     tap and the client share one.
   - `seq` and `limit` are `std::optional`: a resync has neither, and an absent value is not a zero.
   - A subscribe request refuses, in `to_json()`, what the venue would refuse for a missing field: an empty symbol, a
     `limit` outside 1 to 50 (the default, 0, is "not set"), no ticker symbols, a ticker symbol that is empty or has
     a comma.
   - A tickers frame called a `delta` is refused: the channel has none.
   - Fixtures: the guide's examples (its pages were read as Markdown, `<page>.md`, 2026-12-27). Three are
     synthetic and say so: the subscribe ack, a delta with no levels, and a ticker snapshot with `last_price` only.
   - The clang-tidy gate, first run here, found ten findings, eight of them in steps 3 to 5 (so the pushed
     `clang-tidy.yml` runs of those steps are red): two helpers of `rest_api.cpp` returned a `const&` parameter
     (`bugprone-return-const-ref-from-parameter`; they return a copy), a ternary with equal arms in a test, and
     optionals read through a vector index after `ASSERT_HAS_VALUE` (the check does not follow the index; a named
     reference does). All fixed in this step; the gate is green, 127 of 127.
   - `asan-linux-arm64` (1084 tests) and `tsan-linux-arm64` (1083) pass in the container with CI's options. The
     first ASan build stopped on GCC 13's `-Werror=array-bounds` for a one-element initialiser list assigned to a
     vector in two tests (the instrumented copy is read as past the end of the one-element array); the two lines add
     the element instead.
9. **Examples.** `revolutx_rest_client_example`: a subcommand for each public endpoint, and `balances` and
   `active-orders` with `--credentials <name>`. `revolutx_ws_client_example`: `book <symbol> --limit N` and
   `tickers <symbols>`, with `--credentials <name>` (the venue signs every connection), a 10 s ping and the header
   provider. Both take `--help` and have the `main()` shape that `CLAUDE.md` requires; neither places or cancels an
   order. Done: each public REST subcommand ran against production and printed parsed output; the WebSocket
   example's live run needs a key (R1).

   As built: the six public subcommands (`order-book`, `tickers`, `candles`, `trades`, `currencies`, `pairs`) each
   ran once against production on 2026-12-27 and printed parsed output; a seventh call at once after them was
   answered 429 and printed "Rate limit exceeded; HTTP 429; error_id ...", which is the error path working. Each
   public subcommand takes `--region`. `balances`, `active-orders` and the WebSocket example were not run: there
   was no key. With a credentials file that does not exist they end with "fatal: Failed to read credentials file".
10. **Docs and proofs.** The README's `## Revolut X` section with a public REST, a private REST and a WebSocket
   snippet (`tests/readme_snippets/revolutx_*.cpp`), the venue in the README's intro, options table, credentials
   table and link lines; the playbook's list of adapters, with this one as its reference for a venue whose
   subscription id stands in for a request id; `CLAUDE.md`'s first line, Layout and option list (see R6); the
   `revolutx` label's description. The decoupled build (`-DCRYPTOCOGS_BUILD_REVOLUTX=OFF` in a hand-made tree shows
   no `revolutx` target) and the single-venue build (only `REVOLUTX` on) both pass. The `PUT` issue is opened.
   Tests: `test_readme_snippets`, `test_readme_dependencies`, `test_claude_md_budget`, `test_plan_docs`.

A release (5.3.0: a new library, no existing type changes) is not part of this plan unless Rob says so.

## 4. Self-review

- **R1. Neither the private REST half nor the WebSocket can be run by this plan.** There is no test environment and
  no API key here, and the WebSocket signs even a market-data connection. So their fixtures are the venue's
  documented examples and the signature is proved by construction (the venue's example message, RFC 8032's vector,
  a round trip through the public key), not by the venue accepting one. With a key of Rob's (scope `ws.md.read` for
  the WebSocket), `revolutx_rest_client_example balances` and `revolutx_ws_client_example book BTC-USD` settle it;
  the plan's Outcome says whether they were run. Until then D10 rests on the guide's statement that the ack and
  every push echo the `subscription_id`.
- **R9. A subscribe that the venue refuses without a `subscription_id`** (the contract makes it optional on an
  error) cannot be tied to its request: the error reaches the caller's error callback (D10a), and the subscribe ends by its timeout
  (`subscribe`) or stays pending (`subscribe_async`), as an unanswered request does on any venue. The guide's
  examples of errors to a subscribe all carry the id.
- **R10. The transport change is in the shared scaffold** (D13), which an adapter otherwise does not edit, as the
  `Host` header override was for Crypto.com. It is additive; `test_ix_ws_connection` holds today's behaviour for a
  connection that sets neither option. How ixwebsocket behaves when its own reconnection is turned off before the
  first open is read from its source in step 7 before the code is written, and the plan doc records it.
- **R11. The venue allows 2 connections per client and per IP**, so the WebSocket example opens one, and a live run
  beside another client of the same key can be refused with close code 1008.
- **R2. Two sources disagree on the public endpoints** (the reference lists six under `/public/`; the venue's client
  reference lists two others). Step 3 settles it against production and records the result.
- **R3. The reference was read in part.** The order schema, enums and error body come from the venue's client
  repository instead. Its client sends a `time_in_force` on a limit order that its own reference says cannot be set;
  the plan follows the reference and leaves it out. If step 3's reading of the live reference shows otherwise, the
  plan doc is updated before step 5.
- **R4. Signed body must equal sent body.** The signature covers the body's bytes, so `build()` serialises once and
  the client signs and sends that string. Step 6's test holds it.
- **R5. A query string is signed as sent.** The venue's client percent-encodes each value; the adapter signs the
  `query` field of the `HttpRequest` it sends, so the two cannot differ. A comma in a list filter is sent as the
  transport sends it; the test pins the string.
- **R6. `CLAUDE.md` is at 20,935 of its 21,000 bytes.** Naming a fifth venue needs about 300. Step 8 makes the room
  by shortening wording in the same sections it edits, with no rule removed; if that cannot be done, it stops and
  asks.
- **R7. An unknown enum string throws**, so a status or type the venue adds later fails the parse of a whole
  response. That is the library's rule (no guessed value) and matches the other adapters; the message names the
  string.
- **R8. Live captures call production** at the public rate limit (about one request a second): step 3 makes one call
  per endpoint.
- **Assumption:** the label `revolutx` is added to the repo's area labels. No milestone fits a new venue, so the
  issue has none.

## 5. Decisions (Rob, 2026-12-27)

1. The slug is `revolutx`, and the scope is as written in section 1: REST and the two WebSocket channels; replace,
   TWAP, RFQ, sub-accounts, volume, transactions and `list_subscriptions` are left out.
2. The credentials file holds `private_key_file`, a path to the PEM (D2).
3. The `IxWsConnection` change (D13) is step 7 of this plan.

Still open, and neither holds up a step before 9: whether there is an API key (with `ws.md.read`) for the two live
checks of R1, and whether a 5.3.0 release follows.

## 6. Outcome (2026-12-27)

All ten steps are done, each a checkpoint commit on `main` (steps 1 to 9, and 2a for base64, then this one).

**What was measured**

- `debug-macos-arm64` (Apple clang): 1081 tests pass. `release-linux-arm64` (GCC 13, in the container): 1081 pass.
- `asan-linux-arm64`: 1084 pass; `tsan-linux-arm64`: 1083 pass; both with CI's options. Measured at step 8; steps 9
  and 10 add two example programs, three README snippet files (compiled, never run) and documentation.
- The clang-tidy gate on the Mac, over the final tree: 132 of 132. Its run here found one finding in step 9's
  WebSocket example (`bugprone-exception-escape`: a lambda that captured a copy of a `const` reference, so its move
  copied), fixed in step 10, so the `clang-tidy.yml` run of step 9's push is red.
- A tree with `-DCRYPTOCOGS_BUILD_REVOLUTX=OFF`: no target named `revolutx`, 873 tests pass. A tree with only
  `REVOLUTX` on: no target of another venue, 336 tests pass.
- The six public REST endpoints answered the example program from production, parsed.
- `CLAUDE.md` is 20,994 of its 21,000 bytes (R6): the room came from shorter wording in the lines that were edited,
  and no rule was removed.

**Not measured**

- When the steps were done, the private REST requests and the WebSocket had not met the venue (R1): there was no
  key. "Live checks with a key" below has what a key settled later, and what it left.
- The x86_64 trees, which CI builds, were not built here; nor was GCC 15.2.
- No CI run was watched.

**Live checks with a key** (2026-12-27, after the steps; `debug-macos-arm64` at `7a05618`, production, all read-only)

- `revolutx_rest_client_example balances --credentials default`: exit 0, "0 balances".
  `revolutx_rest_client_example active-orders --credentials default`: exit 0, "0 active orders". The venue accepts
  the Ed25519 signature of a private GET, and both empty answers parse.
- `revolutx_ws_client_example book BTC-USD --credentials default --limit 10 --seconds 45`: exit 0. The signed
  handshake is accepted, the venue's own subscribe acknowledgement parses ("subscribed (subscription 1)"), and a
  snapshot of 10 bids and 10 asks and 110 deltas parse, their `seq` consecutive.
- `revolutx_ws_client_example tickers BTC-USD ETH-USD --credentials default --seconds 45`: exit 0, 154 ticker
  frames of the two symbols parse.
- Both connections lasted their 45 s with no error, close or reconnect.
- Not settled: the account is empty, so no live balance row and no live order row has been parsed; their fixtures
  are still the venue's documented examples. Nor the pings on a quiet connection: the longest silence between
  frames was 6.9 s, so no run went 20 s without data. The other private requests were not sent (the example
  programs send only these two).

**Where it differs from the plan** (each is written up in its step)

- Step 2a: one base64 in `exchange_common`, at Rob's request, replacing the copies in the Kraken and Coinbase
  adapters.
- Steps 2 and 3: `parse_revolutx_response` takes the body's text and the status; the deprecated `last-trades` and
  1.0 public order book are left out; a limit order takes `time_in_force`; query values are percent-encoded.
- Step 7: ixwebsocket's own retry is kept, and the header provider is asked again after each failed attempt; the
  two options are setters.
- Step 8: the error tap reports every error frame of the venue; `seq` and `limit` are optional. The clang-tidy
  findings of steps 3 to 5 were fixed here, so the `clang-tidy.yml` runs of the pushes of steps 3 to 7 are red.
- The `PUT` issue is [#124](https://github.com/tomlin256/cryptocogs/issues/124). The `revolutx` label existed with
  its description.

**Left for Rob**

- A live balance row and a live order row (see "Live checks with a key"): they need an account that holds
  something.
- Whether 5.3.0 is released: a new library, and two additions to `IxWsConnection`; no existing type changes layout.

**Released** as [v5.3.0](https://github.com/tomlin256/cryptocogs/releases/tag/v5.3.0) (2026-12-27), a minor, by
Rob's decision. "No existing type changes layout" above was wrong: measured before the notes (Apple clang, libc++),
`sizeof(IxWsConnection)` is 416 bytes and was 376 at v5.2.0, from the header provider and the ping interval. The
class is header-only, and the release notes say so.
