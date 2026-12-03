# A Coinbase subscribe that throws leaves each message type's callback as it was

**Status:** Approved as written (2026-12-02), so D1 to D3 stand at their defaults. **Done (2026-12-02).** #91 is closed. Of the
issues the work opened, #96 is closed (plan ws-callback-destroyed-under-the-lock), and #99 and #100 are open. Released in
[v5.0.0](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.0) (2026-12-03).

Closes [#91](https://github.com/tomlin256/cryptocogs/issues/91).

**Milestone:** none, as #91 has none: milestone 7 is `ExchangeWsClient`'s, which `CoinbaseStreamClient` is not.

## Problem

`CoinbaseStreamClient::subscribe_raw` (`src/coinbase/ws_streams.cpp`) installs `raw_handler` under each of the subscription's
message types, and only then makes the unsubscribe frame (`unsub.dump()`, which the handle keeps) and the subscribe frame
(`sub.dump()`), and sends the latter. When a `dump()` throws (a string that is not UTF-8) or the send throws, the exception
reaches the caller and no handle is returned, but the handlers stay installed:

- a frame of one of those types that arrives later calls the caller's callback, and the handler keeps what the callback captured
  until the channel is subscribed again or the client is destroyed;
- a re-subscribe of a channel has replaced the previous subscription's callback by the time it throws, so the previous
  subscription, whose handle is still active, receives nothing more.

Two more defects sit on the same lines, and the change below closes both:

- `handlers_[t] = raw_handler` destroys the callback that a re-subscribe replaces while `mu_` is held, so a capture whose
  destructor uses the client deadlocks;
- `on_raw_message` copies the handler out of `handlers_` for every frame and calls the copy, so state that a callback keeps does
  not persist from one frame to the next (a counter in a `mutable` lambda reads 1 on every frame), and each frame copies what the
  callback captured.

A fix that installs first and puts back what it replaced when the send throws is not enough on its own: with two subscribes of
one type under way at once, the restores can run in an order that puts a failed callback back. An independent review of a first
prototype showed it (A installed; B installed, saving A; C installed, saving B; B's send throws and leaves the type, which holds
C; C's send throws and puts back B).

Measured at `74af164` with the tests below (Apple clang 21, arm64), then with the change:

| Call | At `74af164` | With the change |
|---|---|---|
| `subscribe_ticker({"BTC-\xff"}, cb)`, connection open | `json::type_error`, nothing sent; the callback's capture alive, and a ticker frame calls `cb` | the same exception, nothing sent; the capture released; the frame reaches nothing |
| `subscribe_user` with an `api_key` that is not UTF-8 (the unsubscribe frame can be made, the subscribe frame cannot) | `json::type_error`, nothing sent; the capture alive; a `received` and a `done` frame call `cb` twice | released; neither frame reaches it |
| `subscribe_level2` whose send throws | the transport's exception; the capture alive; a snapshot and an update call the callbacks twice | released; neither reaches them |
| a ticker re-subscribe whose send throws, after one that was sent | the next ticker frame reaches the failed subscribe's callback, and not the previous one's | it reaches the previous one's, and not the failed one's |
| two and three concurrent ticker subscribes over an existing one, in every order of ending, each send going through or throwing (56 cases) | 28 cases end wrong | each ends as if the subscribes that threw had never been made |
| a re-subscribe that replaces a callback whose capture subscribes on the client in its destructor | deadlock under `mu_` (killed by `timeout 10`) | the destructor's subscribe is sent |
| a `mutable` counter in a matches callback, over three frames | 1, 1, 1 | 1, 2, 3 |

## The change

In `include/exchange/coinbase/ws_streams.hpp` and `src/coinbase/ws_streams.cpp` only. No public declaration changes.

**Everything that can be refused is made first.** The handle, which carries the unsubscribe frame, and the subscribe frame are
made before anything is installed, so a subscribe whose frame `dump()` cannot write installs nothing.

**Each type keeps the handlers of the subscribes that are still in play, in the order they were installed.** `handlers_` maps
each message type to a `std::list<std::shared_ptr<const RawHandler>>`, oldest first; a type's frames go to the last. A subscribe
makes one shared handler from `raw_handler` (taken by value and moved), which each of its types points at, where it copied the
`std::function` into each:

```cpp
    const auto handler = std::make_shared<const RawHandler>(std::move(raw_handler));
    try {
        {
            const std::lock_guard<std::mutex> lk(mu_);
            for (const auto& t : message_types) {
                // A type's list is made with the handler in it, so no list is empty.
                const auto [it, inserted] = handlers_.try_emplace(t, std::size_t{1}, handler);
                if (!inserted)
                    it->second.push_back(handler);
            }
        }
        enqueue_or_send(sub_frame);
    } catch (...) {
        // Takes this subscribe's handler out of each type, wherever it is in
        // the type's list, and nothing else: whatever other subscribes and
        // cancel() did in the meantime stands. A type left with no handler is
        // erased.
        const std::lock_guard<std::mutex> lk(mu_);
        for (const auto& t : message_types) {
            const auto it = handlers_.find(t);
            if (it == handlers_.end())
                continue;
            it->second.remove(handler);
            if (it->second.empty())
                handlers_.erase(it);
        }
        throw;
    }

    // The handlers installed before this one, which it replaces.
    std::list<RawHandlerPtr> replaced;
    {
        const std::lock_guard<std::mutex> lk(mu_);
        for (const auto& t : message_types) {
            const auto it = handlers_.find(t);
            if (it == handlers_.end())
                continue;                          // a cancel() erased the type
            auto& installed = it->second;
            const auto own = std::find(installed.begin(), installed.end(), handler);
            if (own != installed.end())            // else a later subscribe replaced it, or a cancel() erased it
                replaced.splice(replaced.end(), installed, installed.begin(), own);
        }
    }
    return handle;
```

A subscribe that throws takes out only its own handler, so nothing is ever put back, and the type holds what the subscribes that
did not throw left there, in their order: the last installed of those that returned, or the one before them all. One that
returns drops the handlers installed before its own, which it replaces. `handler` and `replaced` are locals, destroyed after `mu_`
is released, so the destructor of what a replaced or released callback captured may use the client. No list is empty, and when
no subscribe is under way each holds one handler. The installation is inside the `try`: a `std::bad_alloc` while installing is
undone too.

**Dispatch.** `on_raw_message` copies the last handler's `shared_ptr` under `mu_` and calls `(*handler)(j)` outside it, where it
copied the `std::function`. The callback is one object for all of a subscription's frames and types.

**`cancel()` is unchanged**, and still destroys the callbacks it removes while it holds `mu_` (D3's third issue). Its declaration
says so: what they captured must not use the client in its destructor. Once that issue exists, the comment cites it.

**What a caller is told.** A comment above the typed `subscribe_*` declarations:

```cpp
    // Every subscribe_* (subscribe_user too) installs its callback under its
    // channel's message types, replacing what a type held, and sends the
    // subscribe frame, or queues it until the open. The callback is one object
    // for all of the subscription's frames and message types, so state that it
    // keeps persists from frame to frame: a counter in a mutable lambda counts
    // 1, 2, 3.
    //
    // A subscribe that throws returns no handle: json::type_error when a frame
    // cannot be made (a string that is not UTF-8), or whatever the transport's
    // send threw. Each of its message types is then left as if the subscribe
    // had never been made, whatever other subscribes (nested or concurrent) and
    // cancel() did in the meantime, and its own callback is released with what
    // it captured. A callback that a subscribe replaces or releases is
    // destroyed after the client's lock is released, so the destructor of what
    // it captured may use the client.
```

`subscribe_raw` and `handlers_` say the same of the private function and the member.

**What a caller sees.** A subscribe that succeeds sends the same frames, in the same order, and returns the same handle; while it
is under way the type's frames go to its callback, as before. One that throws throws the same exception, and every message type is
left as if it had never been made. The callback a re-subscribe replaces is destroyed after the lock. A callback's state persists
from frame to frame.

**What it costs.** Release, Apple clang 21, arm64, 7 repetitions a run, the binaries run in turn, two sets of three runs:

| Path | At `74af164` | With the change |
|---|---|---|
| `BM_OnRawMessage_TickerPush` (`tests/benchmarks/bench_coinbase_ws.cpp`), medians | 2259–2320 ns | 2215–2245 ns |
| a ticker re-subscribe on an open client whose send does nothing (a scratch benchmark) | 953–994 ns | 984–1032 ns |
| the same on the full channel (six types) | 1058–1103 ns | 1104–1152 ns |

A dispatch is 20 to 80 ns faster: it copies a `shared_ptr` where it copied a `std::function` whose callable, the typed wrapper
around the caller's `std::function`, does not fit the function's buffer. A subscribe takes `mu_` a second time to drop what it
replaces: up to about 70 ns on a microsecond.

## Tests

Fourteen, in `tests/unit/test_coinbase_ws_client.cpp`, after the existing tests: a group `CoinbaseSubscribeThatThrows`, a group
`CoinbaseConcurrentSubscribes`, and two in `CoinbaseWsClient`, which are about a subscribe that succeeds. Helpers in the file's
anonymous namespace:

- `FailingSendConnection`: a `MockWsConnection` whose next send, once `fail_next_send()` has armed it, throws instead of
  sending, after running the action given to it, which may call back into the client;
- `GatedConnection`: each of the next *n* sends stops at a gate of its own until the test opens it to go through or to throw,
  and tells the test when it has arrived (condition variables, no sleeps);
- `run_concurrent`: subscribes to ticker, then makes more ticker subscribes, each on a thread of its own, started once the one
  before has stopped in its send, so they are installed in order; optionally cancels the first; opens the gates in a given order,
  joining each thread before the next; and injects one ticker frame. It reports, for every subscribe, whether it threw, the
  frames its callback received, and whether what its callback captured was released;
- `SubscribeOnDestruction` and `LargeCallback`: a ticker callback, padded past the buffer inside `std::function` (80 bytes,
  against 24 in libc++ and 16 in libstdc++), whose capture subscribes on the client when it is destroyed.

| Test | Holds | At `74af164` |
|---|---|---|
| `CoinbaseSubscribeThatThrows.ProductIdThatIsNotUtf8LeavesNoCallback` | `json::type_error`, nothing sent (connection open), the capture released, a later ticker frame reaches nothing | fails |
| `.CredentialThatIsNotUtf8LeavesNoCallback` | the user channel with an `api_key` that is not UTF-8: the unsubscribe frame can be made and the subscribe frame cannot; then the same | fails |
| `.SendThatThrowsLeavesNoCallback` | a level2 subscribe whose send throws: the transport's exception, the capture released, a snapshot and an update reach nothing | fails |
| `.FailedResubscribeKeepsThePreviousCallback` | after a ticker re-subscribe whose send throws, the previous subscription's callback receives the next frame and the failed one's does not | fails |
| `.NestedSubscribeDuringTheSendStands` | the send makes a nested subscribe of the same type, then throws: the next frame reaches only the nested subscribe's callback | passes |
| `.CancelDuringTheSendStands` | the send cancels the previous subscription, then throws: the type stays empty, the unsubscribe is sent, the next frame reaches nothing | passes |
| `.ReleasedCallbackMayUseTheClient` | a subscribe whose send throws, with a `LargeCallback`: released after the lock; its destructor's heartbeat subscribe is sent | fails |
| `CoinbaseConcurrentSubscribes.FrameDuringTheSendReachesTheNewCallback` | while a re-subscribe is stopped in its send, and after it returns, the type's frames reach its callback, not the replaced one | passes |
| `.BothThrowEarlierFirst` | two ticker subscribes over an existing one, both stopped in their sends; the earlier throws first, then the later: the existing callback alone receives the next frame, and both failed callbacks are released | fails |
| `.BothThrowLaterFirst` | the same, the later throwing first | fails |
| `.CancelWhileBothAreStoppedStands` | the existing subscription cancelled while both are stopped, in both orders: the type keeps no callback, and every callback is released | passes |
| `.EveryOrderEndsAsIfTheFailedOnesWereNeverMade` | two and three subscribes, every order of ending, every combination of going through and throwing (56 cases): only the last installed of those that went through, or the existing one if none did, receives the next frame, and every other callback is released | fails: 28 of 56 cases |
| `CoinbaseWsClient.ReplacedCallbackMayUseTheClient` | a re-subscribe that succeeds destroys the `LargeCallback` it replaces after the lock: the destructor's subscribe is the third frame sent | hangs (124) |
| `CoinbaseWsClient.CallbackKeepsItsStateFromFrameToFrame` | a `mutable` counter in a matches callback counts a match, a last_match and a match as 1, 2, 3 | fails: 1, 1, 1 |

The four that pass at `74af164` hold what the change must keep.

Prototyped on a worktree made from `74af164`: with the change the file's 27 tests pass, and a Coinbase-only `debug-macos-arm64`
tree passes all 202 of its tests (188 before), builds 79 objects with no warning, and with the clang-tidy gate passes 239, the
gate's 37 among them, with no finding. Coinbase-only trees under ThreadSanitizer and under AddressSanitizer and UBSan pass the
file, its new groups repeated five times, with no report.

Mutants, on a scratch copy of the change (a Ninja, Debug, Coinbase-only tree), each of the binary's 27 tests run alone under
`timeout 10`; each mutant compiled two objects with no warning:

| Mutant | Red |
|---|---|
| none (the control) | none |
| the first prototype's restore: each type gets back what the subscribe saved, whatever has become of it | `BothThrowEarlierFirst`, `EveryOrderEndsAsIfTheFailedOnesWereNeverMade` |
| no rollback | `SendThatThrowsLeavesNoCallback`, `FailedResubscribeKeepsThePreviousCallback`, `ReleasedCallbackMayUseTheClient`, `BothThrowEarlierFirst`, `BothThrowLaterFirst`, `EveryOrder…` |
| the rollback takes out the last handler, whoever's it is | `NestedSubscribeDuringTheSendStands`, `EveryOrder…` |
| the rollback takes out everything from its own handler to the end | `EveryOrder…` |
| the rollback covers the first type only | `SendThatThrowsLeavesNoCallback` |
| the rollback erases the type, whatever it holds | `FailedResubscribeKeepsThePreviousCallback`, `NestedSubscribeDuringTheSendStands`, both `BothThrow…`, `EveryOrder…` |
| a subscribe that returns drops nothing | `ReplacedCallbackMayUseTheClient`, `EveryOrder…` |
| it keeps only the last handler | `EveryOrder…` |
| it drops the handlers before where its own would be, without finding its own | `EveryOrder…` (a crash: it empties a list, whose `back()` dispatch then reads) |
| the released handler is destroyed under `mu_` | `ReleasedCallbackMayUseTheClient` (124) |
| the replaced handlers are destroyed under `mu_` | `CoinbaseWsClient.ReplacedCallbackMayUseTheClient` (124) |
| dispatch calls a copy of the handler | `CallbackKeepsItsStateFromFrameToFrame` |
| dispatch reads the first handler, not the last | `FrameDuringTheSendReachesTheNewCallback` |
| the subscribe frame is made after the installation, inside the `try` | none |
| the same, with no rollback | `CredentialThatIsNotUtf8LeavesNoCallback` and the tests of "no rollback" |
| the handle (and the unsubscribe frame) is made after the installation | none |
| the installation is outside the `try` | none |

Three rows are red on nothing, and why:
- *The subscribe frame made after the installation:* the rollback undoes it. What making the frame first still buys is a shorter
  window: between the installation and the rollback, a frame dispatched on the receive thread reaches the failed subscribe's
  callback. No test can stop a thread there without a hook in the client; the row below it shows that
  `CredentialThatIsNotUtf8LeavesNoCallback` holds the frame's place wherever the rollback does not cover it.
- *The unsubscribe frame made after the installation:* every string of the unsubscribe frame is also in the subscribe frame, so
  when the subscribe frame has been made the unsubscribe frame cannot fail, and where it is made cannot be seen.
- *The installation outside the `try`:* no test can make the installation throw; the code's shape holds it.

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. The release.** No public declaration changes. Two private ones do: `handlers_` maps each type to a list of
  `shared_ptr`s where it held a `std::function` (`sizeof(std::unordered_map)` does not depend on its mapped type, so the class's
  size does not change), and `subscribe_raw` takes its handler by value. A callback's state now persists from frame to frame,
  which a caller can see. `main` already carries plan common-rest-no-request-templates's break under version 4.0.0, so the next
  release from it is v5.0.0 whatever it carries. *Default:* no release in this plan; the fix ships in that v5.0.0.
  *Alternative:* v5.0.0 as the last step of this plan, by `docs/dev-recipes.md` "Releasing".
- **D2. What a failed re-subscribe leaves.** #91's suggested fix removes the handlers when the send throws. For a re-subscribe
  that would leave the channel with no callback, while the previous subscription's handle stays active and the venue goes on
  sending its frames. *Default:* each type is left as if the failed subscribe had never been made: the per-type list of *The
  change*, about 70 ns more a subscribe, and the tests of `CoinbaseConcurrentSubscribes`. *Alternatives:* erase, as #91 says; or
  put back what the subscribe replaced, which a review showed wrong when two subscribes of one type fail in turn (the first
  mutant row).
- **D3. Three issues found while prototyping.** Each was shown with a scratch harness at `74af164` and again with the change, with
  the same result. *Default:* Step 0 opens all three, labels `bug`, `coinbase`, no milestone (milestone 7 is
  `ExchangeWsClient`'s). *Alternative:* any subset, or none.
  1. *Coinbase stream client: the backlog's flush drops the frames after a send that throws, and a frame made during it goes
     out first.* `on_open_handler` swaps the queue out under `mu_` and sends it outside the lock. With three subscribes queued and
     a transport whose second send throws: the open callback throws; only the first frame is sent, and the one that threw and the
     one after it are neither sent nor queued, so a second open sends nothing; their handles stay active and their callbacks
     installed (a heartbeat frame reaches the callback of a subscribe that was never sent); `connected_` stays set. And with
     ticker, matches and heartbeat queued, a level2 subscribe made from inside the first send goes out second. A `cancel()` made
     there sends its unsubscribe before the queued subscribe of the same channel, so the venue keeps a subscription whose handle
     is inactive and whose callback is gone. `IxWsConnection::send` throws nothing of its own. It is
     [#99](https://github.com/tomlin256/cryptocogs/issues/99).
  2. *Coinbase stream client: cancelling a subscription that a later subscribe of the same channel replaced removes the later
     one's callback.* `remove_handlers` erases the handle's message types whatever they hold. After a ticker subscribe for
     BTC-USD and one for ETH-USD, the first handle's `cancel()` erases the ETH-USD subscribe's callback and unsubscribes
     BTC-USD: the next ticker frame reaches nothing, though the venue goes on sending ETH-USD's, and the second handle stays
     active. The header's "one active callback per message type" covers the replacement, not the cancel. With this plan's lists,
     a `cancel()` could take out only its own subscription's handler, which the handle would need to know. It is
     [#100](https://github.com/tomlin256/cryptocogs/issues/100).
  3. *Coinbase stream client: `cancel()` destroys the subscription's callback while it holds the client's lock.* A capture
     whose destructor subscribes on the client, or cancels another of its subscriptions, deadlocks inside `cancel()` (killed by
     `timeout 10`). The same defect in `ExchangeWsClient` is [#95](https://github.com/tomlin256/cryptocogs/issues/95), an issue
     of plan common-ws-request-the-connection-fails. It is [#96](https://github.com/tomlin256/cryptocogs/issues/96).

## Steps

### Step 0: the plan and the issues

1. Commit this plan as approved, with the status line saying so. A push that changes only `docs/**` starts no CI run, so run
   `ctest --preset debug-macos-arm64` first.
2. Comment on #91 with this plan's path.
3. Open the issues of D3, and link them from D3.
4. Each text is audited (`check_public_leaks.py --tree`) before it is posted.

**Done when:** `test_plan_docs` passes, the commit is pushed, #91 links the plan, and each issue of D3 exists with its labels
(read back with `gh issue view`) and is linked from here.

### Step 1: the tests, then the change

The prototype is one commit on a worktree branch made from `74af164`, whose diff touches only the three files above.

1. Before the change, read each checkpoint tree's number of tests with `ctest -N` (`debug-macos-arm64` has 759 today).
2. Cherry-pick the prototype onto `main`, add the number of D3's third issue (#96) to the comment at `cancel()`'s declaration,
   and read the diff.
3. Build each tree and run its full suite:
   - `debug-macos-arm64`;
   - `bench-macos-arm64` (Debug, with the benchmarks and the clang-tidy gate, as `clang-tidy.yml` builds), with every
     `clang_tidy_` test;
   - then, never alongside a Mac build, `release-`, `asan-` and `tsan-linux-arm64` in `ubuntu-dev` with GCC 13 at `-j4`, the
     sanitizer trees with CI's options.
4. Commit by path, `git fetch`, push. The subject is `fix: a Coinbase subscribe that throws leaves each message type's callback
   as it was (plan coinbase-subscribe-that-throws, step 1)`, and the body says `See #91.` (no closing keyword: the issue is
   closed by hand in Step 2).

**Done when:**
- every suite passes, each with its number of tests from item 1 plus fourteen (the gate's units do not change);
- the gate reports nothing in `bench-macos-arm64`, and no build has a warning;
- the commit is pushed.

(That ten of the tests fail or hang at `74af164`, and the mutants, are recorded above from the prototype.)

### Step 2: the record

1. Write the Outcome below, and the status line.
2. Run `ctest --preset debug-macos-arm64` before pushing, as in Step 0.
3. Post a closing comment on #91 (audited): what changed, what a caller sees, the release (D1), the answer to D2, and the issues
   of D3. Then close #91 by hand.

**Done when:** the commit is pushed and #91 is closed.

## Self-review

- **A subscribe that succeeds is unchanged**, but for where the callback it replaces is destroyed (after `mu_`, when the call
  returns) and for the second hold of `mu_` that drops it. Its frames, the order of the installation and the send, and its
  handle are as they were; while it is under way its callback receives the type's frames, as it did.
- **No list is empty.** Dispatch reads `back()`, so an empty list would be undefined behaviour: the installation makes a list
  with the handler in it, and the rollback erases a list it empties. The mutant that drops handlers without finding its own
  crashed on exactly that.
- **The window that no test reaches.** Between the installation and the rollback, a frame of one of the types dispatched on the
  receive thread reaches the failed subscribe's callback, as it would reach the callback of a re-subscribe that succeeds. Its own
  frame was never sent, so such a frame belongs to an earlier subscription of the channel. The header promises only what holds
  after the call has thrown.
- **One callback object.** Frames are delivered from the transport's receive thread (ixwebsocket's I/O thread), so a callback
  that keeps state is not called from two threads at once. A transport that delivered frames from two threads at once would
  race on that state; before, each frame ran on a copy of its own.
- **Locks.** No lock is added and none is held across the send. The rollback and the drop each take `mu_` once; nothing a callback
  captured is destroyed under it in `subscribe_raw`. `cancel()` still destroys under it (D3's third issue).
- **GCC.** No GCC build yet; the Linux trees of Step 1 are the first. `LargeCallback` is larger than libstdc++'s buffer as well
  as libc++'s, so the lifetime tests hold under both. The concurrency tests are new to ThreadSanitizer under GCC.
- **The tests need Coinbase**, as the file's other tests do; they use no other venue.
- **Comments** state what the code does; none cites #91 or this plan.
- **`CLAUDE.md` does not change:** the behaviour is said at its declaration, and it adds no rule, command or trap.
- **This plan names no plan path that does not exist,** because `test_plan_docs` reads every file for one.
- **Another session's files** may be in the checkout: each commit is by path, after reading the diff of each file. The untracked
  `.DS_Store` is not this plan's.

## Not here

- The issues of D3: the flush, `cancel()` of a replaced subscription, and `cancel()` under the lock.
- `ExchangeWsClient`: plan common-ws-request-the-connection-fails.

## Outcome

**Step 0** (`b17fabe`). The plan is committed and pushed, with plan common-ws-request-the-connection-fails, after the same build
and suite run (759 of 759). #91 has a comment with this plan's path, what was measured, the change, the answer to D2, the issues
of D3 and the release. The issues of D3 are [#99](https://github.com/tomlin256/cryptocogs/issues/99),
[#100](https://github.com/tomlin256/cryptocogs/issues/100) and [#96](https://github.com/tomlin256/cryptocogs/issues/96) (`bug`,
`coinbase`, no milestone), read back with `gh issue view`. Each text was audited before it was posted. The prototype's worktree
was removed after its commit was checked to be on its branch.

**Step 1** (`81b33f7`). Before the change the five checkpoint trees had 759, 879, 759, 762 and 761 tests, in the order of the
table below. The prototype was cherry-picked onto `main`, and `(cryptocogs#96)` added to the comment at `cancel()`'s declaration;
`git diff` of its three files against the prototype's branch showed that one line. Each tree was then built and its whole suite
run:

| Tree | Units compiled | Warnings | Suite |
|---|---|---|---|
| `debug-macos-arm64` (Apple clang 21) | 4 | 0 | 773/773 |
| `bench-macos-arm64`, with the clang-tidy gate | 5 | 0 | 893/893 |
| `release-linux-arm64` (GCC 13.3) | 4 | 0 | 773/773 |
| `asan-linux-arm64` | 4 | 0 | 776/776 |
| `tsan-linux-arm64` | 4 | 0 | 775/775 |

Each suite has its count from before plus the fourteen. `bench-macos-arm64` ran its 893 in one `ctest` call at `-j8`, the gate's
120 among them, and the gate reports nothing. The Linux trees were built at `-j4` after the Mac ones and never alongside them,
and the sanitizer trees ran with CI's options. Both CI runs on `81b33f7` (`cmake-single-platform.yml`, `clang-tidy.yml`) passed.
The prototype's branch was deleted.

How the prototype was made: two agents built this plan's prototype and plan common-ws-request-the-connection-fails's, each in a
worktree of its own, and a third, which wrote neither, reviewed both twice; the lead checked each finding against the code. The
first review found the race of D2, which the per-type lists replaced; the second found one test comment that said too much,
which was corrected before Step 0.

**Step 2.** This record. #91 was closed by hand after its closing comment, which says what changed, what a caller sees, the
answer to D2, the release and the issues of D3.

Left for later: the nightly sanitizers run, the first build of this code with GCC 15 under ThreadSanitizer.
