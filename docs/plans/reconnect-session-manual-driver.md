# A reconnect session a test can step

**Status:** Done (2026-12-25). Rob approved the plan as written; released in v5.1.0. What differs from the design is under "As built".

Closes [#42](https://github.com/tomlin256/cryptocogs/issues/42).

## Problem

`exchange::ws::WsReconnectSession` runs every reconnect on a worker thread of its own, after a backoff on the real clock
(`include/exchange/common/reconnect_session.inl`, `workerLoop`: `cv_.wait_for(lk, backoff, …)`). There is no way to run a
scheduled reconnect from the caller's thread, so nothing that holds a session can be tested without waiting on that thread:

- `tests/unit/test_ws_reconnect_session.cpp` waits on the wall clock at seven sites (#42): a `waitFor` helper that polls
  with `sleep_for(1ms)` against a deadline (five uses) and two bare `sleep_for(20ms)` "to give the worker time to enter the
  backoff wait". Two tests assert elapsed time. `CLAUDE.md` says in three places that these tests are deterministic and
  have no sleeps, which is not true of them.
- The same holds for any code built on the session: a test of it can fire a close, and then can only poll until the
  worker has reconnected.

The project's rule is that tests are driven by synchronous step injection, with no sleeps, wall-clock timeouts or polling.

## Design

**D1. A manual driver, chosen at construction.** A new class beside the session:

```cpp
namespace exchange::ws {

// Runs a WsReconnectSession's reconnects on the caller's thread, one attempt per call.
class ManualReconnect {
public:
    // A reconnect has been scheduled and no attempt has connected since.
    bool pending() const noexcept;
    // What a threaded session would wait before the next attempt: minBackoff for the first
    // attempt of a reconnect, doubled after each failed one, capped at kMaxBackoff.
    std::chrono::milliseconds nextBackoff() const noexcept;
    // One attempt, here and now: DisconnectFn, then ConnectFn. True when it connected (nothing
    // is pending and the backoff is back at minBackoff). False when ConnectFn threw (still
    // pending, backoff doubled), and when there was nothing to attempt: none pending, the
    // session stopped, or no session attached.
    bool attempt();
};

}
```

`WsReconnectSession` gains a fourth constructor argument, `std::shared_ptr<ManualReconnect> manual = nullptr`. With a
driver, the session starts no thread: `start()` connects on the caller as it does today, `scheduleReconnect()` marks the
driver pending, `stop()` clears it and disconnects, and the reconnect itself happens when the test calls `attempt()`.
Without one, nothing changes: the default is the threaded session, and every existing caller compiles and behaves as
before.

**D2. One attempt function, two callers.** The body of an attempt (disconnect, connect, the backoff arithmetic, the
catch around a throwing `DisconnectFn`) moves out of `workerLoop` into one private function that both the worker and
`ManualReconnect::attempt()` call. The manual tests therefore test the code the thread runs, not a copy of it. What stays
only in the worker is the waiting: for a request, and for the backoff.

**D3. No clock is injected.** An injectable wait (the other option #42 names) keeps the worker thread, so a test would
still need to rendezvous with it. The backoff is observable as a number (`nextBackoff()`) instead, which is what the two
elapsed-time tests are trying to learn.

**D4. What still needs the thread keeps it, with no clock.** Three properties are about the thread itself: that the
destructor joins it, that a scheduled reconnect runs with no one calling `attempt()`, and that `stop()` interrupts the
backoff wait. Their tests keep a threaded session and block, untimed, on a latch the connect callback releases; the
`stop()`-during-backoff test uses a backoff of an hour and simply returns, so a regression is a hang that ctest's timeout
reports, not an elapsed-time comparison.

**Rejected.** A virtual `IReconnectSession` interface: every holder would have to take the session by pointer to gain
what one optional argument gives. A "step mode" flag with the stepping methods on the session itself: test-only methods
on the production type, callable in the threaded mode where they would race the worker.

## Steps

Each step ends in a checkpoint commit with the full build and `ctest` green on the Mac (`debug-macos-arm64`).

1. **The driver.** `ManualReconnect` in `reconnect_session.hpp`/`.inl`; the attempt function shared with the worker (D2).
   New tests, all single-threaded, no clock: a scheduled reconnect is pending until attempted; `attempt()` disconnects
   before it connects; a failed attempt stays pending and doubles `nextBackoff()`; the doubling caps at `kMaxBackoff`; a
   success resets it; `attempt()` with nothing pending, after `stop()`, and on a driver with no session does nothing and
   returns false; `scheduleReconnect()` after `stop()` leaves nothing pending; a `DisconnectFn` that throws is contained
   and the attempt still connects; a manual session's `start()` propagates a connect failure and its destructor stops it.
   Done: the existing tests pass unchanged, and the new ones pass under `tsan` (they start no thread).
2. **The seven sites.** `ScheduleReconnectTriggersFurtherConnect`, `ScheduleReconnectCallsDisconnectBeforeReconnect`,
   `FailedConnectIsRetriedWithBackoff`, `BackoffResetsAfterSuccessfulReconnect` and
   `WorkerContainsAThrowFromDisconnectAndStillReconnects` assert what step 1's tests now assert without a thread; each
   becomes the threaded statement of D4 where one is worth keeping (a scheduled reconnect runs on its own; the worker
   survives a throwing disconnect) and is otherwise replaced by its manual twin, named in the commit. `StopDuringBackoffExitsPromptly`
   takes the form in D4. `waitFor` and both `sleep_for` go. Done: no `sleep_for`, `steady_clock` or polling loop in the
   file; `tsan` green.
3. **Documentation.** The header's comment block describes both modes. The three `CLAUDE.md` lines #42 cites are checked
   against the tests as they then are. `docs/dev-recipes.md` gains the recipe for testing code that holds a session:
   construct it with a `ManualReconnect`, fire the close, call `attempt()`.
4. **Release.** Additive, so a minor version (`docs/releasing.md`): the Linux build and tests in the container, the
   sanitizer trees, tag, release page.

## Self-review

- **Risk: the refactor changes the threaded path.** D2 moves the worker's inner loop body. The threaded tests of D4 and
  the three throwing-`DisconnectFn` tests are what hold it; they are kept through step 1 unchanged for that reason and
  only rewritten in step 2.
- **Risk: a driver shared by two sessions, or outliving its session.** The driver holds a non-owning link that the
  session sets at construction and clears in its destructor, under the driver's mutex; attaching a second session to a
  driver that has one throws `std::logic_error`. Tested in step 1.
- **Risk: `attempt()` called from a callback of the connection it tears down.** The same rule as the threaded mode's
  `scheduleReconnect` contract: `DisconnectFn` may join the transport's thread, so an attempt must not run on it. Stated
  in the comment; a test thread is never that thread.
- **Assumption:** a manual session is for tests. Nothing stops production code from using one, and nothing in the library
  does.
- **Not here:** the other wall-clock waits in the suite, if any remain outside this file (a grep in step 2 lists them and
  they go to an issue).

## As built (2026-12-25)

- **The shared state is its own object.** The session, its worker thread and the driver hold a `detail::ReconnectCore` by
  `shared_ptr` (the callbacks, the flags, the backoff, and the attempt of D2). The driver holds it weakly, so it refers to
  no session and a driver that outlives its session does nothing. `stop()` takes the mutex a manual attempt holds, which is
  the self-review's "non-owning link" made safe without a raw pointer.
- **`stop()` and the callbacks.** Neither callback may call `stop()` or destroy the session, in either mode: `stop()` waits
  for the attempt that is running. This was already so in the threaded mode (a join of the calling thread).
- **Layout.** `sizeof(WsReconnectSession)` changes (the header is inline and no compiled library holds one), which the
  release notes say.
- **Step 3.** The three `CLAUDE.md` lines #42 cites were already gone; the one line that named this file as the exception
  now states the rule. The recipe is the header's comment block, so `docs/dev-recipes.md` is not changed.
- **No other waits.** Every other `wait_for(` in `tests/unit/` is a `wait_for(0s)` readiness check on a future, which does
  not wait. No issue was needed.

### Mutants (a scratch copy of the header, the real test file)

| Mutant | Result |
|---|---|
| a failed attempt does not double the backoff | killed |
| the doubling has no cap | killed |
| a success does not reset the backoff | killed |
| the attempt does not disconnect | killed |
| the attempt does not contain a throwing `DisconnectFn` | killed (the process ends) |
| the pending flag is not cleared by an attempt | killed |
| the pending flag is cleared after the attempt, not before | killed |
| a failed attempt is no longer pending | killed |
| `attempt()` ignores a stopped session | killed |
| a second live session may take the driver | killed |
| `stop()` does not notify the worker | killed (hang) |
| `stop()` does not disconnect | killed |
| `scheduleReconnect()` does not check for stop | survives: equivalent, since `pending()` and `attempt()` check it too |
| a manual session starts the worker thread as well | survives: the thread would attempt only after the backoff, which no test waits for |
| the backoff wait does not wake for stop | survives when `stop()` reaches the worker before it enters the wait, which it did here |

The last two are what a test with no clock cannot pin: nothing a callback can signal says "the worker is now inside the
backoff wait". `StopDuringBackoffExitsPromptly` can only hang, never flake, and catches that mutant whenever the worker
gets to the wait first.

### Measured

Mac (Apple clang): `debug` 830 of 830, `tsan` 832 of 832, `asan` 833 of 833, and the session's tests 20 times under `tsan`
with no report. Container (GCC 13): `debug`, `release`, `tsan` and `asan` trees all pass. The clang-tidy unit for the
test file passes. Left for later: CI's GCC 15.2 leg, read after the push.
