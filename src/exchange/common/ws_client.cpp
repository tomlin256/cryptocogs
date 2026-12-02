// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/common/ws_client.hpp"

#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace exchange::ws {

// SubscriptionHandle and RateLimitedWsErrorHandler are implemented in ws.cpp.

namespace {

// The key of request id in pending_: the id in decimal, which is the
// correlation id that each adapter's identifier gives an answer to a request of
// this client.
std::string pending_key(const int64_t id) { return std::to_string(id); }

} // namespace

// ─────────────────────────────────────────────────────────────────────────────
// ExchangeWsClient
// ─────────────────────────────────────────────────────────────────────────────

void ExchangeWsClient::init() {
    if (!error_handler_)
        error_handler_ = std::make_shared<RateLimitedWsErrorHandler>();

    // A connection that is already open has had its open callback before this client could see it: its frames name it from
    // here on, as a flush would have made them.
    if (conn_->is_connected()) {
        const std::lock_guard<std::mutex> lk(send_mu_);
        connection_ = conn_->connection();
        connected_.store(true);
    }

    auto weak_self = std::weak_ptr<ExchangeWsClient>(shared_from_this());

    conn_->set_on_message([weak_self](const std::string& raw) {
        if (auto self = weak_self.lock()) self->on_raw_message(raw);
    });
    conn_->set_on_open([weak_self]() {
        if (auto self = weak_self.lock()) self->on_open_handler();
    });
    conn_->set_on_close([weak_self](std::string reason) {
        if (auto self = weak_self.lock()) self->on_close_handler(std::move(reason));
    });
    conn_->set_on_error([weak_self](const std::string& reason) {
        if (auto self = weak_self.lock())
            self->error_handler_->on_connection_error(reason);
    });
}

void ExchangeWsClient::set_on_disconnect(std::function<void(std::string)> cb) {
    disconnect_cb_ = std::move(cb);
}

int64_t ExchangeWsClient::gen_req_id() { return next_req_id_.fetch_add(1); }

void ExchangeWsClient::cancel_subscription(const std::string& route_key,
                                            const std::string& unsub_json) {
    // Destroyed when this function ends, after enqueue_or_send and with no lock held: what the subscription's callback
    // captured is the caller's, and its destructor may use this client.
    SubscriptionMap::node_type cancelled;
    // The count of closes as the cancel begins: when a close comes before the unsubscribe frame is sent or queued, it is
    // neither, since the subscription ended with that connection.
    const std::uint64_t closes_seen = closes_.load();
    {
        const std::lock_guard<std::mutex> lk(subs_mu_);
        cancelled = subscriptions_.extract(route_key);
    }
    enqueue_or_send(unsub_json, std::nullopt, closes_seen);
}

void ExchangeWsClient::register_and_send(const int64_t id, PendingRequest request, const std::string& frame) {
    const std::string key = pending_key(id);
    // Read in the hold of pending_mu_ that registers the request: a close moves the count in the hold that takes the
    // requests out, so the count has moved exactly when a close has come since the registration, and that close took the
    // request out if it was still waiting.
    std::uint64_t closes_seen = 0;
    {
        const std::lock_guard<std::mutex> lk(pending_mu_);
        pending_.insert_or_assign(key, std::move(request));
        closes_seen = closes_.load();
    }
    try {
        enqueue_or_send(frame, key, closes_seen);
    } catch (...) {
        const std::lock_guard<std::mutex> lk(pending_mu_);
        pending_.erase(key);
        throw;
    }
}

bool ExchangeWsClient::answered_within(const int64_t id,
                                       std::condition_variable& wake,
                                       const std::chrono::milliseconds timeout) {
    const std::string key = pending_key(id);
    // Destroyed when this function returns, after the lock is released: what a
    // subscription's callback captured is the caller's, and its destructor may
    // use this client.
    PendingMap::node_type given_up;
    {
        std::unique_lock<std::mutex> lk(pending_mu_);
        if (wake.wait_for(lk, timeout, [&] { return !pending_.contains(key); }))
            return true;
        // The request is there: the wait's last look found it under this hold.
        given_up = pending_.extract(key);
    }
    return false;
}

void ExchangeWsClient::fail_request(const PendingRequest& request, const std::string_view error) {
    if (request.wake)
        request.wake->notify_one();
    // This runs in the transport's open and close callbacks, which an exception must not leave.
    try {
        request.fail(std::string(error));
    } catch (const std::exception& e) {
        error_handler_->on_connection_error(std::string("fail handler threw: ").append(e.what()));
    } catch (...) {
        error_handler_->on_connection_error("non-std::exception thrown by a fail handler");
    }
}

