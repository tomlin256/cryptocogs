// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/common/reconnect_session.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace exchange::ws;
using namespace std::chrono_literals;

// Nothing here sleeps, polls or reads a clock. A reconnect is stepped on this thread through a ManualReconnect; the few
// tests whose subject is the worker thread itself block, untimed, on a promise that one of the session's callbacks
// fulfils, so a regression there is a hang that the test's timeout reports.

// The threaded tests never wait this long: every attempt they need is the first of its reconnect.
static constexpr auto kTestBackoff = 5ms;

// ── start() ──────────────────────────────────────────────────────────────────

TEST(WsReconnectSession, StartCallsConnectOnce) {
    std::atomic<int> connects{0};

    WsReconnectSession session(
        [&]{ ++connects; },
        []{},
        kTestBackoff
    );
    session.start();
    session.stop();

    EXPECT_EQ(connects.load(), 1);
}

TEST(WsReconnectSession, StartPropagatesConnectException) {
    WsReconnectSession session(
        []{ throw std::runtime_error("no network"); },
        []{},
        kTestBackoff
    );
    EXPECT_THROW(session.start(), std::runtime_error);
}

// ── stop() ───────────────────────────────────────────────────────────────────

TEST(WsReconnectSession, StopCallsDisconnect) {
    std::atomic<int> disconnects{0};

    WsReconnectSession session(
        []{},
        [&]{ ++disconnects; },
        kTestBackoff
    );
    session.start();
    session.stop();

    EXPECT_GE(disconnects.load(), 1);
}

TEST(WsReconnectSession, StopBeforeStartIsSafe) {
    WsReconnectSession session([]{}, []{}, kTestBackoff);
    // Should not crash or hang.
    session.stop();
}

TEST(WsReconnectSession, DestructorStopsCleanly) {
    std::atomic<bool> workerStarted{false};

    {
        WsReconnectSession session(
            [&]{ workerStarted.store(true); },
            []{},
            kTestBackoff
        );
        session.start();
        // Session goes out of scope here — destructor must join the thread.
    }

    EXPECT_TRUE(workerStarted.load());
    // If we reach here without deadlock, the destructor worked correctly.
}

// ── The worker thread ────────────────────────────────────────────────────────

// With no driver, a scheduled reconnect runs by itself: the worker disconnects, then connects.
TEST(WsReconnectSession, ScheduleReconnectTriggersFurtherConnect) {
    std::atomic<int> connects{0};
    std::promise<void> reconnected;

    WsReconnectSession session(
        [&]{ if (++connects == 2) reconnected.set_value(); },   // the initial connect is 1, the reconnect is 2
        []{},
        kTestBackoff
    );
    session.start();

    session.scheduleReconnect("test disconnect");
    reconnected.get_future().get();

    session.stop();
    EXPECT_EQ(connects.load(), 2);
}

TEST(WsReconnectSession, ScheduleReconnectCallsDisconnectBeforeReconnect) {
    std::atomic<int> disconnects{0};
    std::atomic<int> connects{0};
    std::atomic<int> disconnectsSeenByReconnect{-1};
    std::promise<void> reconnected;

    WsReconnectSession session(
        [&]{
            if (++connects == 2) {
                disconnectsSeenByReconnect = disconnects.load();
                reconnected.set_value();
            }
        },
        [&]{ ++disconnects; },
        kTestBackoff
    );
    session.start();

    session.scheduleReconnect();
    reconnected.get_future().get();

    EXPECT_EQ(disconnectsSeenByReconnect.load(), 1);
    session.stop();
}

// The worker retries a failed attempt by itself until one connects.
TEST(WsReconnectSession, FailedConnectIsRetriedWithBackoff) {
    std::atomic<int> connects{0};
    std::promise<void> reconnected;

    WsReconnectSession session(
        [&]{
            const int n = ++connects;
            if (n == 2 || n == 3) throw std::runtime_error("transient failure");
            if (n == 4) reconnected.set_value();
        },
        []{},
        1ms
    );
    session.start();

    session.scheduleReconnect("dropped");
    reconnected.get_future().get();

    session.stop();
    EXPECT_EQ(connects.load(), 4);
}

