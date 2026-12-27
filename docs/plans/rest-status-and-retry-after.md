# REST: the HTTP status and Retry-After, typed, on every response

**Status:** done (2026-12-27), and released in v6.0.0: steps 1 to 4; Binance gets no `Retry-After` conversion (section 5). The Linux half is not tested (section 6).

Closes [#127](https://github.com/tomlin256/cryptocogs/issues/127).

## 1. Goal

A caller of a typed REST request reads the HTTP status and the delay the venue asked for as fields, on every venue,
and matches no error text to find a rate-limit refusal.

### What is there now

| Where | Now |
|---|---|
| `HttpResponse` (`http_client.hpp`) | `status`, `body`; `CurlHttpClient::perform` reads no response header |
| `RestResponse<T>` (`rest.hpp`), `exchange::kraken::RestResponse<T>` | `ok`, `result`, `errors` |
| `parse_{binance,coinbase,cryptocom}_response<T>(int, const json&)`, `parse_revolutx_response<T>(int, string_view)` | fold the status into an error's text |
| `parse_rest_response<T>(const json&)` (Kraken) | never sees the status |
| every client's `execute` | a body that is not JSON (an edge proxy's 429 or 502 page) throws inside `execute` and becomes `"request failed: …"`, the status lost |

## 2. Design

**Transport.** `HttpResponse` moves to `rest.hpp`, beside `HttpRequest` (so that a venue's `types.hpp` can name it
without `<curl/curl.h>`; `http_client.hpp` includes `rest.hpp`, so no include breaks), and gains the headers:

```cpp
struct HttpResponse {
    int         status{0};
    std::string body;
    std::map<std::string, std::string, std::less<>> headers;  // of the final response; names in lower case
    std::optional<std::string_view> header(std::string_view lower_case_name) const;
};
```

- `perform` sets `CURLOPT_HEADERFUNCTION` / `CURLOPT_HEADERDATA` on every call, after the reset. A line that starts
  `HTTP/` begins a response and clears the map, so an interim `100 Continue` leaves nothing behind. A name is
  lower-cased, a value trimmed, and a repeated name's values are joined with `", "` (RFC 9110 §5.3).
- All headers are kept, not `Retry-After` alone (D1): the venues' used-weight and pagination headers come with it.
  The cost is measured in step 1 (`bench_kraken_rest` against `keepalive_server.hpp`, before and after) and recorded.
- `curl_easy_header()` is not used: it needs libcurl 7.84, and the floor is 7.80.0.
- **A callback must not throw into libcurl**, and `write_cb` can today (`std::string::append` on a failed
  allocation). It is on the path this plan changes, so it is fixed here: both callbacks run through
  `detail::guarded(fn) noexcept`, which returns `fn()`'s count, or 0 when it throws. libcurl then fails with
  `CURLE_WRITE_ERROR`, not `CURLE_ABORTED_BY_CALLBACK`, so the "not sent a second time" text stays the pre-request
  callback's alone, and `perform` throws `std::runtime_error` as for any other libcurl failure. The comment at the
  `CURLE_ABORTED_BY_CALLBACK` branch is rewritten to say so.

**Typed response.** Two fields, on `exchange::rest::RestResponse<T>` and on `exchange::kraken::RestResponse<T>` (which
keeps "the same members") (D2):

```cpp
int                                      http_status{0};  // 0: no HTTP response (the transport threw, or a test performer gave none)
std::optional<std::chrono::milliseconds> retry_after;     // the venue's Retry-After, converted by its adapter
```

**Adapters.** Each venue gets `std::optional<std::chrono::milliseconds> <venue>_retry_after(const HttpResponse&)` and
an overload `parse_<venue>_response<T>(const HttpResponse&)` (Kraken: `parse_rest_response<T>(const HttpResponse&)`)
that the client calls. It fills both fields on every answer, success included. The existing parsers keep their
signatures (67 uses in the tests) and set `http_status` from the status they are given.

