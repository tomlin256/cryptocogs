# A WebSocket frame goes out only on the connection it was sent for

**Status:** Approved as written (2026-12-02), so D1 to D7 stand at their defaults. **Done (2026-12-02).** #98 is closed;
#105, which the work opened, is open. D1 stood at no release; Rob then asked for one, and it is
[v5.0.0](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.0) (2026-12-03, Outcome).

Closes [#98](https://github.com/tomlin256/cryptocogs/issues/98).

**Milestone:** Common WS client: every answer delivered, nothing left behind (#98's).

## Problem

`ExchangeWsClient` settles every request still waiting when the connection closes, with `"connection closed"` (plan
common-ws-request-the-connection-fails). #98 says that a frame that was being sent when the connection closed can still go out
on the next connection that ixwebsocket opens of its own accord: the venue may act on a request whose caller was told
`"connection closed"`, and its answer reaches no handler; a subscribe made that way lasts as long as that connection, with an
inactive handle and its callback released. #98 calls this rare, needing a thread to stall through a TCP, TLS and WebSocket
handshake between two adjacent statements. It is not rare: on an abnormal close it needs no stall at all.

What ixwebsocket v12.1.0 does (`_deps/ixwebsocket-src/ixwebsocket/`; W is `IXWebSocket.cpp`, T `IXWebSocketTransport.cpp`):

- **One `ix::WebSocket` makes every connection.** `run` (W:382) loops `checkConnection` (W:316), which calls `connect` (W:352),
  which calls `connectToUrl` (W:242). That holds `_socketMutex` (T:109) through the TCP, TLS and upgrade handshake (T:143; its
  timeout is 60 s, W:28), replaces `_socket` (T:129) and sets OPEN (T:164) before it lets go; the Open message, our open callback,
  comes after (W:248). The first attempt after a close has no wait (`retries` and `duration` are reset on each call, W:320-321,
  and it sleeps only when `duration > 0`, W:340); then 100 ms doubling, at least 1 ms and at most 10 s (W:31-32, W:361,
  `IXExponentialBackoff.cpp`:13-42).
- **A send that has passed its checks writes on whatever socket is there.** `sendMessage` checks `isConnected()` (W:549) and
  takes `_writeMutex` (W:560); `sendData` checks the state (T:840) and appends the frame to `_txbuf` (T:1033); `sendOnSocket`
  takes `_socketMutex` for each write (T:1077-1078). A sender held up between T:840 and T:1077 while the I/O thread reconnects
  writes on the next connection. This is #98's window.
- **Bytes that a write could not deliver go out first on the next connection.** `_txbuf` (`IXWebSocketTransport.h`:173) belongs
  to the transport, which outlives its connections, and nothing clears it: it is only appended to (T:419-420) and trimmed by
  what a write delivered (T:1096). A write that fails (`ret <= 0` and not `EAGAIN`) closes the socket and returns without
  trimming (T:1085-1092), so the whole frame stays, and the next write of anything on the next connection (the client's flush, a
  request, the PONG that T:654 sends a server's ping) writes it first. On an abnormal close the I/O thread closes the socket
  first (T:1131, T:1183; `_sockfd` is then -1, `IXSocket.cpp`:240, and an OpenSSL socket's send returns 0,
  `IXSocketOpenSSL.cpp`:825-828), dispatches the frames still buffered, and only then runs the close callback, while the state
  stays OPEN until that callback has returned (T:237). Every send in that interval, from a push callback on the I/O thread or
  from any other thread, passes both checks, fails, and stays in `_txbuf`. The client settles its request in the close callback,
  which runs inside that send when the send's own write fails. A frame that a full socket left half written (`EAGAIN`) leaves
  its tail, which corrupts the next connection's stream. Per-message deflate is off by default
  (`IXWebSocketPerMessageDeflateOptions.h`:18), so a kept frame is a valid frame on the next connection.
- **The close callback runs under a lock that a failing send waits for.** `setReadyState(CLOSED)` runs it holding
  `_setReadyStateMutex` (T:215, T:222) and stores CLOSED after it (T:237); a send whose write fails calls `setReadyState(CLOSED)`
  (T:1090) holding `_txbufMutex` and `_writeMutex`. A lock that a transport held across `ws.send()` and that its close callback
  took would deadlock, as D4 of plan common-ws-request-the-connection-fails records for the client's own locks; and a send from
  the close callback on the same `ix::WebSocket` deadlocks in ixwebsocket itself: its write fails on the closed socket and
  `setReadyState(CLOSED)` locks the mutex that the thread already holds.
- `IxWsConnection::send` drops ixwebsocket's `WebSocketSendInfo`, so the client is not told that a write failed.
  `disableAutomaticReconnection()` (W:618) ends an `ix::WebSocket`'s loop once its connection closes (W:331, W:399); `start()`
  after `stop()` reuses the same transport and its `_txbuf` (W:180-209). Only a fresh `ix::WebSocket` for each connection keeps
  one connection's bytes off the next.

So no check that `IxWsConnection` makes before `ws.send()` closes the window: the bytes are already inside ixwebsocket when the
connection dies. The client cannot tell which connection a frame went to, either: `IWsConnection` says nothing of connections.

Measured with ixwebsocket against a server on 127.0.0.1 that drops a connection with no close frame, at `2a032a6` (`ccedf4c` with
the prototype of plan ws-callback-destroyed-under-the-lock, for #95 and #96, which changes neither the send path nor
`IxWsConnection`; the scratch harness ran on its first version, `8feef1e`, which has the same two), then with the change:

| Call | At `2a032a6` | With the change |
|---|---|---|
| a push callback makes a request while its connection dies: the push and the end of the stream are read together, the write fails on the closed socket (a scratch harness; it waits 100 ms for the server's FIN to arrive before it lets the I/O thread go on) | 30 of 30: the request is settled `"connection closed"` inside its own send, and its frame is the first that connection 2 receives, ahead of the next request | 30 of 30: settled `"connection closed"`; connection 2 receives only the next request |
| a request whose send reaches the transport after a close and the next open (a mock that reopens inside the send, in ixwebsocket's order) | its frame goes out on connection 2 | refused: sent on neither |
| a 16 MiB frame that the server does not read, then the server resets the connection, then `next` on the next connection | connection 2's first bytes are the rest of the large frame: a "header" of `0a 6e` in the test, `2a 4e` in the harness, 5 of 5 | its first frame is `next` (`81 84`), in the test and 5 of 5 in the harness |
| the same frame, then `disconnect()` and `connect()` | connection 2's first bytes are the rest of the large frame (`0a 6e`) | its first frame is `next` |
| a send from `IxWsConnection`'s own close callback on an abnormal close | deadlock inside ixwebsocket (killed by `timeout 10`) | refused: `false` |
| a request held after it has read the connection open and before it takes `send_mu_`, while connection 1 closes (settling it) and connection 2 opens and flushes (a scratch copy of the client with a hook there: the review's harness) | 3 of 3: its frame goes out on connection 2 | 3 of 3: not sent at all; `"connection closed"` |
| a `cancel()` held at the same place while connection 1 closes and connection 2 opens and flushes (the same harness) | 3 of 3: the unsubscribe frame goes out on connection 2 | 3 of 3: not sent at all |
| a `connect()` from the close callback that `disconnect()` reports (a disconnect callback that reconnects) | does nothing: ixwebsocket's `start()` returns while its thread runs | does nothing: when `disconnect()` returns nothing is open or being made, and a later `connect()` opens connection 2 (3 of 3 in a scratch harness whose callback goes on for 300 ms; the test is a smoke test of the path) |

## The change

**`IWsConnection` numbers its connections, and each frame names one** (`include/exchange/common/ws.hpp`). A public interface
change, which every transport must follow (*D1*, *D2*):

```cpp
    // The number of the connection that is open, or of the last one that was:
    // 0 before any has opened, then 1, 2, and so on. It changes before the
    // open callback of the connection that it names runs, so the open callback
    // reads the number of its own connection. ExchangeWsClient reads it there,
    // and names that connection in every frame it sends until the next open.
    virtual std::uint64_t connection() const = 0;

    // Sends msg on the connection numbered `connection` and returns true. A
    // frame handed to a connection is lost if that connection closes before
    // it has been written. Returns false when that connection is not open, or
    // stops being open during the send: nothing of the frame goes out on any
    // other connection, ever, though a write that fails part way may have put
    // some of it on that one; that connection has closed or is closing, and
    // its close callback has run or will run, or disconnect() has ended it.
    // Throws, having sent nothing, when the frame cannot be sent for any other
    // reason, the connection staying open: ...
    virtual bool send(const std::string& msg, std::uint64_t connection) = 0;
```

`send(msg)` is gone. A comment above the class says that a transport sends a frame on the connection it names or on none.

**The client names the connection that its open read, and sends no frame on a later connection than the one open when the
frame was decided** (`ws_client.hpp`, `src/exchange/common/ws_client.cpp`). A private `std::uint64_t connection_`, guarded by
`send_mu_`, is set by the flush (`on_open_handler`, under `send_mu_`, before it sets `connected_`) and by `init()` when the
connection is already open. Every send names it. A private `std::atomic<std::uint64_t> closes_` counts the closes (*D7*):

```cpp
    // on_close_handler: one hold of pending_mu_, before anything else
        closes_.fetch_add(1);
        connected_.store(false);
        settled.swap(pending_);

    // register_and_send reads the count in the hold that registers the request; cancel_subscription, as it begins
        pending_.insert_or_assign(key, std::move(request));
        closes_seen = closes_.load();

    // enqueue_or_send(frame, key, closes_seen)
    const auto of_a_closed_connection = [&] { return closes_.load() != closes_seen; };
    if (!connected_.load()) {
        const std::lock_guard<std::mutex> lk(queue_mu_);
        if (!connected_.load()) {
            if (!of_a_closed_connection())
                queue();
            return;
        }
    }
    const std::lock_guard<std::mutex> lk(send_mu_);
    if (!connected_.load()) {
        const std::lock_guard<std::mutex> q(queue_mu_);
        if (!of_a_closed_connection())
            queue();
        return;
    }
    if (of_a_closed_connection())
        return;
    std::ignore = conn_->send(frame, connection_);
```

So a frame decided while a connection is open, a request's as it is registered or an unsubscribe as its `cancel()` begins, goes
out on that connection or on none, and one decided while the connection is closed is queued for the next open, as before,
unless that connection has opened and closed again by the time the frame would be queued. The count closes the window that is
left in the client: a frame decided while connection 1 is open, whose sender reads
`connected_` set and is held up before it takes `send_mu_`, while 1 closes and 2 opens and its flush sets `connected_` and
`connection_` again. Under `send_mu_` the sender would find the flag set and name connection 2; the count has moved, so it
sends nothing. That closes it: a count that has not moved under `send_mu_` means that no close has come since the frame was
decided, and no open comes while `send_mu_` is held (the flush takes it first), so `connection_` names the connection that was
open when the frame was decided, or, for one decided while the connection was closed, the first to open after, which is where
a queued frame goes. A close that comes after the check leaves `connection_` naming the closed connection, and the transport
sends the frame nowhere. The close moves the count in the hold of `pending_mu_` that takes the requests out, and registration
reads it under the same lock, so a request's count has moved exactly when a close has come since it was registered, which
settled it if nothing had before. The two queueing branches check the count too, and the close moves it before it clears
`connected_`, so a sender that reads `connected_` as a close left it reads the moved count: a frame decided before that close
is not queued for the next open. For a request the flush would skip it anyway (`waiting(key)`); an unsubscribe has no request,
and without the check it would go out on the next connection. The flush still skips a keyed frame whose request has gone. No lock
nests anew: the count is an atomic, and the close's hold of `pending_mu_` was there. It costs an atomic load at registration and
one or two in `enqueue_or_send` (*What it costs*). *D7*'s alternative, a lookup of a keyed frame's request in `pending_` under
`send_mu_`, closes the window for a request only: an unsubscribe held there goes out on connection 2.

A refused frame needs nothing more: its connection has closed, and that close settles its request (an unsubscribe frame ends
with its connection's subscriptions). The number is read at the open and never at a send: read at the send, it could be the
number of a connection that a transport opened before the client's close callback for the last one had settled the request.
`NamesTheConnectionThatTheOpenRead` holds that.

**`IxWsConnection` makes each connection with an `ix::WebSocket` of its own** (`include/exchange/common/ix_ws_connection.hpp`,
still header-only). It keeps three slots under a mutex `mu_`: `connecting_` until an `ix::WebSocket` opens, `current_` until it
closes, `retired_` until the next opens. Each `ix::WebSocket` reconnects of its own accord, with ixwebsocket's retry policy and
its error callback for each failed attempt, until it has opened, and not after:

```cpp
    void on_open(const ix::WebSocket* const ws) {          // on the I/O thread of the ix::WebSocket that has opened
        std::shared_ptr<ix::WebSocket> previous;
        {
            const std::lock_guard<std::mutex> lk(mu_);
            if (stopping_ || connecting_.get() != ws)
                return;  // disconnect() stops it, and its open is not reported
            connecting_->disableAutomaticReconnection();
            previous = std::move(retired_);
        }
        if (previous)
            previous->stop();                              // its I/O thread has ended: no callback of it runs from here on
        {
            const std::lock_guard<std::mutex> lk(mu_);
            if (stopping_ || connecting_.get() != ws)
                return;
            current_ = std::move(connecting_);
            open_    = true;
            ++opened_;
        }
        if (open_cb_) open_cb_();
    }

    void on_close(const ix::WebSocket* const ws, std::string reason) {
        {
            const std::lock_guard<std::mutex> lk(mu_);
            if (current_.get() != ws)
                return;  // a connection whose open was not reported
            open_    = false;
            retired_ = std::move(current_);                // a send for it is refused from here on
        }
        if (close_cb_) close_cb_(std::move(reason));
        try {                                              // the next connection starts after the close callback
            const std::lock_guard<std::mutex> lk(mu_);
            if (!stopping_ && !connecting_ && !current_)
                connecting_ = start_locked();
        } catch (const std::exception& e) {
            if (error_cb_) error_cb_(std::string("could not start the next connection: ").append(e.what()));
        }
    }

    bool send(const std::string& msg, const std::uint64_t connection) override {
        std::shared_ptr<ix::WebSocket> ws;
        {
            const std::lock_guard<std::mutex> lk(mu_);
            if (!open_ || connection != opened_)
                return false;
            ws = current_;
        }
        const ix::WebSocketSendInfo sent = ws->send(msg);  // mu_ released: the close callback takes it
        if (sent.success)
            return true;
        if (sent.compressionError)
            throw std::runtime_error("ixwebsocket could not compress the frame");
        return false;
    }
```

A frame handed to a connection's `ix::WebSocket` goes out on that connection or on none, since that `ix::WebSocket` never opens
another; what it could not write dies with it. `mu_` is never held while ixwebsocket sends, stops or runs a callback, so the
close callback, which ixwebsocket runs inside a failing send or under `_setReadyStateMutex`, can take it. The next connection
starts after the previous close callback has returned, and its open callback runs after the previous one's I/O thread has ended,
so no callback of a closed connection runs at the same time as the next one's open callback or any after it. The next one's
error callbacks, one for each failed attempt before it opens, can: the closed connection's I/O thread may still be delivering
frames that it had read when the next one starts trying.

Of ixwebsocket's failures (*D5*): a connection that is closing or closed, a write that fails (ixwebsocket then closes the
connection) and text that is not UTF-8 (it closes the connection with 1007) return `false`, since each means that the connection
has closed or is closing and its close callback has run or will run. A frame that it could not compress throws, which needs
per-message deflate, which `IxWsConnection` never enables: where it was dropped, the contract now says that it throws. A frame
that ixwebsocket buffers because the socket is full returns `true`, and is lost if its connection closes first.

`disconnect()` sets `stopping_`, stops every `ix::WebSocket` and joins its I/O thread on the caller's thread, and starts no other
until a `connect()` made after it returns. It leaves the open connection in `current_` while it stops it, so that its close is
reported when ixwebsocket delivers its Close, as today, which it does unless the stop lands between two turns of its loop (D6's
issue). It takes `connecting_` and `retired_` out of their slots, so that each `ix::WebSocket` is stopped by one thread only, and
it allocates nothing, since the destructor calls it. A `connect()` while it runs, from the close callback that it reports (a
disconnect callback that reconnects) or from another thread, does nothing, as at the base, where ixwebsocket's `start()` returns
while its thread runs: a flag, `disconnecting_`, set for `disconnect()`'s length and apart from `stopping_`, which that
`connect()` would otherwise reset. Without it, such a `connect()` started a second `ix::WebSocket`; when that one opened before
`disconnect()`'s join of the first had returned, its `on_open` stopped the first one too, and two threads joined one thread (the
review's harness: 3 of 3 `thread::join failed: Invalid argument`, and a ThreadSanitizer CHECK), and if it opened before
`disconnect()`'s last hold of `mu_`, that hold would drop it unstopped while its I/O thread waited for `mu_`. One `disconnect()`
runs at a time: it holds a mutex of its own, `disconnect_mu_`, for its whole run, so that a second, from another thread, waits
for the first and then finds nothing to stop. Without it, the second copied the open connection that the first leaves in
`current_` and stopped it as well, and the first's last hold of `mu_` cleared `disconnecting_` while the second still ran (a
scratch harness with a hook that holds the first `disconnect()` after it has taken the slots: 3 of 3 the second returned while
the first was held, and the open `ix::WebSocket` was stopped twice; with the mutex, 3 of 3 the second waited and each was stopped
once). Nothing that a callback may call takes it (`connect()`, `send()`, `connection()`, `is_connected()`), and nothing takes it
while holding `mu_`. `connect()` after `disconnect()` starts a fresh `ix::WebSocket`. The destructor still stops every I/O thread
before the callbacks are destroyed.
`disconnect()` must not be called from a callback of the connection: on an I/O thread, that thread would join itself, and in a
close callback that runs inside a failing send on a caller's thread, ixwebsocket would wait for `_setReadyStateMutex`, which that
thread holds. The URL factory's ownership warning says of `~IxWsConnection` what it said of `~ix::WebSocket`: destroying the
connection from one of its I/O threads joins that thread.

**The other implementations.** `HeartbeatResponder` forwards `connection()` and `send(msg, connection)`, and its heartbeat answer
names the connection that `connection()` gives in the message callback: over `IxWsConnection`, the one the heartbeat came on.
`CoinbaseStreamClient` reads the number at the send, `conn_->send(payload, conn_->connection())` (*D4*): its callbacks and handles
outlive a reconnect and its subscriptions are optimistic, so a subscribe decided while one connection was open is better made on
the next than nowhere (`FrameGoesOutOnTheConnectionOpenAtTheSend`). What the change does to it is that a frame written into a
failing connection is no longer carried to the next: a Coinbase send in the abnormal-close window passes `IxWsConnection`'s
check, fails inside ixwebsocket, returns `false` and is lost, as any frame written into a failing connection is, where at the base
it went out first on the next connection. That connection's subscriptions end with it, and nothing makes Coinbase's subscriptions
again (*Not here*).

`MockWsConnection` numbers its connections: `fire_open()` opens the next and runs the open callback, `fire_close()` closes it and
runs the close callback, `send()` records a frame for the open connection and refuses (and records in `refused()`) any other, and
`open_next()` and `run_open_callback()` are `fire_open()`'s two halves, for ixwebsocket's order.

**What a caller is told.** `IWsConnection`'s comments (above). The comment above `execute_async` says that the venue may still
act on a request whose frame had been sent, or was being sent, on the connection that closed, and that a request's frame goes out
only on the connection that was open when the request was made, never on a later one, and not at all once a close has settled
the request; the one above `subscribe_async`, that such a subscription ends with that connection; the one above
`SubscriptionHandle::cancel()`, that the unsubscribe frame goes out on the connection open at the `cancel()`, or, when none is, is
queued for the next to open, and never goes out on a later one, being dropped when that connection closes first, since the
subscription ended with it. `IxWsConnection`'s says how it reconnects, why each connection is an `ix::WebSocket` of its own, and
that one `disconnect()` runs at a time. The README gains a section, *WebSocket — the transport*,
that says the same for a transport of one's own;
`docs/agent-add-exchange.md` says that a connection decorator forwards all of `IWsConnection`, and that the mock refuses a frame
for a connection that is not open, so that a test that sends on it directly opens it first.

**What a caller sees.** A request answered over an open connection is unchanged, and so is one that a close settles: it is
`"connection closed"`, also when its own send meets the dying connection; its frame then goes out nowhere, where it went out first
on the next connection. A large frame cut off by a close no longer corrupts the next connection, and nothing written before a
`disconnect()` goes out after the next `connect()`. `IxWsConnection` reconnects as before: the first attempt at once, then
ixwebsocket's backoff, each failure reported to the error callback, an open and a close reported for each connection. A send
from its close callback is refused, where it deadlocked; `is_connected()` is false from the start of the close callback, where it
was true until it returned. A `connect()` made while `disconnect()` runs does nothing, as before, and a second `disconnect()`
waits for the first. A reconnect starts a thread (the next `ix::WebSocket`'s) and joins the last. An unsubscribe frame whose
`cancel()` was made while a connection was open, and which that connection's close overtakes, is dropped. A transport of one's
own must implement `connection()` and the new `send`, and a direct caller of `send` must name a connection.

**What it costs.** Scratch benchmarks, Release `-O2`, Apple clang 21, arm64, built against `8feef1e`'s `ws_client.cpp`, `ws.cpp`
and `IxWsConnection` (the same in `2a032a6`) or the change's, with ixwebsocket compiled `-O2`; each figure the median of seven
repetitions, three runs, the binaries run in turn:

| Path | At `8feef1e` | With the change |
|---|---|---|
| `execute_async`, its answer and `get()`, over a transport that sends nowhere (200 000 calls on a fresh client) | 493–503 ns | 483–499 ns (with neither check) |
| the same, in a second session, four binaries in turn: the base; the change with neither check; with *D7*'s pending check; with a first sketch of the count | 507–514 ns | 512–515, 499–529 and 503–531 ns |
| the same, in a third session, three binaries in turn: the base; *D7*'s pending check; the change, with the count | 487–496 ns | 497–508 and 491–496 ns |
| `IxWsConnection::send` of a 64-byte frame over 127.0.0.1, as the caller's thread sees it (20 000 sends on a fresh connection to a server that reads them) | 2910–3083 ns | 3043–3123 ns |

All within the spread of one binary between runs; the second session's machine was busier. What `IxWsConnection::send` adds before
ixwebsocket's own send, a lock, a compare and a `shared_ptr` copy, costs 5.6 ns measured alone (10 million calls), against one
`send()` system call a frame. The client passes one more argument, and the count costs an atomic load in the hold that registers
the request and one or two in `enqueue_or_send`, less than 1 ns measured alone; the close adds an atomic increment. *D7*'s
pending check costs 9.4 to 9.8 ns measured alone, uncontended, with one request pending (more with many pending, or while the
receive thread holds the lock). `disconnect()` takes one more mutex, uncontended unless two run at once, against a stop that joins
a thread; not measured. A reconnect starts one thread (the next `ix::WebSocket`'s) and joins one, which is not measured; it comes
with a TCP and TLS handshake of milliseconds.

## Tests

Fifteen, with no sleeps: every wait is on a condition variable, a promise or a join that something else ends. Two repeat an
attempt, up to a bound of attempts and never of time, until ixwebsocket has done what they need (a Close delivered during a
stop; a reset that reaches the client before its I/O thread sees it), as the file's test of a delivered Close does.

- `tests/unit/test_ws_client.cpp`, at the end of the file: a group `FrameForAClosedConnection`, with
  `ReopenInSendConnection` (inside its send number *n*, before the frame reaches its check, it reports a close, opens the next
  connection and runs the open callback on a thread of its own, which waits for `send_mu_`: ixwebsocket's order with the sending
  thread held up) and `ReopenWhenAskedConnection` (once armed, its next `connection()` reports a close and opens the next
  connection first).
- `tests/unit/test_mock_ws_connection.cpp`: the mock's numbering.
- `tests/unit/test_coinbase_ws_client.cpp`, at the end of the file: `FrameGoesOutOnTheConnectionOpenAtTheSend`, with a
  `ReopenWhenAskedConnection` of its own, which also records the connection that each frame it sent named.
- `tests/unit/test_ix_ws_connection.cpp`: a group `IxWsConnectionReconnect` against a new helper, `tests/unit/raw_ws_server.hpp`
  (`RawWsServer`: one thread, `poll()` with no timeout and a wake-up pipe, as `KeepAliveServer`; it drops a connection with no
  close frame, can leave one unread, answers a close frame, records each frame and each frame header as it arrives, and tells
  when it has closed a connection), and one more fixture test.

| Test | Holds | At `2a032a6` |
|---|---|---|
| `FrameForAClosedConnection.IsNotSentOnTheNextConnection` | a request whose send reaches the transport after a close and the next open is refused and sent on neither; it is `"connection closed"`, the error handler is told nothing, and a request made after the open goes out on connection 2 | fails: its frame goes out on connection 2 |
| `.QueuedFrameIsSentOnTheConnectionThatOpens` | a request that the disconnect callback of that close makes is queued, and the next open sends it on connection 2 | fails: the settled request's frame goes out on 2 first |
| `.NamesTheConnectionThatTheOpenRead` | the client reads the number at the open, never at a send: a transport armed to reopen when its number is read is not asked, and the frame goes out on connection 1 | new interface: no variant |
| `.ClientMadeOnAnOpenConnectionSendsOnIt` | `init()` on a connection that is already open reads its number, and a request is sent on it | passes |
| `MockWsConnection.SendRefusesAFrameForAConnectionThatIsNotOpen` | 0 before any open, then 1, 2; a frame for any connection but the open one is refused and recorded | new interface |
| `MockWsConnection.OpenNextNumbersTheConnectionBeforeItsCallbackRuns` | `open_next()` opens and numbers the connection before the open callback, which reads its number | new interface |
| `IxWsConnectionTest.DroppingAConnectionWhileItReconnectsStopsEveryThreadFirst` | dropped from the test's thread while the next connection is being made, or has just opened: no callback is called after one was destroyed, and the four are destroyed | passes |
| `IxWsConnectionReconnect.OpensTheNextConnectionAfterADrop` | after a drop with no close frame, the close is reported and connection 2 opens, its open callback reading 2; a frame for 2 is sent on it | passes (without the numbers) |
| `.RefusesAFrameForAConnectionThatIsNotOpen` | frames for 0 before any open, for 1 after it closed and for 3 are refused; connection 2's first frame is the one for 2 | new interface |
| `.BytesLeftUnwrittenDoNotReachTheNextConnection` | a 16 MiB frame that the server does not read, then a reset: connection 2's first frame is `next` (`81 84`) | fails: `0a 6e` |
| `.ConnectAfterDisconnectStartsAfresh` | the same frame, then `disconnect()`: not connected, frames refused, nothing more opens; `connect()` opens connection 2, whose first frame is `next` | fails: `0a 6e` |
| `.SendFromTheCloseCallbackIsRefused` | a send for the closing connection from the close callback is refused; connection 2 opens, and its frame is sent | hangs (124) |
| `.ConnectDuringDisconnectLeavesNothingOpenWhenItReturns` | a smoke test of that path: with a `connect()` from the close callback that `disconnect()` reports, nothing is open and the server has seen one handshake when `disconnect()` returns, and a `connect()` made then opens connection 2. It passes without `disconnecting_` too (*Mutants*): the evidence that such a `connect()` starts nothing is the scratch harness | passes (without the numbers) |
| `.SendWhoseWriteFailsReturnsFalseAndClosesOnItsThread` | with the I/O thread held in a message callback and the server's reset in, a send's write fails inside ixwebsocket: the send returns `false`, and the close callback ran inside it, on the sending thread | passes (the close on the sending thread; `send` returns nothing there) |
| `CoinbaseWsClient.FrameGoesOutOnTheConnectionOpenAtTheSend` | a subscribe whose number is read as the next connection opens goes out on that connection, 2 | new interface |

The results at `2a032a6` are of each test written against the interface there (`send(msg)`, no numbers), compiled with
`2a032a6`'s headers and its `ws_client.cpp` and `ws.cpp`, each run alone under `timeout 10`; a test that needs the numbers has no
such variant. The five that pass there hold what the change must keep.

Existing tests change with the interface, none weakened: the six transports of `test_ws_client.cpp` (the cancel
prototype's `UnsubscribeThatThrowsConnection` among them) and the two of
`test_coinbase_ws_client.cpp` override the new `send` and pass its result through; the five tests of `test_mock_ws_connection.cpp`
open a connection first and send for it; `test_cryptocom_ws_client.cpp`'s heartbeat tests open the inner connection first, which
`feed_a_responder`'s two tests need so that "not answered" still means something (a refused answer would leave `sent` empty
too), and `ForwardsTransportMethods` also holds that `connection()` is forwarded and that a frame for another connection is
refused; `test_ix_ws_connection.cpp`'s `Signals` gains a `closed` gate.

Prototyped on a worktree with `2a032a6` on `ccedf4c`: the at-`2a032a6` results above (the same at `8feef1e`, the cancel
prototype's first version), and with the change all fifteen pass. A `debug-macos-arm64` tree passes 817 of 817 (802 before) with
no warning, and its clang-tidy gate's 113 tests pass with no finding. The gate's first run found `bugprone-exception-escape` in
`~IxWsConnection` and in `ws_client_example`'s `~Session`, both through `disconnect()`, which filled a `std::vector`; it fills a
`std::array`. An AddressSanitizer and UBSan tree (with `max_free_fill_size=4096:free_fill_byte=221`) passes 820 of 820 and a
ThreadSanitizer tree 819 of 819, all venues on; in each, the six binaries that the change touches (`test_ws_client`,
`test_mock_ws_connection`, `test_ix_ws_connection` and the Binance, Coinbase and Crypto.com clients' tests, which use the mock)
pass with no report, and so do the fifteen new tests, with the client's tests of the flush, of `cancel()` and of unsubscribe
frames, repeated 50 times. The scratch harness's two scenarios with the change's
`IxWsConnection`: the push 30 of 30 and the large frame 5 of 5 as in the measured table. The review's hooked harness, extended:
a scratch copy of the change's `ws_client.cpp` with four hooks, each between two adjacent statements that the count depends on,
and six scenarios, a request and an unsubscribe held before `send_mu_` while connection 1 closes and 2 opens, an unsubscribe
and a request held before the first read of `connected_` while 1 closes, an unsubscribe held there until the close is between
moving the count and clearing `connected_`, and a request held after registration's hold of `pending_mu_`: with the change none
of the six sends its frame on connection 2, 3 of 3 each; at `2a032a6` the first two send it there, 3 of 3, and so does the
unsubscribe with *D7*'s pending check. Each mutant of the count sends it in the scenarios of the statement it breaks
(*Mutants*). The two-`disconnect()` harness: 3 of 3 the second waits and each `ix::WebSocket` is stopped once, also under
ThreadSanitizer with no report. `SendWhoseWriteFailsReturnsFalseAndClosesOnItsThread`'s steps run 300 times on their own: every
first attempt had a send fail inside ixwebsocket, at the 1st to the 26th send after the reset, and every such send returned
`false`.

## Mutants

On a scratch copy of the change as it was on `8feef1e` (the rebase onto `2a032a6` touches none of the mutated lines), a Ninja,
Debug, Kraken-only tree, each test of the binaries that a mutant touches run alone under `timeout 10`: `test_ws_client` (80 tests
there) for the client, it and `test_mock_ws_connection` (7) for the mock, `test_ix_ws_connection` (10) for `IxWsConnection`. Each
old text occurred once; each mutant compiled one or two objects with no warning:

| Mutant | Red |
|---|---|
| none (the control, before and after) | none |
| the client reads the number at the send (`conn_->send(frame, conn_->connection())`) | `NamesTheConnectionThatTheOpenRead` |
| the open does not read the number | 51 of the 80, six hanging and fourteen crashing (`sent()[0]` of an empty log), the three `FrameForAClosedConnection` tests of the open among them |
| `init()` does not read the number | `ClientMadeOnAnOpenConnectionSendsOnIt` |
| the mock sends a frame for any connection while one is open | `SendRefusesAFrameForAConnectionThatIsNotOpen`, `IsNotSentOnTheNextConnection`, `QueuedFrameIsSentOnTheConnectionThatOpens` |
| the mock's close leaves its connection open | `SendRefusesAFrameForAConnectionThatIsNotOpen` |
| the mock's `open_next()` numbers nothing | the seven of `test_mock_ws_connection` (two hang), `IsNotSentOnTheNextConnection`, `QueuedFrameIsSentOnTheConnectionThatOpens` |
| no next connection after a close | `OpensTheNextConnectionAfterADrop`, `RefusesAFrameForAConnectionThatIsNotOpen`, `BytesLeftUnwrittenDoNotReachTheNextConnection`, `SendFromTheCloseCallbackIsRefused` (124) |
| the number changes after the open callback | `OpensTheNextConnectionAfterADrop`, `ConnectAfterDisconnectStartsAfresh` |
| `send` ignores the number | `RefusesAFrameForAConnectionThatIsNotOpen` |
| the closed `ix::WebSocket` makes the next connection itself, as the one `ix::WebSocket` of `2a032a6` does | `BytesLeftUnwrittenDoNotReachTheNextConnection` |
| `disconnect()` does not stop the connection being made | `DroppingAConnectionWhileItReconnectsStopsEveryThreadFirst` |
| the next connection starts while `disconnect()` runs | `DroppingAnOpenConnectionStopsItBeforeAnyCallbackIsDestroyed`, `ConnectAfterDisconnectStartsAfresh` (124) |
| the close callback runs before the connection is unpublished | `SendFromTheCloseCallbackIsRefused` (124: the send deadlocks in ixwebsocket) |
| `disconnect()` leaves the open connection in its slot | none |
| the next connection starts before the close callback | none |
| the open callback runs before the previous I/O thread is joined | none |

Why three rows are red on nothing:
- *`disconnect()` leaves the open connection in its slot:* the Close that ixwebsocket delivers as `stop()` ends the connection
  moves it out of `current_` first. The reset matters when that Close does not come (D6's issue), which no test can make happen.
- *The next connection starts before the close callback:* its open callback could then run while the close callback runs. A
  test would have to hold the close callback until the next connection had opened, and on the change, where the next connection
  starts only after the close callback, that test would hang.
- *The open callback runs before the previous I/O thread is joined:* the join keeps a late callback of the previous connection
  (a frame it dispatches after a close that another thread's failing write reported) from running at the same time as the next
  open callback. No test can hold the previous I/O thread inside a callback at that moment without a hook in ixwebsocket.

The code's shape and the comments at `on_open` and `on_close` hold those three.

The review's fixes were mutated on a scratch copy of the change on `2a032a6` (a Ninja, Debug tree with Kraken and Coinbase), the
binaries they touch run test by test as above (`test_ws_client` 81 tests, `test_ix_ws_connection` 12, `test_coinbase_ws_client`
35), with a control before and after (none red); each mutant compiled one or two objects with no warning:

| Mutant | Red |
|---|---|
| a `connect()` while `disconnect()` runs starts a connection (no `disconnecting_`) | none (and 0 of 50 runs of `ConnectDuringDisconnectLeavesNothingOpenWhenItReturns` alone) |
| `send` holds `mu_` across ixwebsocket's send | `SendWhoseWriteFailsReturnsFalseAndClosesOnItsThread` (124: the close callback, on the sending thread, waits for `mu_`) |
| `send` returns `true` when ixwebsocket's send fails | `SendWhoseWriteFailsReturnsFalseAndClosesOnItsThread` |
| Coinbase reads the number at its open, as `ExchangeWsClient` does | `FrameGoesOutOnTheConnectionOpenAtTheSend` |

The count and `disconnect_mu_` were mutated the same way, on a scratch copy of the change as it is (the same three binaries and
counts, a control before and after, none red); each old text occurred once, and each mutant compiled one or two objects with no
warning. The last column is the hooked harness of *Tests*, three runs a scenario:

| Mutant | Red | Sent on connection 2 in the hooked harness |
|---|---|---|
| no count check (`of_a_closed_connection()` is always false) | none | 3 of 3: the request and the unsubscribe held before `send_mu_`, the unsubscribe held before the first read of `connected_`, the request held after registration |
| the two queueing branches do not check the count | none | 3 of 3: the unsubscribe held before the first read of `connected_` |
| the send branch does not check the count | none | 3 of 3: the request and the unsubscribe held before `send_mu_`, the request held after registration |
| the close clears `connected_` before it moves the count | none | 3 of 3: the unsubscribe that decides between the two |
| registration reads the count after its hold of `pending_mu_` | none | 3 of 3: the request held after that hold |
| `disconnect()` takes no `disconnect_mu_` | none | (the two-`disconnect()` harness) 3 of 3: the second returned while the first was held, and the open `ix::WebSocket` was stopped twice |

In no variant does the request held before the first read of `connected_` go out: the flush skips a request that a close has
settled.

Why these rows are red on nothing:
- *The count:* each window is between two adjacent statements of the client: the first read of `connected_` and the hold of
  `send_mu_`, the decision and the first read, the close's two statements, registration's hold and its read. No test can hold a
  thread there without a hook in the client, and none goes into it. The harness puts hooks into a scratch copy and holds the
  thread on a promise while the mock's connection closes and the next opens. Without a hook the review saw the first window 0
  times in 200 runs: rare, as #98 first thought of its own window, which the stall moves from after the decision to before it.
- *No `disconnect_mu_`:* the second `disconnect()` must run between the first's taking of the slots and its stops, and a test
  can hold the first there only with a hook in `IxWsConnection`; telling a second `disconnect()` that waits from one that is slow
  would also need the clock. The harness holds the first on a promise and waits up to 1 s for the second to return; it is
  scratch, not a test.
- *No `disconnecting_`:* the second `ix::WebSocket` that the close callback's `connect()` starts opens about a millisecond later,
  after `disconnect()` has joined the first and returned, so the test sees one handshake and nothing open, and its own `connect()`
  finds a connection being made and does nothing. What goes wrong needs that connection to open while `disconnect()` still runs, or
  to open after it, unasked: a scratch harness shows both, with a 300 ms wait in the close callback after its `connect()` (3 of 3
  `thread::join failed: Invalid argument`) and with none (3 of 3: connection 2 open 500 ms after `disconnect()` returned, with no
  `connect()` made). A test would have to wait for a connection that the change never makes. With the flag the same harness
  sees nothing open and one handshake 500 ms after `disconnect()`, and the later `connect()` opens connection 2 (3 of 3, with the
  wait and without).

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. The release.** Public declarations change: `IWsConnection::send(msg)` becomes `send(msg, connection)`, returning `bool`,
  and `connection()` is added, both pure virtual, so every transport of a caller's own must change, and so must a caller of
  `send`. `IxWsConnection`'s members change (it is header-only, so a caller recompiles). `main` already carries plan
  common-rest-no-request-templates's break under version 4.0.0, so the next release from it is v5.0.0 whatever it carries; its
  notes must name this change. *Default:* no release in this plan; the fix ships in that v5.0.0. *Alternative:* v5.0.0 as the
  last step of this plan, by `docs/dev-recipes.md` "Releasing".
- **D2. The interface.** *Default:* `connection()` and `send(msg, connection)`, pure virtual, replacing `send(msg)`.
  *Alternatives:* keep `send(msg)` as well, as "send on the open connection", a third member for every transport; or give the two
  new members default bodies (`connection()` returning 0, `send(msg, connection)` calling `send(msg)`), so that a caller's
  transport compiles unchanged but carries its frames to the next connection as before, which leaves the defect open for it.
- **D3. Who reconnects.** *Default:* `IxWsConnection`, as ixwebsocket does today, with ixwebsocket's own policy by
  construction: each `ix::WebSocket` retries until it opens. *Alternative:* `IxWsConnection` makes one connection per
  `connect()`, and a caller that wants another calls `connect()` again or uses `WsReconnectSession`: less code (no slots, no
  joins), the same fix, but a caller that relies on ixwebsocket's reconnection today would be left without one.
- **D4. Coinbase.** *Default:* `CoinbaseStreamClient` reads the number at the send, so that it sends on whichever connection is
  open, for the reason in *The change* (`FrameGoesOutOnTheConnectionOpenAtTheSend` holds it). A frame sent as a connection fails is
  lost, as any frame written into a failing connection is: the transport refuses it, or, in the abnormal-close window, which is
  common, it passes `IxWsConnection`'s check, fails inside ixwebsocket and returns `false`, where at the base it went out first on
  the next connection. That leaves an active handle whose subscription was made nowhere; that connection's subscriptions end with
  it anyway, and nothing makes Coinbase's subscriptions again (*Not here*). *Alternative:* it captures the number at its open, as
  `ExchangeWsClient` does: a subscribe decided while one connection was open and sent after the next has opened is refused too,
  and made nowhere.
- **D5. ixwebsocket's failures in `IxWsConnection::send`.** *Default:* as in *The change*: closed or closing, a failed write and
  text that is not UTF-8 return `false`; a compression failure throws, which cannot happen while `IxWsConnection` enables no
  deflate. *Alternative:* a compression failure returns `false` as well, which the contract would then have to allow for a
  connection that stays open (its request would wait for a close that is not coming), or keeps being dropped.
- **D6. An issue found while prototyping.** *Default:* Step 0 opens it, labels `bug` and `transport` (the label of
  `IxWsConnection`), milestone 7. *Alternative:* none, or its fix folded into this plan.
  1. *IxWsConnection: a `disconnect()` that ixwebsocket does not report leaves the client's requests waiting.* ixwebsocket
     delivers no Close when `stop()` lands while its I/O thread is on its way back from a callback (`test_ix_ws_connection.cpp`'s
     header measured 4 in 100 there). The client is then not told that the connection has gone: a request in flight is never
     settled, `connected_` stays set, and a later request is sent into the stopped connection, refused, and waits. Measured with a
     scratch harness: two requests sent, the server answers the first, and `disconnect()` comes as soon as its future is ready;
     the second was not settled when `disconnect()` returned in 1 of 800 runs at `8feef1e` (whose `IxWsConnection` is
     `2a032a6`'s), and in 1 of 800 with the change, which does not change this (`disconnect()` still reports the close only when
     ixwebsocket delivers it). A fix: `IxWsConnection::disconnect()` reports the close of the open connection itself when ixwebsocket
     has not, after `stop()` has returned. It is [#105](https://github.com/tomlin256/cryptocogs/issues/105).
- **D7. How the client finds a frame of a connection that has closed** (*The change*). *Default:* a count of closes, which the
  close moves under `pending_mu_` as it takes the requests out and before it clears `connected_`; `register_and_send` reads it
  under the same lock as it registers the request, and `cancel_subscription` as it begins, and each hands it to
  `enqueue_or_send`, which neither sends nor queues a frame whose count has moved. It covers a request's frame and an unsubscribe
  frame alike, so that a frame decided while a connection was open never goes out on a later one: the hooked harness sends
  neither on connection 2 (3 of 3 each). It costs less than 1 ns a send measured alone, takes no lock, and adds a member and a
  parameter. *Alternative:* under `send_mu_`, a keyed frame's request is looked up in `pending_`, as the flush does: about 9.5 ns
  a send measured alone (one more hold of `pending_mu_` and a map lookup), more with many requests waiting or while the receive
  thread holds the lock. It closes the window for a request (3 of 3 not sent) and not for an unsubscribe, which has no request:
  one held before `send_mu_` goes out on connection 2 (3 of 3), where it could end a subscription of the same parameters that a
  new subscribe made there. On the `execute_async` path neither shows against the spread (*What it costs*).

## Steps

### Step 0: the plan and the issue

1. Commit this plan as approved, with the status line saying so. A push that changes only `docs/**` starts no CI run, so run
   `ctest --preset debug-macos-arm64` first.
2. Comment on #98 with this plan's path and what was measured: the window is common on an abnormal close, and needs no stall
   (the table above), not the rare stall that #98 describes.
3. Open the issue of D6, and link it from D6.
4. Each text is audited (`check_public_leaks.py --tree`) before it is posted.

**Done when:** `test_plan_docs` passes, the commit is pushed, #98 links the plan, and D6's issue exists with its labels and
milestone (read back with `gh issue view`) and is linked from here.

### Step 1: the tests, then the change

The prototype is one commit (`5cf086e`) on a worktree branch, on top of the prototype of plan
ws-callback-destroyed-under-the-lock (`2a032a6`) on `ccedf4c`. It lands after that plan's Step 1.

1. Before the change, read each checkpoint tree's number of tests with `ctest -N`.
2. Cherry-pick the prototype onto `main`, and read its diff.
3. Build each tree and run its full suite:
   - `debug-macos-arm64`;
   - `bench-macos-arm64` (Debug, with the benchmarks and the clang-tidy gate, as `clang-tidy.yml` builds), with every
     `clang_tidy_` test: `ws.hpp` and `ix_ws_connection.hpp` are read by every unit of every venue's WebSocket code and by the
     examples;
   - then, never alongside a Mac build, `release-`, `asan-` and `tsan-linux-arm64` in `ubuntu-dev` with GCC 13 at `-j4`, the
     sanitizer trees with CI's options.
4. Commit by path, `git fetch`, push. The subject is `fix: a WebSocket frame goes out only on the connection it was sent for
   (plan common-ws-frame-on-the-next-connection, step 1)`, and the body says `See #98.` (no closing keyword: the issue is closed
   by hand in Step 2).

**Done when:**
- every suite passes, each with its number of tests from item 1 plus fifteen (the gate's units do not change: the new helper
  is a header);
- the gate reports nothing in `bench-macos-arm64`, and no build has a warning;
- the commit is pushed.

(That five of the tests fail or hang at `2a032a6`, and the mutants, are recorded above from the prototype.)

### Step 2: the record

1. Write the Outcome below, and the status line.
2. Run `ctest --preset debug-macos-arm64` before pushing, as in Step 0.
3. Post a closing comment on #98 (audited): what changed, what a caller sees, the release (D1) and the answers to D2 to D6. Then
   close #98 by hand.

**Done when:** the commit is pushed and #98 is closed.

## Self-review

- **An answered request is unchanged**, and so are the frames, their order and their ids; a frame now names a connection, and
  `send` returns whether it was handed to it.
- **The window is closed for the default transport, and for every transport that keeps the contract.** A frame can reach only
  the `ix::WebSocket` of the connection it names, which never opens another. The client names the connection that its open read,
  so a frame decided while one connection was open never names a later one, and it neither sends nor queues a frame whose count
  of closes has moved since it was decided, so a sender held up before `send_mu_` while the next connection opens sends nothing
  either, a request's frame or an unsubscribe (*D7*; the hooked harness, since no test can hold a thread there). What the count
  does not cover is a frame already queued: one decided while the connection was closed goes out at the next open, as before; a
  request's is skipped there if a close has settled it, and over `IxWsConnection`, which reports a close only for a connection
  that opened, no close comes between the queueing and that open. A transport of a caller's own must refuse a frame for a
  connection that is not its open one: the interface says so, and the README and `docs/agent-add-exchange.md` point at it.
- **Locks.** `IxWsConnection`'s `mu_` guards its slots, `open_` and `opened_`, and is held while ixwebsocket sends, stops or runs a
  callback never: `send` copies the `shared_ptr` and lets go first (`SendWhoseWriteFailsReturnsFalseAndClosesOnItsThread` holds it:
  a send that held it would wait for itself in the close callback that runs inside it), `disconnect()` stops with it released, and
  `on_open` and `on_close` release it before the callbacks and before they stop the previous `ix::WebSocket`. It is held across
  `ws->start()`, which starts the I/O thread and returns, and across `disableAutomaticReconnection()`, an atomic store. The client
  calls `send` under `send_mu_`, so the order is `send_mu_`, then `mu_`; the callbacks, which take the client's locks, run with
  `mu_` released, so nothing takes them the other way round. `disconnect_mu_` is taken by `disconnect()` alone, first, before
  `mu_`, and held while it joins the I/O threads; nothing that a callback may call takes it, so a callback never waits for it. A
  `disconnect()` from a callback, which was already forbidden (an I/O thread would join itself), would now also wait for a
  `disconnect()` that joins that callback's thread. The count of closes is an atomic, read and moved under locks the client
  already held there, so the client's locks nest as before.
- **Threads and lifetimes.** During a reconnect the closed connection's I/O thread and the next one's both live, until the next
  opens and joins the other. A callback of the closed connection that blocks (an `execute` with a long timeout, made from a push
  callback) holds up the next open until it returns, as with one `ix::WebSocket`, where it held up the reconnect itself. Every
  `ix::WebSocket` leaves its slot only to be stopped (by `on_open`, or by `disconnect()`), so a sender that holds the last
  reference after its send destroys one whose I/O thread has been joined: no thread joins itself, but in the case that the URL
  factory's warning describes, as before. A next connection that cannot be started (no thread to be had) is reported to the
  error callback instead of escaping into ixwebsocket's thread. Callbacks of two connections overlap only in one way: the next
  one's error callbacks, for attempts that fail before it opens, can run while the closed one's I/O thread still delivers frames
  that it had read; its open callback, and every later one, waits for that thread to end. A `connect()` while `disconnect()` runs
  does nothing, so no `ix::WebSocket` starts while one is being stopped, and one `disconnect()` runs at a time, so each is stopped
  once (the two-`disconnect()` harness).
- **Reconnection** is ixwebsocket's own, by construction: each `ix::WebSocket` runs its retry loop until it opens. What changes is
  that a closed connection's `ix::WebSocket` is not reused. A connection's `extra_headers` are set on each.
- **`is_connected()`** is `IxWsConnection`'s own flag: false from the start of the close callback, where ixwebsocket's state stayed
  OPEN until it returned. The client reads it only in `init()`.
- **ixwebsocket's behaviour is read in its source** (v12.1.0, file and line above) **and measured** with the scratch harness and the
  tests: `BytesLeftUnwrittenDoNotReachTheNextConnection` and `ConnectAfterDisconnectStartsAfresh` leave a real write unwritten, by a
  frame larger than the socket buffers, and `SendWhoseWriteFailsReturnsFalseAndClosesOnItsThread` makes one fail, by a reset that
  reaches the client while its I/O thread is held. The push scenario needs the end of the stream to arrive before the I/O thread
  polls, which no test can wait for without the clock; it stays in the scratch harness, with its 100 ms wait.
- **`SendWhoseWriteFailsReturnsFalseAndClosesOnItsThread` is bounded by counts, never by time.** When the server's reset reaches
  the client's socket is the kernel's affair, so the test's inner loop sends one frame after another until a send fails inside
  ixwebsocket on that reset, at most 1000 sends an attempt, and the outer loop makes a fresh attempt, at most 10, while none has.
  Nothing sleeps, reads the clock or waits for a condition with a deadline: the loop ends at the first failed send, and each turn
  is a send, which is the operation under test and which makes the kernel deal with the socket, not a check repeated while time
  passes. A count bound is the same on a fast machine and a loaded one (cycle counts as bounds instead of durations), where a
  wall-clock wait would be too short on the one and wasted on the other; the price is that a machine on which 1000 sends pass
  before a reset that has been sent arrives fails that attempt, and the test fails only if all ten do. Measured: 300 runs of the
  test's steps, every first attempt enough, by the 26th send at most.
- **`CoinbaseStreamClient`** names whichever connection is open as it sends (D4). A frame that it sends as a connection fails is
  lost: in the abnormal-close window, which is common, it passes `IxWsConnection`'s check, fails inside ixwebsocket and returns
  `false`, where at the base it went out first on the next connection. That connection's subscriptions end with it, and nothing
  makes Coinbase's subscriptions again (*Not here*); the client does not retry.
- **Recompilation.** `ws.hpp` is read by every venue's WebSocket code, and `ix_ws_connection.hpp` by the examples, the README
  snippets and `test_ix_ws_connection`, so each tree compiles most of its units again. A Linux build never runs alongside a Mac
  one.
- **GCC.** No GCC build yet; the Linux trees of Step 1 are the first. Nothing here is new to GCC 13 (`std::array`, `std::exchange`,
  `std::shared_ptr`), and the tests' sockets are POSIX, as `KeepAliveServer`'s are.
- **Test time.** `test_ix_ws_connection`'s twelve tests take about 1.1 s together in Debug, most of it the 300 ms that
  ixwebsocket waits for the close handshake of a connection that the server leaves unread; the suite still runs in under 10 s at
  `-j4`.
- **Plan ws-callback-destroyed-under-the-lock underneath.** The counts are from `ccedf4c` with its prototype, `2a032a6`, 802 in
  `debug-macos-arm64`; its tests pass with the change. Both touch `test_ws_client.cpp` and `test_coinbase_ws_client.cpp`: its tests
  sit inside them and mine at their ends, and the change re-signs its `UnsubscribeThatThrowsConnection`.
- **Comments** state what the code does; none cites #98 or this plan.
- **`CLAUDE.md`** changes in one place: the list of test helpers names `raw_ws_server.hpp`. It adds no rule.
- **This plan names no plan path that does not exist,** because `test_plan_docs` reads every file for one.
- **Another session's files** may be in the checkout: each commit is by path, after reading the diff of each file.

## Not here

- A report to machinezone/IXWebSocket of `_txbuf`, which outlives a connection and is written first on the next: a third-party
  repository; yours to decide.
- The issue of D6.
- `CoinbaseStreamClient`'s subscriptions, which the venue ends with each connection while their handles stay active and nothing
  makes them again.
- #83 (a second answer to one `req_id`) and #95 (plan ws-callback-destroyed-under-the-lock), milestone 7's other open issues;
  #97, which is in no milestone.

## Outcome

**Step 0** (`387efa3`). The plan is committed and pushed, with plan ws-callback-destroyed-under-the-lock, whose Outcome records
the suite run before the push (790 of 790) and [#106](https://github.com/tomlin256/cryptocogs/issues/106), found then. #98 has a
comment with this plan's path, why the window is common on an abnormal close and needs no stall (the measured table), the
change, what was measured with it, the issue of D6 and the release. The issue of D6 is
[#105](https://github.com/tomlin256/cryptocogs/issues/105) (`bug`, `transport`; milestone 7), read back with `gh issue view`.
Each text was audited before it was posted.

**Step 1** (`54a7e65`). Before the change the five checkpoint trees had 802, 922, 802, 805 and 804 tests, in the order of the
table below (plan ws-callback-destroyed-under-the-lock's twelve among them). The prototype, `5cf086e`, was cherry-picked onto
`main` unchanged: the staged diff had the prototype's patch id, and after the commit `git diff 5cf086e` of its seventeen files
showed nothing. Each tree was then built and its whole suite run:

| Tree | Units compiled | Warnings | Suite |
|---|---|---|---|
| `debug-macos-arm64` (Apple clang 21) | 36 | 0 | 817/817 |
| `bench-macos-arm64`, with the clang-tidy gate | 40 | 0 | 937/937 |
| `release-linux-arm64` (GCC 13.3) | 36 | 0 | 817/817 |
| `asan-linux-arm64` | 36 | 0 | 820/820 |
| `tsan-linux-arm64` | 36 | 0 | 819/819 |

Each suite has its count from before plus the fifteen. `bench-macos-arm64` ran its 937 in one `ctest` call at `-j8`, the gate's
120 among them, and the gate reports nothing. The Linux trees were built at `-j4` after the Mac ones and never alongside them,
and the sanitizer trees ran with CI's options and reported nothing.

How the prototype was made: an agent built it in a worktree of its own, on plan ws-callback-destroyed-under-the-lock's
prototype, and a reviewer that wrote neither reviewed it; the lead checked each finding against the code and ixwebsocket's
source. The review found that a sender held up before `send_mu_` while the next connection opened could put a settled
request's frame on that connection, that a `connect()` during `disconnect()` could make two threads join one, that two tests
were missing, a claim about Coinbase that did not hold, and comment nits. A re-check of the fixes found that the first, a
lookup of the request under `send_mu_`, left an unsubscribe held there to go out on the next connection and cost about 9.5 ns
where a count of closes costs less than 1 (*D7*), and that two `disconnect()`s at once could stop one `ix::WebSocket` twice
(`disconnect_mu_`). All were corrected before Step 0.

**Step 2.** This record; `debug-macos-arm64`'s suite ran before the push, 817 of 817. #98 was closed by hand after its closing
comment, which says what changed, what a caller sees, the answers to D2 to D5 and D7, the release and the issue of D6. Not in
the plan's list: the status line of plan common-ws-request-the-connection-fails, which said that #95 and #98 are open, now says
that they are closed.

Left for later: the CI runs on `54a7e65`, which were queued when this was written, and the nightly sanitizers run, the first
build of these tests with GCC 15 under ThreadSanitizer.

**Step 3: release v5.0.0** (`b0f425e`). Rob asked for the release on 2026-12-03, after Step 2, so D1 went to its alternative.

*Before the release.* The nightly `sanitizers.yml` run on `48b0ac4`, which this plan and the three before it left for later,
failed in its tsan job (47024899588): GCC 15.2 did not build `test_ws_client`, reporting `-Wmaybe-uninitialized`, a false
positive, on the destructor of the `TickerSubscribeRequest` that `WsErrorIsolation.ThrowingPushCallbackIsContained` copied into
`subscribe_async`. The last green nightly was on `74af164`. GCC 15.2 on arm64, in a throwaway `ubuntu:26.04`, reported the same
at `48b0ac4`, in that unit alone. `c9da019` turns into moves all six places where the file copied a named `TickerSubscribeRequest`
into `subscribe_async`, and the comment there and `docs/dev-recipes.md` say so; no library code changes. Its checkpoint:
`debug-macos-arm64` 817 of 817, and the GCC 15.2 tsan tree built with no warning. On `c9da019`, `CMake on a single platform` and
`clang-tidy` are green, and so are both jobs of `sanitizers.yml`, dispatched on it (47069909800).

*Before the notes.*
- `git log v4.0.0..v5.0.0`: 38 commits. The release carries nine plans:
  [install-prefix-cryptocogs-only](install-prefix-cryptocogs-only.md) (#21),
  [tomlplusplus-install-switch](tomlplusplus-install-switch.md) (#89),
  [common-rest-no-request-templates](common-rest-no-request-templates.md) (#76),
  [common-ws-request-that-throws](common-ws-request-that-throws.md) (#85),
  [common-ws-request-that-times-out](common-ws-request-that-times-out.md) (#93),
  [common-ws-request-the-connection-fails](common-ws-request-the-connection-fails.md) (#92, #94),
  [coinbase-subscribe-that-throws](coinbase-subscribe-that-throws.md) (#91),
  [ws-callback-destroyed-under-the-lock](ws-callback-destroyed-under-the-lock.md) (#95, #96) and this one (#98). Each of those
  issues was read with `gh issue view` and is closed.
- `git diff v4.0.0 -- include` changes seven files. Public: `IWsConnection::send` and `connection()`, the same two in
  `IxWsConnection` and `HeartbeatResponder`, `IxWsConnection`'s copy and move operations, now declared deleted, and the removal of
  `TypedPublicRequest` and `TypedPrivateRequest` from `common/rest.hpp`. The other changed signatures are private.
- The layout: a program printed `sizeof` and `alignof` of 11 types of the changed headers at `v4.0.0` (`git archive` into a
  scratch directory) and at `48b0ac4`, whose `include/` is the release's, with Apple clang 21 (libc++, arm64).
  `ExchangeWsClient` goes from 392 to 472 bytes and `IxWsConnection` from 1664 to 376; the other nine keep their sizes, and all
  are aligned to 8 in both.

*The gate.* On `b0f425e`, before it was pushed, with no compiler warning:
- the Mac (Apple clang 21, LLVM 23's clang-tidy): `build/bench-macos-arm64` (Debug, the gate and the benchmarks) 937 of 937, the
  120 `clang_tidy_` tests among them; `debug-macos-arm64` and `release-macos-arm64` 817 of 817 each;
- `ubuntu-dev` (GCC 13.3, clang-tidy 23.1.6): `bench-linux-arm64` (Debug, the gate and the benchmarks) 937 of 937; `release-`,
  `asan-` and `tsan-linux-arm64` 817, 820 and 819, with CI's sanitizer options;
- GCC 15.2 (a throwaway `ubuntu:26.04`, CMake 4.2.3, `git archive` of `b0f425e`, the dependencies of `debug-linux-arm64`):
  `release-`, `asan-` and `tsan-linux-arm64` and a Debug tree with the benchmarks built in full, 155, 157, 156 and 182 objects;
  the release and asan trees pass 817 and 820.

*The release.*
- `b0f425e` `chore: bump version to 5.0.0`: the `project(...)` line; the README's `GIT_TAG`, its `find_package(cryptocogs 5)`
  lines, the `SameMajorVersion` sentence and a sentence on moving from 4.x; the sentence of `CLAUDE.md`.
- The annotated tag `v5.0.0` on `b0f425e`, its message starting `v5.0.0 - WebSocket: a frame goes out only on its own
  connection, and IWsConnection numbers its connections`; `gh api` shows the tag object pointing at the bump.
- The [GitHub Release](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.0), marked Latest, not a draft: the breaking
  changes, the layout, what is fixed and changed, the cost, what is still open and the gate. Its notes read back equal to the
  text sent. The tag's text and the notes passed `check_public_leaks.py --tree` (exit 0) before they were pushed and posted.
- `test_package_version` passes at 5.0.0, in each ctest above.
- CI on `b0f425e`: `CMake on a single platform` (47072504425) and `clang-tidy` (47072504416) green. This record was pushed
  after both had finished.

*Left for later:* the `asan-` and `tsan-macos-arm64` full suites on `b0f425e`, and a sanitizers run on it: the dispatched run
above was on `c9da019`, from which the bump differs in the version, `README.md` and `CLAUDE.md` alone.
