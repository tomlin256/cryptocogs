// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// IxWsConnection against a loopback ix::WebSocketServer (plan transport-callback-lifetimes, #39).
//
// What the destructor promises about the callbacks and the I/O thread. IxWsConnection declares its socket before its four
// callbacks, so on its own the callbacks are destroyed first, and the I/O thread then delivers the final Close (and any
// frame in flight) to a destroyed std::function. These tests drop a connection that is still open and ask the CallbackProbe
// whether any callback was called after one was destroyed.
//
// Real sockets on 127.0.0.1, no network. No sleeps and no timeouts: every wait is on a gate that the I/O thread opens, and a
// wait that never ends is stopped by the test preset's 120 s timeout.
//
// ixwebsocket does not always deliver the final Close. stop() sets a flag and then closes; the I/O thread leaves its loop at
// once if it sees the flag before the socket is closing, and then no handshake runs and no Close is delivered. That happens
// when stop() lands while the thread is still on its way back from a callback, which is where a test that has just waited on
// a gate opened by that callback puts it: about 4 in 100 runs on the Mac (measured, plan transport-callback-lifetimes). So no
// assertion here depends on a Close having been delivered, and the one test that needs one (it is what makes a late call
// possible) repeats the attempt until an attempt has had one.
//
// The tests of reconnection, at the end, run against RawWsServer (raw_ws_server.hpp), which drops a connection with no close
// frame, as a venue or a load balancer that goes away does, and can leave a connection unread.

#include "exchange/common/ix_ws_connection.hpp"
#include "callback_probe.hpp"
#include "raw_ws_server.hpp"

#include <gtest/gtest.h>
#include <ixwebsocket/IXWebSocketServer.h>

#include <unistd.h>

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using exchange::ws::IWsConnection;
using exchange::ws::IxWsConnection;

namespace {

// Opens once; wait() blocks until it has. Many waiters are fine, and so are many open() calls.
class Gate {
public:
    void open() {
        if (!opened_.exchange(true))
            promise_.set_value();
    }
    void wait() const { future_.wait(); }

private:
    std::atomic<bool>        opened_{false};
    std::promise<void>       promise_;
    std::shared_future<void> future_{promise_.get_future().share()};
};

// What the callbacks tell the test. They reach it through g_signals and not through a capture, because on the code these
// tests hunt, the callbacks run after they were destroyed (see callback_probe.hpp).
struct Signals {
    Gate              opened;
    Gate              got_message;
    Gate              closed;
    std::atomic<bool> message_seen{false};
    std::string       message;          // written once, before got_message opens
    std::atomic<int>  close_calls{0};
};

Signals* g_signals = nullptr;

IWsConnection::MessageCb message_cb() {
    return [token = CallbackProbe::token()](const std::string& msg) {
        CallbackProbe::record_call();
        if (!g_signals->message_seen.exchange(true)) {
            g_signals->message = msg;
            g_signals->got_message.open();
        }
    };
}

IWsConnection::OpenCb open_cb() {
    return [token = CallbackProbe::token()]() {
        CallbackProbe::record_call();
        g_signals->opened.open();
    };
}

IWsConnection::CloseCb close_cb() {
    return [token = CallbackProbe::token()](const std::string&) {
        CallbackProbe::record_call();
        g_signals->close_calls.fetch_add(1);
        g_signals->closed.open();
    };
}

IWsConnection::ErrorCb error_cb() {
    return [token = CallbackProbe::token()](const std::string&) {
        CallbackProbe::record_call();
    };
}

void install_callbacks(IxWsConnection& conn) {
    conn.set_on_message(message_cb());
    conn.set_on_open(open_cb());
    conn.set_on_close(close_cb());
    conn.set_on_error(error_cb());
}

// A WebSocket server on 127.0.0.1 that sends "hello" to every client that connects. ixwebsocket cannot report the port it
// bound when asked for port 0, so this scans upward from a port derived from the process id until one binds; two test
// processes under ctest -j then settle on different ports without any randomness.
class LoopbackServer {
public:
    LoopbackServer() {
        const int first_port = 49152 + static_cast<int>(::getpid() % 16000);
        for (int attempt = 0; attempt < 200 && !server_; ++attempt) {
            const int port = first_port + attempt;
            auto candidate = std::make_unique<ix::WebSocketServer>(port, "127.0.0.1");
            candidate->setOnClientMessageCallback(
                [](const std::shared_ptr<ix::ConnectionState>&, ix::WebSocket& ws, const ix::WebSocketMessagePtr& msg) {
                    if (msg->type == ix::WebSocketMessageType::Open)
                        ws.send("hello");
                });
            if (candidate->listenAndStart()) {
                port_   = port;
                server_ = std::move(candidate);
            }
        }
    }