void ExchangeWsClient::enqueue_or_send(const std::string& frame, const std::optional<std::string_view> key,
                                       const std::uint64_t closes_seen) {
    // Queues frame. The caller holds queue_mu_ and has read connected_ false where no flush can set it before the frame
    // is queued: under queue_mu_, under which the flush sets it and takes the backlog, or under send_mu_, which the
    // flush takes first. So the next flush sends the frame.
    const auto queue = [&] { send_queue_.push_back({frame, key ? std::optional<std::string>(*key) : std::nullopt}); };

    // True once a close has come since the frame was decided (closes_seen is the count then): the frame is of a
    // connection that has closed, and goes out on no other, sent or queued. That close has settled the frame's request if
    // it was still waiting, and an unsubscribe's subscription ended with that connection. The close moves the count before
    // it clears connected_, so a read here that comes after a read of connected_ cleared by that close finds the count
    // moved.
    const auto of_a_closed_connection = [&] { return closes_.load() != closes_seen; };

    // A closed connection queues the frame under queue_mu_ alone, so that a request made from the close callback never
    // waits for a send: the transport may run that callback inside a send, or while a send waits for a lock that the
    // transport holds around it.
    if (!connected_.load()) {
        const std::lock_guard<std::mutex> lk(queue_mu_);
        if (!connected_.load()) {
            if (!of_a_closed_connection())
                queue();
            return;
        }
    }
    // Otherwise the decision and the send are one hold of send_mu_. After init(), only the flush sets connected_, under
    // send_mu_ (the close only clears it), so no flush comes between them, and a false read here stays false while
    // send_mu_ is held.
    const std::lock_guard<std::mutex> lk(send_mu_);
    if (!connected_.load()) {
        const std::lock_guard<std::mutex> q(queue_mu_);
        if (!of_a_closed_connection())
            queue();
        return;
    }
    // A close may have come, and the next connection opened and flushed, since connected_ was first read above: the
    // count has then moved, and connection_ names the next connection, so the frame is not sent. When the count has not
    // moved, no close has come since the frame was decided, and no open comes while send_mu_ is held, so connection_
    // names the connection that was open when the frame was decided, or the first to open after, as for a queued frame.
    // A close that comes after this point leaves connection_ naming the closed connection, and the transport then sends
    // the frame nowhere.
    if (of_a_closed_connection())
        return;
    std::ignore = conn_->send(frame, connection_);
}

void ExchangeWsClient::on_open_handler() {
    // A frame whose send threw: the error, and its request if that was still in
    // pending_. Declared before the lock, so that each such request is failed,
    // and destroyed, after send_mu_ is released.
    struct Unsent {
        std::string           error;
        PendingMap::node_type request;
    };
    std::vector<Unsent> unsent;

    const auto waiting = [this](const std::string& key) {
        const std::lock_guard<std::mutex> lk(pending_mu_);
        return pending_.contains(key);
    };
    const auto take = [this](const std::optional<std::string>& key) {
        PendingMap::node_type request;
        if (key) {
            const std::lock_guard<std::mutex> lk(pending_mu_);
            request = pending_.extract(*key);
        }
        return request;
    };

    {
        // send_mu_ is taken first and held until the backlog has been sent: an
        // enqueue_or_send that sees connected_ set waits for it, and sends after
        // the backlog.
        const std::lock_guard<std::mutex> lk(send_mu_);
        // The connection that has opened: this open callback reads its number
        // (IWsConnection::connection), and every frame names it until the next.
        connection_ = conn_->connection();
        // Every frame leaves the queue before the first is sent. A frame queued
        // from here on, by a request made from a close that the transport runs
        // inside one of these sends, waits for the next open.
        std::vector<QueuedFrame> backlog;
        {
            const std::lock_guard<std::mutex> q(queue_mu_);
            connected_.store(true);
            backlog.swap(send_queue_);
        }
        for (const QueuedFrame& queued : backlog) {
            // A request that a close has failed, or that execute or subscribe has given up, is not sent.
            if (queued.key && !waiting(*queued.key))
                continue;
            // A send that throws has sent nothing (IWsConnection::send), so its request will get no answer. One that the
            // transport refuses has sent nothing either: the connection has closed during the flush, and its close settles
            // the request.
            try {
                std::ignore = conn_->send(queued.frame, connection_);
            } catch (const std::exception& e) {
                unsent.push_back({std::string("send failed: ").append(e.what()), take(queued.key)});
            } catch (...) {
                unsent.push_back({"send failed: non-std::exception thrown by IWsConnection::send", take(queued.key)});
            }
        }
    }

    for (const Unsent& u : unsent) {
        if (u.request)
            fail_request(u.request.mapped(), u.error);
        error_handler_->on_connection_error(u.error);
    }
}

