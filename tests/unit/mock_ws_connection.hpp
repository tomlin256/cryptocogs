// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// MockWsConnection — shared test double for ExchangeWsClient suites (Kraken,
// Binance, Coinbase and Crypto.com). Avoids any real network I/O; tests can:
//   - Inspect outbound messages (conn->sent(), a copy taken under a lock), and
//     the frames it refused (conn->refused())
//   - Wait for an outbound message from another thread (conn->wait_for_sent(n))
//   - Inject inbound server frames (conn->inject_message(...))
//   - Simulate connection open/close (conn->fire_open() / fire_close())
//
// It numbers its connections as IWsConnection says: fire_open() opens the next
// one, 1 for the first, and runs the open callback; fire_close() closes it and
// runs the close callback. send() records a frame that names the open
// connection, and refuses any other, as a transport does a frame meant for a
// connection that has closed. open_next() and run_open_callback() are the two
// halves of fire_open(), for a test that opens the next connection before its
// open callback runs, as ixwebsocket does.
//
// The outbound log is safe to use from a second thread (plan tsan-races-in-the-tests, #27): send()
// appends under a lock and wakes the waiters, and sent() copies under the same
// lock. The log is private for that reason: the unlocked read from another
// thread that ThreadSanitizer reported in Execute.BlocksUntilResponse can no
// longer be written. The refusals and the open connection's number are under
// the same lock, so fire_close() may race a send on another thread. The rest
// (the connected flag, the callbacks) is for the test thread, as before;
// inject_message() and fire_close() may be called from a second thread once
// the callbacks are set.

#pragma once

#include "exchange/common/ws.hpp"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

class MockWsConnection : public exchange::ws::IWsConnection {
public:
    // connect() marks the connection as internally ready but does NOT fire
    // on_open automatically – tests call fire_open() for full control.
    void connect()    override { connected_ = true; }
    void disconnect() override { connected_ = false; }
    bool is_connected() const override { return connected_; }

    // The number of the last connection that fire_open() or open_next() opened: 0 before the first.
    std::uint64_t connection() const override {
        const std::lock_guard<std::mutex> lock(mu_);
        return connection_;
    }

    // When `connection` names the open connection, appends msg to the outbound log under the lock, wakes every
    // wait_for_sent() and returns true. Otherwise records msg as refused and returns false.
    bool send(const std::string& msg, const std::uint64_t connection) override {
        {
            const std::lock_guard<std::mutex> lock(mu_);
            if (!open_ || connection != connection_) {
                refused_.push_back(msg);
                return false;
            }
            sent_.push_back(msg);
        }
        sent_cv_.notify_all();
        return true;
    }

    // A copy of everything sent so far, in order, taken under the lock. A copy, so the caller can look at it while the log
    // goes on growing; the temporary lives to the end of the full expression, so conn->sent()[0] is fine.
    std::vector<std::string> sent() const {
        const std::lock_guard<std::mutex> lock(mu_);
        return sent_;
    }

    // A copy of every frame that send() refused, in order, taken under the lock.
    std::vector<std::string> refused() const {
        const std::lock_guard<std::mutex> lock(mu_);
        return refused_;
    }

    // Blocks until at least `count` messages have been sent, and returns true; or until release_waiters() has been called,
    // and returns whether `count` messages had been sent by then. No timeout and no polling: it waits on a condition
    // variable for its predicate, so it returns the moment the predicate is true, whichever thread gets there first. A
    // test that waits for a message that will never come is freed by release_waiters(), from the thread that knows so,
    // and by the test preset's timeout otherwise.
    bool wait_for_sent(const std::size_t count) {
        std::unique_lock<std::mutex> lock(mu_);
        sent_cv_.wait(lock, [this, count] { return sent_.size() >= count || released_; });
        return sent_.size() >= count;
    }

    // Wakes every thread in wait_for_sent(), now and later.
    void release_waiters() {
        {
            const std::lock_guard<std::mutex> lock(mu_);
            released_ = true;
        }
        sent_cv_.notify_all();
    }

    void set_on_message(MessageCb cb) override { msg_cb_  = std::move(cb); }
    void set_on_open(OpenCb cb)       override { open_cb_ = std::move(cb); }
    void set_on_close(CloseCb cb)     override { close_cb_= std::move(cb); }
    void set_on_error(ErrorCb cb)     override { error_cb_= std::move(cb); }

    // Test helpers
    void inject_message(const std::string& raw)  { if (msg_cb_)   msg_cb_(raw);    }
    void fire_open()                              { open_next(); run_open_callback(); }
    void fire_error(const exchange::ws::WsError& error) { if (error_cb_) error_cb_(error); }
    // An error with no HTTP status: any but a refused upgrade.
    void fire_error(const std::string& reason) {
        fire_error(exchange::ws::WsError{.reason = reason, .http_status = std::nullopt});
    }

    // Opens the next connection, numbered one more than the last, without running the open callback.
    void open_next() {
        const std::lock_guard<std::mutex> lock(mu_);
        ++connection_;
        open_ = true;
    }

    void run_open_callback() { if (open_cb_) open_cb_(); }

    // Closes the open connection, so that send() refuses its frames, and then runs the close callback with `close`.
    void fire_close(exchange::ws::WsClose close) {
        {
            const std::lock_guard<std::mutex> lock(mu_);
            open_ = false;
        }
        if (close_cb_) close_cb_(std::move(close));
    }

    // The same for a close with no code, as a connection that dropped has: `reason` is the close's reason text.
    void fire_close(std::string reason = "") {
        fire_close(exchange::ws::WsClose{.code = std::nullopt, .reason = std::move(reason), .from_peer = false});
    }

private:
    bool      connected_{false};
    MessageCb msg_cb_;
    OpenCb    open_cb_;
    CloseCb   close_cb_;
    ErrorCb   error_cb_;

    // The outbound log, the refusals, the open connection and what guards them. mu_ is mutable because sent(), refused()
    // and connection() are logically const but have to take the lock.
    mutable std::mutex       mu_;
    std::condition_variable  sent_cv_;
    std::vector<std::string> sent_;
    std::vector<std::string> refused_;
    std::uint64_t            connection_{0};
    bool                     open_{false};
    bool                     released_{false};
};
