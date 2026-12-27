# PUT in the REST transport, and Revolut X's replace order

**Status:** done (2026-12-27), and released in v5.3.0: steps 1 to 4. Not run against the venue (no key), and not tested over HTTP/2 (#69). See section 6.

Closes [#124](https://github.com/tomlin256/cryptocogs/issues/124).

**Source** (read 2026-12-27): the venue's OpenAPI document,
<https://developer.revolut.com/docs/api/revolut-x-crypto-exchange.yml>, operation `replaceOrder` and the schemas
`OrderReplacementRequest`, `OrderReplacementResponse` and `OrderTriggerConfiguration`. Read through a fetch that quoted
the operation and the two schemas verbatim and summarised the four request examples and the error schema.

## 1. Goal

- `exchange::rest::HttpRequest::Method::PUT`, sent by `CurlHttpClient::perform` with its body and held to one write as
  a POST and a DELETE are.
- `RevolutXReplaceOrderRequest`, so that a Revolut X order is replaced in one call instead of a cancel and a new order.

### What the venue does

| Aspect | Value |
|---|---|
| Operation | `PUT /api/1.0/orders/{venue_order_id}`, no query, a JSON body, the three `X-Revx-*` headers |
| Required | `client_order_id` (a UUID: the idempotency key of the replacement, not the original's) |
| Optional | `base_size`, `quote_size`, `price` (decimal strings); `time_in_force` (`gtc`, `ioc`); `execution_instructions` (`allow_taker`, `post_only`; `[]` clears them); `conditional` (a trigger); `take_profit`, `stop_loss` (a trigger, or `null` to remove the leg) |
| A trigger | `trigger_price` (required), `limit_price` (optional: unset places a market order when it fires) |
| Omitted field | Inherited from the original. With only `price` given, the venue recalculates one size (a buy's base size, a sell's quote size) |
| By order type | limit: sizes, `price`, `time_in_force`, `execution_instructions`. conditional: sizes, `conditional` (the trigger cannot be removed). tpsl: `base_size`, `take_profit`, `stop_loss` (not both removed in one request) |
| Answer | 200 with `{"data": {"venue_order_id", "client_order_id", "state"}}`, the shape `POST /orders` answers |
| Order id | "For `limit` and `market` orders, the venue order ID of the order will be updated as well": the answer carries the new id. Not said for conditional and tpsl |
| Errors | 400, 401, 403, 404, 409, 429, 5XX with the venue's usual error body |
| Rate limit | 10 a second; replacements do not count towards the daily order limit |

## 2. Design

**Transport.** `perform` sends a PUT as `CURLOPT_POST` with `CURLOPT_POSTFIELDS` / `POSTFIELDSIZE` and
`CURLOPT_CUSTOMREQUEST "PUT"`: the body goes out as a POST's does, with a `Content-Length` even when it is empty, and
no `Expect: 100-continue` or read callback (which `CURLOPT_UPLOAD` would bring). The method branch becomes a `switch`
with no `default`, so a method added later is a compile error there and not a silent POST, which is what the present
`else` would make of it. `hold_to_one_write` already applies to every method that is not a GET; its error text and the
comments say "a POST, a PUT or a DELETE".

**Signers.** The two `method_str` switches (`src/coinbase/auth.cpp`, `src/revolutx/auth.cpp`) and the one in
`test_coinbase_client.cpp` gain `PUT` (a missing case is `-Wswitch` under `-Werror`). `RevolutXAuth::sign` sets
`Content-Type: application/json` for a POST or a PUT with a body. `BinanceAuth::sign` signs query-side for everything
but a POST, which is where Binance takes a PUT's parameters; no Binance request uses one and none is added. Kraken and
Crypto.com have no PUT.

**Request type** (`include/exchange/revolutx/rest_api.hpp`):

```cpp
struct RevolutXKeepLeg {};    // send no field: the leg stays as it is
struct RevolutXRemoveLeg {};  // send null: the leg is removed
using RevolutXLegChange = std::variant<RevolutXKeepLeg, RevolutXRemoveLeg, RevolutXTpslLeg>;

struct RevolutXReplaceOrderRequest : TypedPrivateRequest<RevolutXOrderPlacement> {
    std::string                venue_order_id;   // required: the order to replace
    std::string                client_order_id;  // required: a new UUID, the replacement's idempotency key
    std::optional<std::string> base_size;
    std::optional<std::string> quote_size;
    std::optional<std::string> price;
    std::optional<TimeInForce> time_in_force;    // GTC or IOC
    std::optional<std::vector<RevolutXExecutionInstruction>> execution_instructions;  // empty list sends []
    std::optional<RevolutXTpslLeg> conditional;  // the new trigger of a conditional order
    RevolutXLegChange          take_profit;
    RevolutXLegChange          stop_loss;
    json        to_json() const;
    HttpRequest build() const override;
};
```

`RevolutXTpslLeg` already is the venue's trigger (`trigger_price`, optional `limit_price`) and is reused. The answer is
`RevolutXOrderPlacement`, whose comment gains that after a replace `venue_order_id` is the replacement's. `build()`
throws `std::invalid_argument`, naming the field, for what the venue would refuse on its face: an empty
`venue_order_id` or `client_order_id`; a size, price or `trigger_price` given as an empty string; a `time_in_force`
that is not GTC or IOC; both legs removed. It does not refuse a mix of fields from different order types or both
sizes at once: the request does not know the order's type, and the document does not say that the sizes exclude each
other here.

## 3. Steps

Each step ends with a checkpoint commit after a full build and `ctest --preset debug-macos-arm64`, both green. Before
the first push of code the tree is built with GCC in `ubuntu-dev` (`release-`, `asan-`, `tsan-linux-arm64`) and tested
there.

1. **`Method::PUT` in the transport.** `rest.hpp` (enum, field comments), `http_client.cpp` (the `switch`, texts,
   comments), `http_client.hpp` (comments), the three `method_str` switches.
   Tests, `test_http_client.cpp`: a PUT sends its body and headers and the request line says `PUT`; a PUT with an empty
   body after a POST sends `Content-Length: 0` and no body of the POST's; `APutThatTheServerClosesWithoutAReplyIsSentOnce`;
   the used-connection table gains "a PUT after a POST" and "a PUT after a GET"; `AMixOfMethodsSharesOneConnection`
   gains a PUT; the refused-option text names PUT. `test_coinbase_auth.cpp`: the prehash of a PUT says `PUT`.
   Done: those tests pass, and a `Method` value with no case in `perform` does not compile (shown once by hand, not kept).
2. **Revolut X signing.** `auth.cpp`, and the comment in `auth.hpp`.
   Tests, `test_revolutx_auth.cpp`: `SignsTheBodyOfAPutAndSetsItsContentType` (the signature verifies over
   `timestamp + "PUT" + path + body`); a PUT with no body gets no `Content-Type`; a caller's `Content-Type` is kept.
3. **`RevolutXReplaceOrderRequest`.** `rest_api.hpp`, `rest_api.cpp`.
   Tests: `test_revolutx_rest_requests.cpp`: method, path and exact body for each of the document's four examples
   (limit, price only, conditional, tpsl with `stop_loss: null`), a bare request sends `client_order_id` alone,
   `execution_instructions` empty sends `[]`, and one throw per refusal with the field's name;
   `test_revolutx_rest_responses.cpp`: the document's example answer parses into `RevolutXOrderPlacement`;
   `test_revolutx_client.cpp`: the client signs it and hands the performer a PUT, and a 404 error body reaches `errors`.
4. **Docs.** README's Revolut X section (replace in the list of what the adapter covers); `docs/agent-add-exchange.md`
   where it lists the methods; `CLAUDE.md`'s transport line reworded to cover PUT within the byte budget (the file is
   6 bytes under it, so the line gets shorter, not longer); plan revolutx-exchange-adapter's "Out of scope" entry points
   here. A comment on #69 says that its HTTP/2 table needs a PUT row. Then the clang-tidy gate
   (`ctest -R '^clang_tidy_'`), the Outcome section here, the closing comment on #124 and its close.

## 4. Self-review

- **HTTP/2 is not tested, for a PUT or for anything else.** The test tree has no HTTP/2 server: that is #69, open in
  the same milestone. The PUT gets every HTTP/1.1 test the POST has, and takes the same code path as a POST for the
  one-write rule (`method != GET`), so #69's test covers it once its table has the row that step 4 asks for.
- **Not run against the venue.** There is no API key for it, as for the other private Revolut X requests. The body
  shapes rest on the OpenAPI examples, which were read as a summary, not verbatim: if a key becomes available, one
  replace of a far-from-market limit order settles them.
- **Source compatibility.** A caller with an exhaustive `switch` over `HttpRequest::Method` gets a `-Wswitch` warning.
  No layout changes, so this is a minor version, not a major. This plan does not release.
- **Assumption:** a `null` `conditional` is never sent (the document says the trigger cannot be removed), so
  `conditional` is a plain optional.
- **Assumption:** `CURLOPT_CUSTOMREQUEST` with `CURLOPT_POST` keeps libcurl's rewind and resend behaviour that of a
  POST. The send-once tests of step 1 hold it over a real libcurl.
- **Risk:** on a 301/302/303 libcurl would keep the custom method; `perform` does not follow redirects, so it does
  not arise.

## 5. Rob's answers (2026-12-27)

Approved as written, so:

1. `RevolutXLegChange` is the three-way variant (keep / remove / new leg), default keep.
2. `revolutx_rest_client_example` gets no `replace` subcommand.
3. This plan does not release; the change goes out with the next release, as a minor version.

## 6. Outcome (2026-12-27)

Done as planned, with these differences:

- **`CoinbaseAuth::sign` gives a PUT's body its `Content-Type`** (step 1), as it does a POST's. The plan gave Coinbase
  the method's name only; without this a PUT with a JSON body would have gone out as form data. Test:
  `CoinbaseAuth.PutRequest_SignsWithPutMethodAndSetsContentType`.
- **A fourth `method_str` switch**, in `test_revolutx_client.cpp`, gained `PUT` (the plan counted three).
- **A trigger's `limit_price` set to `""` is refused** too, with the other empty decimals.
- **`docs/agent-add-exchange.md` is unchanged**: it does not list the methods.
- `CLAUDE.md`'s transport line now says "a non-GET request", one byte shorter than before.

Checks:

- `debug-macos-arm64` (Apple clang): build and `ctest` green at every step; 1103 tests at the end, 22 more than at
  the start.
- `ubuntu-dev` (GCC 13.3): `release-linux-arm64` and `asan-linux-arm64` built and tested green (CI's `ASAN_OPTIONS`,
  leaks on); `tsan-linux-arm64` built, its tests left to CI (they cannot run in the container).
- The clang-tidy gate (`ctest -R '^clang_tidy_'`, 132 tests) is green on the Mac.
- A `Method` with no case in `perform` does not compile: `http_client.cpp` with the `PUT` case taken out fails with
  `enumeration value 'PUT' not handled in switch [-Werror,-Wswitch]` (a scratch copy, not kept).

Left for later:

- CI's runs of these commits (GCC 15.2, clang-tidy, the nightly sanitizers) were not waited for.
- One replace of a far-from-market limit order against the venue, when there is a key: the request examples were read
  from the OpenAPI document as a summary.
- The HTTP/2 row for a PUT, with #69.

Released as [v5.3.0](https://github.com/tomlin256/cryptocogs/releases/tag/v5.3.0) (2026-12-27), a minor, by Rob's
decision. Section 4's "No layout changes" holds for `sizeof` (`HttpRequest` is 104 bytes at v5.2.0 and here, Apple
clang and libc++), but `PUT` sits before `DELETE`, so `HttpRequest::Method::DELETE` is 3 and was 2: code compiled
against 5.2.0's headers must be rebuilt, and the release notes say so.
