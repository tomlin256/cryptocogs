# WebSocket close code: typed, beside the reason text

**Status:** done (2026-12-27), and released in v6.0.0: steps 1 to 4. The Linux half is not tested (section 6).

Closes [#126](https://github.com/tomlin256/cryptocogs/issues/126).

## 1. Goal

A caller that must act on a WebSocket close code, or on the HTTP status of a refused handshake, reads a number and
parses no text; and it can make `WsReconnectSession` wait longer before the reconnect that follows such a close.

### What is there now

| Where | Now |
|---|---|
| `IWsConnection::CloseCb` (`ws.hpp`) | `void(std::string reason)` |
| `IxWsConnection` (`ix_ws_connection.hpp`) | builds `"[code 1008] <reason>"` from `closeInfo.code` and `.reason`; `closeInfo.remote` is dropped |
| `IWsConnection::ErrorCb` | `void(const std::string& reason)`; `errorInfo.http_status` is dropped |
| `ExchangeWsClient::set_on_disconnect` | `std::function<void(std::string)>`, handed the transport's text |
| `IWsErrorHandler::on_connection_error` | text only; 10 call sites, most of them not handshake failures |
| `WsReconnectSession::scheduleReconnect(reason)` | the reason is ignored; every reconnect waits `minBackoff`, doubling per failed attempt |
| `revolutx/ws.hpp` | "close code 1008" in a comment |

## 2. Design

**Types** (`ws.hpp`, namespace `exchange::ws`):

```cpp
struct WsClose {
    std::optional<std::uint16_t> code;       // the close frame's status code; empty when no close frame carried one
    std::string                  reason;     // the close frame's reason text, or the transport's words for a drop
    bool                         from_peer{false};  // the peer's close frame ended the connection, not ours
};
std::string to_string(const WsClose& close);  // "[code 1008] <reason>", or "<reason>" with no code: the text of today

struct WsError {
    std::string        reason;
    std::optional<int> http_status;          // the status of a refused upgrade; empty for every other error
};

using CloseCb = std::function<void(WsClose close)>;
using ErrorCb = std::function<void(const WsError& error)>;
```

- **No code.** 1005 ("no status received") and 1006 ("abnormal closure") never travel in a close frame (RFC 6455
  §7.4.1); ixwebsocket reports them for a close frame without a code and for a drop. `IxWsConnection` maps both to an
  empty `code` and keeps ixwebsocket's reason text, which tells the two apart. Any other code passes through,
  ixwebsocket's own (1011 on a ping timeout, 1000 on `disconnect()`) included, with `from_peer` false.
- **The signature changes; nothing is added beside it** (D1). `to_string` gives a caller that only logs the text it
  had. `HeartbeatResponder` and `RevolutXErrorTap` forward the callbacks and change by type only.
- **`ExchangeWsClient::set_on_disconnect`** takes `std::function<void(WsClose)>`: the Revolut X client is one, so the
  code must come through it. `CoinbaseStreamClient` ignores the close's argument today and exposes no close callback;
  it gains none.
- **`IWsErrorHandler`** gains `virtual void on_handshake_refused(int http_status, const std::string& reason)`, whose
  default body calls `on_connection_error(reason)`, so an existing handler sees what it saw. Both clients call it when
  `WsError::http_status` is set, and `on_connection_error` otherwise. `on_connection_error` keeps its signature (D2).
- **`WsReconnectSession`** (D3). It never sees the close: its caller does, in its own close callback, and calls
  `scheduleReconnect`. So the caller chooses the delay and the session honours it:

  ```cpp
  void scheduleReconnect(const std::string& reason = "", std::chrono::milliseconds atLeast = {});
  ```

  The wait before each attempt of that reconnect is `max(backoff, atLeast)`, until an attempt connects, which clears
  it. Two calls before a connect keep the larger. It is not capped at `kMaxBackoff` (the caller chose it); a negative
  value throws `std::invalid_argument`. `ManualReconnect::nextBackoff()` reports the same `max`, which is how the tests
  read it with no clock. In the threaded mode a call made while the worker is already waiting wakes it, and it waits
  out the rest of the longer delay. The header's usage example becomes
  `session.scheduleReconnect(to_string(close), close.code == WS_CLOSE_CONNECTION_LIMIT ? 60s : 0s)`.
- **Revolut X** (`revolutx/ws.hpp`): `inline constexpr std::uint16_t WS_CLOSE_CONNECTION_LIMIT = 1008;`, cited by the
  "Limits" comment, which also says that whether a third connection is refused at the upgrade or closed after it is
  not known, and that both are now typed.

## 3. Steps

Each step ends with a checkpoint commit after a full build and `ctest --preset debug-macos-arm64`, both green. Before
the first push of code the tree is built with GCC in `ubuntu-dev` (`release-`, `asan-`, `tsan-linux-arm64`) and tested
there (`ix_ws_connection.hpp` is a header change).

1. **`WsClose` on the close path.** `ws.hpp`, `ws.cpp` (`to_string`), `ix_ws_connection.hpp`, `ws_client.hpp/.cpp`
   (`on_close_handler`, `set_on_disconnect`), `heartbeat_connection.*`, `revolutx/ws.*`, `coinbase/ws_streams.cpp`,
   `mock_ws_connection.hpp` (`fire_close(WsClose)`, and the text form kept as a shorthand for a close with no code),
   the examples and README snippets that register a close callback.
   Tests: `test_ix_ws_connection.cpp` against `raw_ws_server.hpp`: a server close frame 1008 "limit" gives
   `code == 1008`, `reason == "limit"`, `from_peer`; a server that drops the socket gives no code; a close frame with
   no code gives no code; `disconnect()` gives 1000 and not `from_peer`. `test_mock_ws_connection.cpp`: `fire_close`
   delivers what it was given. `test_ws_client.cpp`: `set_on_disconnect` receives the code after the pending requests
   are settled. `to_string`: with a code, without one, with an empty reason. `test_revolutx_ws_client.cpp`: a mock
   close with `WS_CLOSE_CONNECTION_LIMIT` reaches the client's disconnect callback as 1008. `HeartbeatResponder`
   forwards a close unchanged.
2. **`WsError` on the error path.** `ws.hpp`, `ix_ws_connection.hpp` (`errorInfo.http_status`, 0 read as empty),
   `IWsErrorHandler::on_handshake_refused`, `RateLimitedWsErrorHandler`, both clients, the mock's `fire_error`.
   Tests: `test_ix_ws_connection.cpp`: `raw_ws_server.hpp` answers the upgrade with `403` and the error callback reads
   403; a refused TCP connect reads no status. `test_ws_client.cpp` and `test_coinbase_ws_client.cpp`: an error with a
   status reaches `on_handshake_refused`, one without reaches `on_connection_error`, and a handler that overrides
   neither new method still gets the text.
3. **`scheduleReconnect(reason, atLeast)`.** `reconnect_session.hpp/.inl`.
   Tests, `test_ws_reconnect_session.cpp`, manual mode: `nextBackoff()` is `atLeast` when it exceeds the backoff and
   the backoff when it does not; it holds across a failed attempt (`max` with the doubled backoff) and is gone after a
   connect; two schedules keep the larger; a value above `kMaxBackoff` is kept; a negative one throws; a mock
   connection closes with 1008, the close callback schedules with a delay chosen from the code, and the driver reads
   that delay (the issue's "the session's caller reads 1008").
   Added while doing it, on the code this step rewrites: the worker thread took the pending request before the wait,
   so a `scheduleReconnect` made during the wait started a second, needless reconnect after the first had connected,
   while the manual mode made one of them (`TwoSchedulesAreOneReconnect`). Both modes now run one function,
   `ReconnectCore::attemptPending`, which takes the request at the attempt; the manual tests hold it.
4. **Revolut X constant and docs.** `revolutx/ws.hpp`; the comments at the declarations changed above; README where it
   shows a close or error callback; `docs/agent-add-exchange.md` if it shows `CloseCb`. `test_revolutx_ws_client.cpp`:
   `static_assert(WS_CLOSE_CONNECTION_LIMIT == 1008)`. Then the clang-tidy gate (`ctest -R '^clang_tidy_'`), the
   Outcome section, the closing comment on #126 and its close.

## 4. Self-review

- **Breaking.** Every implementer of `IWsConnection` and every caller of `set_on_close`, `set_on_error` and
  `set_on_disconnect` must change, at compile time. It needs a major version, which plan rest-status-and-retry-after
  needs anyway (a layout change), so the two go out together (D4). This plan does not release.
- **Assumption: ixwebsocket reports a drop as 1006 and an empty close frame as 1005.** Step 1's tests run against the
  real library and settle it; if it reports something else, the mapping follows what it reports and the Outcome says so.
- **Assumption: `errorInfo.http_status` is the upgrade's status when the server refuses it, and 0 otherwise.** Step 2's
  test against a local 403 settles it. If ixwebsocket does not fill it, the status is parsed from nothing: the field
  stays empty, the Outcome says so, and a fix belongs in the ixwebsocket fork first.
- **Risk: `raw_ws_server.hpp` may not yet send a close frame with a code or refuse an upgrade.** It gains what the
  tests need, in the step that needs it, with no sleeps.
- **`IxWsConnection` goes on reconnecting by itself after a refused upgrade**, with ixwebsocket's own backoff. A caller
  that wants a longer wait calls `disconnect()` from outside the callback and schedules with `atLeast`. Changing that
  retry loop is not part of this plan.
- **Threaded mode's waiting is not unit-tested** (no clock in tests): the arithmetic is one function shared with the
  manual mode, which is tested; the wake-and-wait-the-rest path is read, built under TSan, and its existing threaded
  tests stay green.
- **The Revolut X behaviour is not observed** (no third connection was opened against the venue): the constant rests
  on the venue's documentation.

## 5. Decisions for Rob

Rob's answer (2026-12-27): approved, each at its recommended default.

- **D1.** Change `CloseCb` / `ErrorCb` in place (recommended, a major), or add second callbacks beside them (a minor;
  two ways to hear one event, kept for good).
- **D2.** `on_handshake_refused` with a forwarding default (recommended), or `on_connection_error(const WsError&)`
  (uniform, breaks every handler).
- **D3.** The session takes a delay from its caller (recommended), or takes a `WsClose` and a delay policy function at
  construction.
- **D4.** Released with #127 as v6.0.0, by a release issue of its own (recommended).

## 6. Outcome (2026-12-27)

Done as planned, steps 1 to 4, with these differences:

- **The worker thread takes the pending request at the attempt** (step 3, said there): schedules made during the wait
  are one reconnect in both modes.
- **A delay scheduled from `ConnectFn` outlives that connect.** An attempt that connects clears `atLeast` only if no
  `scheduleReconnect` came while it ran (a counter, `ReconnectCore::schedules`): a close during the connect asks for
  the reconnect after it. Test: `ManualReconnectAtLeast.ADelayScheduledWhileConnectingOutlivesThatConnect`.
- **`report_connection_error(handler, error)`** (`ws.hpp`) is the one place that chooses between `on_handshake_refused`
  and `on_connection_error`; both clients call it.
- **The refused upgrade is tested with a 409**, which `raw_ws_server.hpp` already answered, not a 403. The server
  gained `send_close(n, code, reason)`.
- **`docs/agent-add-exchange.md` is unchanged**: it shows no close callback.
- Both assumptions about ixwebsocket hold: it reports a drop as 1006 and a close frame without a code as 1005 (both
  read as no code), and `errorInfo.http_status` is the upgrade's status (409 in the test) and 0 for a connect that
  reaches no server.

Checks:

- `debug-macos-arm64` (Apple clang): build and `ctest` green at every step; 1130 tests at the end of step 4.
- The clang-tidy gate (`ctest -R '^clang_tidy_'`, 132 tests) is green on the Mac, after one finding of the gate was
  fixed (`bugprone-signed-bitwise` in `raw_ws_server.hpp`).
- `ubuntu-dev` (GCC 13.3): `release-linux-arm64` built at step 1 and again with both plans in, exit 0. It was not
  tested there, and the `asan-` and `tsan-linux-arm64` trees were not built: Rob stopped the container run (the Mac was
  in full use) and takes any Linux problem later.

Left for later:

- The Linux half: `release-linux-arm64`'s tests, and the `asan-` and `tsan-linux-arm64` builds and tests. CI's runs
  were not waited for (its compute is used up).
- The threaded mode's wake-and-wait-the-rest path has no unit test (section 4); TSan has not run over it.
- What Revolut X does at a third connection is still not observed.

Another session's test run in the same build tree made five configure-check tests fail once (`test_tree_name`,
`test_sanitize_option`, `test_clang_tidy_wiring`, `test_warning_option`, `test_strict_configure`: nested configures
that share a scratch directory); they pass when run alone.

Released as [v6.0.0](https://github.com/tomlin256/cryptocogs/releases/tag/v6.0.0) (2026-12-27), a major, on Rob's word and before the Linux half was
run: the release notes say that it was tested on macOS only.
