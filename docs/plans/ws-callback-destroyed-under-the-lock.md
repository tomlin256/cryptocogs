# A WebSocket client destroys the callbacks it lets go of after its lock

**Status:** Approved as written (2026-12-02), so D1 to D5 stand at their defaults. **Done (2026-12-02).** #95 and #96 are
closed; #101, #102, #103, #104 and #106, which the work opened, are open. Released in
[v5.0.0](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.0) (2026-12-03).

Closes [#95](https://github.com/tomlin256/cryptocogs/issues/95) and [#96](https://github.com/tomlin256/cryptocogs/issues/96).

**Milestone:** Common WS client: every answer delivered, nothing left behind, #95's. #96 has none: milestone 7 is
`ExchangeWsClient`'s, which `CoinbaseStreamClient` is not.

## Problem

Both clients keep the callbacks that their caller hands them. What a callback captured is the caller's, and its destructor may
use the client. Five places in the two clients destroy such a callback while the client holds its lock:

- **#95.** `ExchangeWsClient::cancel_subscription` (`src/exchange/common/ws_client.cpp`), which `SubscriptionHandle::cancel()`
  calls, erases the subscription's callback from `subscriptions_` under `subs_mu_`.
- **The acknowledgement of a subscribe** (`include/exchange/common/ws_client.inl`) assigns its callback over the one that its
  route key holds, an earlier subscription's, under `subs_mu_`, and so destroys the earlier one there.
- **#96.** `CoinbaseStreamClient::remove_handlers` (`src/coinbase/ws_streams.cpp`), which `CoinbaseSubscriptionHandle::cancel()`
  calls, erases the subscription's handlers from `handlers_` under `mu_`.
- **`set_on_error` and `set_on_subscriptions`** assign over the observer set before, under `mu_`.

When the callback holds the last reference to an object whose destructor uses the client on the same thread, and that use takes
the same lock, the thread deadlocks. In `CoinbaseStreamClient` every call takes `mu_`: a destructor that cancels another
subscription or subscribes deadlocks. In `ExchangeWsClient` a `cancel()` takes `subs_mu_`, and a subscribe takes it only in its
acknowledgement, so a destructor that cancels another subscription deadlocks, and one that subscribes deadlocks when the
transport acknowledges inside the send. A lock that the destructor takes is ordered after the client's, so it deadlocks with
another thread that holds that lock while it uses the client. And in `ExchangeWsClient` a destructor that makes a request,
which takes no `subs_mu_` and goes through on one thread, holds `subs_mu_` across the request's send. ixwebsocket runs the close
callback on its I/O thread under `_setReadyStateMutex`, and a send whose write fails waits for that lock (plan
common-ws-request-the-connection-fails, *Problem*): if that close releases the callback of a subscribe still waiting for its
acknowledgement, whose capture cancels a subscription, the two threads deadlock.

The other places where the clients let go of a callback already destroy it after the lock: a request that times out or that a
close settles (`answered_within`, `on_close_handler`), and a Coinbase subscribe that replaces a callback or throws
(`subscribe_raw`). `register_and_send` erases a request under `pending_mu_` when its send throws, while `send_subscribe` still
holds the callback, as its comment says.

Measured at `ccedf4c` with the tests below (Apple clang 21, arm64), then with the change:

| Call | At `ccedf4c` | With the change |
|---|---|---|
| `cancel()` of a subscription whose callback's capture cancels another subscription of the client when it is destroyed, in either client | deadlock (killed by `timeout 10`) | both unsubscribe frames are sent, the cancelled subscription's first |
| the same, the capture subscribes (Coinbase), or subscribes on a transport that acknowledges inside its send (`ExchangeWsClient`) | deadlock | the subscribe is sent after the unsubscribe; `ExchangeWsClient`'s is acknowledged and its handle active |
| the same, the capture makes a request with `execute_async`, the connection open (`ExchangeWsClient`, a scratch harness) | the request goes out before the unsubscribe | after it |
| a `cancel()` whose capture makes a request, while the transport reports a close on its own thread under a lock that the request's send waits for, and the close releases a callback whose capture cancels a third subscription (`ExchangeWsClient`) | deadlock | both threads end; the third subscription's unsubscribe and the request are queued, and sent at the next open |
| a `cancel()` whose capture waits for a lock of the caller's that another thread holds while it subscribes (Coinbase) | deadlock | both end |
| the acknowledgement of a subscribe that replaces an earlier subscription's callback, whose capture waits for a thread that cancels a subscription | deadlock | both end |
| the same, the replaced callback's capture cancels its own subscription's handle (`ExchangeWsClient`, a scratch harness) | deadlock | the unsubscribe is sent, and it takes out the replacing subscription's callback: *What a caller sees* |
| `set_on_error` or `set_on_subscriptions` replacing a callback whose capture waits for a thread that subscribes | deadlock | both end |

## The change

In `common/` and `coinbase/`: `ws.hpp` (a comment), `ws_client.hpp`, `ws_client.inl`, `src/exchange/common/ws_client.cpp`,
`ws_streams.hpp` (comments) and `src/coinbase/ws_streams.cpp`; the tests' helpers add `tests/unit/on_destruction.hpp`, which
`CLAUDE.md`'s list of test helpers names. No public declaration changes, and no class's layout.

**A callback leaves its container under the lock and is destroyed after it.** `cancel_subscription` extracts the map's node,
which the function's end destroys:

```cpp
void ExchangeWsClient::cancel_subscription(const std::string& route_key,
                                            const std::string& unsub_json) {
    // Destroyed when this function ends, after enqueue_or_send and with no lock held: what the subscription's callback
    // captured is the caller's, and its destructor may use this client.
    SubscriptionMap::node_type cancelled;
    {
        const std::lock_guard<std::mutex> lk(subs_mu_);
        cancelled = subscriptions_.extract(route_key);
    }
    enqueue_or_send(unsub_json, std::nullopt);
}
```

`SubscriptionMap` is a new private alias of the map's type. The acknowledgement copies the callback before it takes `subs_mu_`,
and swaps the copy in, so the callback that the route key held leaves in the local:

```cpp
            std::function<void(const json&)> swapped = *erased_push;
            {
                std::lock_guard<std::mutex> slk(subs_mu_);
                subscriptions_[rk].swap(swapped);
            }
```

It is destroyed at the end of the `if (ws.ok)` block, before the promise is set, as it was (no test holds that order, and no
comment promises it). Copying outside the lock also takes the copy of the callback out of `subs_mu_`'s hold, which the push
dispatch waits for.

`remove_handlers` splices each type's handlers into a local list, erases the emptied type, and sends the unsubscribe; the list
is destroyed when the function ends:

```cpp
    std::list<RawHandlerPtr> removed;
    {
        const std::lock_guard<std::mutex> lk(mu_);
        for (const auto& t : message_types) {
            const auto it = handlers_.find(t);
            if (it == handlers_.end())
                continue;
            removed.splice(removed.end(), it->second);
            handlers_.erase(it);
        }
    }
    enqueue_or_send(unsub_json);
```

`set_on_error` and `set_on_subscriptions` swap the member with their parameter under `mu_`, so the callback they replace is
destroyed with the parameter, after the lock:

```cpp
void CoinbaseStreamClient::set_on_error(ErrorCallback cb) {
    {
        const std::lock_guard<std::mutex> lk(mu_);
        on_error_.swap(cb);
    }
}
```

Nothing that can throw runs under a lock that did not before: `extract`, `splice` and `std::function::swap` neither allocate nor
throw. A send that throws in `cancel()` still reaches the caller, the handle stays inactive and the callback removed, and the
callback is destroyed as the exception leaves, as it was destroyed before the send at `ccedf4c`.

**Where the callback is destroyed: after the unsubscribe frame** (*D2*). Each `cancel()` sends or queues the frame first, so a
frame that the destructor sends follows it, where at `ccedf4c` it went first. The venue then sees the cancelled subscription end
before anything its callback's captures do as they go: a capture that subscribes to the same channel again is not undone by the
unsubscribe that follows it. `ExchangeWsClient` keeps that order also while the open's flush sends a backlog that holds the
unsubscribe: the flush holds `send_mu_` until the backlog is out, and a frame made meanwhile either joins the queue behind the
unsubscribe or waits for `send_mu_`. `CoinbaseStreamClient`'s flush sends its backlog outside `mu_`, so a frame that a destructor
makes then goes out ahead of the queued unsubscribe (a review harness, three runs of three): #99, *a frame made during it goes
out first*, which the comment at `CoinbaseSubscriptionHandle::cancel()` cites.

**Not a recursive lock** (*D3*). A `std::recursive_mutex` for `subs_mu_` or `mu_` would end the deadlock of one thread and leave
the one between two: a destructor that runs under the lock and waits for another thread that uses the client. The tests below
that use a second thread are red under it (*Mutants*).

**The locks.** After the change neither client destroys a callback that it lets go of under `subs_mu_` or `mu_`, `cancel()`
destroys it with no lock of the client held, and `subs_mu_` is a leaf: no other lock of `ExchangeWsClient` is taken while it is
held. Each of the client's handlers runs where the transport delivers its frame. On ixwebsocket and `MockWsConnection`, which
deliver frames outside a send, that is with no lock of the client held, so the acknowledgement destroys the callback it
replaces with none held. A transport that delivers a frame inside its send (`AnswerInSendConnection` in the tests) has the
client handle it under the `send_mu_` of the send that it is inside, the acknowledgement included: the callback that the
acknowledgement replaces is destroyed there, and a capture that makes a request while the connection is open waits for that
`send_mu_` on its own thread (a review harness hangs, at `ccedf4c` and with the change). Plan
common-ws-request-the-connection-fails's *Self-review* left that transport as it was for the answer handler; *D5*'s fourth
issue covers the answer, the acknowledgement and a push's callback.

The lock-order inversions that the destruction under the lock made possible, at `ccedf4c`:

1. `subs_mu_` → `send_mu_` → the transport's lock on a thread whose `cancel()` released a callback whose capture makes a
   request, against the transport's lock → `subs_mu_` on the I/O thread, whose close callback releases a waiting subscribe's
   callback whose capture cancels a subscription. ixwebsocket's shape (`_setReadyStateMutex`);
   `CancelledSubscription.CallbackMayRequestWhileAnotherThreadCloses` holds it. Closed.
2. `subs_mu_` → `send_mu_` on that thread, against `send_mu_` → `subs_mu_` on a thread whose send reports the close itself
   (ixwebsocket, when a write fails) and so releases such a callback. Whether the first thread reads `connected_` before the close
   clears it decides it, and no test can stop a thread there without a hook in the client. Closed: the first thread no longer
   holds `subs_mu_`.
3. `subs_mu_` → `send_mu_` on a thread whose `cancel()` released a callback whose capture makes a request, against `send_mu_` →
   `subs_mu_` on a transport that delivers an acknowledgement or a push inside its send. The two-thread inversion is closed the
   same way; the deadlock of one thread on such a transport, above, is not. Not tested; ixwebsocket delivers no frame inside a
   send.
4. Either client's lock → a lock of the caller's that a destructor takes, against that lock → the client's lock on a thread that
   uses the client while it holds it. Tests hold it for the Coinbase `cancel()`, the acknowledgement and the two setters.
   Closed.

What remains under a lock: `ExchangeWsClient`'s push dispatch copies the callback under `subs_mu_` (#97), and the Coinbase
dispatch copies the two observers under `mu_` for every frame, so the copy constructors of what a callback captured run under the
lock. The second also means that an observer's state does not persist from frame to frame: *D5*'s third issue, #103.

**What a caller is told.** `SubscriptionHandle::cancel()` (`ws.hpp`):

```cpp
    // Remove the push callback and send the pre-built unsubscribe frame.
    // Idempotent — safe to call from any thread, including after the client
    // is destroyed (the weak_ptr guards against use-after-free). The callback
    // is destroyed once the frame has been sent or queued, with no lock of the
    // client held: the destructor of what it captured may use the client
    // (cancel another subscription, subscribe, make a request), and a frame
    // that it sends follows the unsubscribe frame. When the send throws,
    // cancel() throws the transport's exception: the handle is inactive and
    // the callback removed, and the callback is destroyed as the exception
    // leaves, with no lock held.
```

`CoinbaseSubscriptionHandle::cancel()` says the same of its callbacks, with the exception of #99, where it said that they are
destroyed under the lock and cited #96:

```cpp
    // ... and a frame that it sends follows the unsubscribe
    // frame, except while the open's flush is sending a backlog that holds the
    // unsubscribe frame: a frame made then goes out first (cryptocogs#99).
```

The comment above the two Coinbase setters says that each replaces the callback set before and destroys it after the lock.
`cancel_subscription`, `subscriptions_` (with `subs_mu_`), `remove_handlers` and `handlers_` say what they do and hold; the
acknowledgement's swap and each function's local say why.

**What a caller sees.** A `cancel()`, a re-subscribe of a route key and a setter whose callback's captures do not use the client
are unchanged, but for where the callback is destroyed. One whose captures use the client goes through where it deadlocked, and
a request or a subscribe that a cancelled callback's destructor makes goes out after the unsubscribe (but for #99's case). One
case goes through to a result that a caller may not expect: in `ExchangeWsClient`, when an acknowledgement replaces an earlier
subscription's callback and that callback's capture cancels the earlier subscription's own handle, the cancel takes out the
callback that the route key now holds, the replacing subscription's, and sends the unsubscribe; the replacing handle stays
active and a push of the route reaches nothing (a scratch harness; at `ccedf4c` it deadlocked). That is one callback per route
key, *D5*'s first issue.

