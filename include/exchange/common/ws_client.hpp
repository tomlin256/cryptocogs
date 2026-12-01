// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/common/ws_client.hpp
// Exchange-agnostic WebSocket client.
//
// ExchangeWsClient provides the complete typed request/subscription lifecycle
// — pending-handler map, push-subscription map, pre-connection queue,
// SubscriptionHandle, thread safety — parameterised by a per-exchange
// MessageIdentifier function that maps inbound JSON frames to FrameDescriptor.
//
// Factories:
//   make_exchange_ws_client(conn, identifier, error_handler)
//     — wraps an already-managed IWsConnection; callers call conn->connect()
//       themselves if they want to control the connection lifecycle.
//
// Usage (see exchange/common/ix_ws_connection.hpp for the URL-based factory):
//   auto conn   = std::make_shared<MyMockConn>();
//   auto client = exchange::ws::make_exchange_ws_client(
//       std::static_pointer_cast<exchange::ws::IWsConnection>(conn),
//       my_exchange_identifier);

#include "exchange/common/ws.hpp"

#include <condition_variable>
#include <future>
#include <map>
#include <mutex>
#include <vector>

namespace exchange::ws {

// ─────────────────────────────────────────────────────────────────────────────
// ExchangeWsClient
// ─────────────────────────────────────────────────────────────────────────────

class ExchangeWsClient : public std::enable_shared_from_this<ExchangeWsClient> {
public:
    ExchangeWsClient(std::shared_ptr<IWsConnection>  conn,
                     MessageIdentifier                identifier,
                     std::shared_ptr<IWsErrorHandler> error_handler = nullptr)
        : conn_(std::move(conn))
        , identifier_(std::move(identifier))
        , error_handler_(std::move(error_handler))
    {}

    // Must be called once after the shared_ptr<ExchangeWsClient> is created.
    // The factory functions handle this.
    void init();

    // ── Method calls (request → single typed response) ────────────────────
    //
    // When the request's to_json() refuses it, dump() cannot write its frame (a
    // string that is not UTF-8) or the send throws, execute_async and execute
    // throw that exception to the caller and leave nothing registered for it.
    //
    // execute waits up to timeout for the answer to arrive. When it has, execute
    // returns it, waiting if need be for it to be read. When it has not, execute
    // returns ok=false with "request timed out" and gives the request up: an
    // answer that arrives later reaches no handler.

    template<typename Req>
    std::future<WsResponse<typename Req::response_type>>
    execute_async(Req req);

    template<typename Req>
    WsResponse<typename Req::response_type>
    execute(Req req,
            std::chrono::milliseconds timeout = std::chrono::milliseconds{5000});

    // ── Subscriptions (three-phase: open → ack → push stream) ─────────────
    //
    // Req must satisfy the subscribe-request concept (see ws.hpp):
    //   Req::push_type, Req::response_type, route_key(), to_json(), unsubscribe_json()
    //
    // When the request's route_key(), to_json() or unsubscribe_json() refuses
    // it, dump() cannot write one of its frames or the send throws,
    // subscribe_async and subscribe throw that exception to the caller, leave
    // nothing registered for it, and release the callback with what it
    // captured.
    //
    // subscribe waits up to timeout for the acknowledgement to arrive. When it
    // has, subscribe returns it, waiting if need be for it to be read, with an
    // active handle when it accepts the subscription. When it has not,
    // subscribe returns ok=false with "subscribe timed out" and an inactive
    // handle, and gives the request up: the callback is released with what it
    // captured and never called, and an acknowledgement that arrives later
    // installs nothing. The venue may still make the subscription. Nothing here
    // unsubscribes it, so it lasts until the connection closes, and its pushes
    // reach whichever callback holds its route key, if any.

    template<typename Req>
    std::future<std::pair<WsResponse<typename Req::response_type>, SubscriptionHandle>>
    subscribe_async(Req req,
                    std::function<void(typename Req::push_type)> callback);