    ~LoopbackServer() {
        if (server_)
            server_->stop();
    }

    LoopbackServer(const LoopbackServer&)            = delete;
    LoopbackServer& operator=(const LoopbackServer&) = delete;

    bool        running() const { return server_ != nullptr; }
    std::string url() const     { return "ws://127.0.0.1:" + std::to_string(port_); }

private:
    std::unique_ptr<ix::WebSocketServer> server_{};
    int                                  port_{0};
};

class IxWsConnectionTest : public ::testing::Test {
protected:
    IxWsConnectionTest()           { fresh_attempt(); }
    ~IxWsConnectionTest() override { g_signals = nullptr; }

    // A new set of signals and a new probe count, for the next connection. Only between connections: nothing of the last
    // one may still be able to call a callback.
    void fresh_attempt() {
        signals_ = std::make_unique<Signals>();
        g_signals = signals_.get();
        probe_.reset();
    }

    // Connects a fresh connection and returns once it is open and has received the server's "hello".
    std::shared_ptr<IxWsConnection> open_connection() {
        auto conn = std::make_shared<IxWsConnection>(server_.url());
        install_callbacks(*conn);
        conn->connect();
        signals_->opened.wait();
        signals_->got_message.wait();
        return conn;
    }

    CallbackProbe            probe_;
    std::unique_ptr<Signals> signals_;
    LoopbackServer           server_;
};

} // namespace

// The harness works: the connection opens and the frame reaches the message callback. Without this, the tests below could pass
// because nothing ever connected.
TEST_F(IxWsConnectionTest, DeliversAFrameToTheMessageCallback) {
    ASSERT_TRUE(server_.running());
    const auto conn = open_connection();
    EXPECT_EQ(signals_->message, "hello");
    EXPECT_TRUE(conn->is_connected());
    conn->disconnect();
}

// The regression test for #39. The connection is dropped while it is open and nobody calls disconnect(). The destructor has to
// stop the socket, which delivers the final Close, while the callbacks are still alive. An attempt in which ixwebsocket
// delivered no Close (see the top of the file) could not have shown the bug, so it is repeated; the attempt that did deliver
// one must have seen no call after a destruction.
TEST_F(IxWsConnectionTest, DroppingAnOpenConnectionStopsItBeforeAnyCallbackIsDestroyed) {
    ASSERT_TRUE(server_.running());
    constexpr int max_attempts = 100;
    bool delivered_a_close = false;
    for (int attempt = 1; attempt <= max_attempts && !delivered_a_close; ++attempt) {
        fresh_attempt();
        {
            const auto conn = open_connection();
        }
        EXPECT_EQ(probe_.calls_after_a_destruction(), 0) << "attempt " << attempt;
        EXPECT_EQ(probe_.destroyed(), 4) << "attempt " << attempt;     // the four callbacks, and nothing else
        EXPECT_LE(signals_->close_calls.load(), 1) << "attempt " << attempt;
        delivered_a_close = signals_->close_calls.load() == 1;
    }
    EXPECT_TRUE(delivered_a_close) << "no attempt in " << max_attempts << " delivered a Close, so none could show the bug";
}

// disconnect() first (what the Crypto.com and Coinbase examples do), then the drop: the destructor's stop() is a second one
// and must not deliver a Close of its own or call anything after a destruction.
TEST_F(IxWsConnectionTest, DisconnectThenDropDeliversNoSecondClose) {
    ASSERT_TRUE(server_.running());
    int closes_after_disconnect = -1;
    {
        const auto conn = open_connection();
        conn->disconnect();
        closes_after_disconnect = signals_->close_calls.load();
        EXPECT_LE(closes_after_disconnect, 1);
        EXPECT_FALSE(conn->is_connected());
    }
    EXPECT_EQ(signals_->close_calls.load(), closes_after_disconnect);
    EXPECT_EQ(probe_.calls_after_a_destruction(), 0);
    EXPECT_EQ(probe_.destroyed(), 4);
}