// stop() interrupts the wait. The backoff is an hour and the attempt that follows it would fail the test, so a stop()
// that waited the backoff out is a hang, and a stop() that let the attempt run is a failure.
TEST(WsReconnectSession, StopDuringBackoffExitsPromptly) {
    std::atomic<int> connects{0};

    WsReconnectSession session(
        [&]{ ++connects; },
        []{},
        1h
    );
    session.start();
    session.scheduleReconnect();

    session.stop();

    EXPECT_EQ(connects.load(), 1);
}

// ── A DisconnectFn that throws ────────────────────────────────────────────────
//
// reconnect_session.hpp says DisconnectFn must not throw. The two empty catch blocks around it, in stop() and in the
// attempt, defend that contract (they carry a NOLINT that says so): stop() runs from the destructor, which must not throw,
// and a throw that escaped the worker thread would end the process. These tests are what keeps those blocks honest. Without
// a catch, the destructor test and the worker test end the process (std::terminate) instead of failing politely.

TEST(WsReconnectSession, StopContainsAThrowFromDisconnect) {
    std::atomic<int> disconnects{0};

    WsReconnectSession session(
        []{},
        [&]{ ++disconnects; throw std::runtime_error("disconnect failed"); },
        kTestBackoff
    );
    session.start();

    EXPECT_NO_THROW(session.stop());
    EXPECT_EQ(disconnects.load(), 1);
}

TEST(WsReconnectSession, DestructorContainsAThrowFromDisconnect) {
    std::atomic<int> disconnects{0};

    {
        WsReconnectSession session(
            []{},
            [&]{ ++disconnects; throw std::runtime_error("disconnect failed"); },
            kTestBackoff
        );
        session.start();
        // The destructor calls stop(), which calls the throwing disconnect once: a throw out of it would end the process.
    }

    EXPECT_EQ(disconnects.load(), 1);
}

// The worker thread calls DisconnectFn before every reconnect attempt. A throw there must neither end the thread nor
// stop the reconnect: the next connect still happens.
TEST(WsReconnectSession, WorkerContainsAThrowFromDisconnectAndStillReconnects) {
    std::atomic<int> connects{0};
    std::atomic<int> disconnects{0};
    std::promise<void> reconnected;

    WsReconnectSession session(
        [&]{ if (++connects == 2) reconnected.set_value(); },   // the initial connect is 1, the reconnect is 2
        [&]{ ++disconnects; throw std::runtime_error("disconnect failed"); },
        kTestBackoff
    );
    session.start();
    session.scheduleReconnect("dropped");

    reconnected.get_future().get();   // returns once the worker has disconnected (throwing) and connected again

    EXPECT_GE(disconnects.load(), 1);
    EXPECT_EQ(connects.load(), 2);
    session.stop();
}

// ── ManualReconnect ──────────────────────────────────────────────────────────
//
// A session given a driver starts no thread, so everything below runs on this thread and the counters are plain ints.

namespace {

// A manual session whose connect and disconnect are recorded in order, and whose connect fails while failNext > 0.
struct ManualSession {
    std::vector<std::string>         calls;
    int                              failNext{0};
    WsReconnectSession::ManualPtr    manual{std::make_shared<ManualReconnect>()};
    WsReconnectSession               session;

    explicit ManualSession(const std::chrono::milliseconds minBackoff = 1s)
        : session(
              [this]{
                  calls.emplace_back("connect");
                  if (failNext > 0) { --failNext; throw std::runtime_error("down"); }
              },
              [this]{ calls.emplace_back("disconnect"); },
              minBackoff,
              manual) {}
};

} // namespace

TEST(ManualReconnect, StartConnectsOnTheCallerAndNothingIsPending) {
    ManualSession s;
    s.session.start();

    EXPECT_EQ(s.calls, std::vector<std::string>{"connect"});
    EXPECT_FALSE(s.manual->pending());
    EXPECT_EQ(s.manual->nextBackoff(), 1s);
}

