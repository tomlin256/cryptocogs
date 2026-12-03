# A WebSocket request that times out leaves nothing behind

**Status:** Approved as written (2026-12-01), so D1 to D4 stand at their defaults. **Done (2026-12-01).** #93 is closed; #94,
which the work opened, is closed too (plan common-ws-request-the-connection-fails). Released in
[v5.0.0](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.0) (2026-12-03).

Closes [#93](https://github.com/tomlin256/cryptocogs/issues/93).

**Milestone:** Common WS client: every answer delivered, nothing left behind (#93's own).

## Problem

`ExchangeWsClient::execute` and `subscribe` (`include/exchange/common/ws_client.inl`) call `execute_async` / `subscribe_async` and
wait on the future with `wait_for(timeout)`. When the wait times out they return `ok=false` with `"request timed out"` /
`"subscribe timed out"`, and the request's handler stays in `pending_`:

- an answer that arrives later runs it. For `subscribe` the handler installs the callback, which then receives the
  subscription's pushes while the caller holds an inactive handle, whose `cancel()` does nothing;
- an answer that never arrives leaves the entry, and whatever the callback captured, until the client is destroyed. Each
  timeout adds one.

The same happens, from the other side, to an answer that arrives as the wait ends: its handler has been taken from `pending_`
and is still being read when `wait_for` gives up, so the caller is told "timed out" of a request that was answered, and a
subscribe's callback is installed under an inactive handle.

Measured at `909dc0d` with a scratch harness (Apple clang 21, arm64) that reads `pending_` and `subscriptions_`, then with the
change below applied to a scratch copy:

| Call | At `909dc0d` | With the change |
|---|---|---|
| `subscribe(req, cb, 1 ms)`, no acknowledgement | "subscribe timed out", an inactive handle; one entry left, and the callback's capture alive | the same result; no entry; the capture released |
| then an acknowledgement with its id, then a push | the acknowledgement installs the callback and the push calls it; the handle stays inactive, and after its `cancel()` a second push calls the callback again | neither reaches anything |
| `execute(req, 1 ms)`, no answer, then the answer | one entry left; the answer runs the handler | no entry; the answer reaches nothing |
| 1000 × `execute(req, 0 ms)`, never answered | 1000 entries | none |
| `execute(req, 0 ms)` whose answer has been taken from `pending_` and is still being read when the wait ends | "request timed out" | the answer |
| `subscribe(req, cb, 0 ms)`, the same with its acknowledgement | "subscribe timed out" and an inactive handle; the acknowledgement then installs the callback, and a push calls it | the acknowledgement and an active handle; the push calls the callback |

In the last two rows the transport's `send` hands the frame to a second thread that answers it, and returns once that thread has
taken the handler and is held in the answer's `from_json`; the hold ends 200 ms later.

## The change

In `common/` only: `ws_client.hpp`, `ws_client.inl` and `src/exchange/common/ws_client.cpp`. No adapter changes, no public
declaration changes, and no class gains or loses a data member.

**The wait and the giving up are one hold of the lock.** `execute` and `subscribe` no longer wait on the future. Each makes a
`std::condition_variable` and waits on it, under `pending_mu_`, until its handler is no longer in `pending_` or the timeout
ends; the handler notifies it as it starts. When the wait ends with the handler still there, it is removed under the same hold
of the lock, under which `on_raw_message` takes a handler, so an answer either took the handler before or finds nothing after:

```cpp
// src/exchange/common/ws_client.cpp
bool ExchangeWsClient::answered_within(const int64_t id,
                                       std::condition_variable& wake,
                                       const std::chrono::milliseconds timeout) {
    const std::string key = pending_key(id);
    // Destroyed when this function returns, after the lock is released: what a
    // subscription's callback captured is the caller's, and its destructor may
    // use this client.
    std::function<void(const json&)> given_up;
    {
        std::unique_lock<std::mutex> lk(pending_mu_);
        if (wake.wait_for(lk, timeout, [&] { return !pending_.contains(key); }))
            return true;
        // The handler is there: the wait's last look found it under this hold.
        const auto it = pending_.find(key);
        given_up      = std::move(it->second);
        pending_.erase(it);
    }
    return false;
}

// ws_client.inl
template<typename Req>
WsResponse<typename Req::response_type>
ExchangeWsClient::execute(Req req, std::chrono::milliseconds timeout) {
    const auto wake = std::make_shared<std::condition_variable>();
    auto       sent = send_request(std::move(req), wake);
    if (!answered_within(sent.id, *wake, timeout)) {
        WsResponse<typename Req::response_type> err;
        err.ok    = false;
        err.error = "request timed out";
        return err;
    }
    return sent.future.get();
}
```

`subscribe` is the same with `send_subscribe`, `"subscribe timed out"` and an inactive handle.

**The id comes out with the future.** The bodies of `execute_async` and `subscribe_async` become two private templates,
`send_request` and `send_subscribe`, changed only in that they take a `std::shared_ptr<std::condition_variable> wake`, pass it to
`register_and_send`, and return a `Sent<Answer>`: the request's id and its future. `execute_async` becomes
`return send_request(std::move(req), nullptr).future;`, and `subscribe_async` its twin. The handlers `on_answer` and `on_ack` do
not change.

**The handler wakes the waiter.** `register_and_send` takes `wake` and, when it is not null, wraps the handler in one that
notifies it first:

```cpp
void ExchangeWsClient::register_and_send(const int64_t id,
                                         std::function<void(const json&)> handler,
                                         const std::string& frame,
                                         std::shared_ptr<std::condition_variable> wake) {
    if (wake) {
        handler = [wake = std::move(wake), answer = std::move(handler)](const json& j) {
            wake->notify_one();
            answer(j);
        };
    }
    const std::string key = pending_key(id);
    // ... as it is: register, then send, and remove the handler again if the send throws
}
```

The key, the id in decimal, is made for `register_and_send` and `answered_within` by one function of the file, `pending_key`, in
an anonymous namespace; the comment that `register_and_send` carries about the key moves to it. `on_raw_message` does not change.

**What a caller is told.** The comments above `execute_async` and `subscribe_async` (`ws_client.hpp`) gain:

```cpp
    // execute waits up to timeout for the answer to arrive. When it has, execute
    // returns it, waiting if need be for it to be read. When it has not, execute
    // returns ok=false with "request timed out" and gives the request up: an
    // answer that arrives later reaches no handler.

    // subscribe waits up to timeout for the acknowledgement to arrive. When it
    // has, subscribe returns it, waiting if need be for it to be read, with an
    // active handle when it accepts the subscription. When it has not,
    // subscribe returns ok=false with "subscribe timed out" and an inactive
    // handle, and gives the request up: the callback is released with what it
    // captured and never called, and an acknowledgement that arrives later
    // installs nothing. The venue may still make the subscription. Nothing here
    // unsubscribes it, so it lasts until the connection closes, and its pushes
    // reach whichever callback holds its route key, if any.
```

The private declarations (`Sent`, `send_request`, `send_subscribe`, `register_and_send`'s new parameter, `answered_within`) each
say what they do, as the code above does.

**What a caller sees.** A timeout returns what it returned before; then a later answer reaches nothing, and the callback of a
subscribe that timed out has been released before `subscribe` returns. An answer that has arrived when the wait ends is
returned, where "timed out" was. `execute_async`, `subscribe_async`, the dispatch and every adapter behave as they did.

**What it costs.** Release `-O2`, Apple clang 21, arm64; each figure the median of seven repetitions of 200 000, over three
runs:

| Path | At `909dc0d` | With the change |
|---|---|---|
| `execute_async`, its answer and `get()` | 678–688 ns | 690–696 ns |
| the same, with one thread blocked in `execute` | 675–686 ns | 689–703 ns |
| the same, with four | 692–699 ns | 704–741 ns |
| `execute` whose answer arrives inside the send | 515–538 ns | 587–606 ns |

No handler of `execute_async` or `subscribe_async` notifies anything, and a waiting `execute` is woken only by its own answer.
`execute` pays for a condition variable, the handler's wrapper and one more hold of `pending_mu_`: 49–81 ns a call.

## Tests

Five, in `tests/unit/test_ws_client.cpp`: a group `RequestThatTimesOut` after `RequestThatThrows`, whose probe types they use
(`ProbeRequest`, `ProbeSubscribe`, `probe_identifier`, `answer_to`, `probe_push`, `probe_answers()`). A timeout of 0 ms ends the
wait at once, so no test waits on the clock. Three helpers join the file's anonymous namespace:

- `AnswerInSendConnection`: a `MockWsConnection` that answers each request inside its `send`, before the client waits;
- `RequestOnDestruction`: makes a request of the client when it is destroyed, and sets a flag the test reads if that throws (a
  destructor must not throw);
- `LargeCallback`: a subscription callback that holds a `RequestOnDestruction`, padded past the buffer inside `std::function`.
  libc++ copies a callable that fits that buffer when the `std::function` is moved, so a small callback leaves a copy in each
  moved-from parameter of the call, and the last copy dies as `subscribe` returns, after the lock, wherever the handler was
  destroyed. Measured: with a 16-byte lambda the mutant below that destroys the handler under the lock passed.

| Test | Holds |
|---|---|
| `LateAnswerReachesNoHandler` | `execute(req, 0 ms)` returns "request timed out" with the frame sent, and the answer that then arrives reaches no handler; a request made after it is answered |
| `LateAckInstallsNothing` | `subscribe(req, cb, 0 ms)` returns "subscribe timed out" and an inactive handle, with the callback's capture released; an acknowledgement and a push that then arrive reach nothing; a subscribe made after it is acknowledged and its push arrives |
| `AnswerThatHasArrivedIsReturned` | on `AnswerInSendConnection`, `execute(req, 0 ms)` returns the answer, and `subscribe(req, cb, 0 ms)` the acknowledgement and an active handle, whose push reaches the callback |
| `AnswerEndsTheWait` | `execute` and `subscribe`, given an hour and answered from a second thread once each frame is sent (`wait_for_sent`), return at once: a wait that only its timeout ended would outlast the test preset's 120 s |
| `ReleasedCallbackMayUseTheClient` | a subscribe that times out with a `LargeCallback` releases it after the lock: its `RequestOnDestruction` makes its request, which is sent |

Prototyped on a scratch copy. Against the code at `909dc0d`, `LateAnswerReachesNoHandler`, `LateAckInstallsNothing` and
`ReleasedCallbackMayUseTheClient` fail, and the other two pass: they hold what the change must keep. With the change the file's
55 tests pass, with Apple clang 21 and with GCC 13 under AddressSanitizer (`detect_leaks=1`, in `ubuntu-dev`), and a Kraken-only
tree with the clang-tidy gate passes all 490 of its tests, the gate's 62 among them, and builds with no warning. That tree is
outside the copy: a tree inside it whose name does not start with `build` is read by the checks that read every file of the
checkout, and under `ctest -j8` four of them failed on other tests' temporary files.

Mutants, on the scratch copy, each test run alone under `timeout 10` (124 is a hang):

| Mutant | Red |
|---|---|
| none (the control) | none |
| `answered_within` keeps the handler of a request that times out | `LateAnswerReachesNoHandler`, `LateAckInstallsNothing`, `ReleasedCallbackMayUseTheClient` |
| `answered_within` destroys that handler while it holds `pending_mu_` | `ReleasedCallbackMayUseTheClient` (124) |
| the handler that `register_and_send` wraps does not notify `wake` | `AnswerEndsTheWait` (124) |
| `execute` registers its request without `wake` | `AnswerEndsTheWait` (124) |
| `subscribe` registers its request without `wake` | `AnswerEndsTheWait` (124) |
| a wait of 0 ms gives up without looking whether an answer took the handler | `AnswerThatHasArrivedIsReturned` |
| `answered_within` lets go of the lock between the wait's last look and the removal | none |

The last mutant reopens the race that the lock closes: an answer taken in that instant leaves `find` with no entry. No test
reaches the instant, because no test can stop a thread between two statements of the client without a hook in it; what holds
the property is the code's shape, which the comment on `answered_within` states.

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. The release.** No public declaration and no layout changes, and the one function whose signature changes,
  `register_and_send`, is private and came after v4.0.0, so on its own the change is a patch. `execute` and `subscribe` are
  templates, so a caller has the fix once it is compiled against the new headers. `main` already carries plan
  common-rest-no-request-templates's break under version 4.0.0, so the next release from it is v5.0.0 whatever it carries.
  *Default:* no release in this plan; the fix ships in that v5.0.0. *Alternative:* v5.0.0 as the last step of this plan, by
  `docs/dev-recipes.md` "Releasing".
- **D2. How the wait ends.** #93 asks only that the entry go when the wait times out. Waiting on the future as now, and then
  taking `pending_mu_` to remove the entry if it is still there or `get()` the answer if it is not, is also correct and costs
  no condition variable; but its branch in which the answer took the handler between the two is reached only by a race, so no
  test holds it, and a mutant that drops the branch returns "timed out" of an answered request and leaves a subscribe's callback
  installed under an inactive handle (the last two rows of *Problem*). *Default:* the per-call condition variable of *The
  change*: 49–81 ns a call of `execute` or `subscribe`, nothing on the asynchronous path, and every branch held by a test.
  *Alternative:* the future's wait, then the removal. One condition variable in the client, notified by `on_raw_message` for
  every answer, was measured (one run) and not taken: it adds 31 ns to every answer, and it wakes every waiting `execute` on
  each, which took an asynchronous round trip from 692 to 1551 ns with one waiter and from 701 to 5340 ns with four.
- **D3. An acknowledgement that arrives after the caller gave up.** #93 leaves this to the plan. With the change it reaches
  nothing, so the venue may hold a subscription that nobody has a handle for: it lasts until the connection closes, and its
  pushes reach whichever callback holds its route key, if any. *Default:* that, as the comment above `subscribe` says.
  *Alternative:* keep a record of each subscribe that timed out, and send its unsubscribe frame when a late acknowledgement
  accepts it. Its costs: the record waits for an answer that may never come, which is the entry this plan removes, smaller;
  and an unsubscribe frame names a subscription by its parameters, not by the request, so on a venue that keeps one
  subscription for a repeated subscribe it would also end the one the caller has made since with the same parameters, whose
  handle stays active.
- **D4. An issue found while measuring.** *Default:* Step 0 opens it. *Alternative:* no issue.
  *Common WS client: a request in flight when the connection closes is never answered, and its entry stays.* Measured at
  `909dc0d` with the harness: after `execute_async` and a close, the entry stays and the future is not ready, and an open
  changes neither. `execute` and `subscribe` wait out their timeout (with this plan, then give the request up); a caller of
  `execute_async` or `subscribe_async` that does not time its own wait waits for ever, and the entry and what its callback
  captured stay until the client is destroyed. **A fix** resolves each pending request to `ok=false` when the connection closes
  and removes its entry; a test closes the mock with a request pending and holds that its future is ready and that an answer
  sent after a reopen reaches nothing. Labels `bug`, `common`; milestone 7 (nothing left behind). It is
  [#94](https://github.com/tomlin256/cryptocogs/issues/94).

## Steps

### Step 0: the plan and the issue

1. Commit this plan as approved, with the status line saying so. A push that changes only `docs/**` starts no CI run, so run
   `ctest --preset debug-macos-arm64` first.
2. Comment on #93 with this plan's path.
3. Open the issue of D4, and link it from D4.
4. Each text is audited (`check_public_leaks.py --tree`) before it is posted.

**Done when:** `test_plan_docs` passes, the commit is pushed, #93 links the plan, and the issue of D4 exists with its labels and
milestone (read back with `gh issue view`) and is linked from here.

### Step 1: the tests, then the change

1. Before the edit, read each checkpoint tree's number of tests with `ctest -N` (`debug-macos-arm64` has 754 today).
2. Add the five tests and their helpers (*Tests*), and `<array>` and `<cstdint>`, to `tests/unit/test_ws_client.cpp`. Build
   `test_ws_client` against the code as it stands and run it: three fail as *Tests* says, the other 52 pass.
3. Make the change (*The change*) to `ws_client.hpp`, `ws_client.inl` and `src/exchange/common/ws_client.cpp`. The 55 pass.
4. Run the mutants of *Tests* on a scratch copy, by the global mutation guide, and delete the copy.
5. Build each tree and run its full suite:
   - `debug-macos-arm64`;
   - `bench-macos-arm64` (Debug, with the benchmarks and the clang-tidy gate, as `clang-tidy.yml` builds), with every
     `clang_tidy_` test: `ws_client.hpp` is read by every unit of every venue's WebSocket code;
   - then, never alongside a Mac build, `release-`, `asan-` and `tsan-linux-arm64` in `ubuntu-dev` with GCC 13 at `-j4`, the
     sanitizer trees with CI's options.
6. Read the diff of each file, commit them by path, `git fetch`, push. The subject is `fix: a WebSocket request that times out
   leaves nothing registered (plan common-ws-request-that-times-out, step 1)`, and the body says `See #93.` (no closing keyword:
   the issue is closed by hand in Step 2).

**Done when:**
- the three tests fail before the change and all five pass after it, and the mutants are red as the table says;
- every suite passes, each with its number of tests from item 1 plus five (the gate's units do not change);
- the gate reports nothing in `bench-macos-arm64`;
- the commit is pushed.

### Step 2: the record

1. Write the Outcome below, and the status line.
2. Run `ctest --preset debug-macos-arm64` before pushing, as in Step 0.
3. Post a closing comment on #93 (audited): what changed, what a caller sees, the release (D1), the answer to D3, and the issue
   of D4. Then close #93 by hand.

**Done when:** the commit is pushed and #93 is closed.

## Self-review

- **A call that does not time out is unchanged**, but for where `execute` and `subscribe` wait: on their condition variable
  until the handler is taken, then on the future. The frame, its id and the order of registration and send are as they were.
- **`execute` can return after its timeout.** An answer taken before the wait's last look is returned, so the call lasts as long
  as the answer takes to be read (a `from_json`, and for a subscribe the callback's installation) past the timeout. Before, it
  said "timed out" at the deadline and the answer went to no one.
- **Locks.** `answered_within` holds `pending_mu_` while it looks and while it removes, never while it waits; `on_raw_message`
  takes it, as before, only to find and remove a handler. No lock is added and no order between locks changes. The handler
  notifies outside the lock. A notify sent before `execute` starts to wait is not lost: its first look, under the lock, finds
  the handler gone.
- **A callback destroyed on the caller's thread.** The handler of a subscribe that timed out is destroyed by `answered_within`
  after the lock is released, so a capture whose destructor uses the client (one that cancels its orders, say) does not
  deadlock. The other removals of a handler already destroy it outside the lock (`on_raw_message`) or while the call still holds
  its own reference to the callback (`register_and_send`'s `catch`).
- **`execute` called from a callback on the receive thread** waits out its timeout, since no answer can be dispatched while that
  thread waits; it then gives the request up, where it used to leave it.
- **#83.** A request held open for several answers would leave its handler in `pending_` after the first, so its `execute` would
  wait for "an answer has arrived" rather than "the handler is gone"; that plan changes the predicate, and nothing here prevents
  it.
- **#92.** The flush of the queue does not change. A request queued before the open has its handler registered before it is
  queued, so `execute` waits on it the same way.
- **The tests need Kraken.** `test_ws_client.cpp` is built only with `CRYPTOCOGS_BUILD_KRAKEN`, as the client's other tests are;
  the five use no Kraken type.
- **GCC 15.** CI's compiler is GCC 15.2, and its first build of this code under ThreadSanitizer is the nightly sanitizers run.
  The tests hold no Kraken request, the type that `docs/dev-recipes.md` says GCC 15 misreads there; a red run there is a patch.
- **Recompilation.** `ws_client.hpp` is included by every venue's WebSocket code, so each tree compiles most of its units again.
  A Linux build never runs alongside a Mac one.
- **Comments.** They state what the code does; none cites #93 or the plan.
- **`CLAUDE.md` does not change.** The behaviour is said at its declaration; it adds no rule, command or trap.
- **This plan names no plan path that does not exist,** because `test_plan_docs` reads every file for one.
- **Another session's files** may be in the checkout: each commit is by path, after reading the diff of each file. The untracked
  `.DS_Store` is not this plan's.

## Not here

- #94, the issue of D4.
- #83 and #92, the milestone's other issues.

## Outcome

**Step 0** (`4df1907`). The plan is committed and pushed. The push changes documentation only and starts no CI run, so
`debug-macos-arm64` was built first (it compiled nothing) and its suite run: 754 of 754. #93 has a comment with this plan's path,
what was measured, the change, the answer to D3 and the release. The issue of D4 is
[#94](https://github.com/tomlin256/cryptocogs/issues/94) (`bug`, `common`, milestone 7), read back with `gh issue view`. Each
text was audited before it was posted.

**Step 1** (`5a1502f`). Before the edit the five checkpoint trees had 754, 874, 754, 757 and 756 tests, in the order of the table
below. The five tests went in first, and `test_ws_client` was built against the code as it stood: `LateAnswerReachesNoHandler`,
`LateAckInstallsNothing` and `ReleasedCallbackMayUseTheClient` failed, and the other 52 passed. With the change the 55 pass.

The mutants ran on the scratch copy made for the prototype, checked file by file against the working tree first (every tracked
file the same, but for this plan, which the copy lacked), with a Ninja, Debug, Kraken-only tree outside the copy, configured
offline. For each mutant every object of the project's libraries and of `test_ws_client` was deleted and built again (14 each),
and each of the 55 tests ran alone under `timeout 10`. Each mutant was red on exactly the tests that the table in *Tests* names,
and the last on none. The copy, its tree and the prototype's copy in `ubuntu-dev` are deleted.

Then each tree was built and its whole suite run:

| Tree | Units compiled | Warnings | Suite |
|---|---|---|---|
| `debug-macos-arm64` (Apple clang 21) | 23: 1 with the tests, 4 when `test_ws_client` was built with the change, 18 for the rest | 0 | 759/759 |
| `bench-macos-arm64`, with the clang-tidy gate | 25 | 0 | 879/879 |
| `release-linux-arm64` (GCC 13.3) | 22 | 0 | 759/759 |
| `asan-linux-arm64` | 22 | 0 | 762/762 |
| `tsan-linux-arm64` | 22 | 0 | 761/761 |

Each suite has its count from before plus the five. `bench-macos-arm64` ran its 879 in one `ctest` call at `-j8`, the gate's 120
among them, and the gate reports nothing. The Linux trees were built at `-j4` after the Mac ones and never alongside them, and
the sanitizer trees ran with CI's options.

**Step 2.** This record. #93 was closed by hand after its closing comment, which says what changed, what a caller sees, the
answer to D3, the release and #94. Not in the plan's list: the status line of plan common-ws-request-that-throws, which said
that #93 is open, now says that it is closed.

Left for later: the CI runs on `5a1502f`, which were in progress when this was written, and the nightly sanitizers run, the
first build of this code with GCC 15 under ThreadSanitizer.