// No connect(), so no thread and nothing to stop: the destructor returns, and no callback runs.
TEST_F(IxWsConnectionTest, DroppingAConnectionThatWasNeverConnectedReturns) {
    {
        IxWsConnection conn("ws://127.0.0.1:1");
        install_callbacks(conn);
    }
    EXPECT_EQ(probe_.calls(), 0);
    EXPECT_EQ(probe_.destroyed(), 4);
    EXPECT_EQ(signals_->close_calls.load(), 0);
}

// The connection is dropped from the test's thread while it reconnects: after the server has dropped the first connection
// with no close frame, the close is reported and the next ix::WebSocket is being made, or has just opened. Every I/O thread
// is stopped before any callback is destroyed.
TEST_F(IxWsConnectionTest, DroppingAConnectionWhileItReconnectsStopsEveryThreadFirst) {
    RawWsServer raw;
    ASSERT_TRUE(raw.listening());
    {
        const auto conn = std::make_shared<IxWsConnection>(raw.url());
        install_callbacks(*conn);
        conn->connect();
        signals_->opened.wait();
        raw.drop(1);
        signals_->closed.wait();                              // the next connection starts as the close callback returns
    }
    EXPECT_EQ(probe_.calls_after_a_destruction(), 0);
    EXPECT_EQ(probe_.destroyed(), 4);
}

// ─────────────────────────────────────────────────────────────────────────────
// Reconnection. Each connection is an ix::WebSocket of its own: when one
// closes, the next starts once the close callback has returned, and is
// numbered one more. A frame names the connection that it is for, and goes out
// on it or on none: bytes that a connection could not write before it closed
// die with it. No sleeps: every wait is on a condition variable that a
// callback, or the server's thread, notifies.
// ─────────────────────────────────────────────────────────────────────────────

namespace {

// What a connection's callbacks have reported: for each open, the number that connection() gave inside the open callback,
// and the closes. The callbacks use this object, which must outlive the connection's I/O threads, so a test declares it
// before the connection.
class Reports {
public:
    // after_close, if set, runs in the close callback once the close has been counted.
    void install(IxWsConnection& conn, std::function<void()> after_close = {}) {
        conn.set_on_open([this, &conn] { opened(conn.connection()); });
        conn.set_on_close([this, after_close = std::move(after_close)](const std::string&) {
            closed();
            if (after_close)
                after_close();
        });
        conn.set_on_message([](const std::string&) {});
        conn.set_on_error([](const std::string&) {});
    }

    int closes() const {
        const std::lock_guard<std::mutex> lock(mu_);
        return closes_;
    }

    // Blocks until `count` opens have been reported, and returns the number that each read.
    std::vector<std::uint64_t> wait_for_opens(const std::size_t count) {
        std::unique_lock<std::mutex> lock(mu_);
        changed_.wait(lock, [&] { return opens_.size() >= count; });
        return opens_;
    }

    // Blocks until `count` closes have been reported.
    void wait_for_closes(const int count) {
        std::unique_lock<std::mutex> lock(mu_);
        changed_.wait(lock, [&] { return closes_ >= count; });
    }

    std::size_t opens() const {
        const std::lock_guard<std::mutex> lock(mu_);
        return opens_.size();
    }

private:
    void opened(const std::uint64_t number) {
        {
            const std::lock_guard<std::mutex> lock(mu_);
            opens_.push_back(number);
        }
        changed_.notify_all();
    }

    void closed() {
        {
            const std::lock_guard<std::mutex> lock(mu_);
            ++closes_;
        }
        changed_.notify_all();
    }

    mutable std::mutex         mu_;
    std::condition_variable    changed_;
    std::vector<std::uint64_t> opens_;
    int                        closes_{0};
};

// Larger than the socket buffers of both ends together, on the platforms the tests run on: while the server reads none of a
// frame of this size, most of it waits in the client's ix::WebSocket.
constexpr std::size_t kLargerThanTheSocketBuffers = std::size_t{16} << 20U;

}  // namespace

// After the server drops the connection with no close frame, the close is reported and a fresh connection opens, numbered 2,
// whose open callback reads its own number; a frame for it is sent on it.
TEST(IxWsConnectionReconnect, OpensTheNextConnectionAfterADrop) {
    RawWsServer server;
    ASSERT_TRUE(server.listening());
    Reports        reports;
    IxWsConnection conn(server.url());
    reports.install(conn);
    conn.connect();
    EXPECT_EQ(reports.wait_for_opens(1), std::vector<std::uint64_t>{1});
    EXPECT_TRUE(conn.is_connected());

    server.drop(1);
    reports.wait_for_closes(1);
    EXPECT_EQ(reports.wait_for_opens(2), (std::vector<std::uint64_t>{1, 2}));
    EXPECT_EQ(conn.connection(), 2u);
    EXPECT_TRUE(conn.send("after the drop", 2));
    EXPECT_EQ(server.wait_for_frames(2, 1), std::vector<std::string>{"after the drop"});
    conn.disconnect();
}