**What it costs.** Nothing measurable, and no benchmark: no path that a push or a request takes changes. The change touches
`cancel()`, a subscribe's acknowledgement and the two setters, each once per call, and does the same work in another order
(`extract` for `erase`, `splice` and `erase` for `erase`, `swap` for an assignment); the acknowledgement holds `subs_mu_` for a
swap where it held it for a copy.

## Tests

Twelve: five in `tests/unit/test_ws_client.cpp` (groups `CancelledSubscription` and `ReplacedSubscription`, in a section after
`RequestWhoseConnectionCloses`) and seven in `tests/unit/test_coinbase_ws_client.cpp` (`CoinbaseCancel`, and two in
`CoinbaseWsClient`, in a section after `CoinbaseWsClient.ReplacedCallbackMayUseTheClient`). Helpers:

- `tests/unit/on_destruction.hpp`, which both files include: `CancelOnDestruction<Handle>` and `cancel_on_destruction(handle,
  threw)`, a capture that cancels a subscription when it is destroyed; `LockOnDestruction`, a capture that says it is being
  destroyed and then takes a lock of the caller's; and `let_go_while_another_thread_uses_the_client`, in which a second thread
  takes the caller's lock, waits until the capture is being destroyed, uses the client and lets the lock go, while the test makes
  the client let go of the callback (a promise and a future, no sleeps). Each destructor catches what it calls;
