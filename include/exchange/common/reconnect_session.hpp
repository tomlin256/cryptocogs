// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/common/reconnect_session.hpp
// WsReconnectSession — transport-level WebSocket reconnect machinery.
//
// Encapsulates the background thread, mutex/cv, exponential backoff, and stop
// signal that every reconnecting WebSocket consumer needs.  Callers supply two
// callbacks and never implement the thread machinery themselves:
//
//   ConnectFn    — called to open (or re-open) the connection; throws on failure.
//   DisconnectFn — called to tear down the current connection before reconnecting,
//                  and once more on stop(). Must not throw.
//
// Typical usage, with conn an IxWsConnection:
//   // Leave reconnecting to the session. Without this, conn opens the next
//   // connection as soon as its close callback has returned, whatever the wait.
//   conn.set_reconnect_after_close(false);
//   WsReconnectSession session(
//       [&]{ conn.connect(); },
//       [&]{ conn.disconnect(); }
//   );
//   conn.set_on_close([&](WsClose close) {
//       // A close that a prompt reconnect would only repeat waits longer.
//       session.scheduleReconnect(to_string(close), close.code == 1008 ? 60s : 0s);
//   });
//   session.start();
//   // On shutdown:
//   session.stop();
//
// Backoff: initial = minBackoff (default 1 s), doubles per consecutive failure,
// caps at 60 s.  Resets to minBackoff after a successful connect. A caller that
// wants a longer wait after one close gives it to scheduleReconnect.
//
// The session waits; it does not touch the connection until the wait has run, when
// it calls DisconnectFn. A transport that reconnects of its own accord is not held
// by the wait, so it must be told not to, as above.
//
// Two modes, chosen at construction:
//
//   threaded (the default)  a worker thread of the session's own waits out the
//                           backoff on the real clock and runs each attempt.
//   manual                  given a ManualReconnect, the session starts no thread
//                           and waits for nothing: a scheduled reconnect stays
//                           pending until ManualReconnect::attempt() runs one
//                           attempt on its caller's thread. It is how a test of
//                           code that holds a session steps a reconnect with no
//                           clock and no second thread:
//
//   auto manual = std::make_shared<ManualReconnect>();
//   WsReconnectSession session(connect, disconnect, 1s, manual);
//   session.start();
//   session.scheduleReconnect("dropped");   // manual->pending() is true
//   manual->attempt();                      // disconnect, connect: here, now
//
// Both modes run the same attempt (DisconnectFn, then ConnectFn, then the backoff
// arithmetic); the worker thread adds only the waiting.
//
// Neither callback may call stop() or destroy the session: stop() waits for the
// attempt that is running.

#include "exchange/common/cxx_standard.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace exchange::ws {

namespace detail {

// The cap on the backoff; WsReconnectSession::kMaxBackoff is its public name.
inline constexpr std::chrono::milliseconds kMaxReconnectBackoff{60000};

// What a session, its worker thread and its ManualReconnect share. The worker
// and the driver hold it by shared_ptr, so neither refers to the session.
struct ReconnectCore {
    using Fn = std::function<void()>;

    ReconnectCore(Fn connectFn, Fn disconnectFn, std::chrono::milliseconds minBackoffIn);

    // One attempt on the calling thread: disconnect, then connect. True when it
    // connected, which puts the backoff back at minBackoff; false when connect
    // threw, which doubles it up to the cap. One caller at a time.
    bool attemptOnce();

    // Takes the pending reconnect and runs one attempt of it. False, having done
    // nothing, when none is pending or stop is requested. The request is taken
    // before the attempt, so every scheduleReconnect made up to then is one
    // reconnect, and one that ConnectFn itself makes is still pending after it.
    // A failed attempt leaves the reconnect pending. One caller at a time.
    bool attemptPending();

    // The wait before the next attempt: the backoff, or atLeast when that is
    // longer. Call with mu held.
    std::chrono::milliseconds nextWait() const;

    // The threaded mode's loop: wait for a request, wait out nextWait(), attempt,
    // until one connects; return when stop is requested.
    void workerLoop();

    const Fn                        connect;
    const Fn                        disconnect;
    const std::chrono::milliseconds minBackoff;

