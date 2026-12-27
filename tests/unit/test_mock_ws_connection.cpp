// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// Tests of MockWsConnection's thread-safe outbound log: sent(), wait_for_sent() and release_waiters() (plan
// tsan-races-in-the-tests, #27), and of its numbered connections: send() records a frame that names the open connection and
// refuses any other.
//
// The mock is shared by the Kraken, Binance, Coinbase and Crypto.com WebSocket suites, and Execute.BlocksUntilResponse
// reads it from a second thread, so what it promises about threads is itself tested. Nothing here sleeps: every wait is
// on a predicate, so it does not matter which thread gets there first. In the tsan tree these tests are also what
// proves that the lock is taken.

#include "mock_ws_connection.hpp"

#include "exchange/common/reconnect_session.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

TEST(MockWsConnection, SentReturnsTheMessagesInOrderAsACopy) {
    MockWsConnection conn;
    conn.fire_open();
    EXPECT_TRUE(conn.send("a", 1));
    EXPECT_TRUE(conn.send("b", 1));
    EXPECT_TRUE(conn.send("c", 1));

    // Binding a reference to the returned temporary keeps that copy alive. Were sent() to return a reference to the log
    // itself, this would follow the log, and the size below would be 4.
    const auto& snapshot = conn.sent();
    EXPECT_EQ(snapshot, (std::vector<std::string>{"a", "b", "c"}));

    EXPECT_TRUE(conn.send("d", 1));
    EXPECT_EQ(snapshot.size(), 3u) << "a copy taken earlier must not follow the log";
    EXPECT_EQ(conn.sent().size(), 4u);
}

TEST(MockWsConnection, WaitForSentReturnsAtOnceWhenAlreadySatisfied) {
    MockWsConnection conn;
    conn.fire_open();
    EXPECT_TRUE(conn.send("a", 1));
    EXPECT_TRUE(conn.send("b", 1));

    EXPECT_TRUE(conn.wait_for_sent(2));
    EXPECT_TRUE(conn.wait_for_sent(1));
    EXPECT_TRUE(conn.wait_for_sent(0));
}

TEST(MockWsConnection, WaitForSentWakesWhenAnotherThreadSends) {
    // Many rounds, because the order that a missing notification breaks (the waiter is already waiting when the message
    // arrives) cannot be forced without a sleep. The waiter says it is about to wait and the sender goes once it has heard
    // that, which makes that order the usual one. A correct mock passes every round in either order.
    for (int round = 0; round < 50; ++round) {
        MockWsConnection conn;
        conn.fire_open();
        std::promise<void> about_to_wait;
        const std::future<void> heard = about_to_wait.get_future();
        bool woke = false;

        std::thread waiter([&] {
            about_to_wait.set_value();
            woke = conn.wait_for_sent(1);
        });
        heard.wait();
        EXPECT_TRUE(conn.send("x", 1));
        waiter.join();

        EXPECT_TRUE(woke) << "round " << round;
    }
}

TEST(MockWsConnection, ReleaseWaitersWakesWithFalse) {
    for (int round = 0; round < 50; ++round) {
        MockWsConnection conn;
        std::promise<void> about_to_wait;
        const std::future<void> heard = about_to_wait.get_future();
        bool reached = true;

        std::thread waiter([&] {
            about_to_wait.set_value();
            reached = conn.wait_for_sent(1);     // nothing is ever sent
        });
        heard.wait();
        conn.release_waiters();
        waiter.join();

        EXPECT_FALSE(reached) << "round " << round;
    }

    // A waiter that comes after the release does not block either: true if its count was already reached, false if not.
    MockWsConnection conn;
    conn.fire_open();
    EXPECT_TRUE(conn.send("a", 1));
    conn.release_waiters();
    EXPECT_TRUE(conn.wait_for_sent(1));
    EXPECT_FALSE(conn.wait_for_sent(2));
}

TEST(MockWsConnection, ConcurrentSendsLoseNothingAndKeepEachThreadsOrder) {
    constexpr int threads = 4;
    constexpr int per_thread = 100;
    MockWsConnection conn;
    conn.fire_open();

    std::vector<std::thread> senders;
    senders.reserve(static_cast<std::size_t>(threads));
    for (int t = 0; t < threads; ++t) {
        senders.emplace_back([&conn, t] {
            for (int k = 0; k < per_thread; ++k) {
                EXPECT_TRUE(conn.send(std::to_string(t) + ":" + std::to_string(k), 1));
            }
        });
    }
    for (std::thread& sender : senders) {
        sender.join();
    }

    const std::vector<std::string> all = conn.sent();
    ASSERT_EQ(all.size(), static_cast<std::size_t>(threads * per_thread));

    // Each thread's messages appear in the order that thread sent them.
    std::vector<int> next(threads, 0);
    for (const std::string& message : all) {
        const std::size_t colon = message.find(':');
        const int t = std::stoi(message.substr(0, colon));
        const int k = std::stoi(message.substr(colon + 1));
        EXPECT_EQ(k, next[static_cast<std::size_t>(t)]) << "thread " << t;
        ++next[static_cast<std::size_t>(t)];
    }
    for (int t = 0; t < threads; ++t) {
        EXPECT_EQ(next[static_cast<std::size_t>(t)], per_thread) << "thread " << t;
    }
}