    template<typename Req>
    std::pair<WsResponse<typename Req::response_type>, SubscriptionHandle>
    subscribe(Req req,
              std::function<void(typename Req::push_type)> callback,
              std::chrono::milliseconds timeout = std::chrono::milliseconds{5000});

    // Register a callback invoked when the WebSocket connection closes.
    void set_on_disconnect(std::function<void(std::string)> cb);

    // Called by SubscriptionHandle::cancel() to remove the push callback
    // and transmit the unsubscribe frame.
    void cancel_subscription(const std::string& route_key,
                             const std::string& unsub_json);

private:
    std::shared_ptr<IWsConnection>   conn_;
    MessageIdentifier                identifier_;
    std::shared_ptr<IWsErrorHandler> error_handler_;
    std::function<void(std::string)> disconnect_cb_;
    std::atomic<int64_t>             next_req_id_{1};
    std::atomic<bool>                connected_{false};

    std::mutex               queue_mu_;
    std::vector<std::string> send_queue_;

    // Pending method-call / subscribe-ack handlers keyed by string correlation id.
    // Kraken stringifies its int64_t req_id; Binance uses its id string directly.
    std::mutex                                              pending_mu_;
    std::map<std::string, std::function<void(const json&)>> pending_;

    std::mutex                                              subs_mu_;
    std::map<std::string, std::function<void(const json&)>> subscriptions_;

    int64_t gen_req_id();

    // A request that has been registered and sent: its id, and the future that
    // its handler sets.
    template<typename Answer>
    struct Sent {
        int64_t             id{0};
        std::future<Answer> future;
    };

    // The bodies of execute_async and subscribe_async, which also return the id
    // that execute and subscribe need to give the request up. wake is passed on
    // to register_and_send.
    template<typename Req>
    Sent<WsResponse<typename Req::response_type>>
    send_request(Req req, std::shared_ptr<std::condition_variable> wake);

    template<typename Req>
    Sent<std::pair<WsResponse<typename Req::response_type>, SubscriptionHandle>>
    send_subscribe(Req req,
                   std::function<void(typename Req::push_type)> callback,
                   std::shared_ptr<std::condition_variable> wake);

    // Registers handler as the answer to request id, then sends or queues
    // frame. When wake is not null, the handler notifies it before anything
    // else: execute and subscribe wait on it. A send that throws removes the
    // handler again before the exception reaches the caller.
    void register_and_send(int64_t id,
                           std::function<void(const json&)> handler,
                           const std::string& frame,
                           std::shared_ptr<std::condition_variable> wake);

    // Waits on wake, up to timeout, for an answer to take the handler of request
    // id, and returns true once one has: the thread that took it sets the
    // request's future. Otherwise removes the handler, so that no later answer
    // reaches it, and returns false; the handler, with what it captured, is
    // destroyed after pending_mu_ is released. The wait's last look and the
    // removal are one hold of pending_mu_, under which an answer takes its
    // handler, so an answer either takes the handler first or finds nothing.
    bool answered_within(int64_t id,
                         std::condition_variable& wake,
                         std::chrono::milliseconds timeout);

    void enqueue_or_send(const std::string& msg);
    void on_open_handler();
    void on_raw_message(const std::string& raw);
};

// ── Factory (conn-based) ──────────────────────────────────────────────────────
//
// Wraps an already-managed IWsConnection with the given identifier and calls
// init(). Callers call conn->connect() themselves; the URL overload in
// ix_ws_connection.hpp does it automatically. Defined in
// src/exchange/common/ws_client.cpp.

std::shared_ptr<ExchangeWsClient>
make_exchange_ws_client(std::shared_ptr<IWsConnection>   conn,
                        MessageIdentifier                identifier,
                        std::shared_ptr<IWsErrorHandler> error_handler = nullptr);

} // namespace exchange::ws

#include "exchange/common/ws_client.inl"