TEST(ManualReconnect, StartPropagatesConnectException) {
    ManualSession s;
    s.failNext = 1;
    EXPECT_THROW(s.session.start(), std::runtime_error);
}

TEST(ManualReconnect, AScheduledReconnectIsPendingUntilAttempted) {
    ManualSession s;
    s.session.start();
    s.calls.clear();

    s.session.scheduleReconnect("dropped");
    EXPECT_TRUE(s.manual->pending());
    EXPECT_TRUE(s.calls.empty()) << "nothing runs until attempt()";

    EXPECT_TRUE(s.manual->attempt());
    EXPECT_FALSE(s.manual->pending());
    EXPECT_EQ(s.calls, (std::vector<std::string>{"disconnect", "connect"}));
}

TEST(ManualReconnect, AttemptWithNothingPendingDoesNothing) {
    ManualSession s;
    s.session.start();
    s.calls.clear();

    EXPECT_FALSE(s.manual->attempt());
    EXPECT_TRUE(s.calls.empty());
}

TEST(ManualReconnect, TwoSchedulesAreOneReconnect) {
    ManualSession s;
    s.session.start();
    s.session.scheduleReconnect("first");
    s.session.scheduleReconnect("second");

    EXPECT_TRUE(s.manual->attempt());
    EXPECT_FALSE(s.manual->pending());
    EXPECT_FALSE(s.manual->attempt());
}

TEST(ManualReconnect, AFailedAttemptStaysPendingAndDoublesTheBackoff) {
    ManualSession s(1s);
    s.session.start();
    s.session.scheduleReconnect("dropped");
    s.failNext = 2;

    EXPECT_FALSE(s.manual->attempt());
    EXPECT_TRUE(s.manual->pending());
    EXPECT_EQ(s.manual->nextBackoff(), 2s);

    EXPECT_FALSE(s.manual->attempt());
    EXPECT_TRUE(s.manual->pending());
    EXPECT_EQ(s.manual->nextBackoff(), 4s);

    EXPECT_TRUE(s.manual->attempt());
    EXPECT_FALSE(s.manual->pending());
}

TEST(ManualReconnect, ASuccessfulAttemptResetsTheBackoff) {
    ManualSession s(1s);
    s.session.start();
    s.session.scheduleReconnect("first drop");
    s.failNext = 2;
    EXPECT_FALSE(s.manual->attempt());
    EXPECT_FALSE(s.manual->attempt());
    EXPECT_TRUE(s.manual->attempt());
    EXPECT_EQ(s.manual->nextBackoff(), 1s);

    // The next reconnect starts from the minimum, not from where the last one got to.
    s.session.scheduleReconnect("second drop");
    EXPECT_EQ(s.manual->nextBackoff(), 1s);
    s.failNext = 1;
    EXPECT_FALSE(s.manual->attempt());
    EXPECT_EQ(s.manual->nextBackoff(), 2s);
}

TEST(ManualReconnect, TheBackoffIsCappedAtTheMaximum) {
    ManualSession s(1s);
    s.session.start();
    s.session.scheduleReconnect("dropped");
    s.failNext = 8;

    std::chrono::milliseconds last{0};
    for (int i = 0; i < 8; ++i) {
        EXPECT_FALSE(s.manual->attempt());
        EXPECT_GE(s.manual->nextBackoff(), last);
        last = s.manual->nextBackoff();
    }
    // 1 s doubled six times is 64 s, over the cap.
    EXPECT_EQ(last, WsReconnectSession::kMaxBackoff);
    static_assert(WsReconnectSession::kMaxBackoff == 60s);
}

TEST(ManualReconnect, AReconnectScheduledByTheConnectItselfIsStillPending) {
    const auto manual = std::make_shared<ManualReconnect>();
    int connects = 0;
    std::unique_ptr<WsReconnectSession> session;
    session = std::make_unique<WsReconnectSession>(
        [&]{ if (++connects == 2) session->scheduleReconnect("closed while connecting"); },
        []{},
        1s,
        manual);
    session->start();
    session->scheduleReconnect("dropped");

    EXPECT_TRUE(manual->attempt());
    EXPECT_TRUE(manual->pending());
    EXPECT_TRUE(manual->attempt());
    EXPECT_FALSE(manual->pending());
    EXPECT_EQ(connects, 3);
}