// fire_close hands the close callback the close it was given; its text form is a close with no code.
TEST(MockWsConnection, FireCloseDeliversTheCloseItWasGiven) {
    MockWsConnection                  conn;
    std::vector<exchange::ws::WsClose> closes;
    conn.set_on_close([&closes](exchange::ws::WsClose close) { closes.push_back(std::move(close)); });

    conn.fire_open();
    conn.fire_close(exchange::ws::WsClose{.code = 1008, .reason = "policy", .from_peer = true});
    conn.fire_open();
    conn.fire_close("dropped");
    conn.fire_open();
    conn.fire_close();

    ASSERT_EQ(closes.size(), 3u);
    EXPECT_EQ(closes[0].code, std::optional<std::uint16_t>{1008});
    EXPECT_EQ(closes[0].reason, "policy");
    EXPECT_TRUE(closes[0].from_peer);
    EXPECT_FALSE(closes[1].code.has_value());
    EXPECT_EQ(closes[1].reason, "dropped");
    EXPECT_FALSE(closes[1].from_peer);
    EXPECT_FALSE(closes[2].code.has_value());
    EXPECT_EQ(closes[2].reason, "");
}

// The close code reaches the caller of a WsReconnectSession as a number, and the delay it chooses from it is the wait before
// the reconnect: a policy close (1008) waits a minute, a drop waits the session's own backoff.
TEST(MockWsConnection, ACloseCodeChoosesTheReconnectDelay) {
    using namespace std::chrono_literals;
    auto                                conn   = std::make_shared<MockWsConnection>();
    const auto                          manual = std::make_shared<exchange::ws::ManualReconnect>();
    exchange::ws::WsReconnectSession    session([conn] { conn->connect(); }, [conn] { conn->disconnect(); }, 1s, manual);
    std::vector<std::optional<std::uint16_t>> codes;
    conn->set_on_close([&session, &codes](const exchange::ws::WsClose& close) {
        codes.push_back(close.code);
        session.scheduleReconnect(exchange::ws::to_string(close), close.code == 1008 ? 60s : 0s);
    });
    session.start();

    conn->fire_open();
    conn->fire_close(exchange::ws::WsClose{.code = 1008, .reason = "connection limit", .from_peer = true});
    EXPECT_EQ(codes, (std::vector<std::optional<std::uint16_t>>{1008}));
    EXPECT_TRUE(manual->pending());
    EXPECT_EQ(manual->nextBackoff(), 60s);
    EXPECT_TRUE(manual->attempt());

    conn->fire_open();
    conn->fire_close("dropped");
    EXPECT_EQ(codes, (std::vector<std::optional<std::uint16_t>>{1008, std::nullopt}));
    EXPECT_EQ(manual->nextBackoff(), 1s);
    session.stop();
}

// Connections are numbered as IWsConnection says: 0 before the first opens, then 1, 2, and so on, the last open one's after a
// close. A frame that names the open connection is sent; any other is refused, and recorded as refused.
TEST(MockWsConnection, SendRefusesAFrameForAConnectionThatIsNotOpen) {
    MockWsConnection conn;
    EXPECT_EQ(conn.connection(), 0u);
    EXPECT_FALSE(conn.send("before any open", 0));
    conn.fire_open();
    EXPECT_EQ(conn.connection(), 1u);
    EXPECT_TRUE(conn.send("first", 1));
    EXPECT_FALSE(conn.send("for a connection not yet open", 2));
    conn.fire_close();
    EXPECT_EQ(conn.connection(), 1u);
    EXPECT_FALSE(conn.send("after the close", 1));
    conn.fire_open();
    EXPECT_EQ(conn.connection(), 2u);
    EXPECT_FALSE(conn.send("for the connection that closed", 1));
    EXPECT_TRUE(conn.send("second", 2));

    EXPECT_EQ(conn.sent(), (std::vector<std::string>{"first", "second"}));
    EXPECT_EQ(conn.refused(), (std::vector<std::string>{"before any open", "for a connection not yet open", "after the close",
                                                        "for the connection that closed"}));
}

// open_next() opens the next connection before its open callback runs, as ixwebsocket does; a frame for it is sent at once,
// and the callback, which run_open_callback() runs, reads the connection's number.
TEST(MockWsConnection, OpenNextNumbersTheConnectionBeforeItsCallbackRuns) {
    MockWsConnection conn;
    std::uint64_t    read_in_callback = 0;
    bool             called           = false;
    conn.set_on_open([&conn, &read_in_callback, &called] {
        called           = true;
        read_in_callback = conn.connection();
    });
    conn.open_next();
    EXPECT_FALSE(called);
    EXPECT_EQ(conn.connection(), 1u);
    EXPECT_TRUE(conn.send("before the callback", 1));
    conn.run_open_callback();
    EXPECT_TRUE(called);
    EXPECT_EQ(read_in_callback, 1u);
}