// A frame that names a connection other than the open one is refused and sent nowhere: before the first connection opens, for
// the connection that has closed, and for one that has not opened yet. Connection 2's first frame is the one sent for it.
TEST(IxWsConnectionReconnect, RefusesAFrameForAConnectionThatIsNotOpen) {
    RawWsServer server;
    ASSERT_TRUE(server.listening());
    Reports        reports;
    IxWsConnection conn(server.url());
    reports.install(conn);
    EXPECT_FALSE(conn.send("before any connection", 0));
    conn.connect();
    reports.wait_for_opens(1);
    server.drop(1);
    reports.wait_for_opens(2);

    EXPECT_FALSE(conn.send("for the connection that closed", 1));
    EXPECT_FALSE(conn.send("for a connection not yet open", 3));
    EXPECT_TRUE(conn.send("for the open one", 2));
    EXPECT_EQ(server.wait_for_frames(2, 1), std::vector<std::string>{"for the open one"});
    conn.disconnect();
}

// A frame larger than the socket buffers, which the server does not read, still waits in good part in the client when the
// server drops the connection: those bytes die with it. The next connection's first frame is the next one sent, "next" (a
// final, masked text frame of 4 bytes: "81 84"), and not the rest of the large one.
TEST(IxWsConnectionReconnect, BytesLeftUnwrittenDoNotReachTheNextConnection) {
    RawWsServer server(/*unread=*/1);
    ASSERT_TRUE(server.listening());
    Reports        reports;
    IxWsConnection conn(server.url());
    reports.install(conn);
    conn.connect();
    reports.wait_for_opens(1);

    EXPECT_TRUE(conn.send(std::string(kLargerThanTheSocketBuffers, 'a'), 1));
    server.drop(1);                                           // with the frame unread: a reset
    reports.wait_for_closes(1);
    reports.wait_for_opens(2);
    EXPECT_TRUE(conn.send("next", 2));
    ASSERT_EQ(server.wait_for_headers(2, 1).front(), "81 84");
    EXPECT_EQ(server.wait_for_frames(2, 1), std::vector<std::string>{"next"});
    conn.disconnect();
}

// disconnect() with a large frame partly unwritten stops the connection, opens no other and refuses its frames; connect() then
// opens a fresh connection, numbered 2, whose first frame is the next one sent.
TEST(IxWsConnectionReconnect, ConnectAfterDisconnectStartsAfresh) {
    RawWsServer server(/*unread=*/1);
    ASSERT_TRUE(server.listening());
    Reports        reports;
    IxWsConnection conn(server.url());
    reports.install(conn);
    conn.connect();
    reports.wait_for_opens(1);
    EXPECT_TRUE(conn.send(std::string(kLargerThanTheSocketBuffers, 'a'), 1));

    conn.disconnect();
    EXPECT_FALSE(conn.is_connected());
    EXPECT_FALSE(conn.send("after the disconnect", 1));
    EXPECT_EQ(reports.opens(), 1u);

    conn.connect();
    EXPECT_EQ(reports.wait_for_opens(2), (std::vector<std::uint64_t>{1, 2}));
    EXPECT_TRUE(conn.send("next", 2));
    ASSERT_EQ(server.wait_for_headers(2, 1).front(), "81 84");
    EXPECT_EQ(server.wait_for_frames(2, 1), std::vector<std::string>{"next"});
    conn.disconnect();
}

// A send from the close callback, for the connection that is closing, is refused: the connection is no longer the open one
// once its close is reported. The next connection opens, and a frame for it is sent on it.
TEST(IxWsConnectionReconnect, SendFromTheCloseCallbackIsRefused) {
    RawWsServer server;
    ASSERT_TRUE(server.listening());
    std::promise<bool> sent_in_close;
    std::atomic<bool>  first_close{true};
    Reports            reports;
    IxWsConnection     conn(server.url());
    reports.install(conn);
    conn.set_on_close([&sent_in_close, &first_close, &conn](const std::string&) {
        if (first_close.exchange(false))
            sent_in_close.set_value(conn.send("from the close callback", 1));
    });
    conn.connect();
    reports.wait_for_opens(1);

    server.drop(1);
    EXPECT_FALSE(sent_in_close.get_future().get());
    reports.wait_for_opens(2);
    EXPECT_TRUE(conn.send("next", 2));
    EXPECT_EQ(server.wait_for_frames(2, 1), std::vector<std::string>{"next"});
    conn.disconnect();
}

