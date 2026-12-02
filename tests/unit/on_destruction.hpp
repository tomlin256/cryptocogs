// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Captures that use a WebSocket client when they are destroyed, for the tests of a client that lets go of a callback (a
// cancel(), a callback that another replaces): the client must destroy it with none of its locks held. Either client's tests
// use them, inside a callback large enough that the client holds its only copy.
//
//   LargeCallback{cancel_on_destruction(other, threw)}                                  // cancels `other` when destroyed
//   LargeCallback{std::make_shared<LockOnDestruction>(caller_lock, destroying, threw)}  // waits for caller_lock
//   let_go_while_another_thread_uses_the_client(caller_lock, destroying,
//                                               [&] { handle.cancel(); },               // lets go of the callback
//                                               [&] { other.cancel(); });               // the other thread's use
//
// CancelOnDestruction uses the client on the thread that destroys it: a client that destroys it under a lock that cancel()
// takes deadlocks on that thread. LockOnDestruction waits, when it is destroyed, for a lock of the caller's that another thread
// holds while it uses the client: a client that destroys it under a lock that the other thread needs deadlocks between the
// two, which a recursive lock does not cure. A promise, a future and the lock order the threads; nothing waits on the clock.
//
// A destructor must not throw, so each one catches what it calls and sets `threw`.

#pragma once

#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

// Cancels the subscription of `handle` (an exchange::ws::SubscriptionHandle or a CoinbaseSubscriptionHandle) when it is
// destroyed.
template<typename Handle>
struct CancelOnDestruction {
    Handle                handle;
    std::shared_ptr<bool> threw;

    CancelOnDestruction(Handle h, std::shared_ptr<bool> t) : handle(std::move(h)), threw(std::move(t)) {}
    CancelOnDestruction(const CancelOnDestruction&)            = delete;
    CancelOnDestruction& operator=(const CancelOnDestruction&) = delete;
    CancelOnDestruction(CancelOnDestruction&&)                 = delete;
    CancelOnDestruction& operator=(CancelOnDestruction&&)      = delete;

    ~CancelOnDestruction() {
        try {
            handle.cancel();
        } catch (...) {
            *threw = true;
        }
    }
};

// A CancelOnDestruction of a copy of `handle`, which shares the handle's state, for a callback to capture.
template<typename Handle>
std::shared_ptr<CancelOnDestruction<Handle>> cancel_on_destruction(Handle handle, std::shared_ptr<bool> threw) {
    return std::make_shared<CancelOnDestruction<Handle>>(std::move(handle), std::move(threw));
}

// Says through `destroying` that it is being destroyed, then takes `lock`, a lock of the caller's, and lets it go.
struct LockOnDestruction {
    std::shared_ptr<std::mutex>         lock;
    std::shared_ptr<std::promise<void>> destroying;
    std::shared_ptr<bool>               threw;

    LockOnDestruction(std::shared_ptr<std::mutex> l, std::shared_ptr<std::promise<void>> d, std::shared_ptr<bool> t)
        : lock(std::move(l)), destroying(std::move(d)), threw(std::move(t)) {}
    LockOnDestruction(const LockOnDestruction&)            = delete;
    LockOnDestruction& operator=(const LockOnDestruction&) = delete;
    LockOnDestruction(LockOnDestruction&&)                 = delete;
    LockOnDestruction& operator=(LockOnDestruction&&)      = delete;

    ~LockOnDestruction() {
        try {
            destroying->set_value();
            const std::lock_guard<std::mutex> held(*lock);
        } catch (...) {
            *threw = true;
        }
    }
};

// Runs `let_go`, which makes the client let go of a callback whose capture is a LockOnDestruction of `caller_lock` and
// `destroying`, while another thread holds caller_lock: that thread takes it before let_go starts, waits until the capture is
// being destroyed, runs `use`, which uses the client, and then lets the lock go. The capture waits for the lock, so let_go ends
// after use, and neither ends if the client holds a lock that use needs while it destroys the callback.
inline void let_go_while_another_thread_uses_the_client(const std::shared_ptr<std::mutex>&         caller_lock,
                                                        const std::shared_ptr<std::promise<void>>& destroying,
                                                        const std::function<void()>& let_go, const std::function<void()>& use) {
    std::promise<void> holding;
    auto               held = holding.get_future();
    std::thread other([&caller_lock, &holding, &use, destroyed = destroying->get_future()] {
        const std::lock_guard<std::mutex> lock(*caller_lock);
        holding.set_value();
        destroyed.wait();
        use();
    });
    held.wait();
    let_go();
    other.join();
}