- in `test_ws_client.cpp`'s section: `SubscribeOnDestruction` (subscribes on the route `renewed` and keeps the future),
  `UnsubscribeThatThrowsConnection` (its send of an unsubscribe frame throws) and `subscribe_acknowledged` (subscribes on a route
  and acknowledges it);
- `LargeCallback`, in both files, holds a `std::shared_ptr<void>`, so that it carries any of the captures; the Coinbase one takes
  any event, so that it is also an observer. `ProbeSubscribe` gains a `route` (default `"probe"`, so the frames of the existing
  tests are unchanged) and `probe_push` takes one.

The tests on two threads use `LockInSendConnection` or the caller's lock; the second thread waits on a future or on
`wait_for_sent`, and nothing sleeps or polls.

| Test | Holds | At `ccedf4c` |
|---|---|---|
| `CancelledSubscription.CallbackMayCancelAnother` | a `cancel()` whose `LargeCallback`'s capture cancels another subscription: both unsubscribe frames, the cancelled one's first; a push of the other reaches nothing | hangs (124) |
| `.CallbackMaySubscribe` | on `AnswerInSendConnection`, whose acknowledgement takes `subs_mu_` inside the send: the capture's subscribe goes out after the unsubscribe, is acknowledged, and its handle is active | hangs |
| `.CallbackMayRequestWhileAnotherThreadCloses` | inversion 1: a `cancel()` on a second thread whose send waits for `LockInSendConnection`'s lock; the test reports the close under it, which settles a waiting subscribe whose capture cancels a third subscription; the cancelled capture makes a request. Both threads end; the waiting subscribe is `"connection closed"`; the next open sends the third subscription's unsubscribe and then the request | hangs |
| `.SendThatThrowsReleasesTheCallback` | a `cancel()` whose unsubscribe's send throws: `write refused` reaches the caller, the capture is released by the time it is caught, the handle is inactive, and a push reaches nothing | passes |
| `ReplacedSubscription.CallbackMayWaitForAThreadThatUsesTheClient` | an acknowledgement that replaces an earlier subscription's callback with the same route key: its capture waits for a thread that cancels another subscription, and both end; the new callback receives the next push | hangs |
| `CoinbaseCancel.CallbackMayCancelAnother` | the ticker's `cancel()`, whose capture cancels the heartbeat subscription: both unsubscribe frames, the ticker's first; a heartbeat frame reaches nothing | hangs |
| `.CallbackMaySubscribe` | the capture subscribes to heartbeat: its frame follows the unsubscribe | hangs |
| `.CallbackMayWaitForAThreadThatUsesTheClient` | the capture waits for a thread that subscribes to heartbeat: both end, and the subscribe follows the unsubscribe | hangs |
| `.RemovesEveryMessageTypeOfTheChannel` | a level2 `cancel()` takes the callback out of both `snapshot` and `l2update` | passes |
| `.SendThatThrowsReleasesTheCallback` | the same as `ExchangeWsClient`'s, with `FailingSendConnection` and a ticker frame | passes |
| `CoinbaseWsClient.ReplacedErrorCallbackMayWaitForAThreadThatUsesTheClient` | `set_on_error` over a callback whose capture waits for a thread that subscribes: both end; the new callback receives the next error frame | hangs |
| `.ReplacedSubscriptionsCallbackMayWaitForAThreadThatUsesTheClient` | the same for `set_on_subscriptions` and a subscriptions frame | hangs |