TEST(ManualReconnect, AThrowFromDisconnectIsContainedAndTheAttemptConnects) {
    const auto manual = std::make_shared<ManualReconnect>();
    int connects = 0;
    int disconnects = 0;
    WsReconnectSession session(
        [&]{ ++connects; },
        [&]{ ++disconnects; throw std::runtime_error("disconnect failed"); },
        1s,
        manual);
    session.start();
    session.scheduleReconnect("dropped");

    EXPECT_TRUE(manual->attempt());
    EXPECT_EQ(disconnects, 1);
    EXPECT_EQ(connects, 2);
}

TEST(ManualReconnect, StopDisconnectsAndLeavesNothingToAttempt) {
    ManualSession s;
    s.session.start();
    s.session.scheduleReconnect("dropped");
    s.calls.clear();

    s.session.stop();
    EXPECT_EQ(s.calls, std::vector<std::string>{"disconnect"});
    EXPECT_FALSE(s.manual->pending());
    EXPECT_FALSE(s.manual->attempt());
    EXPECT_EQ(s.calls, std::vector<std::string>{"disconnect"});
}

TEST(ManualReconnect, ScheduleReconnectAfterStopIsNoOp) {
    ManualSession s;
    s.session.start();
    s.session.stop();
    s.calls.clear();

    s.session.scheduleReconnect("too late");

    EXPECT_FALSE(s.manual->pending());
    EXPECT_FALSE(s.manual->attempt());
    EXPECT_TRUE(s.calls.empty());
}

TEST(ManualReconnect, ADriverWithNoSessionDoesNothing) {
    ManualReconnect manual;
    EXPECT_FALSE(manual.pending());
    EXPECT_EQ(manual.nextBackoff(), 0ms);
    EXPECT_FALSE(manual.attempt());
}

TEST(ManualReconnect, ADriverOutlivesItsSessionAndDoesNothing) {
    const auto manual = std::make_shared<ManualReconnect>();
    int connects = 0;
    {
        WsReconnectSession session([&]{ ++connects; }, []{}, 1s, manual);
        session.start();
        session.scheduleReconnect("dropped");
        EXPECT_TRUE(manual->pending());
    }
    EXPECT_FALSE(manual->pending());
    EXPECT_EQ(manual->nextBackoff(), 0ms);
    EXPECT_FALSE(manual->attempt());
    EXPECT_EQ(connects, 1);
}

TEST(ManualReconnect, ADriverTakesOneLiveSessionAtATime) {
    const auto manual = std::make_shared<ManualReconnect>();
    {
        const WsReconnectSession first([]{}, []{}, 1s, manual);
        EXPECT_THROW(WsReconnectSession([]{}, []{}, 1s, manual), std::logic_error);
    }
    // The first is gone, so the driver is free again.
    int connects = 0;
    WsReconnectSession second([&]{ ++connects; }, []{}, 1s, manual);
    second.start();
    second.scheduleReconnect("dropped");
    EXPECT_TRUE(manual->attempt());
    EXPECT_EQ(connects, 2);
}

// ── scheduleReconnect's atLeast ──────────────────────────────────────────────
//
// The delay that a caller asks for is read through the driver's nextBackoff(), which is what a threaded session would wait:
// no clock runs here.

TEST(ManualReconnectAtLeast, ALongerDelayThanTheBackoffIsTheWait) {
    ManualSession s(1s);
    s.session.start();

    s.session.scheduleReconnect("policy close", 30s);
    EXPECT_EQ(s.manual->nextBackoff(), 30s);
}

TEST(ManualReconnectAtLeast, AShorterDelayThanTheBackoffLeavesTheBackoff) {
    ManualSession s(2s);
    s.session.start();

    s.session.scheduleReconnect("dropped", 500ms);
    EXPECT_EQ(s.manual->nextBackoff(), 2s);
}

