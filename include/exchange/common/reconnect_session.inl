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

    try {
        connect();
    } catch (...) {
        const std::lock_guard<std::mutex> lk(mu);
        backoff = std::min(backoff * 2, kMaxReconnectBackoff);
        return false;
    }
    const std::lock_guard<std::mutex> lk(mu);
    backoff = minBackoff;
    return true;
}

inline void ReconnectCore::workerLoop() {
    while (true) {
        {
            std::unique_lock<std::mutex> lk(mu);
            cv.wait(lk, [this] { return stopRequested || reconnectRequested; });
            if (stopRequested) return;
            reconnectRequested = false;
        }

        while (true) {
            {
                std::unique_lock<std::mutex> lk(mu);
                cv.wait_for(lk, backoff, [this] { return stopRequested; });
                if (stopRequested) return;
            }
            if (attemptOnce()) break;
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
    return c->backoff;
}

inline bool ManualReconnect::attempt() {
    const auto c = core();
    if (!c) return false;

    const std::lock_guard<std::mutex> running(c->attemptMu);
    {
        const std::lock_guard<std::mutex> lk(c->mu);
        if (c->stopRequested || !c->reconnectRequested) return false;
        // Cleared before the attempt, as the worker thread does, so a reconnect
        // that ConnectFn itself schedules is still pending when it returns.
        c->reconnectRequested = false;
    }
    if (c->attemptOnce()) return true;

    const std::lock_guard<std::mutex> lk(c->mu);
    c->reconnectRequested = true;
    return false;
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

inline void WsReconnectSession::scheduleReconnect(const std::string& /*reason*/) {
    {
        const std::lock_guard<std::mutex> lk(core_->mu);
        if (core_->stopRequested) return;
        core_->reconnectRequested = true;
    }
    core_->cv.notify_all();
}

} // namespace exchange::ws