The three that pass at `ccedf4c` hold what the change must keep: `remove_handlers`'s loop is rewritten, and no other test cancels
a channel of two message types; and a `cancel()` whose send throws released its callback before the send at `ccedf4c`, and with
the change releases it as the exception leaves.

Prototyped on a worktree made from `ccedf4c`: against the code there nine of the tests hang and three pass, and the files' 72
and 27 existing tests pass with the helpers changed; with the change all 77 and 34 pass, each run alone. A `debug-macos-arm64`
tree passes 802 of 802 (790 before), compiling 29 units with no warning, and with the clang-tidy gate 915, the gate's 113 among
them, with no finding. Trees with Kraken and Coinbase only, under AddressSanitizer and UBSan (with
`max_free_fill_size=4096:free_fill_byte=221`) and under ThreadSanitizer, pass both files, and the twelve tests repeated
100 times, with no report.

Mutants, on a scratch copy of the change (a Ninja, Debug, Kraken- and Coinbase-only tree), each of the two binaries' 111 tests
run alone under `timeout 10`; each mutant compiled seven objects with no warning:

| Mutant | Red |
|---|---|
| none (the control, before and after) | none |
| `cancel_subscription` erases the callback under `subs_mu_`, as at `ccedf4c` | `CancelledSubscription.CallbackMayCancelAnother`, `.CallbackMaySubscribe`, `.CallbackMayRequestWhileAnotherThreadCloses` (124) |
| it destroys the callback after the lock, before the unsubscribe frame | the same three (the order of the frames) |
| it holds `subs_mu_` across the send of the unsubscribe frame, and destroys the callback after | `.CallbackMayRequestWhileAnotherThreadCloses` (124) |
| it puts the callback back when the send throws | `.SendThatThrowsReleasesTheCallback` |
| `SubscriptionHandle::cancel()` makes the handle active again when the send throws | `.SendThatThrowsReleasesTheCallback` |
| `cancel_subscription` removes nothing | `Cancel.RemovesPushCallback`, and `CallbackMayCancelAnother`, `CallbackMaySubscribe`, `CallbackMayRequestWhileAnotherThreadCloses`, `SendThatThrowsReleasesTheCallback` (each fails) |
| the acknowledgement assigns over the callback that it replaces under `subs_mu_`, as at `ccedf4c` | `ReplacedSubscription.CallbackMayWaitForAThreadThatUsesTheClient` (124) |
| it destroys the callback that it replaces after it sets the promise | none |
| `subs_mu_` is a `std::recursive_mutex`, and `cancel_subscription` and the acknowledgement destroy under it | `.CallbackMayCancelAnother` and `.CallbackMaySubscribe` (the order); `.CallbackMayRequestWhileAnotherThreadCloses` and `ReplacedSubscription.…` (124) |
| `remove_handlers` erases the handlers under `mu_`, as at `ccedf4c` | `CoinbaseCancel.CallbackMayCancelAnother`, `.CallbackMaySubscribe`, `.CallbackMayWaitForAThreadThatUsesTheClient` (124) |
| it destroys them after the lock, before the unsubscribe frame | the same three (the order) |
| it takes out the handlers of the first message type only | `CoinbaseCancel.RemovesEveryMessageTypeOfTheChannel` |
| it leaves the emptied list in `handlers_` | `CoinbaseWsClient.CancelRemovesCallbackSendsUnsubscribeAndIsIdempotent`, `CoinbaseCancel.CallbackMayCancelAnother`, `.RemovesEveryMessageTypeOfTheChannel` (a crash: dispatch reads the list's `back()`) |
| it puts the handlers back when the send throws | `CoinbaseCancel.SendThatThrowsReleasesTheCallback` |
| `CoinbaseSubscriptionHandle::cancel()` makes the handle active again when the send throws | `CoinbaseCancel.SendThatThrowsReleasesTheCallback` |
| `remove_handlers` removes nothing | three existing tests of `cancel()` and five of `CoinbaseCancel` (each fails), and `.CallbackMayWaitForAThreadThatUsesTheClient` (124) |
| `set_on_error` assigns under `mu_`, as at `ccedf4c` | `CoinbaseWsClient.ReplacedErrorCallbackMayWaitForAThreadThatUsesTheClient` (124) |
| it installs nothing | `CoinbaseWsClient.ErrorFrameRoutedToCallbackAndErrorHandler`, `.ReplacedErrorCallbackMayWaitForAThreadThatUsesTheClient` |
| `set_on_subscriptions` assigns under `mu_` | `CoinbaseWsClient.ReplacedSubscriptionsCallbackMayWaitForAThreadThatUsesTheClient` (124) |
| it installs nothing | `CoinbaseWsClient.SubscriptionsConfirmationObserved`, `.ReplacedSubscriptionsCallbackMayWaitForAThreadThatUsesTheClient` |
| `mu_` is a `std::recursive_mutex`, and `remove_handlers` and both setters destroy under it | `CoinbaseCancel.CallbackMayCancelAnother` and `.CallbackMaySubscribe` (the order); `.CallbackMayWaitForAThreadThatUsesTheClient` and both `Replaced…MayWaitForAThreadThatUsesTheClient` (124) |

Under a recursive lock a nested `cancel()` or subscribe goes through on one thread, and its frame goes out before the
unsubscribe of the `cancel()` that it runs inside: the tests on one thread see the order, and those on two threads hang. One
row is red on nothing: the acknowledgement destroys the callback it replaces before it sets the promise, and no comment
promises that order and no test holds it (*Self-review*).

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. The release.** No public declaration changes, and no class's layout: `SubscriptionMap` is an alias of the type that
  `subscriptions_` had. What a caller sees changes: a `cancel()`, an acknowledgement or a setter whose callback's captures use
  the client goes through where it deadlocked, and a frame that a cancelled callback's destructor sends follows the unsubscribe
  (*D2*). `main` already carries a break under version 4.0.0, so the next release from it is v5.0.0 whatever it carries.
  *Default:* no release in this plan; the fix ships in that v5.0.0. *Alternative:* v5.0.0 as the last step of this plan, by
  `docs/dev-recipes.md` "Releasing".
- **D2. Where `cancel()` destroys the callback.** *Default:* after the unsubscribe frame has been sent or queued, so the frames
  that the destructor of a capture sends follow it, and the venue sees the cancelled subscription end first; `cancel()`'s
  comment says so. One exception stays: a Coinbase `cancel()` whose unsubscribe is queued, while the open's flush sends the
  backlog on another thread, lets a frame that the destructor makes go out first (#99, which the comment cites).
  *Alternative:* after the lock and before the frame, the order of `ccedf4c` (measured with a request); the destructor's frames
  then go first, and a capture that subscribes to the same channel again is undone by the unsubscribe that follows it.
- **D3. The design.** *Default:* each callback leaves its container under the lock and is destroyed after it, as the issues
  suggest. *Alternative:* a recursive `subs_mu_` and `mu_`, which ends the deadlock of one thread only; the tests on two threads
  hang under it (*Mutants*).
- **D4. The siblings.** The acknowledgement that replaces a route key's callback and the two Coinbase setters destroy under the
  lock the same way, and no issue names them. *Default:* this plan fixes them with #95 and #96, each with its test, and the
  closing comments say so. *Alternative:* an issue for them, and this plan closes #95 and #96 only.
- **D5. Four issues found while prototyping and reviewing.** Each was shown with a scratch harness, and none is changed here.
  *Default:* Step 0 opens all four, with the labels below and no milestone (as #97: none of the milestones is about dispatch,
  the setters or such a transport). *Alternative:* any subset, or none.
  1. *Common WS client: two subscriptions with one route key share one callback, and cancelling either removes it.* Labels
     `bug`, `common`, `kraken`. `subscriptions_` holds one callback per route key, and a Kraken route key is the channel. After
     a ticker subscribe for BTC/USD and one for ETH/USD, both acknowledged, a BTC/USD push and an ETH/USD push both reach the
     second subscription's callback and none the first's; the first handle's `cancel()` unsubscribes BTC/USD and removes the
     second's callback, so the next ETH/USD push reaches nothing while the second handle stays active (at `ccedf4c`). It is
     #100's for `ExchangeWsClient`, and broader, since a channel's subscriptions for different symbols collide. It is
     [#101](https://github.com/tomlin256/cryptocogs/issues/101).
  2. *Common WS client: `set_on_disconnect` races the close callback.* Labels `bug`, `common`. `set_on_disconnect` writes
     `disconnect_cb_` with no lock, and `on_close_handler` reads it on the transport's thread. A call made while the connection
     may close is a data race: ThreadSanitizer reports it in five runs of five at `ccedf4c`, `set_on_disconnect` on a second
     thread against a close on the first. The order that `ix_ws_connection.hpp` recommends (register the callbacks, then
     connect) avoids it; its URL factory connects before it returns the client, so a caller of that one cannot. It is
     [#102](https://github.com/tomlin256/cryptocogs/issues/102).
  3. *Coinbase stream client: each frame runs a fresh copy of the error and subscriptions observers.* Labels `bug`, `coinbase`.
     `on_raw_message` copies `on_error_` and `on_subscriptions_` under `mu_` for every frame and calls the copy, so state that an
     observer keeps does not persist, and each frame copies what it captured: a `mutable` counter in each observer reads 1, 1, 1
     over three frames, where a ticker callback's reads 1, 2, 3 (a review harness, on the change, whose dispatch is
     `ccedf4c`'s; plan coinbase-subscribe-that-throws made the subscriptions' callbacks one object). #97 is the same for
     `ExchangeWsClient`'s pushes. It is [#103](https://github.com/tomlin256/cryptocogs/issues/103).
  4. *Common WS client: a frame that a transport delivers inside the client's send is handled under `send_mu_`.* Labels `bug`,
     `common`. The client sends under `send_mu_`, so a transport that delivers a frame inside that send
     (`AnswerInSendConnection` in the tests) has the client handle the frame there: an answer, an acknowledgement, which
     destroys there the callback that it replaces, and a push, whose callback runs there. A capture's destructor or a callback
     that makes a request while the connection is open then waits for `send_mu_` on its own thread: a review harness, whose
     replaced callback's capture makes a request, hangs at `ccedf4c` and with the change. ixwebsocket delivers no frame inside a
     send, and `IWsConnection` does not say whether a transport may. It is
     [#104](https://github.com/tomlin256/cryptocogs/issues/104).

## Steps

### Step 0: the plan and the issues

1. Commit this plan as approved, with the status line saying so. A push that changes only `docs/**` starts no CI run, so run
   `ctest --preset debug-macos-arm64` first.
2. Comment on #95 and #96 with this plan's path.
3. Open the issues of D5 that you approve, and link them from D5.
4. Each text is audited (`check_public_leaks.py --tree`) before it is posted.

**Done when:** `test_plan_docs` passes, the commit is pushed, #95 and #96 link the plan, and each issue of D5 exists with its
labels (read back with `gh issue view`) and is linked from here.

### Step 1: the tests, then the change

The prototype is one commit (`2a032a6`) on a worktree branch made from `ccedf4c`, whose diff touches only the ten files above
(the six of the change, the two test files, `on_destruction.hpp` and `CLAUDE.md`). It lands first: plan
common-ws-frame-on-the-next-connection's prototype is built on it, and its Step 1 follows this one.

1. Before the change, read each checkpoint tree's number of tests with `ctest -N`.
2. Cherry-pick the prototype onto `main`, and read its diff.
3. Build each tree and run its full suite:
   - `debug-macos-arm64`;
   - `bench-macos-arm64` (Debug, with the benchmarks and the clang-tidy gate, as `clang-tidy.yml` builds), with every
     `clang_tidy_` test: `ws_client.hpp` is read by every unit of every venue's WebSocket code;
   - then, never alongside a Mac build, `release-`, `asan-` and `tsan-linux-arm64` in `ubuntu-dev` with GCC 13 at `-j4`, the
     sanitizer trees with CI's options.
4. Commit by path, `git fetch`, push. The subject is `fix: a WebSocket client destroys the callbacks it lets go of after its
   lock (plan ws-callback-destroyed-under-the-lock, step 1)`, and the body says `See #95 and #96.` (no closing keyword: the
   issues are closed by hand in Step 2).

**Done when:**
- every suite passes, each with its number of tests from item 1 plus twelve (the gate's units do not change);
- the gate reports nothing in `bench-macos-arm64`, and no build has a warning;
- `test_claude_md_budget` passes with the helper's name added;
- the commit is pushed.

(That nine of the tests hang at `ccedf4c` and three pass, and the mutants, are recorded above from the prototype.)

### Step 2: the record

1. Write the Outcome below, and the status line.
2. Run `ctest --preset debug-macos-arm64` before pushing, as in Step 0.
3. Post a closing comment on #95 and on #96 (audited): what changed, what a caller sees, the release (D1), the answers to D2 to
   D4, and the issues of D5. Then close both by hand.

**Done when:** the commit is pushed and #95 and #96 are closed.

## Self-review

- **A `cancel()`, a re-subscribe and a setter whose captures do not use the client are unchanged**, but for where the callback is
  destroyed: the frames, their order and the handles are as they were. The acknowledgement still destroys the callback it
  replaces before it sets the promise; no test holds that, and no comment promises it, so a later change may move it.
- **The order of the frames** that a cancelled callback's destructor sends changes (*D2*): measured at `ccedf4c` with a request,
  which went out before the unsubscribe; with the change it follows, but for #99's case in `CoinbaseStreamClient`. A destructor
  that cancelled or subscribed deadlocked there.
- **A replaced callback that cancels its own handle** now takes out the replacing subscription's callback (*What a caller
  sees*), which is #100's mechanism for `ExchangeWsClient` (*D5*'s first issue) and deadlocked before.
- **Locks.** No lock is added, and none is held longer: the acknowledgement copies outside `subs_mu_`. Nothing under a lock can
  throw that could not before. *The locks* says what holds on each kind of transport and lists the inversions; the deadlock of
  one thread on a transport that delivers a frame inside its send is *D5*'s fourth issue.
- **The tests on two threads** hold one interleaving each, made by a promise or by `wait_for_sent`, not by timing. Inversion 2
  needs a thread stopped between reading `connected_` and taking `send_mu_`, which no test can do without a hook in the client,
  and inversion 3 a transport that delivers a frame inside its send; the change closes both two-thread inversions, and they are
  recorded here.
- **A mutant that releases no callback** (a `cancel()` that removes nothing, a setter that installs nothing) is red on the
  existing tests of `cancel()` and of the observers, and on these. Most fail;
  `CoinbaseCancel.CallbackMayWaitForAThreadThatUsesTheClient` hangs, since its second thread waits for a destruction that never
  comes, and the test preset's 120 s timeout ends it (*Mutants*).
- **GCC.** No GCC build yet; the Linux trees of Step 1 are the first. `std::map::extract` and `node_type` are C++17.
  `LargeCallback` is larger than libstdc++'s buffer as well as libc++'s. The tests on two threads are new to ThreadSanitizer
  under GCC; CI's GCC 15.2 first builds them under it in the nightly sanitizers run, and a red run there is a patch.
- **Recompilation.** `ws_client.hpp` and `ws_client.inl` are included by every venue's WebSocket code, so each tree compiles
  most of its units again. A Linux build never runs alongside a Mac one.
- **Comments** state what the code does; none cites #95, #96 or this plan, and the citation of #96 at
  `CoinbaseSubscriptionHandle::cancel()` goes. That comment cites #99, which is open and tracks the exception it states.
- **`CLAUDE.md`** gains `on_destruction.hpp` in its list of the test helpers that explain themselves in their header comments,
  and nothing else: the behaviour is said at its declarations, and it adds no rule, command or trap.
- **This plan names no plan path that does not exist,** because `test_plan_docs` reads every file for one.
- **Another session's files** may be in the checkout: each commit is by path, after reading the diff of each file.

## Not here

- #97 (each push runs a fresh copy of the callback), #98 (a frame that goes out on the transport's next connection), #99 (the
  Coinbase flush) and #100 (a Coinbase `cancel()` of a subscription that a later subscribe replaced).
- The issues of D5.

## Outcome

**Step 0** (`abfc59e`). The plan is committed and pushed, with plan common-ws-frame-on-the-next-connection. The push changes
documentation only and starts no CI run, so `debug-macos-arm64` was built first (it compiled nothing) and its suite run: 790 of
790. A first run failed `test_ci_cache_key`, which read the `CMakeLists.txt` files of the three worktrees that the prototypes and
the review were made in, under `.claude/worktrees/`; `check_cache_key.cmake` skips neither `.claude/` nor `.cache/`, which the
checks of the documentation skip. The worktrees were removed, their commits kept on their branches, and the suite run again; the
check's gap is [#106](https://github.com/tomlin256/cryptocogs/issues/106) (`bug`, `tests`; no milestone fits). #95 and #96
each have a comment with this plan's path, the change, what a caller sees, what was measured, the answers to D2 to D4, the
issues of D5 and the release. The issues of D5 are [#101](https://github.com/tomlin256/cryptocogs/issues/101) (`bug`,
`common`, `kraken`), [#102](https://github.com/tomlin256/cryptocogs/issues/102) and
[#104](https://github.com/tomlin256/cryptocogs/issues/104) (`bug`, `common`) and
[#103](https://github.com/tomlin256/cryptocogs/issues/103) (`bug`, `coinbase`), none in a milestone, read back with
`gh issue view`. Each text was audited before it was posted.

**Step 1** (`d9e90f0`). Before the change the five checkpoint trees had 790, 910, 790, 793 and 792 tests, in the order of the
table below. The prototype, `2a032a6`, was cherry-picked onto `main` unchanged: the staged diff had the prototype's patch id, and
after the commit `git diff 2a032a6` of its ten files showed nothing. Each tree was then built and its whole suite run:

| Tree | Units compiled | Warnings | Suite |
|---|---|---|---|
| `debug-macos-arm64` (Apple clang 21) | 36 | 0 | 802/802 |
| `bench-macos-arm64`, with the clang-tidy gate | 40 | 0 | 922/922 |
| `release-linux-arm64` (GCC 13.3) | 36 | 0 | 802/802 |
| `asan-linux-arm64` | 36 | 0 | 805/805 |
| `tsan-linux-arm64` | 36 | 0 | 804/804 |

Each suite has its count from before plus the twelve. `bench-macos-arm64` ran its 922 in one `ctest` call at `-j8`, the gate's
120 among them, and the gate reports nothing; `test_claude_md_budget` passes with the helper's name added. The Linux trees were
built at `-j4` after the Mac ones and never alongside them, and the sanitizer trees ran with CI's options and reported nothing.
CI on `d9e90f0` finished green: `CMake on a single platform` (run 46972624295) and `clang-tidy` (run 46972624303).

How the prototype was made: two agents built this plan's prototype and plan common-ws-frame-on-the-next-connection's, each in a
worktree of its own, the second on the first, and a third, which wrote neither, reviewed both; the lead checked each finding
against the code. The review of this one found that its comments promised an order of frames that #99 breaks for Coinbase, and
that no callback runs under a lock, which a transport that delivers a frame inside its send breaks (*D5*'s fourth issue); that
the Coinbase observers are copied for every frame (*D5*'s third); that no test covered a `cancel()` whose send throws; and that
the tests' helpers were written twice. All were corrected before Step 0.

**Step 2.** This record; `debug-macos-arm64`'s suite ran before the push, 817 of 817 with plan
common-ws-frame-on-the-next-connection's change. #95 and #96 were closed by hand after their closing comments, which say what
changed, what a caller sees, the answers to D2 to D4, the release and the issues of D5. The branches of the two prototypes and
of the review were deleted once `git cherry` showed both prototypes on `main`; the review's held earlier drafts of both. Not in
the plan's list: the status line of plan coinbase-subscribe-that-throws, which said that #96 is open, now says that it is
closed.

Left for later: the nightly sanitizers run, the first build of these tests with GCC 15 under ThreadSanitizer.
