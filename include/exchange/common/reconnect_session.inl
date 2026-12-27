// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// exchange/common/reconnect_session.inl — WsReconnectSession method implementations.
// Included at the bottom of reconnect_session.hpp; never include directly.

#pragma once

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace exchange::ws {

namespace detail {

inline ReconnectCore::ReconnectCore(Fn connectFn, Fn disconnectFn,
                                    const std::chrono::milliseconds minBackoffIn)
    : connect(std::move(connectFn))
    , disconnect(std::move(disconnectFn))
    , minBackoff(minBackoffIn)
    , backoff(minBackoffIn)
{}

inline bool ReconnectCore::attemptOnce() {
    // DisconnectFn must not throw (reconnect_session.hpp). This catch defends that
    // contract and is not an error path: a throw that escaped the worker thread
    // would end it in std::terminate, and there is no error channel here, so the
    // reconnect goes on.
    try { disconnect(); } catch (...) {}  // NOLINT(bugprone-empty-catch)

    std::uint64_t schedulesBefore = 0;
    {
        const std::lock_guard<std::mutex> lk(mu);
        schedulesBefore = schedules;
    }
    try {
        connect();
    } catch (...) {
        const std::lock_guard<std::mutex> lk(mu);
        backoff = std::min(backoff * 2, kMaxReconnectBackoff);
        return false;
    }
    const std::lock_guard<std::mutex> lk(mu);
    backoff = minBackoff;
    if (schedules == schedulesBefore)
        atLeast = std::chrono::milliseconds{0};
    return true;
}

inline bool ReconnectCore::attemptPending() {
    {
        const std::lock_guard<std::mutex> lk(mu);
        if (stopRequested || !reconnectRequested) return false;
        reconnectRequested = false;
    }
    if (attemptOnce()) return true;

    const std::lock_guard<std::mutex> lk(mu);
    reconnectRequested = true;
    return false;
}

inline std::chrono::milliseconds ReconnectCore::nextWait() const {
    return std::max(backoff, atLeast);
}

inline void ReconnectCore::workerLoop() {
    while (true) {
        {
            std::unique_lock<std::mutex> lk(mu);
            cv.wait(lk, [this] { return stopRequested || reconnectRequested; });
            if (stopRequested) return;
        }

        while (true) {
            {
                // The wait is measured from here. A scheduleReconnect that comes
                // meanwhile with a longer atLeast wakes this, and the rest of the
                // longer wait is waited out.
                std::unique_lock<std::mutex> lk(mu);
                const auto began = std::chrono::steady_clock::now();
                while (true) {
                    const std::chrono::milliseconds wait = nextWait();
                    const bool woken = cv.wait_until(lk, began + wait,
                                                     [this, wait] { return stopRequested || nextWait() != wait; });
                    if (stopRequested) return;
                    if (!woken) break;
                }
            }
            if (attemptPending()) break;
        }
    }
}

} // namespace detail

// ── ManualReconnect ──────────────────────────────────────────────────────────

inline std::shared_ptr<detail::ReconnectCore> ManualReconnect::core() const {
    const std::lock_guard<std::mutex> lk(mu_);
    return core_.lock();
}

inline bool ManualReconnect::pending() const {
    const auto c = core();
    if (!c) return false;
    const std::lock_guard<std::mutex> lk(c->mu);
    return c->reconnectRequested && !c->stopRequested;
}

inline std::chrono::milliseconds ManualReconnect::nextBackoff() const {
    const auto c = core();
    if (!c) return std::chrono::milliseconds{0};
    const std::lock_guard<std::mutex> lk(c->mu);
    return c->nextWait();
}

inline bool ManualReconnect::attempt() {
    const auto c = core();
    if (!c) return false;

    const std::lock_guard<std::mutex> running(c->attemptMu);
    return c->attemptPending();
}

// ── WsReconnectSession ───────────────────────────────────────────────────────

inline WsReconnectSession::WsReconnectSession(ConnectFn    connect,
                                               DisconnectFn disconnect,
                                               const std::chrono::milliseconds minBackoff,
                                               const ManualPtr& manual)
    : core_(std::make_shared<detail::ReconnectCore>(std::move(connect), std::move(disconnect),
                                                    minBackoff))
    , manual_(manual != nullptr)
{
    if (manual) {
        const std::lock_guard<std::mutex> lk(manual->mu_);
        if (!manual->core_.expired()) {
            throw std::logic_error("ManualReconnect already drives a live WsReconnectSession");
        }
        manual->core_ = core_;
    }
}

inline WsReconnectSession::~WsReconnectSession() {
    stop();
}

inline void WsReconnectSession::start() {
    core_->connect();
    if (!manual_) {
        worker_ = std::thread([core = core_] { core->workerLoop(); });
    }
}

inline void WsReconnectSession::stop() {
    {
        const std::lock_guard<std::mutex> lk(core_->mu);
        core_->stopRequested = true;
    }
    core_->cv.notify_all();

    if (worker_.joinable())
        worker_.join();

    // Wait out a manual attempt that is running; one that starts after this sees
    // stopRequested and does nothing.
    { const std::lock_guard<std::mutex> running(core_->attemptMu); }

    // DisconnectFn must not throw (reconnect_session.hpp). This catch defends that
    // contract and is not an error path: stop() runs from the destructor, which
    // must not throw, and the session has no error channel to report to.
    try { core_->disconnect(); } catch (...) {}  // NOLINT(bugprone-empty-catch)
}

inline void WsReconnectSession::scheduleReconnect(const std::string& /*reason*/,
                                                  const std::chrono::milliseconds atLeast) {
    if (atLeast < std::chrono::milliseconds{0})
        throw std::invalid_argument("WsReconnectSession::scheduleReconnect: atLeast is negative");
    {
        const std::lock_guard<std::mutex> lk(core_->mu);
        if (core_->stopRequested) return;
        core_->reconnectRequested = true;
        core_->atLeast            = std::max(core_->atLeast, atLeast);
        ++core_->schedules;
    }
    core_->cv.notify_all();
}

} // namespace exchange::ws
