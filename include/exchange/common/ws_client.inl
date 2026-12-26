// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

// exchange/common/ws_client.inl — inline and template method implementations
// for ExchangeWsClient.  Included at the bottom of ws_client.hpp; do not
// include directly.
//
// It includes the standard headers that only it uses, <concepts> and
// <type_traits>: clangd and clang-include-cleaner read ws_client.hpp alone, and
// would report those includes there as unused.

#pragma once

#include <concepts>
#include <type_traits>

namespace exchange::ws {

// Note: the non-template bodies for RateLimitedWsErrorHandler and
// SubscriptionHandle live in src/exchange/common/ws.cpp — this .inl is
// template-only.

// ─────────────────────────────────────────────────────────────────────────────
// detail::make_ws_response<T>
// ─────────────────────────────────────────────────────────────────────────────

namespace detail {

template<typename T>
WsResponse<T> make_ws_response(T r) {
    WsResponse<T> ws;
    if constexpr (std::is_base_of_v<BaseWsResponse, T>) {
        ws.ok    = r.success;
        ws.error = r.error;
    } else {
        ws.ok = true;
    }
    ws.result = std::move(r);
    return ws;
}

// A push type that is built from a frame's text as well as from its parsed form.
template<typename PushMsg>
concept BuiltFromFrame = requires(const json& j, const std::string_view raw) {
    { PushMsg::from_frame(j, raw) } -> std::convertible_to<PushMsg>;
};

// The push message of a frame: PushMsg::from_frame(j, raw) for a type that declares it, PushMsg::from_json(j) otherwise.
template<typename PushMsg>
PushMsg make_push(const json& j, [[maybe_unused]] const std::string_view raw) {
    if constexpr (BuiltFromFrame<PushMsg>) {
        return PushMsg::from_frame(j, raw);
    } else {
        return PushMsg::from_json(j);
    }
}

} // namespace detail

// ─────────────────────────────────────────────────────────────────────────────
// ExchangeWsClient template methods
// ─────────────────────────────────────────────────────────────────────────────

template<typename Req>
ExchangeWsClient::Sent<WsResponse<typename Req::response_type>>
ExchangeWsClient::send_request(Req req, std::shared_ptr<std::condition_variable> wake) {
    using Resp = typename Req::response_type;

    const int64_t id = gen_req_id();
    req.req_id       = id;

    // Made before anything is registered, so a request whose to_json() or dump()
    // throws leaves nothing behind.
    const std::string frame = req.to_json().dump();

    auto prom = std::make_shared<std::promise<WsResponse<Resp>>>();
    auto fut  = prom->get_future();

    auto on_answer = [prom](const json& j) {
        // Resp::from_json may throw on an unexpected frame shape; resolve the
        // future to a clean ok=false rather than leaving a broken promise
        // (and the on_raw_message guard keeps the receive thread alive).
        try {
            prom->set_value(detail::make_ws_response(Resp::from_json(j)));
        } catch (const std::exception& e) {
            WsResponse<Resp> err;
            err.ok    = false;
            err.error = std::string("response parse failed: ") + e.what();
            prom->set_value(std::move(err));
        }
    };

    auto on_fail = [prom](std::string error) {
        WsResponse<Resp> err;
        err.ok    = false;
        err.error = std::move(error);
        prom->set_value(std::move(err));
    };

    register_and_send(id, {std::move(on_answer), std::move(on_fail), std::move(wake)}, frame);
    return {id, std::move(fut)};
}

template<typename Req>
std::future<WsResponse<typename Req::response_type>>
ExchangeWsClient::execute_async(Req req) {
    return send_request(std::move(req), nullptr).future;
}

template<typename Req>
WsResponse<typename Req::response_type>
ExchangeWsClient::execute(Req req, std::chrono::milliseconds timeout) {
    const auto wake = std::make_shared<std::condition_variable>();
    auto       sent = send_request(std::move(req), wake);
    if (!answered_within(sent.id, *wake, timeout)) {
        WsResponse<typename Req::response_type> err;
        err.ok    = false;
        err.error = "request timed out";
        return err;
    }
    return sent.future.get();
}

template<typename Req>
ExchangeWsClient::Sent<std::pair<WsResponse<typename Req::response_type>, SubscriptionHandle>>
ExchangeWsClient::send_subscribe(Req req,
                                 std::function<void(typename Req::push_type)> callback,
                                 std::shared_ptr<std::condition_variable> wake) {
    using AckType = typename Req::response_type;
    using PushMsg = typename Req::push_type;

    const int64_t id = gen_req_id();
    req.req_id       = id;

    // Not const, unlike the other locals: the ack handler below takes it by move,
    // and a const member would make that closure's implicit move constructor
    // copy it, which can throw (bugprone-exception-escape).
    std::string rk       = req.route_key();
    std::string unsub_js = req.unsubscribe_json().dump();

    // Made before anything is registered, so a request whose to_json() or dump()
    // throws leaves nothing behind.
    const std::string frame = req.to_json().dump();

    // `callback` is a sink: the by-value parameter is moved into the closure.
    auto erased_push = std::make_shared<PushCallback>(
        [callback = std::move(callback)](const json& j, const std::string_view raw) {
            callback(detail::make_push<PushMsg>(j, raw));
        }
    );

    auto active = std::make_shared<std::atomic<bool>>(false);

    auto prom = std::make_shared<
        std::promise<std::pair<WsResponse<AckType>, SubscriptionHandle>>>();
    auto fut = prom->get_future();

    auto on_ack = [this, prom, rk = std::move(rk), erased_push, active,
                   unsub_js = std::move(unsub_js)](const json& j) mutable
    {
        // A malformed ack frame must not throw into the receive thread or
        // leave the subscribe future broken — resolve it to ok=false (no
        // subscription installed, inactive handle).
        WsResponse<AckType> ws;
        try {
            ws = detail::make_ws_response(AckType::from_json(j));
        } catch (const std::exception& e) {
            ws.ok    = false;
            ws.error = std::string("subscribe ack parse failed: ") + e.what();
        }

        SubscriptionHandle handle;
        if (ws.ok) {
            active->store(true);
            // A copy of the callback, which the swap installs under the route
            // key, leaving here the callback that the route key held (an
            // earlier subscription's), if any. That one is destroyed at the end
            // of this block, after subs_mu_ is released: what it captured is the
            // caller's, and its destructor may use this client.
            PushCallback swapped = *erased_push;
            {
                std::lock_guard<std::mutex> slk(subs_mu_);
                subscriptions_[rk].swap(swapped);
            }
            handle = SubscriptionHandle(
                active,
                std::weak_ptr<ExchangeWsClient>(shared_from_this()),
                rk,
                std::move(unsub_js)
            );
        }
        prom->set_value({std::move(ws), std::move(handle)});
    };

    // No subscription is installed, and the handle is inactive.
    auto on_fail = [prom](std::string error) {
        WsResponse<AckType> ws;
        ws.ok    = false;
        ws.error = std::move(error);
        prom->set_value({std::move(ws), SubscriptionHandle{}});
    };

    register_and_send(id, {std::move(on_ack), std::move(on_fail), std::move(wake)}, frame);
    return {id, std::move(fut)};
}

template<typename Req>
std::future<std::pair<WsResponse<typename Req::response_type>, SubscriptionHandle>>
ExchangeWsClient::subscribe_async(Req req,
                                   std::function<void(typename Req::push_type)> callback) {
    return send_subscribe(std::move(req), std::move(callback), nullptr).future;
}

template<typename Req>
std::pair<WsResponse<typename Req::response_type>, SubscriptionHandle>
ExchangeWsClient::subscribe(Req req,
                             std::function<void(typename Req::push_type)> callback,
                             std::chrono::milliseconds timeout) {
    const auto wake = std::make_shared<std::condition_variable>();
    auto       sent = send_subscribe(std::move(req), std::move(callback), wake);
    if (!answered_within(sent.id, *wake, timeout)) {
        WsResponse<typename Req::response_type> err;
        err.ok    = false;
        err.error = "subscribe timed out";
        return {std::move(err), SubscriptionHandle{}};
    }
    return sent.future.get();
}

} // namespace exchange::ws