TEST(ManualReconnectAtLeast, NoDelayIsTheBackoffAlone) {
    ManualSession s(1s);
    s.session.start();

    s.session.scheduleReconnect("dropped");
    EXPECT_EQ(s.manual->nextBackoff(), 1s);
}

// The delay holds for every attempt of the reconnect, beside the doubling backoff, and is gone once one connects.
TEST(ManualReconnectAtLeast, ItHoldsAcrossFailedAttemptsAndEndsWithAConnect) {
    ManualSession s(1s);
    s.session.start();
    s.session.scheduleReconnect("policy close", 3s);
    s.failNext = 2;

    EXPECT_FALSE(s.manual->attempt());
    EXPECT_EQ(s.manual->nextBackoff(), 3s);  // the backoff is 2 s, below the delay
    EXPECT_FALSE(s.manual->attempt());
    EXPECT_EQ(s.manual->nextBackoff(), 4s);  // the backoff has passed it

    EXPECT_TRUE(s.manual->attempt());
    EXPECT_EQ(s.manual->nextBackoff(), 1s);
    s.session.scheduleReconnect("dropped");
    EXPECT_EQ(s.manual->nextBackoff(), 1s) << "the next reconnect does not inherit the delay";
}

TEST(ManualReconnectAtLeast, TwoSchedulesKeepTheLongerDelay) {
    ManualSession s(1s);
    s.session.start();

    s.session.scheduleReconnect("first", 30s);
    s.session.scheduleReconnect("second", 5s);
    EXPECT_EQ(s.manual->nextBackoff(), 30s);
    s.session.scheduleReconnect("third", 45s);
    EXPECT_EQ(s.manual->nextBackoff(), 45s);

    EXPECT_TRUE(s.manual->attempt());
    EXPECT_FALSE(s.manual->pending()) << "three schedules were one reconnect";
}

TEST(ManualReconnectAtLeast, ADelayAboveTheBackoffCapIsKept) {
    ManualSession s(1s);
    s.session.start();

    s.session.scheduleReconnect("policy close", WsReconnectSession::kMaxBackoff + 240s);
    EXPECT_EQ(s.manual->nextBackoff(), 300s);
}

TEST(ManualReconnectAtLeast, ANegativeDelayIsRefusedAndSchedulesNothing) {
    ManualSession s(1s);
    s.session.start();

    EXPECT_THROW(s.session.scheduleReconnect("dropped", -1ms), std::invalid_argument);
    EXPECT_FALSE(s.manual->pending());
    EXPECT_EQ(s.manual->nextBackoff(), 1s);
}

// A reconnect that ConnectFn schedules, as a close during the connect does, is for the reconnect after this one: the attempt
// that connects does not clear its delay.
TEST(ManualReconnectAtLeast, ADelayScheduledWhileConnectingOutlivesThatConnect) {
    const auto manual = std::make_shared<ManualReconnect>();
    int connects = 0;
    std::unique_ptr<WsReconnectSession> session;
    session = std::make_unique<WsReconnectSession>(
        [&]{ if (++connects == 2) session->scheduleReconnect("closed while connecting", 20s); },
        []{}, 1s, manual);
    session->start();
    session->scheduleReconnect("dropped", 5s);

    EXPECT_TRUE(manual->attempt());
    EXPECT_TRUE(manual->pending());
    EXPECT_EQ(manual->nextBackoff(), 20s);

    EXPECT_TRUE(manual->attempt());
    EXPECT_FALSE(manual->pending());
    EXPECT_EQ(manual->nextBackoff(), 1s);
}

TEST(ManualReconnectAtLeast, AfterStopADelayChangesNothing) {
    ManualSession s(1s);
    s.session.start();
    s.session.stop();

    s.session.scheduleReconnect("too late", 30s);
    EXPECT_FALSE(s.manual->pending());
    EXPECT_EQ(s.manual->nextBackoff(), 1s);
}