void ExchangeWsClient::on_close_handler(std::string reason) {
    // One hold of pending_mu_, before anything else, moves the count of closes, clears connected_ and takes every request
    // out. Registration reads the count under the same lock, so a request's count has moved exactly when a close has come
    // since it was registered, and that close has settled it if nothing else had. The count moves before connected_ is
    // cleared, so a sender that reads connected_ as this close left it reads the moved count, and a frame decided before
    // this close is not queued for the next open. connected_ is cleared before anything runs that may make a request, a
    // released callback's destructor or the disconnect callback, so that such a request is queued under queue_mu_ alone
    // and never waits for send_mu_: a transport may run this inside a send, which holds send_mu_, or while a send that
    // holds it waits for a lock that the transport holds around this.
    PendingMap settled;
    {
        const std::lock_guard<std::mutex> lk(pending_mu_);
        closes_.fetch_add(1);
        connected_.store(false);
        settled.swap(pending_);
    }
    for (const auto& entry : settled)
        fail_request(entry.second, "connection closed");
    // Destroyed before the disconnect callback runs, after pending_mu_ is released: what a subscription's callback
    // captured is the caller's, and its destructor may use this client.
    settled.clear();
    if (disconnect_cb_) disconnect_cb_(std::move(reason));
}

void ExchangeWsClient::on_raw_message(const std::string& raw) {
    json j;
    try { j = json::parse(raw); }
    catch (const std::exception& e) {
        error_handler_->on_malformed_frame(raw, e);
        return;
    }

    // The identifier is supplied by the adapter and runs on this thread like the handlers below, so a throw from it ends the
    // process the same way and is contained the same way: report the frame, drop it and go on (plan
    // transport-callback-lifetimes).
    const std::optional<FrameDescriptor> classified = [&]() -> std::optional<FrameDescriptor> {
        try {
            return identifier_(j);
        } catch (const std::exception& e) {
            error_handler_->on_malformed_frame(raw, e);
        } catch (...) {
            const std::runtime_error e("non-std::exception thrown by the MessageIdentifier");
            error_handler_->on_malformed_frame(raw, e);
        }
        return std::nullopt;
    }();
    if (!classified)
        return;
    const FrameDescriptor& desc = *classified;

    // A dispatched handler/callback runs user-supplied from_json + callbacks,
    // any of which can throw (unexpected field type, std::stod on a non-number,
    // a throwing user lambda). This runs on the transport's receive thread, so
    // an escaped exception would std::terminate the process. Isolate it: report
    // via the error handler and keep the dispatch loop alive. The typed futures
    // additionally resolve themselves to ok=false (see ws_client.inl) so callers
    // see a clean error rather than a broken promise.
    auto safe_invoke = [&](const std::function<void(const json&)>& fn) {
        try {
            fn(j);
        } catch (const std::exception& e) {
            error_handler_->on_malformed_frame(raw, e);
        } catch (...) {
            const std::runtime_error e("non-std::exception thrown by WS dispatch handler");
            error_handler_->on_malformed_frame(raw, e);
        }
    };

    switch (desc.kind) {
        case FrameKind::MethodResponse: {
            if (!desc.correlation_id.has_value()) break;
            const auto& cid = *desc.correlation_id;
            PendingMap::node_type taken;
            {
                std::lock_guard<std::mutex> lk(pending_mu_);
                taken = pending_.extract(cid);
            }
            if (taken) {
                const PendingRequest& request = taken.mapped();
                if (request.wake)
                    request.wake->notify_one();
                safe_invoke(request.answer);
            }
            break;
        }
        case FrameKind::PushMessage: {
            const auto& rk = desc.route_key;
            std::function<void(const json&)> cb;
            {
                std::lock_guard<std::mutex> lk(subs_mu_);
                auto it = subscriptions_.find(rk);
                if (it != subscriptions_.end()) cb = it->second;
            }
            if (cb) safe_invoke(cb);
            break;
        }
        case FrameKind::Unknown:
            break;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Factory (conn-based)
// ─────────────────────────────────────────────────────────────────────────────

std::shared_ptr<ExchangeWsClient>
make_exchange_ws_client(std::shared_ptr<IWsConnection>   conn,
                        MessageIdentifier                identifier,
                        std::shared_ptr<IWsErrorHandler> error_handler) {
    auto client = std::make_shared<ExchangeWsClient>(
        std::move(conn), std::move(identifier), std::move(error_handler));
    client->init();
    return client;
}

} // namespace exchange::ws