// A connect() from the close callback that disconnect() reports, as a disconnect callback that reconnects makes: when
// disconnect() has returned, nothing is open and the server has seen one handshake, and a connect() made then opens the next
// connection. It does not show that the connect() during disconnect() started nothing: the handshake of a connection that
// it started may reach the server after these checks. ixwebsocket does not always deliver the Close of a connection that a
// stop ends (see the top of the file), so the attempt is repeated until a close was reported during disconnect().
TEST(IxWsConnectionReconnect, ConnectDuringDisconnectLeavesNothingOpenWhenItReturns) {
    constexpr int max_attempts     = 20;
    bool          reported_a_close = false;
    for (int attempt = 1; attempt <= max_attempts && !reported_a_close; ++attempt) {
        RawWsServer server;
        ASSERT_TRUE(server.listening());
        std::atomic<bool> disconnecting{false};
        Reports           reports;
        IxWsConnection    conn(server.url());
        reports.install(conn, [&conn, &disconnecting] {
            if (disconnecting.load())
                conn.connect();
        });
        conn.connect();
        reports.wait_for_opens(1);

        disconnecting = true;
        conn.disconnect();
        disconnecting    = false;
        reported_a_close = reports.closes() == 1;
        EXPECT_FALSE(conn.is_connected()) << "attempt " << attempt;
        EXPECT_EQ(server.handshakes(), 1) << "attempt " << attempt;

        conn.connect();
        EXPECT_EQ(reports.wait_for_opens(2), (std::vector<std::uint64_t>{1, 2})) << "attempt " << attempt;
        EXPECT_EQ(server.handshakes(), 2) << "attempt " << attempt;
        conn.disconnect();
    }
    EXPECT_TRUE(reported_a_close) << "no attempt in " << max_attempts << " reported a close during disconnect()";
}

// A send whose write fails inside ixwebsocket returns false, and the close callback runs inside it, on the sending thread,
// with no lock of IxWsConnection held, since the close takes that lock. The I/O thread is held inside a message callback, so
// that the server's reset reaches the client before the I/O thread can see it, and the first write after the reset is the
// sender's. When the reset arrives is the kernel's affair: an attempt sends up to a bound of frames after the server has
// closed, and attempts are repeated, up to a bound, until a send has failed that way. Nothing waits on the clock.
TEST(IxWsConnectionReconnect, SendWhoseWriteFailsReturnsFalseAndClosesOnItsThread) {
    constexpr int max_attempts  = 10;
    constexpr int max_sends     = 1000;
    bool          failed_inside = false;
    for (int attempt = 1; attempt <= max_attempts && !failed_inside; ++attempt) {
        RawWsServer server(/*unread=*/1);
        ASSERT_TRUE(server.listening());
        Gate                  opened;
        Gate                  holding;
        Gate                  release;
        std::atomic<bool>     closed_on_the_sender{false};
        const std::thread::id sender = std::this_thread::get_id();
        IxWsConnection        conn(server.url());
        conn.set_on_open([&opened] { opened.open(); });
        conn.set_on_message([&holding, &release](const std::string& msg) {
            if (msg == "hold") {
                holding.open();
                release.wait();
            }
        });
        conn.set_on_close([&closed_on_the_sender, sender](const std::string&) {
            if (std::this_thread::get_id() == sender)
                closed_on_the_sender = true;
        });
        conn.set_on_error([](const std::string&) {});
        conn.connect();
        opened.wait();
        server.send_text(1, "hold");
        holding.wait();                                       // the I/O thread is held inside the message callback
        EXPECT_TRUE(conn.send("left unread", 1)) << "attempt " << attempt;
        server.drop(1);                                       // the server closes with that frame unread: a reset
        server.wait_for_closed(1);
        for (int sends = 0; sends < max_sends && !failed_inside; ++sends) {
            const bool sent = conn.send("after the reset", 1);
            if (closed_on_the_sender.load()) {
                EXPECT_FALSE(sent) << "attempt " << attempt;
                failed_inside = true;
            }
        }
        release.open();
        conn.disconnect();
    }
    EXPECT_TRUE(failed_inside) << "no attempt in " << max_attempts << " had a send fail inside ixwebsocket";
}