| Venue | `Retry-After` unit | Source |
|---|---|---|
| Revolut X | milliseconds | #127, the venue's 429 |
| Binance | not converted | Rob's answer (section 5): the adapter is to be removed (#129) |
| Kraken, Coinbase, Crypto.com | seconds | none documented: RFC 9110's delay-seconds, which is what a proxy in front of the venue sends (D3) |

A value that is not a non-negative integer (an HTTP-date, text, a negative number, an overflow) gives no delay: it is
not guessed. The header is read whatever the status (429, 418, 503).

**A body that is not JSON.** `execute` still answers `ok == false` with the same `"request failed: …"` text, and now
with `http_status` and `retry_after` filled, since the transport did answer. A transport that threw gives
`http_status == 0`.

## 3. Steps

Each step ends with a checkpoint commit after a full build and `ctest --preset debug-macos-arm64`, both green. Before
the first push of code the tree is built with GCC in `ubuntu-dev` (`release-`, `asan-`, `tsan-linux-arm64`) and tested
there.

1. **Headers in the transport.** `rest.hpp` (`HttpResponse`, `header()`), `rest.cpp` or `http_client.cpp` for the
   bodies, `http_client.hpp/.cpp` (the callback, `detail::guarded`, comments).
   Tests, `test_http_client.cpp` against the local server: a response with `Retry-After: 250` gives
   `header("retry-after") == "250"`; a name in mixed case is found in lower case; a value's surrounding spaces are
   gone; a repeated header is joined; a response without the header gives no value; the second call on a reused
   handle carries none of the first call's headers; `detail::guarded` returns the count, and 0 for a callable that
   throws; `HttpResponse{200, "x"}` still compiles (the performers in the tests rely on it).
   Measurement: `bench_kraken_rest`, before and after, in the Outcome.
2. **The two fields, and Revolut X.** `rest.hpp`, `kraken/types.hpp`, `revolutx/types.hpp/.inl`, `revolutx/rest_client.inl`.
   Tests: `test_revolutx_rest_responses.cpp`: a 429 with `retry-after: 1500` gives `http_status == 429` and 1500 ms;
   a 429 without it gives no delay; a 200 gives 200 and no delay; `abc`, `-1`, an HTTP-date and a 30-digit number give
   no delay. `test_revolutx_client.cpp`: through the client, a 429 performer answer gives both fields and the error
   text of today; an HTML body with a 502 gives `http_status == 502`; a performer that throws gives 0.
3. **Coinbase, Crypto.com, Kraken.** Their `types.hpp` / `.inl` and `rest_client.inl`. Binance gets `http_status`
   from its parser, with one test, and nothing else.
   Tests, in each venue's `*_rest_responses` / `*_client` test: the same table as step 2 with the venue's unit
   (`retry-after: 2` is 2000 ms); Kraken's status is filled although its parser ignores
   it; `make_kraken_test_client`'s performer still answers 200.