    std::mutex                mu;                      // guards the six below
    std::condition_variable   cv;
    bool                      stopRequested{false};
    bool                      reconnectRequested{false};
    std::chrono::milliseconds backoff;                 // doubles per failed attempt, minBackoff after a connect
    // The longest delay that a scheduleReconnect has asked for since the last
    // connect, and how many calls have asked for one: an attempt that connects
    // clears atLeast unless a call came while it ran (schedules has moved), as
    // one from ConnectFn does, which is for the reconnect after it.
    std::chrono::milliseconds atLeast{0};
    std::uint64_t             schedules{0};

    // Held across a manual attempt; stop() takes it, so stop() returns only when
    // no attempt is running and none can start.
    std::mutex attemptMu;
};

} // namespace detail

class WsReconnectSession;

// Runs the reconnects of the one WsReconnectSession it was given to, on the
// caller's thread, one attempt per call. With no session (none constructed with
// it yet, or that one destroyed) nothing is pending and attempt() does nothing.
// attempt() must not be called from a callback of the connection that
// DisconnectFn tears down, as DisconnectFn may join that connection's thread.
class ManualReconnect {
public:
    // A reconnect has been scheduled, no attempt has connected since, and the
    // session has not been stopped.
    bool pending() const;

    // What a threaded session would wait before the next attempt: minBackoff for
    // the first attempt of a reconnect, doubled after each failed one, capped at
    // WsReconnectSession::kMaxBackoff; or the delay that scheduleReconnect was
    // given for this reconnect, when that is longer. Zero with no session.
    std::chrono::milliseconds nextBackoff() const;

    // One attempt, here and now: DisconnectFn, then ConnectFn. True when it
    // connected (nothing is pending unless ConnectFn scheduled another reconnect,
    // and the backoff is back at minBackoff). False when ConnectFn threw (still
    // pending, backoff doubled) and when there was nothing to attempt: none
    // pending, the session stopped, or no session.
    bool attempt();

private:
    friend class WsReconnectSession;

    std::shared_ptr<detail::ReconnectCore> core() const;

    mutable std::mutex                   mu_;
    std::weak_ptr<detail::ReconnectCore> core_;   // the attached session's; guarded by mu_
};

class WsReconnectSession {
public:
    using ConnectFn    = std::function<void()>;
    using DisconnectFn = std::function<void()>;
    using ManualPtr    = std::shared_ptr<ManualReconnect>;

    static constexpr std::chrono::milliseconds kMaxBackoff = detail::kMaxReconnectBackoff;

    // A session given `manual` is in the manual mode and that driver runs its
    // reconnects; throws std::logic_error if the driver already has a live session.
    WsReconnectSession(ConnectFn    connect,
                       DisconnectFn disconnect,
                       std::chrono::milliseconds minBackoff = std::chrono::seconds{1},
                       const ManualPtr& manual = nullptr);

    ~WsReconnectSession();

    WsReconnectSession(const WsReconnectSession&)            = delete;
    WsReconnectSession& operator=(const WsReconnectSession&) = delete;

    // Establish the initial connection and, in the threaded mode, start the
    // background reconnect thread. Calls ConnectFn on the calling thread; throws
    // if the initial connect fails.
    void start();

    // Stop reconnecting (the worker thread has exited and no manual attempt is
    // running or can start when this returns), then call DisconnectFn to tear
    // down the live connection.
    void stop();

    // Schedule a reconnect attempt.  Safe to call from any thread. Does nothing
    // once stop() has been called.
    //
    // atLeast is the least that the session waits before each attempt of this
    // reconnect, for a close that a prompt reconnect would only repeat (a venue
    // that closes with a policy code while a limit is exceeded): the wait is the
    // backoff or atLeast, whichever is longer, until an attempt connects. The
    // caller chooses it, from the WsClose its close callback was given, and it is
    // not capped at kMaxBackoff. Calls made before that connect are one
    // reconnect, with the longest atLeast among them; one made while the worker
    // thread is already waiting takes effect on that wait. Throws
    // std::invalid_argument if atLeast is negative.
    void scheduleReconnect(const std::string& reason = "", std::chrono::milliseconds atLeast = {});

private:
    std::shared_ptr<detail::ReconnectCore> core_;
    bool                                   manual_;
    std::thread                            worker_;
};

} // namespace exchange::ws

#include "exchange/common/reconnect_session.inl"
