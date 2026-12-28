# A reconnect wait that holds IxWsConnection off the venue

**Status:** done (2026-12-28), and released in [v6.1.0](https://github.com/tomlin256/cryptocogs/releases/tag/v6.1.0): steps 1 and 2.

Closes [#130](https://github.com/tomlin256/cryptocogs/issues/130).

## 1. Goal

After a close, a caller that uses `WsReconnectSession` can have no connection attempt made before the session's wait has
run. Today `IxWsConnection::on_close` starts the next `ix::WebSocket` as soon as the close callback returns, whatever
wait `scheduleReconnect` was given (measured in the issue: about ten reconnects a second after a 1008).

## 2. Design

`IxWsConnection` gains an option, set before `connect()` like the two it has:

```cpp
// Whether the next connection starts by itself after a close (the default), or only on connect().
void set_reconnect_after_close(bool reconnect);
```

- **Off:** `on_close` runs the close callback and starts nothing. The connection stays closed until `connect()`, which
  may come from any thread, the close callback included. `disconnect()` is unchanged.
- **On (default):** as today, so no existing caller changes. A minor release.
- **An attempt that fails before opening is still retried by ixwebsocket**, with its backoff (at most 10 s), in both
  settings: `connect()` is asynchronous, so a session cannot see that failure and would not retry it.
- **The documented pairing sets it off**: the usage in `reconnect_session.hpp`, the `WS_CLOSE_CONNECTION_LIMIT` comment
  in `revolutx/ws.hpp`, and the README paragraph on closes.

Not chosen: the session calling `DisconnectFn` before the wait (the issue's first shape). The worker thread races the
transport's I/O thread, so an attempt can still go out after each close; and it changes when every caller's
`DisconnectFn` runs.

## 3. Steps

Each step ends with a full build and `ctest --preset debug-macos-arm64`, both green, and a checkpoint commit.

1. **The option.** `ix_ws_connection.hpp`: the setter, a member guarded by `mu_`, the check in `on_close`, the class
   comment. The header is built with GCC in `ubuntu-dev` before the push.
   Tests, `test_ix_ws_connection.cpp`, the real transport against `RawWsServer`, no clock:
   - The issue's test: option off, a `WsReconnectSession` with a `ManualReconnect`, a server close of 1008, and
     `scheduleReconnect(reason, 60s)` from the close callback. Once the closed connection's I/O thread has ended (a
     `thread_local` made in the close callback opens a gate when it is destroyed), the header provider, which is called
     whenever a connection is started, has been called once; the reconnect is pending and `nextBackoff()` is 60 s. Then
     `attempt()` opens connection 2.
   - Option off, `connect()` from the close callback opens connection 2.
   - Option off, a first handshake refused with 409 is still retried until it opens.
   - The default is held by the existing `IxWsConnectionReconnect` tests. The first new test must fail with the check in
     `on_close` removed.
2. **Docs.** The three places in section 2, and the `ws.hpp` sentence that says `IxWsConnection` reopens of its own
   accord. `revolutx/ws.hpp` also says it is not known whether the venue closes after the upgrade or refuses it: the
   issue's measurement settles that (it closes with 1008 after the upgrade). Then the clang-tidy gate, the Outcome
   section, and the closing comment on #130.

## 4. Self-review

- **Risk: a caller turns it off and schedules nothing**, and stays disconnected. It is opt-in and the setter says so.
- **Gap by default:** a caller that pairs a session with the transport and does not set the option keeps today's
  behaviour. Turning it off by default would leave every caller without a session disconnected after its first drop.
- **Refused upgrades** (the 502s in the issue) keep ixwebsocket's backoff, not the session's wait.
- **Assumption:** the I/O thread ends after a close, since `on_open` disables ixwebsocket's own reconnection. The first
  test depends on it and would hang to the preset's timeout otherwise.
- **The URL factory** `make_exchange_ws_client(url, ...)` connects before it returns, so it cannot take the option; its
  comment already sends long-lived callers to the connection-based factory.
- **Not re-measured against the venue:** that needs live credentials.

## 5. Decisions for Rob

Rob's answer (2026-12-28): approved, D1 as recommended (opt-in); D2: cut v6.1.0 when done.

- **D1.** An opt-in option on the transport (recommended), or off by default (breaking, a major).
- **D2.** Release: leave it on `main` for the next release (recommended), or cut v6.1.0 when done.

## 6. Outcome (2026-12-28)

Done as planned. `reconnect_session.hpp`'s usage example also registers the close callback before `start()`, so that a
close of the first connection is not missed.

Checks:

- `debug-macos-arm64` (Apple clang): build and 1183 tests green; the clang-tidy gate green (134 tests).
- `release-linux-arm64` in `ubuntu-dev` (GCC 13.3): build and 1183 tests green.
- With the check in `on_close` removed, `OffNothingIsStartedUntilTheSessionsWaitHasRun` fails; with it, the three new
  tests passed 100 runs in a row.
- `sizeof(IxWsConnection)` is unchanged (416 bytes, Apple clang), so the release is a minor.

Left for later: the `asan-` and `tsan-` trees, and a run against the venue. CI's runs were not waited for.
