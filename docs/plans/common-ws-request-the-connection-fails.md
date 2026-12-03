# A WebSocket request that the connection fails is settled, and its frame is sent at most once

**Status:** Approved as written (2026-12-02), so D1 to D6 stand at their defaults. **Done (2026-12-02).** #94 and #92 are
closed. Of the issues the work opened, #95 (plan ws-callback-destroyed-under-the-lock) and #98 (plan
common-ws-frame-on-the-next-connection) are closed, and #97 is open. Released in
[v5.0.0](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.0) (2026-12-03).

Closes [#94](https://github.com/tomlin256/cryptocogs/issues/94) and [#92](https://github.com/tomlin256/cryptocogs/issues/92).

**Milestone:** Common WS client: every answer delivered, nothing left behind (the milestone of both).

## Problem

Two ways in which the connection under `ExchangeWsClient` (`src/exchange/common/ws_client.cpp`) fails a request without the
client saying so, and a lock that a fix of the first must not take.

**#94: a request in flight when the connection closes.** The client keeps each request's handler in `pending_` until an answer
with its id takes it. Nothing answers a request over a connection that has closed, and the close callback that `init()` sets
clears `connected_` and calls the disconnect callback, but leaves `pending_` as it is. A caller of `execute_async` or
`subscribe_async` that does not time its own wait waits for ever, and the entry, with what a subscribe's callback captured, stays
until the client is destroyed; `execute` and `subscribe` wait out their whole timeout.

**#92: a send that throws while the backlog is flushed.** A request made while the connection is closed is queued, and
`on_open_handler` sends the queue when the connection opens, clearing it after the last frame. When a send throws, the exception
leaves the open callback with the queue whole, the frames already sent included, and `connected_` set. The next open sends the
whole queue again, so each frame that went out before the throw goes out twice: a new order may be placed twice. Until that open,
a new request is sent at once, ahead of the queued frames that were never sent. `IxWsConnection::send` throws nothing of its own
(`ix::WebSocket::send` reports a failure in the value it returns), so this needs a caller's own `IWsConnection`.

**The close callback runs under the transport's lock.** ixwebsocket runs the close callback while it holds its
`_setReadyStateMutex`, and stores `CLOSED` only after the callback returns, so meanwhile `isConnected()` is still true
(`WebSocketTransport::setReadyState`, v12.1.0). It runs it on its I/O thread when the peer goes, and on the sending thread,
inside `send`, when a write to the socket fails (`sendOnSocket` calls `setReadyState(CLOSED)`). `ExchangeWsClient` holds
`queue_mu_` while it sends. So when the peer goes while a thread sends, that thread's write fails and it waits for
`_setReadyStateMutex` holding `queue_mu_`, while the I/O thread runs the close callback holding `_setReadyStateMutex`; anything
the close callback runs that takes `queue_mu_` deadlocks. Today that is a disconnect callback that makes a request of the
client (the same happens inside a send, on one thread). A fix of #94 that releases callbacks in the close adds the destructor
of what a settled subscribe's callback captured, which may make a request too.

Measured at `74af164` with the tests below (Apple clang 21, arm64), then with the change:

| Call | At `74af164` | With the change |
|---|---|---|
| `execute_async`, then a close | the future never becomes ready; after a reopen, the answer to its id still runs the handler | ready: `ok=false`, `"connection closed"`; the answer reaches nothing |
| `subscribe_async`, then a close | never ready; the callback's capture alive | ready: `"connection closed"` and an inactive handle; the capture released |
| `execute(req, 1 h)` or `subscribe(req, cb, 1 h)`, closed from another thread | waits out the hour (killed by `timeout 10`) | returns `"connection closed"` at once |
| `execute_async` before any open, a close, then an open | never ready; the open sends the frame | `"connection closed"`; the open sends nothing |
| `execute(req, 0 ms)` before any open ("request timed out"), then an open | the open sends the frame of the request given up | the open sends nothing |
| three requests queued, the second send throws | the open callback throws `write refused`; one frame sent, three left queued, `connected_` set; a request made then goes out ahead of the second and third | the open throws nothing; the first and third are sent, once each, in order; the second is `ok=false`, `"send failed: write refused"`; the error handler is told once |
| a disconnect callback that makes a request, when the close is reported inside a send, or while another thread's send waits for the transport's lock | deadlock | the request is queued, and sent at the next open |

## The change

In `common/` only: `ws.hpp` (a comment), `ws_client.hpp`, `ws_client.inl` and `src/exchange/common/ws_client.cpp`. No adapter
changes and no public declaration changes; the private members change (*D1*).

**A request can fail without an answer.** `pending_` maps each key to a private `PendingRequest`, where it held the answer
handler alone:

```cpp
    struct PendingRequest {
        std::function<void(const json&)>         answer;  // runs with the answer to the request
        std::function<void(std::string)>         fail;    // runs with the error when no answer will come
        std::shared_ptr<std::condition_variable> wake;    // execute and subscribe wait on it; null otherwise
    };
    using PendingMap = std::map<std::string, PendingRequest>;
```

`send_request` and `send_subscribe` (`ws_client.inl`) make the fail handler beside the answer handler: it sets the promise to
`ok=false` with the error, and for a subscribe with an inactive `SubscriptionHandle`. `register_and_send` takes the whole
`PendingRequest`, and no longer wraps the answer handler to notify `wake`: whoever takes a request out of `pending_` notifies it
and then runs `answer` (`on_raw_message`) or `fail` (the new `fail_request`), after `pending_mu_`. A throw from a fail handler is
contained and reported to `on_connection_error`, since it runs in the transport's open and close callbacks. One request is taken
out with `std::map::extract`, and the close swaps the whole map out; either way the requests are destroyed after the lock.

**No lock is held across a send that a request needs.** A new `send_mu_` is held for every `conn_->send`; `queue_mu_` guards
`send_queue_` and the decision to queue, and is never held while a frame is sent. Where locks nest the order is `send_mu_`,
`queue_mu_`, `pending_mu_`. `enqueue_or_send(frame, key)`:

```cpp
    // A closed connection queues the frame under queue_mu_ alone, so that a request made from the close callback never
    // waits for a send: the transport may run that callback inside a send, or while a send waits for a lock that the
    // transport holds around it.
    if (!connected_.load()) {
        const std::lock_guard<std::mutex> lk(queue_mu_);
        if (!connected_.load()) {
            queue();
            return;
        }
    }
    // Otherwise the decision and the send are one hold of send_mu_. After init(), only the flush sets connected_, under
    // send_mu_ (the close only clears it), so no open comes between them, and a false read here stays false while
    // send_mu_ is held. A close may come between them: the frame then goes to the closed connection, and that close has
    // settled its request, which was registered before connected_ was read.
    const std::lock_guard<std::mutex> lk(send_mu_);
    if (!connected_.load()) {
        const std::lock_guard<std::mutex> q(queue_mu_);
        queue();
        return;
    }
    conn_->send(frame);
```

`queue()` appends the frame with its request's key in `pending_` (an unsubscribe frame from `cancel_subscription` has none),
copied only when the frame is queued. The key is what lets the flush drop a frame whose request no longer waits (c).

**(a) The close settles every request still waiting.** The close callback becomes `on_close_handler`:

```cpp
void ExchangeWsClient::on_close_handler(std::string reason) {
    connected_.store(false);
    PendingMap settled;
    {
        const std::lock_guard<std::mutex> lk(pending_mu_);
        settled.swap(pending_);
    }
    for (const auto& entry : settled)
        fail_request(entry.second, "connection closed");
    settled.clear();
    if (disconnect_cb_) disconnect_cb_(std::move(reason));
}
```

`connected_` is cleared first, so that a request made from here on, by a released callback's destructor or by the disconnect
callback, is queued under `queue_mu_` alone and never waits for `send_mu_`, which the thread inside the transport's send holds.
The close takes `pending_mu_` alone. The requests are destroyed before the disconnect callback runs, which therefore finds every
request settled; a request it makes is queued for the next open, not settled by this close. A request whose frame is still
queued is settled too, and (c) keeps its frame from going out (*D3*).

**(b) A flush that cannot send a frame settles that frame's request and goes on; (c) it sends no frame whose request no longer
waits.** `on_open_handler`:

1. takes `send_mu_` first, and holds it until the backlog has been sent, so that a request that sees `connected_` set waits and
   sends after the backlog;
2. under `queue_mu_`, sets `connected_` and swaps the whole backlog off the queue, so that no frame can be sent twice; a frame
   queued from then on (by a request made from a close that the transport runs inside one of these sends) waits for the next
   open;
3. drops a frame whose request is no longer in `pending_`: a close has settled it, or `execute` / `subscribe` gave it up when
   their wait timed out;
4. sends each other frame; when a send throws, it has sent nothing (`IWsConnection::send`), so the flush takes that frame's
   request out of `pending_` at once (a later close cannot settle it too) and goes on with the next frame;
5. once `send_mu_` is released, settles each such request with `"send failed: "` and the exception's text
   (`"send failed: non-std::exception thrown by IWsConnection::send"` for one that is not a `std::exception`), and tells the error
   handler's `on_connection_error` the same; an unsubscribe frame's failure is only told.

Nothing a send throws leaves the open callback, which runs on the transport's thread as `on_raw_message` does (*D2*).

**What a caller is told.** The comment above `execute_async` (`ws_client.hpp`) gains:

```cpp
    // When the connection closes before the answer arrives, the request is
    // settled at once with ok=false and "connection closed", and an answer that
    // arrives later reaches no handler. The venue may still act on a request
    // whose frame had been sent, or was being sent: a transport that opens a new
    // connection of its own accord before that frame goes out sends it there,
    // where its answer reaches no handler. A request made while the connection is
    // closed is queued, and its frame is sent when the connection opens, unless
    // the request has been settled or given up by then. When that send throws,
    // the venue never received the frame: the request is settled with ok=false
    // and "send failed: " followed by the exception's text, the error handler's
    // on_connection_error is told the same, and the frames queued after it are
    // still sent.
```

The one above `subscribe_async` says the same of a subscribe, with an inactive handle and its callback released with what it
captured, and that after a close the venue may still have made a subscription whose frame had been sent, which ends with that
connection. Both say that a frame that was being sent when the connection closed may go out on a new connection that the
transport opens of its own accord (*D5*). `set_on_disconnect` says that the callback runs after every waiting request has been
settled, in the transport's close callback, which may run inside a send of the client; that a request it makes with
`execute_async` or `subscribe_async`, and a `cancel()`, are queued for the next open; and that an `execute` or a `subscribe` made
there waits out its timeout, holding the transport's thread, since the connection cannot open again before the callback returns
(the same holds for the destructor of what a released callback captured).
`IWsConnection::send` (`ws.hpp`) adds that the client settles with "send failed" a request whose queued frame's send threw, and
that a transport may run the close callback inside `send`, or on its own thread while a send waits for a lock that the transport
holds around that callback, as ixwebsocket does: while it sends, the client holds no lock that its close callback, or a request
made from it, needs. Each new private declaration says what it does.

**What a caller sees.** A request answered over an open connection is unchanged. One whose connection closes first gets
`"connection closed"` at once, where it got nothing (`execute_async`, `subscribe_async`) or `"request timed out"` /
`"subscribe timed out"` at the end of the timeout. A request made while the connection is closed is sent when it opens, as
before, unless the transport reports a close first (ixwebsocket reports a close only after an open: a failed connect is an
`Error`) or `execute` / `subscribe` gave it up, and then it is never sent. A queued frame whose send throws fails its own request
and no other. A disconnect callback, or a released callback's destructor, may make requests of the client.

**What it costs.** A scratch harness, Release `-O2`, Apple clang 21, arm64, linking `ws_client.cpp` and `ws.cpp` of `74af164` or
of the change; each figure the median of seven repetitions of 200 000 calls on a fresh client, two sets of three runs, the
binaries run in turn:

| Path | At `74af164` | With the change | Allocations a call |
|---|---|---|---|
| `execute_async`, its answer and `get()` | 524–535 ns | 531–541 ns | 21, then 21 |
| the same, with one thread blocked in `execute` | 540–561 ns | 546–556 ns | 21, then 21 |
| `execute` answered inside the send | 938–972 ns | 938–964 ns | 41, then 40 |

About 5 to 15 ns on the asynchronous path, within one binary's spread between runs (about ±20 ns). A direct send takes
`send_mu_` where it took `queue_mu_`; reading `connected_` under `queue_mu_` as well, as a first version of the design did, costs
3.7–3.8 ns more, measured apart, and buys nothing (only the flush sets `connected_`, under `send_mu_`). `execute` makes one
allocation fewer: the wrapper that notified `wake` held a `shared_ptr` and a `std::function`, too large for the 24-byte buffer of
libc++'s `std::function`, and it is gone. The fail handler holds one `shared_ptr` (16 bytes) and fits; `PendingRequest` lives in
the map node that held the handler; a queued key is a short decimal.

## Tests

Seventeen, in `tests/unit/test_ws_client.cpp`, after `RequestThatTimesOut`, whose probe types and helpers they use
(`ProbeRequest`, `ProbeSubscribe`, `probe_identifier`, `answer_to`, `probe_push`, `probe_answers()`, `RecordingErrorHandler`,
`LargeCallback`, `RequestOnDestruction`). Four helpers join the file's anonymous namespace:

- `CloseInSendConnection`: records the frame of its send number *n*, then reports a close inside that send, as ixwebsocket does
  when its write fails;
- `LockInSendConnection`: records each frame, then takes a transport lock that the test can hold while it reports a close, as
  ixwebsocket holds `_setReadyStateMutex` around its close callback while a failing send waits for it;
- `NthSendThrowsConnection`: its send number *n* throws `write refused`, having sent nothing;
- `id_of(frame)`.

No test sleeps or polls: a second thread waits on `wait_for_sent`, and a timeout of an hour shows that a wait was ended by
something else.

| Test | Holds | At `74af164` |
|---|---|---|
| `RequestWhoseConnectionCloses.ExecuteAsyncIsSettled` | a close makes `execute_async`'s future ready with `"connection closed"`; a reopen sends nothing again, and the answer reaches no handler | fails: not ready |
| `.SubscribeAsyncIsSettled` | the same for `subscribe_async`: an inactive handle, the capture released; a later acknowledgement and push reach nothing | fails: not ready |
| `.CloseEndsTheWaitOfExecute` | `execute(req, 1 h)` returns `"connection closed"` as soon as a second thread closes the connection | hangs |
| `.CloseEndsTheWaitOfSubscribe` | the same for `subscribe(req, cb, 1 h)`, with an inactive handle | hangs |
| `.ReleasedCallbackMayUseTheClient` | the `LargeCallback` of a subscribe that a close settles is released after the client's locks: its destructor's request is queued, and sent at the next open | fails: not ready |
| `.DisconnectCallbackRunsAfterTheSettling` | the disconnect callback finds the future ready, and a request it makes is queued, not settled, and sent at the next open | fails |
| `.QueuedRequestIsSettledAndNeverSent` | a request queued before any open, then a close: `"connection closed"`, and the next open sends nothing | fails: not ready |
| `.CloseInsideTheSendSettlesItsRequest` | a close reported inside the request's own send settles it; nothing deadlocks | fails: not ready |
| `.CallbackReleasedInsideARequestsSendMayUseTheClient` | a close reported inside a request's send also settles a waiting subscribe, whose `LargeCallback` is released there: its destructor's request is queued without waiting for that send, and sent at the next open | fails: not ready |
| `.CallbackReleasedInsideTheFlushMayUseTheClient` | the same, with the close inside a send of the flush | fails: not ready |
| `.CallbackReleasedWhileAnotherThreadSendsMayUseTheClient` | on `LockInSendConnection`: a second thread's send waits for the transport lock, under which the test reports the close; the settled subscribe's `LargeCallback` makes its request, which is queued; nothing deadlocks; the second thread's request is `"connection closed"` | fails: not ready |
| `.DisconnectCallbackMayRequestWhileAnotherThreadSends` | the same, with a disconnect callback that makes a request | hangs |
| `.DisconnectCallbackMayRequestInsideASend` | on `CloseInSendConnection`, a disconnect callback that makes a request: it is queued, and sent at the next open | hangs |
| `FlushOfTheQueue.GivenUpRequestIsNotSent` | `execute(req, 0 ms)` before the open: the open sends nothing | fails: the frame is sent |
| `.SendThatThrowsFailsOnlyItsRequest` | #92's case: the open throws nothing; frames 1 and 3 are sent once each, in order; request 2 is `"send failed: write refused"`; the error handler is told once; another open while 1 and 3 wait sends nothing; 1 and 3 are answered as usual | fails: the open throws |
| `.NewRequestIsSentAfterTheBacklog` | after that flush, a new request is sent at once, after frame 3 | fails: it goes out ahead of frame 3 |
| `.UnsubscribeThatThrowsIsReported` | an unsubscribe queued while closed, whose send throws in the flush, is told to the error handler, and the frame after it is sent | fails: the open throws |

Prototyped on a worktree made from `74af164`: against the code there thirteen fail and four never finish, and the file's 55
tests pass; with the change all 72 pass. A `debug-macos-arm64` tree passes 776 of 776 (759 before) with no warning, and with the
clang-tidy gate 889, the gate's 113 among them, with no finding. Kraken-only trees under ThreadSanitizer and under
AddressSanitizer and UBSan (with `max_free_fill_size=4096:free_fill_byte=221`) pass the file, and the 22 tests of
`RequestWhoseConnectionCloses`, `FlushOfTheQueue` and `RequestThatTimesOut` repeated 200 and 50 times, with no report.

A first prototype (see *D4*) passed fourteen of these tests and deadlocked in the three that a review added:
`CallbackReleasedWhileAnotherThreadSendsMayUseTheClient`, `DisconnectCallbackMayRequestWhileAnotherThreadSends` and
`DisconnectCallbackMayRequestInsideASend`.

An eighteenth test, a send that throws something that is not a `std::exception`, ran on the scratch copy only: it fails at
`74af164`, passes with the change and is red under the mutants of the flush below that redden `SendThatThrowsFailsOnlyItsRequest`
(but the one that never takes frames off the queue). `throw 7` is `bugprone-std-exception-baseclass`, and a `NOLINT` needs your
OK; the client's other `catch (...)` branches have no test for the same reason.

Mutants, on a scratch copy (a Ninja, Debug, Kraken-only tree), each test of the file run alone under `timeout 10`; each mutant
compiled five objects with no warning:

| Mutant | Red |
|---|---|
| none (the control, before and after) | none |
| the close does not settle the requests | eleven of `RequestWhoseConnectionCloses`; the two `CloseEndsTheWaitOf…` hang |
| the close settles without notifying `wake` | `CloseEndsTheWaitOfExecute`, `CloseEndsTheWaitOfSubscribe` (124) |
| the close destroys the requests while it holds `pending_mu_` | `ReleasedCallbackMayUseTheClient` and the three `CallbackReleased…` (124) |
| the close takes `send_mu_` | `CloseInsideTheSendSettlesItsRequest`, the three `CallbackReleased…`, the two `DisconnectCallbackMayRequest…` (124) |
| the close clears `connected_` after it destroys the requests | `ReleasedCallbackMayUseTheClient` (the destructor's request is sent, not queued); the three `CallbackReleased…` (124) |
| the close clears `connected_` after the disconnect callback | the same, and the two `DisconnectCallbackMayRequest…` (124) |
| the disconnect callback runs before the settling | `DisconnectCallbackRunsAfterTheSettling` and the two `DisconnectCallbackMayRequest…` |
| a request sends under `queue_mu_`, as at `74af164` | `CallbackReleasedInsideARequestsSendMayUseTheClient`, `CallbackReleasedWhileAnotherThreadSendsMayUseTheClient`, the two `DisconnectCallbackMayRequest…` (124) |
| a request takes `send_mu_` first, even when `connected_` reads false | the two `CallbackReleasedInside…`, `CallbackReleasedWhileAnotherThreadSendsMayUseTheClient`, the two `DisconnectCallbackMayRequest…` (124) |
| the flush sends a frame whose request is gone | `QueuedRequestIsSettledAndNeverSent`, `GivenUpRequestIsNotSent` |
| the flush stops at a send that throws and queues the rest again | `SendThatThrowsFailsOnlyItsRequest`, `NewRequestIsSentAfterTheBacklog`, `UnsubscribeThatThrowsIsReported` |
| the flush never takes the frames off the queue | `SendThatThrowsFailsOnlyItsRequest` |
| the flush sends from the queue in place and clears it at the end | `CallbackReleasedInsideTheFlushMayUseTheClient` (the clear drops the frame that the destructor queued) |
| the throw leaves the open callback | `SendThatThrowsFailsOnlyItsRequest`, `NewRequestIsSentAfterTheBacklog`, `UnsubscribeThatThrowsIsReported` |
| `connected_` is left unset after a send threw | `NewRequestIsSentAfterTheBacklog` |
| the request of a frame that threw is not settled | `SendThatThrowsFailsOnlyItsRequest` |
| the flush leaves that request in `pending_` | `SendThatThrowsFailsOnlyItsRequest` |
| the error handler is not told | `SendThatThrowsFailsOnlyItsRequest`, `UnsubscribeThatThrowsIsReported` |
| an answer does not notify `wake` | `RequestThatTimesOut.AnswerEndsTheWait` (124) |
| `execute` registers its request without `wake` | `AnswerEndsTheWait`, `CloseEndsTheWaitOfExecute` (124) |
| `subscribe` registers its request without `wake` | `AnswerEndsTheWait`, `CloseEndsTheWaitOfSubscribe` (124) |
| the close takes `queue_mu_` | none |
| the flush sets `connected_` before it takes `send_mu_` | none |

Why two rows are red on nothing:
- *The close takes `queue_mu_`:* no thread holds `queue_mu_` while it sends, so the close can take it without waiting on a send.
  It is not wrong, only needless; the design keeps the close to `pending_mu_`.
- *The flush sets `connected_` before it takes `send_mu_`:* a request that reads `connected_` set between the store and the
  flush's `send_mu_` could then send ahead of the backlog. No test can stop a thread there without a hook in the client. A
  scratch-only test with two 100 ms sleeps passed five of five runs with the change and failed five of five with the mutant (the
  request waited for `send_mu_` instead of queuing at once); it is not committed, since a test sleeps on nothing here. The code's
  shape, and the comment on `send_mu_`, hold it.

The waits. The mutants that drop a notify are red only when the close or the answer comes after `execute` has started to wait. It
did in every run (20 of 20 for each), but nothing makes it: the test would pass, not hang, if the second thread were faster.
`AnswerEndsTheWait` has the same property.

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. The release.** No public declaration changes. Private ones do: `pending_` maps to `PendingRequest`, `send_queue_` holds
  `QueuedFrame`, `send_mu_` is added, and `register_and_send` and `enqueue_or_send` take other parameters. A new member changes
  `ExchangeWsClient`'s layout, and the class's templates call `register_and_send`, so a caller must compile against the new
  headers. `main` already carries plan common-rest-no-request-templates's break under version 4.0.0, so the next release from it
  is v5.0.0 whatever it carries. *Default:* no release in this plan; the fix ships in that v5.0.0. *Alternative:* v5.0.0 as the
  last step of this plan, by `docs/dev-recipes.md` "Releasing".
- **D2. A queued frame whose send throws.** #92 suggests keeping the frame that threw at the head of the queue for the next open.
  A frame the transport always refuses would then block every frame behind it, at every open; and since the connection is open,
  no open comes, so with `connected_` unset every later request would wait too. *Default:* that frame's request is settled with
  `"send failed: …"`, the error handler is told, and the flush goes on with the next frame, as a send that throws when a request
  is made fails that request alone. *Alternatives:* the frame stays queued for the next open (#92's suggestion); or its request is
  settled and the flush stops there, the rest kept for the next open with `connected_` unset, so that one refused frame stalls the
  others until a reconnect.
- **D3. A request whose frame is still queued when the connection closes.** *Default:* it is settled with `"connection closed"`
  like every other, and (c) keeps its frame from ever being sent. With ixwebsocket the queue is empty at every close (it reports a
  close only after an open, whose flush sends the queue), so this reaches a request made in the instant of the close, and a
  transport that reports a close without an open. *Alternative:* keep it for the next open. The close would have to know which
  requests are queued: each request would record, under `pending_mu_`, whether its frame is queued, set when the frame is queued
  and cleared by the flush, which nests `pending_mu_` under `queue_mu_` for every request made while the connection is closed; and
  the close cannot read the queue itself without taking `queue_mu_` in the transport's close callback.
- **D4. No lock held across a send that a request needs.** The first prototype kept `queue_mu_` across the send and, when the
  close ran inside the client's own send, handed what it settled to the sender to destroy after the lock (a thread-id marker and a
  second map). A review showed that this misses the close that ixwebsocket runs on its I/O thread under `_setReadyStateMutex`
  while another thread's failing send waits for that lock, holding `queue_mu_`: the three tests of that case deadlock under it. It
  also left the disconnect callback's deadlock, which is older than this plan. *Default:* `send_mu_` as in *The change*: no
  marker, about 5 to 15 ns a request, and the three tests; it closes the disconnect callback's deadlock too. *Alternative:* the
  close destroys nothing and runs no callback that may use the client, and the comments above `subscribe_async` and
  `set_on_disconnect` say that what they run must not call the client; the disconnect callback's deadlock then stays, with an
  issue.
- **D5. A frame that is being sent when the connection closes.** ixwebsocket reconnects of its own accord, its first retry
  without a wait, and marks the new connection open before it runs the open callback, whose flush then waits for `send_mu_`. A
  request that has decided to send, under `send_mu_`, but whose frame has not yet reached ixwebsocket's `sendMessage` when the
  close comes, is settled with `"connection closed"` by that close; if its thread is held up for as long as the reconnect
  takes, the frame then goes out on the new connection, ahead of the flush, where the venue may act on it or make the
  subscription, and its answer reaches no handler. An independent review showed it with a model transport that follows
  ixwebsocket's order; the thread must stall through a TCP, TLS and WebSocket handshake between two adjacent statements. At
  `74af164` the same interleaving was answered as usual, since the close settled nothing. The client cannot tell which
  connection the transport used: `IWsConnection` says nothing of it, and every design that closes this needs a transport that
  does. *Default:* the comments above `execute_async` and `subscribe_async` say it (`"connection closed"` already says that the
  venue may have acted), and Step 0 opens an issue (D6's third). *Alternative:* add to `IWsConnection` what the client needs
  (a count of the connections it has opened, say, or a send that refuses a frame meant for an earlier one), a public interface
  that every transport must then implement, in this plan.
- **D6. Three issues found while prototyping and reviewing.** *Default:* Step 0 opens all three, labels below. *Alternative:* any
  subset, or none.
  1. *Common WS client: cancelling a subscription destroys its callback while the client holds its lock.* Labels `bug`,
     `common`; milestone 7. `cancel_subscription` erases the subscription's callback from `subscriptions_` under `subs_mu_`. When
     that callback holds the last reference to an object whose destructor cancels another subscription of the client, the second
     cancel takes `subs_mu_` again and the thread deadlocks. Measured at `74af164` with a scratch harness: `cancel()` never
     returns (killed by `timeout 10`). The same defect in `CoinbaseStreamClient` is
     [#96](https://github.com/tomlin256/cryptocogs/issues/96), an issue of plan coinbase-subscribe-that-throws. It is
     [#95](https://github.com/tomlin256/cryptocogs/issues/95).
  2. *Common WS client: each push runs a fresh copy of the subscription's callback.* Labels `bug`, `common`; no milestone (none
     of the milestones is about dispatch). `on_raw_message` copies the callback out of `subscriptions_` for every push and calls
     the copy, so state that the callback keeps does not persist, and each push copies what it captured (an allocation, since the
     wrapper around the caller's callback does not fit `std::function`'s buffer). Measured at `74af164` with a scratch harness: a
     `mutable` counter in a subscription's callback reads 1 on each of three pushes. Plan coinbase-subscribe-that-throws makes
     Coinbase's callback one object whose state persists, so the two clients would differ until this is fixed. It is
     [#97](https://github.com/tomlin256/cryptocogs/issues/97).
  3. *Common WS client: a frame that is being sent when the connection closes can go out on the transport's next connection,
     after its request was settled.* Labels `bug`, `common`; milestone 7. What D5 describes, and its alternative as the fix:
     `IWsConnection` tells the client which connection a send went to, or refuses a frame meant for an earlier one. Shown by the
     review's model transport; the plan's change makes the request's outcome `"connection closed"`, where at `74af164` the request
     was answered on the new connection. It is [#98](https://github.com/tomlin256/cryptocogs/issues/98).

## Steps

### Step 0: the plan and the issues

1. Commit this plan as approved, with the status line saying so. A push that changes only `docs/**` starts no CI run, so run
   `ctest --preset debug-macos-arm64` first.
2. Comment on #94 and #92 with this plan's path.
3. Open the issues of D6, and link them from D6.
4. Each text is audited (`check_public_leaks.py --tree`) before it is posted.

**Done when:** `test_plan_docs` passes, the commit is pushed, #94 and #92 link the plan, and each issue of D6 exists with its
labels and milestone (read back with `gh issue view`) and is linked from here.

### Step 1: the tests, then the change

The prototype is one commit on a worktree branch made from `74af164`, whose diff touches only the five files above.

1. Before the change, read each checkpoint tree's number of tests with `ctest -N`.
2. Cherry-pick the prototype onto `main`, and read its diff.
3. Build each tree and run its full suite:
   - `debug-macos-arm64`;
   - `bench-macos-arm64` (Debug, with the benchmarks and the clang-tidy gate, as `clang-tidy.yml` builds), with every
     `clang_tidy_` test: `ws_client.hpp` is read by every unit of every venue's WebSocket code;
   - then, never alongside a Mac build, `release-`, `asan-` and `tsan-linux-arm64` in `ubuntu-dev` with GCC 13 at `-j4`, the
     sanitizer trees with CI's options.
4. Commit by path, `git fetch`, push. The subject is `fix: a WebSocket request is settled when its connection closes, and a
   queued frame is sent at most once (plan common-ws-request-the-connection-fails, step 1)`, and the body says
   `See #92 and #94.` (no closing keyword: the issues are closed by hand in Step 2).

**Done when:**
- every suite passes, each with its number of tests from item 1 plus seventeen (the gate's units do not change);
- the gate reports nothing in `bench-macos-arm64`, and no build has a warning;
- the commit is pushed.

(That the seventeen fail or hang at `74af164`, and the mutants, are recorded above from the prototype.)

### Step 2: the record

1. Write the Outcome below, and the status line.
2. Run `ctest --preset debug-macos-arm64` before pushing, as in Step 0.
3. Post a closing comment on #94 and on #92 (audited): what changed, what a caller sees, the release (D1), the answers to D2 to
   D5, and the issues of D6. Then close both by hand.

**Done when:** the commit is pushed and #94 and #92 are closed.

## Self-review

- **An answered request is unchanged**, but for who notifies `wake`: the thread that takes the request, not a wrapper around its
  handler. The frame, its id, and the order of registration and send are as they were.
- **Locks.** One lock is added, `send_mu_`. Where locks nest the order is `send_mu_`, `queue_mu_`, `pending_mu_`; nothing takes
  them the other way round. The close takes `pending_mu_` alone, and a request on a closed connection `queue_mu_` alone, so
  nothing that a close callback runs waits for a send. ixwebsocket holds no lock of its own while it dispatches a message
  (`WebSocket::run` calls `dispatch` with none), so only its close callback runs under one.
- **Lifetimes.** Nothing a callback captured is destroyed under a lock of the client by the code of this change: the close
  destroys what it settles after `pending_mu_`; the flush settles and destroys after `send_mu_`. `register_and_send`'s `catch`
  still erases under `pending_mu_`, while the template that called it holds the callback, as before.
- **A frame that is being sent when the connection closes** can go out on a connection that the transport opens of its own
  accord before it reaches the transport's send (D5). The comments say so; the request is settled `"connection closed"`, which
  says that the venue may have acted.
- **A synchronous request made inside the close callback** (an `execute` or a `subscribe` from the disconnect callback, or from
  the destructor of what a released callback captured) waits out its timeout, holding the transport's thread, since the
  connection cannot open again before the callback returns; the review measured 310 ms on a 300 ms timeout, and the request was
  never sent. `set_on_disconnect`'s comment says so. The asynchronous calls and `cancel()` queue and return at once.
- **Two exotic transports** are left as they were. One that delivers a message inside its send runs the answer handler under
  `send_mu_`, so a request made from that handler, with the connection open, waits for itself; before, it was `queue_mu_`. One
  that runs its open and close callbacks on two threads at once could let a request made from the close see `connected_` set by
  the open and wait for `send_mu_`. ixwebsocket does neither: it runs both on its one I/O thread, and delivers no message inside
  `send`.
- **That ixwebsocket runs the close callback under `_setReadyStateMutex`, and inside `send` when a write fails, is read in its
  source** (v12.1.0, `IXWebSocketTransport.cpp`); `LockInSendConnection` and `CloseInSendConnection` do the same in the tests. No
  test makes a real socket fail a write.
- **GCC.** No GCC build yet; the Linux trees of Step 1 are the first. `std::map::extract` is C++17. CI's compiler is GCC 15.2, and
  its first build of this code under ThreadSanitizer is the nightly sanitizers run; the tests hold no Kraken request, and a red
  run there is a patch.
- **Threads in the tests.** The tests that close from a second thread, or hold the transport lock, call `fire_close` where
  `MockWsConnection` allows it (the callback that `init()` set before the thread started); ThreadSanitizer reported nothing,
  lock-order inversions included, in 200 runs.
- **Recompilation.** `ws_client.hpp` is included by every venue's WebSocket code, so each tree compiles most of its units again.
  A Linux build never runs alongside a Mac one.
- **Comments** state what the code does; none cites #92, #94 or this plan.
- **`CLAUDE.md` does not change:** the behaviour is said at its declarations; it adds no rule, command or trap.
- **This plan names no plan path that does not exist,** because `test_plan_docs` reads every file for one.
- **Another session's files** may be in the checkout: each commit is by path, after reading the diff of each file. The untracked
  `.DS_Store` is not this plan's.

## Not here

- The issues of D6.
- #83, a second answer to one `req_id`, the milestone's other issue.
- `CoinbaseStreamClient`: plan coinbase-subscribe-that-throws.

## Outcome

**Step 0** (`ffb4076`). The plan is committed and pushed, with plan coinbase-subscribe-that-throws. The push changes
documentation only and starts no CI run, so `debug-macos-arm64` was built first (it compiled nothing) and its suite run: 759 of
759. #94 and #92 each have a comment with this plan's path, what was measured, the change, the answers to D2 to D5, the issues
of D6 and the release. The issues of D6 are [#95](https://github.com/tomlin256/cryptocogs/issues/95),
[#97](https://github.com/tomlin256/cryptocogs/issues/97) and [#98](https://github.com/tomlin256/cryptocogs/issues/98) (`bug`,
`common`; #95 and #98 in milestone 7, #97 in none), read back with `gh issue view`. Each text was audited before it was posted.
The prototype's worktree was removed after its commit was checked to be on its branch.

**Step 1** (`e9b1674`). Before the change the five checkpoint trees had 773, 893, 773, 776 and 775 tests, in the order of the
table below (plan coinbase-subscribe-that-throws's fourteen among them). The prototype was cherry-picked onto `main` unchanged:
`git diff` of its five files against the prototype's branch showed nothing. Each tree was then built and its whole suite run:

| Tree | Units compiled | Warnings | Suite |
|---|---|---|---|
| `debug-macos-arm64` (Apple clang 21) | 36 | 0 | 790/790 |
| `bench-macos-arm64`, with the clang-tidy gate | 40 | 0 | 910/910 |
| `release-linux-arm64` (GCC 13.3) | 36 | 0 | 790/790 |
| `asan-linux-arm64` | 36 | 0 | 793/793 |
| `tsan-linux-arm64` | 36 | 0 | 792/792 |

Each suite has its count from before plus the seventeen. `bench-macos-arm64` ran its 910 in one `ctest` call at `-j8`, the gate's
120 among them, and the gate reports nothing. The Linux trees were built at `-j4` after the Mac ones and never alongside them,
and the sanitizer trees ran with CI's options. The prototype's branch was deleted.

How the prototype was made: two agents built this plan's prototype and plan coinbase-subscribe-that-throws's, each in a worktree
of its own, and a third, which wrote neither, reviewed both twice; the lead checked each finding against the code and
ixwebsocket's source. The first review found the deadlock that D4 records, which `send_mu_` replaced the first design's thread
marker to close; the second found the frame of D5, and a comment on `set_on_disconnect` that said more than holds, both
corrected before Step 0.

**Step 2.** This record. #94 and #92 were closed by hand after their closing comments, which say what changed, what a caller
sees, the answers to D2 to D5, the release and the issues of D6. Not in the plan's list: the status lines of plans
common-ws-request-that-times-out and common-ws-request-that-throws, which said that #94, #91 and #92 are open, now say that they
are closed.

Left for later: the CI runs on `e9b1674`, which were queued when this was written, and the nightly sanitizers run, the first
build of this code with GCC 15 under ThreadSanitizer.
