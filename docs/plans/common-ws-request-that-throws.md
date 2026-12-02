# A WebSocket request that throws leaves nothing behind

**Status:** Approved as written (2026-12-01), so D1 to D3 stand at their defaults. **Done (2026-12-01).** #85 is closed. The
issues the work opened are closed: #91 (plan coinbase-subscribe-that-throws), #92 (plan common-ws-request-the-connection-fails)
and #93 (plan common-ws-request-that-times-out). Not released yet: `main` carries a break under version 4.0.0, and the next
release from it is v5.0.0 (D1).

Closes [#85](https://github.com/tomlin256/cryptocogs/issues/85).

**Milestone:** Common WS client: every answer delivered, nothing left behind (#85's own).

## Problem

`ExchangeWsClient::execute_async` and `subscribe_async` (`include/exchange/common/ws_client.inl`) put the request's handler into
`pending_` and then call `req.to_json().dump()`. When that throws, the exception reaches the caller and no future is returned, but
the handler stays in `pending_` until the client is destroyed. The send comes after the registration too, so a send that throws
leaves the same entry.

What an entry left behind does. A `subscribe_async` entry holds the callback, so whatever the callback captured lives as long as
the client. A frame that answers the entry's id runs it: a subscribe entry then installs the callback, which receives the pushes of
a subscription that the caller was told had failed and holds no handle for. Each call that throws adds one entry, so a caller that
keeps sending a refused request grows the map without bound.

What throws today. #85 names `kraken_tif_to_string` on FOK, but plan kraken-api-as-documented has since made it write `fok`. These
do throw:

- Kraken's refusals from `to_json()` (plan kraken-api-as-documented, R6): a `CancelOrderRequest` that names no order or more than
  one, an `AmendOrderRequest` that names none, and a subscribe on `executions` that sets `snapshot`;
- Binance's signed trading-API requests (`BinanceWsNewOrderRequest`, `BinanceWsCancelOrderRequest`), which sign in `to_json()` and
  refuse credentials that are not HMAC-SHA256;
- each venue's enum converters, on a value outside the enum (`to_string(SubscribeChannel)` and its kind);
- nlohmann's `dump()`, on a string that is not UTF-8, in any venue's request.

Measured at `3a74504` with a scratch harness (Apple clang 21, arm64) that reads `pending_` directly, then with the change below
applied to a scratch copy:

| Call | What throws | Entries it leaves, at `3a74504` | With the change |
|---|---|---|---|
| `execute_async` of a probe request | `to_json()` | 1; a frame with its id runs the handler | 0; the frame reaches nothing |
| `subscribe_async` of a probe request | `to_json()` | 1; the callback's capture is alive; an ack with its id and then a push call the callback once | 0; released; called 0 times |
| Kraken `CancelOrderRequest`, no order named | `to_json()` | 1 | 0 |
| Kraken `AmendOrderRequest`, no order named | `to_json()` | 1 | 0 |
| Kraken `ExecutionsSubscribeRequest` with `snapshot` | `to_json()` | 1; the callback's capture is alive | 0; released |
| Binance `BinanceWsNewOrderRequest`, RSA credentials | `to_json()`, which signs | 1 | 0 |
| Kraken `AddOrderRequest`, a symbol that is not UTF-8 | `dump()` | 1 | 0 |
| Kraken `TickerSubscribeRequest`, a symbol that is not UTF-8 | `unsubscribe_json().dump()`, made before the registration | 0 | 0 |
| `execute_async` of a probe request, a transport whose `send` throws | `send` | 1 | 0 |

## The change

In `common/` only: `ws_client.inl`, `ws_client.hpp`, `src/exchange/common/ws_client.cpp`, one sentence in `ws.hpp`, and one in
the playbook. No adapter changes.

**The frame is made first.** Each template makes the frame as a `std::string` before it makes anything that the entry holds:

```cpp
    const int64_t id = gen_req_id();
    req.req_id       = id;

    // Made before anything is registered, so a request whose to_json() or dump()
    // throws leaves nothing behind.
    const std::string frame = req.to_json().dump();
```

In `subscribe_async` it follows `route_key()` and `unsubscribe_json().dump()`, which already come before the registration; all
three still follow the `req_id`'s assignment, which Binance's unsubscribe frame carries. When the call throws, its `callback`
parameter, or the closure it was moved into, is destroyed with the exception, and with it what the callback captured. The handler
becomes a named local (`on_answer`, `on_ack`) and is moved into the call below.

**One private function registers and sends.** It replaces each template's `pending_[key] = …` block and its
`enqueue_or_send(req.to_json().dump())`:

```cpp
// ws_client.hpp, private
    // Registers handler as the answer to request id, then sends or queues
    // frame. A send that throws removes the handler again before the exception
    // reaches the caller.
    void register_and_send(int64_t id,
                           std::function<void(const json&)> handler,
                           const std::string& frame);

// src/exchange/common/ws_client.cpp
void ExchangeWsClient::register_and_send(const int64_t id,
                                         std::function<void(const json&)> handler,
                                         const std::string& frame) {
    // The id in decimal: the correlation id that each adapter's identifier gives
    // an answer to a request of this client.
    const std::string key = std::to_string(id);
    {
        const std::lock_guard<std::mutex> lk(pending_mu_);
        pending_.insert_or_assign(key, std::move(handler));
    }
    try {
        enqueue_or_send(frame);
    } catch (...) {
        const std::lock_guard<std::mutex> lk(pending_mu_);
        pending_.erase(key);
        throw;
    }
}
```

The registration still comes before the send, so no answer can arrive before its handler. `insert_or_assign` adds the whole entry
or, when its node cannot be allocated, nothing; `pending_[key] = closure` inserted an empty function first, and kept it if the
closure's own allocation then failed. The `std::function` is built before the lock is taken, where it was built under it.

**What a transport promises.** `IWsConnection::send` (`ws.hpp`) gains a comment: it sends `msg` or throws having sent nothing, and
`ExchangeWsClient` relies on that when it removes the handler of a request whose send threw. `IxWsConnection::send` throws nothing
of its own (`ix::WebSocket::send` reports a failure in the value it returns, and ixwebsocket's sources hold no `throw`), and
`MockWsConnection::send` appends to its log. A transport that
threw after the frame went out could have the answer dispatched before the handler is removed; the comment makes that transport
wrong, not the client.

**What a caller and an adapter are told.** The comments above `execute_async` and `subscribe_async` (`ws_client.hpp`) say that a
request refused by its `to_json()`, whose frame `dump()` cannot write (a string that is not UTF-8), or whose send throws, throws that
exception to the caller and leaves nothing registered, and that a subscription's callback is released with it. The playbook
(`docs/agent-add-exchange.md`, *WebSocket: request types*) gains one sentence under method calls: a request that the venue's docs
forbid may be refused by throwing from `to_json()`, and the client then sends nothing and keeps nothing.

**What a caller sees.** The same exception as before, and nothing left behind. No public declaration and no layout changes; the new
function is private and not virtual.

## Tests

Five, in `tests/unit/test_ws_client.cpp`: a group `RequestThatThrows` after `WsErrorIsolation`, whose venue-free request types
they follow. In the file's anonymous namespace: `ProbeRequest` and `ProbeSubscribe` record the `req_id` the client gave them and
throw from `to_json()` when told to; `ProbeResponse::from_json` counts the answers that reach a handler (a function-local static
counter, as `CallbackProbe`'s are); `probe_identifier` routes `{"id":N}` to request N and `{"route":"probe"}` to the probe's
subscription; `ThrowingSendConnection` is a `MockWsConnection` whose `send` throws. No test asks the client for `pending_`: an entry
is seen by what it does.

| Test | Holds |
|---|---|
| `RefusedByToJsonLeavesNoHandler` | `execute_async` of a refused probe throws `std::invalid_argument` and sends nothing, and a frame with its id reaches no handler; a request made after it is answered (the control) |
| `FrameThatIsNotUtf8LeavesNoHandler` | a probe whose frame holds `"BTC/\xff"`: `json::type_error`, nothing sent, no handler |
| `RefusedSubscribeLeavesNoHandler` | `subscribe_async` of a refused probe sends nothing and releases the callback's capture as it throws; an ack with its id and a push call nothing; a subscribe made after it is acknowledged and its push arrives (the control) |
| `KrakenRefusalLeavesNoSubscription` | Kraken's `ExecutionsSubscribeRequest` with `snapshot`: `std::invalid_argument`, nothing sent, the callback's capture released |
| `SendThatThrowsLeavesNoHandler` | on `ThrowingSendConnection`, `execute_async` and `subscribe_async` throw the transport's `std::runtime_error`; a frame with either id, and a push, reach nothing; the callback's capture is released |

The Kraken test moves its request into `subscribe_async`, as `docs/dev-recipes.md` says of a request with a
`std::optional<std::string>` under GCC 15's TSan.

Prototyped on scratch copies: the five fail against the code at `3a74504` and pass with the change, and the 45 tests already in
the file pass with it.

Mutants, on a scratch copy of the changed code, each test run alone under a watchdog:

| Mutant | Red |
|---|---|
| none (the control) | none |
| `execute_async` registers its handler before it makes the frame | `RefusedByToJsonLeavesNoHandler`, `FrameThatIsNotUtf8LeavesNoHandler` |
| `subscribe_async` registers its handler before it makes the frame | `RefusedSubscribeLeavesNoHandler`, `KrakenRefusalLeavesNoSubscription` |
| `register_and_send` keeps the handler when the send throws | `SendThatThrowsLeavesNoHandler` |

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. The release.** The change adds no public declaration and changes no layout, so on its own it is a patch. `main` carries
  plan common-rest-no-request-templates's break under version 4.0.0, so the next release from `main` is v5.0.0 whatever it carries.
  *Default:* none in this plan; the fix ships in that v5.0.0. *Alternative:* v5.0.0 as the last step of this plan, by
  `docs/dev-recipes.md` "Releasing".
- **D2. A send that throws.** #85 names `to_json()`; the send, which also follows the registration, leaves the same entry (the last
  row of the table). *Default:* closed here, by `register_and_send`'s `catch`, the comment on `IWsConnection::send` and
  `SendThatThrowsLeavesNoHandler`: six lines of code, a comment and a test. *Alternative:* #85's change alone, and an issue for the
  send.
- **D3. Three issues found while measuring.** Each was measured with the scratch harness at `3a74504`. *Default:* Step 0 opens all
  three. *Alternative:* any subset, or none.
  1. *Coinbase stream client: a subscribe whose frame cannot be written leaves its handlers installed.*
     `CoinbaseStreamClient::subscribe_raw` installs its handler under each message type, then dumps the unsubscribe and subscribe
     frames. `subscribe_ticker({"BTC-\xff"}, cb)` throws `json::type_error` and sends nothing, and a ticker frame that arrives later
     calls `cb`. The shape of #85, in an adapter: making both frames before the handlers are installed closes it. Labels `bug`,
     `coinbase`; no milestone, because milestone 7 is `ExchangeWsClient`'s, which Coinbase's client is not. It is
     [#91](https://github.com/tomlin256/cryptocogs/issues/91).
  2. *Common WS client: a send that throws while the backlog is flushed keeps every queued frame, and a reconnect sends the first
     ones again.* `on_open_handler` sends the queued frames and clears the queue after the last; a send that throws leaves the
     queue whole, the frames already sent included, with `connected_` set. With a mock whose second send throws and three requests
     queued, the exception leaves the open callback with one frame sent and three queued; after a close and an open, the first frame
     is sent a second time, and until then the two unsent ones wait while new requests go straight out. `IxWsConnection::send`
     throws nothing of its own, so it takes a caller's own `IWsConnection`. Labels `bug`, `common`; milestone 7 (nothing left behind).
     It is [#92](https://github.com/tomlin256/cryptocogs/issues/92).
  3. *Common WS client: a request that times out leaves its pending entry, and a late subscribe ack installs a callback that no
     handle cancels.* `execute()` and `subscribe()` return "timed out" and leave the handler in `pending_`. `subscribe()` with a
     1 ms timeout returns `ok=false` and an inactive handle; an ack that arrives later installs the callback, which a push then
     calls, and the caller's handle stays inactive. `execute()` leaves its entry the same way. Labels `bug`, `common`; milestone 7.
     It is [#93](https://github.com/tomlin256/cryptocogs/issues/93).

## Steps

### Step 0: the plan and the issues

1. Commit this plan as approved, with the status line saying so. A push that changes only `docs/**` starts no CI run, so run
   `ctest --preset debug-macos-arm64` first.
2. Comment on #85 with this plan's path.
3. Open the issues of D3, and link them from D3.
4. Each text is audited before it is posted.

**Done when:** `test_plan_docs` passes, the commit is pushed, #85 links the plan, and each issue of D3 exists with its labels and
milestone (read back with `gh issue view`) and is linked from here.

### Step 1: the tests, then the change

1. Before the edit, read each checkpoint tree's number of tests with `ctest -N` (`debug-macos-arm64` has 749 today).
2. Add the five tests (*Tests*) and `#include <tuple>` to `tests/unit/test_ws_client.cpp`. Build `test_ws_client` against the code
   as it stands and run it: the five fail, the other 45 pass.
3. Make the change (*The change*) to `ws_client.hpp`, `ws_client.inl`, `src/exchange/common/ws_client.cpp`, `ws.hpp` and
   `docs/agent-add-exchange.md`. The five pass.
4. Run the mutants of *Tests* on a scratch copy, by the global mutation guide, and delete the copy.
5. Build each tree and run its full suite:
   - `debug-macos-arm64`;
   - `bench-macos-arm64` (Debug, with the benchmarks and the clang-tidy gate, as `clang-tidy.yml` builds), with every `clang_tidy_`
     test: `ws.hpp` is read by every unit of every venue's WebSocket code;
   - then, never alongside a Mac build, `release-`, `asan-` and `tsan-linux-arm64` in `ubuntu-dev` with GCC 13 at `-j4`, the
     sanitizer trees with CI's options.
6. Read the diff of each file, commit them by path, `git fetch`, push. The subject is `fix: … (plan common-ws-request-that-throws,
   step 1)`, and the body says `See #85.` (no closing keyword: the issue is closed by hand in Step 2).

**Done when:**
- the five tests fail before the change and pass after it, and the mutants are red as the table says;
- every suite passes, each with its number of tests from item 1 plus five (the gate's units do not change);
- the gate reports nothing in `bench-macos-arm64`;
- the commit is pushed.

### Step 2: the record

1. Write the Outcome below, and the status line.
2. Change the status line of plan kraken-api-as-documented, which says that #85 is open, to say that it is closed.
3. Run `ctest --preset debug-macos-arm64` before pushing, as in Step 0.
4. Post a closing comment on #85 (audited): what changed, what a caller sees, the release (D1), and the issues of D3. Then close
   #85 by hand.

**Done when:** the commit is pushed and #85 is closed.

## Self-review

- **Serialising first changes no frame and no order.** The frame is the same string, made from the same request after the same
  `req_id` assignment, and it is still sent after its handler is registered. A request that throws still uses up an id, as it did.
- **The race the comment on `send` closes.** If a transport threw after its frame went out, the answer could be dispatched before
  `register_and_send` removes the handler; for a subscribe, the callback would then be installed with no handle. No transport in
  the tree does that (the shipped one throws nothing of its own), and the comment makes it the transport's fault. Removing the subscription too
  was not taken: Kraken keys a subscription by its channel, so two subscriptions of one channel share a route key, and the removal
  could take another subscription's callback.
- **An allocation failure.** `insert_or_assign` is strongly exception-safe where `operator[]` then assignment was not. No test
  injects an allocation failure, so that property is held by the standard, not by a test.
- **The frame parameter is a `const std::string&`, not a `std::string_view`.** It goes on to `enqueue_or_send` and to
  `IWsConnection::send`, both of which take a `const std::string&`; a view would copy every outbound frame once more.
  `test_read_only_text` holds only `const char*`.
- **Static state in the tests.** `probe_answers()` is a function-local static, set to 0 by each test that reads it. ctest runs each
  discovered test in a process of its own, and gtest runs a binary's tests one after another.
- **The tests need Kraken.** `test_ws_client.cpp` is built only with `CRYPTOCOGS_BUILD_KRAKEN`, as the client's other tests are.
  Four of the five use no Kraken type.
- **Recompilation.** `ws.hpp` and `ws_client.hpp` are included by every venue's WebSocket code, so each tree compiles most of its
  units again. A Linux build never runs alongside a Mac one.
- **#83.** A request held open for several answers would still register through `register_and_send`; nothing here constrains it.
- **Comments.** They state what the code does; none cites #85 or the plan.
- **`CLAUDE.md` does not change.** The rule is at its declaration and in the playbook; it adds no command or trap.
- **This plan names no plan path that does not exist,** because `test_plan_docs` reads every file for one.
- **Another session's files** may be in the checkout: each commit is by path, after reading the diff of each file. The untracked
  `.DS_Store` is not this plan's.

## Not here

- The three issues of D3: #91, #92 and #93.
- #83, the milestone's other issue.

## Outcome

**Step 0** (`06a2898`). The plan is committed and pushed. The push changes documentation only and starts no CI run, so
`debug-macos-arm64` was built first (it compiled nothing) and its suite run: 749 of 749. #85 has a comment with this plan's path,
what was measured, the change and the release. The issues of D3 are [#91](https://github.com/tomlin256/cryptocogs/issues/91)
(`bug`, `coinbase`, no milestone), [#92](https://github.com/tomlin256/cryptocogs/issues/92) and
[#93](https://github.com/tomlin256/cryptocogs/issues/93) (each `bug`, `common`, milestone 7), all read back with `gh issue view`.
Each text was audited before it was posted.

**Step 1** (`7a70f8e`). Before the edit the five checkpoint trees had 749, 869, 749, 752 and 751 tests, in the order of the table
below. The five tests went in first, and `test_ws_client` was built against the code as it stood: the five failed and the other 45
passed. With the change the 50 pass.

The mutants ran on a scratch copy of the working tree (an `rsync` without the build trees and `.git`, and a `scratch` tree
configured offline: Ninja, Debug, Kraken only). For each, every object of the project's libraries and of `test_ws_client` was
deleted and built again (14 each), and each of the 50 tests ran alone under `timeout 10`:

| Mutant | Red |
|---|---|
| none (the control) | none |
| `execute_async` registers its handler before it makes the frame | `RefusedByToJsonLeavesNoHandler`, `FrameThatIsNotUtf8LeavesNoHandler` |
| `subscribe_async` registers its handler before it makes the frame | `RefusedSubscribeLeavesNoHandler`, `KrakenRefusalLeavesNoSubscription` |
| `register_and_send` keeps the handler when the send throws | `SendThatThrowsLeavesNoHandler` |

As *Tests* predicted. The first try of the second mutant did not apply: its anchor ended mid-line, and the harness's exactly-once
check refused it. It ran again with the whole line. The copy is deleted.

Then each tree was built and its whole suite run:

| Tree | Units compiled | Warnings | Suite |
|---|---|---|---|
| `debug-macos-arm64` (Apple clang 21) | 31, after two builds of `test_ws_client` alone | 0 | 754/754 |
| `bench-macos-arm64`, with the clang-tidy gate | 40 | 0 | 874/874 |
| `release-linux-arm64` (GCC 13.3) | 36 | 0 | 754/754 |
| `asan-linux-arm64` | 36 | 0 | 757/757 |
| `tsan-linux-arm64` | 36 | 0 | 756/756 |

Each suite has its count from before plus the five. `bench-macos-arm64` ran its 874 in one `ctest` call at `-j8`, the gate's 120
among them, and the gate reports nothing. The Linux trees were built at `-j4` after the Mac ones and never alongside them, and the
sanitizer trees ran with CI's options.

The code does what *The change* says. Its comments say a little more: the comments above `execute_async` and `subscribe_async` also
name `execute` and `subscribe`, which call them, and the one above `subscribe_async` also names `route_key()` and
`unsubscribe_json()`, which were already made before the registration.

**Step 2.** This record. Plan kraken-api-as-documented's status line now says that #85 is closed, and that #86, which it also
called open, is closed too. #85 was closed by hand after its closing comment.