4. **Docs.** The comments at the declarations changed above (`rest.hpp`'s header, each `rest_client.hpp`); README's
   REST sections (one example that reads `retry_after`, as a `tests/readme_snippets/` file); `docs/agent-add-exchange.md`
   (a new venue writes its `<venue>_retry_after` and says its unit). Then the clang-tidy gate
   (`ctest -R '^clang_tidy_'`), the Outcome section, the closing comment on #127 and its close.

## 4. Self-review

- **Layout changes** to `HttpResponse`, `RestResponse<T>` and Kraken's `RestResponse<T>`: a major version, released
  with plan ws-close-code as v6.0.0 by a release issue of its own (D4). This plan does not release.
- **Source compatibility.** `HttpResponse{status, body}` and member access keep compiling; a caller that
  brace-initialises a `RestResponse<T>` positionally keeps compiling (the new members come last).
- **Cost.** One map node and two strings per response header, on every call. Measured in step 1; if it shows in the
  benchmark beside the request itself, D1's alternative (keep `Retry-After` alone, one optional string) replaces it
  before step 2, and the Outcome says so.
- **Assumption (D3): seconds for the three venues that document no header.** If one of them is later seen to send
  another unit, its `_retry_after` changes alone.
- **Not run against a venue.** No 429 was provoked on purpose. The header parsing is tested over a real libcurl and a
  local server, the conversion per venue on captured shapes.
- **Risk: HTTP/2.** Header names arrive in lower case there and there is no reason phrase; the status line is still
  given to the callback as `HTTP/2 429`, which the "starts with `HTTP/`" rule covers. Not tested: the tree has no
  HTTP/2 server (#69); a comment on #69 asks for a header row.
- **Risk: `Set-Cookie`** is the one header that must not be comma-joined. No adapter reads it; the comment at
  `headers` says that a repeated header is joined.

## 5. Decisions for Rob

Rob's answer (2026-12-27): approved, each at its recommended default. Binance is not worth the work: its adapter is to
be deleted (#129), so it gets no `binance_retry_after` and its `retry_after` stays empty.

- **D1.** Keep every response header (recommended, cost measured in step 1), or `Retry-After` alone.
- **D2.** Two fields on `RestResponse<T>` (recommended), or a typed error object beside `errors`.
- **D3.** A venue that documents no `Retry-After` reads one as seconds (recommended), or never fills `retry_after`.
- **D4.** Released with #126 as v6.0.0, by a release issue of its own (recommended).

## 6. Outcome (2026-12-27)

Done as planned, steps 1 to 4, with these differences:

- **`HttpResponse::header` and `exchange::rest::retry_after` are defined in `exchange_http`** (`src/exchange/common/rest.cpp`),
  not `exchange_common`: a target that links the transport alone uses them, and every REST client links it.
- **`exchange::rest::retry_after(response, unit)`** is the one parser; each venue's `<venue>_retry_after` names its
  unit over it. A count that does not fit in milliseconds gives no delay, as a value that is not a number does.
- **`detail::guarded` takes a function pointer and a sink**, not a callable object, so that it allocates nothing.
  `write_cb` is a file-local function and no longer a private static member of `CurlHttpClient` (no layout change).
- **`HttpResponse::headers` has a `{}` initialiser**: without it `HttpResponse{200, body}` is a
  `-Wmissing-field-initializers` error under `-Wextra`.
- **The whole-response parsers catch the parse's exception themselves** (`parse_<venue>_response(const HttpResponse&)`,
  Kraken's `parse_rest_response(const HttpResponse&)`), so the status and the delay survive a proxy's page; the
  clients' own `catch` is left for the transport.
- **Kraken's test client gives a body alone**, so through it the status is always 200; the other statuses are tested
  on the parser the client calls.
- **Binance** gets `http_status` from its parser and one test, and nothing else (section 5, #129).
- **The measurement is a scratch harness**, not `bench_kraken_rest`, which does not call `perform`:
  `detail::take_header_line` over a 20-header response head takes 1.2 µs a response (Apple clang -O2, M-series, load
  average 13), against a network round trip. D1 stands: every header is kept.

Sizes (Apple clang, libc++; v5.3.0 then here): `HttpResponse` 32 then 56 bytes, `exchange::rest::RestResponse<int>` 40
then 64, `exchange::kraken::RestResponse<int>` 40 then 56. `CurlHttpClient` is 56 in both.

Checks:

- `debug-macos-arm64` (Apple clang): build and `ctest` green at every step; 1180 tests at the end.
- The clang-tidy gate (`ctest -R '^clang_tidy_'`, 134 tests) is green on the Mac. It refused a test that threw an
  `int` (`bugprone-std-exception-baseclass`); that case was taken out and no `NOLINT` added.
- `test_read_only_text` refused a `const char*` in the Retry-After parser; the line was rewritten.
- `ubuntu-dev` (GCC 13.3): `release-linux-arm64` built with both plans in, exit 0. It was not tested there, and the
  `asan-` and `tsan-linux-arm64` trees were not built: Rob stopped the container run and takes any Linux problem later.

Left for later:

- The Linux half, as in plan ws-close-code's outcome; CI's runs were not waited for.
- The header row of the HTTP/2 test, with #69 (a comment there asks for it).
- No 429 was provoked at a venue.

Released as [v6.0.0](https://github.com/tomlin256/cryptocogs/releases/tag/v6.0.0) (2026-12-27), a major, on Rob's word and before the Linux half was
run: the release notes say that it was tested on macOS only.
