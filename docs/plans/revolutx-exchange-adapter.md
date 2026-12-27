# Revolut X adapter (REST)

**Status:** proposed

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

## 1. Goal

A fifth peer adapter, `exchange::revolutx::*` (library `revolutx`, `cryptocogs::revolutx`), behind
`CRYPTOCOGS_BUILD_REVOLUTX` (default `ON`), for the Revolut X crypto exchange REST API: public market data,
authenticated market data, balances, configuration and orders.

The venue documents no WebSocket and no FIX API, so the adapter is REST only. Playbook rows 6, 7, 9 and 11 do not
apply, and the README section says so.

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

### Endpoints in scope

Public (no headers):

| Request | Path |
|---|---|
| Order book | `GET /api/2.0/public/order-book/{symbol}` |
| Tickers | `GET /api/1.0/public/tickers` |
| Candles | `GET /api/1.0/public/candles/{symbol}` |
| Trades | `GET /api/1.0/public/trades/all` |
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
  `enhancement`, `transport`, `revolutx`); the request type follows it.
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
- **D5. One response parser**, `parse_revolutx_response<T>(int http_status, const json&)` returning
  `exchange::rest::RestResponse<T>`: a 2xx hands the whole body to `T::from_json` (each type reads its own shape:
  `data`, a bare array or a bare map); anything else puts `message` (and the status) into `errors`. A 204 with an
  empty body is a success with a default `T` (`RevolutXCancelResult`, an empty struct). A non-2xx body that is not
  the documented error object is reported with its status and its text, not parsed as a result.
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

### Files

```
include/exchange/revolutx/  auth.hpp  types.hpp  rest_api.hpp  rest_api.inl  rest_client.hpp  rest_client.inl
src/revolutx/               auth.cpp  types.cpp  rest_api.cpp  rest_client.cpp
tests/unit/                 revolutx_rest_example_json.hpp     (public, captured live)
                            revolutx_account_example_json.hpp  (private, the venue's documented examples, marked so)
                            test_revolutx_auth.cpp  test_revolutx_types.cpp  test_revolutx_rest_requests.cpp
                            test_revolutx_rest_responses.cpp  test_revolutx_client.cpp
tests/examples/revolutx/    revolutx_rest_client_example.cpp
tests/readme_snippets/      revolutx_rest.cpp  revolutx_rest_private.cpp
```

No file of `exchange_common`, `exchange_http` or another adapter changes.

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
3. **Public REST.** Request and response types for the public endpoints; fixtures captured live from production and
   stored verbatim. The endpoints that answered, and the deprecated ones left out, are recorded here.
   Tests: `test_revolutx_rest_requests.cpp` (method, path, query of each, optional parameters absent when unset) and
   `test_revolutx_rest_responses.cpp` (each fixture parsed field by field, the ISO-8601 timestamps kept as text).
4. **Private market data, balances and configuration.** The types for the private reads other than orders.
   Tests: the same two files; fixtures are the venue's documented examples; the `BUYI` side of a book level, a
   balance without `staked`, a top fee tier without `volume_to`, a ticker with `""` fields.
5. **Orders.** Place (D7), get, active, historical, fills, own trades, cancel one, cancel all.
   Tests: the JSON body of each of the four configurations against the venue's examples, key for key; unset
   optionals absent; each `build()` refusal of D7; list filters joined with commas; every documented order example
   parsed (limit, market, tpsl, conditional, `triggered_by`, `on_fill`), a `twap` order parsed as its type.
6. **Client.** `RevolutXRestClient` with both `execute` overloads, `make_revolutx_test_client(fn)`, `HttpTimeouts`.
   Tests, `test_revolutx_client.cpp`: a public request goes out with no auth header; a private one carries the three
   headers and its signature verifies against the prehash of what was sent; the signed body is the body sent, byte
   for byte; a 204 cancel is `ok`; a 400 with the error object is not `ok` and carries its message; a 429 and a 500;
   the production client against a `SilentListener` (the timeouts reach the transport).
   Also here: `asan-` and `tsan-linux-arm64` in the container with CI's options, and the clang-tidy gate
   (`ctest -R '^clang_tidy_'`) on the Mac.
7. **Example.** `revolutx_rest_client_example`: a subcommand for each public endpoint, and `balances` and
   `active-orders` with `--credentials <name>`; `--help`; the `main()` shape that `CLAUDE.md` requires. It places and
   cancels no order. Done: each public subcommand ran against production and printed parsed output.
8. **Docs and proofs.** The README's `## Revolut X` section with a public and a private snippet
   (`tests/readme_snippets/revolutx_*.cpp`), the venue in the README's intro, options table, credentials table and
   link lines; the playbook's list of adapters; `CLAUDE.md`'s first line, Layout and option list (see R6); the
   `revolutx` label's description. The decoupled build (`-DCRYPTOCOGS_BUILD_REVOLUTX=OFF` in a hand-made tree shows
   no `revolutx` target) and the single-venue build (only `REVOLUTX` on) both pass. The `PUT` issue is opened.
   Tests: `test_readme_snippets`, `test_readme_dependencies`, `test_claude_md_budget`, `test_plan_docs`.

A release (5.3.0: a new library, no existing type changes) is not part of this plan unless Rob says so.

## 4. Self-review

- **R1. The private half cannot be run by this plan.** There is no test environment and no API key here, so the
  private fixtures are the venue's documented examples and the signature is proved by construction (the venue's
  example message, RFC 8032's vector, a round trip through the public key), not by the venue accepting one. If Rob
  has a key, `revolutx_rest_client_example balances` is the one live check that would settle it; the plan's Outcome
  says whether it was run.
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

## 5. Questions for Rob

1. The slug `revolutx` and the scope above (REST only; replace, TWAP, RFQ, sub-accounts, volume and transactions
   left out): as proposed?
2. Credentials file: `private_key_file` as a path to the PEM (proposed), or the PEM text inline?
3. Is there an API key to run the one private live check (R1), and is a 5.3.0 release wanted at the end?
