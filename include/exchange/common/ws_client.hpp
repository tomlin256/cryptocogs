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
#include <optional>
#include <string_view>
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
    //
    // When the connection closes before the answer arrives, the request is
    // settled at once with ok=false and "connection closed", and an answer that
    // arrives later reaches no handler. The venue may still act on a request
    // whose frame had been sent, or was being sent, on the connection that
    // closed. A request's frame goes out only on the connection that was open
    // when the request was made, never on a later one (IWsConnection::send),
    // and not at all once a close has settled the request. A request made
    // while the connection is closed is queued, and its frame is sent on the
    // connection that opens next, unless the request has been settled or given
    // up by then. When that send throws, the venue never received the frame:
    // the request is settled with ok=false and "send failed: " followed by the
    // exception's text, the error handler's on_connection_error is told the
    // same, and the frames queued after it are still sent.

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
    // A push is built by Req::push_type::from_json(j), from the parsed frame. A push type that needs what the parse
    // does not keep (the digits of a number as the venue printed them) declares
    //   static PushMsg from_frame(const json& j, std::string_view raw);
    // and is built by that instead, with the parsed frame and the text the connection delivered, which is valid for
    // the call only. A throw from either reaches the error handler's on_malformed_frame with the frame, and the
    // callback is not called for that frame.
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
    //
    // A close before the acknowledgement arrives, and a queued frame whose send
    // throws when the connection opens, settle a subscribe as they settle a
    // method call (see execute): with ok=false, "connection closed" or "send
    // failed: ...", and an inactive handle; the callback is released with what
    // it captured and never called. After a close the venue may still make a
    // subscription whose frame had been sent, or was being sent, on the
    // connection that closed; it ends with that connection, since no frame goes
    // out on a later connection than the one it was sent on.

    template<typename Req>
    std::future<std::pair<WsResponse<typename Req::response_type>, SubscriptionHandle>>
    subscribe_async(Req req,
                    std::function<void(typename Req::push_type)> callback);

    template<typename Req>
    std::pair<WsResponse<typename Req::response_type>, SubscriptionHandle>
    subscribe(Req req,
              std::function<void(typename Req::push_type)> callback,
              std::chrono::milliseconds timeout = std::chrono::milliseconds{5000});

    // Register a callback invoked when the WebSocket connection closes, after
    // every request still waiting has been settled with "connection closed".
    // It is given the transport's account of the close: the close frame's
    // code, when there was one, and its reason (WsClose, ws.hpp).
    // It runs in the transport's close callback, which may run inside a send of
    // this client. A request that it makes with execute_async or
    // subscribe_async, and a cancel(), are queued, and sent when the connection
    // opens again. An execute or a subscribe made there waits out its timeout,
    // since the connection cannot open again before the close callback returns,
    // and holds the transport's thread meanwhile. The same holds for the
    // destructor of what a callback that the close releases captured.
    void set_on_disconnect(std::function<void(WsClose)> cb);

    // Called by SubscriptionHandle::cancel(). Takes route_key's push callback
    // out of the subscriptions, sends the unsubscribe frame or queues it until
    // the connection opens, and then destroys the callback, also when the send
    // throws, with no lock of this client held: what it captured is the
    // caller's, and its destructor may use this client. A cancel() made while
    // a connection is open sends its frame on that connection only: when the
    // connection closes first, the frame is neither sent nor queued, since the
    // subscription ended with it.
    void cancel_subscription(const std::string& route_key,
                             const std::string& unsub_json);

private:
    // A request that waits for its answer. A call that takes it out of pending_
    // to settle it notifies wake, if set, and then runs answer or fail, after it
    // has released pending_mu_. answered_within, and register_and_send when the
    // send throws, take it out without settling it and tell their caller
    // instead. What a subscription's callback captured is the caller's, and its
    // destructor may use this client, so a request is destroyed after
    // pending_mu_ is released. The one exception is register_and_send's catch,
    // which destroys it under pending_mu_: a subscription's callback outlives
    // that, because send_subscribe, which called register_and_send, still
    // holds it.
    struct PendingRequest {
        std::function<void(const json&)>         answer;  // runs with the answer to the request
        std::function<void(std::string)>         fail;    // runs with the error when no answer will come
        std::shared_ptr<std::condition_variable> wake;    // execute and subscribe wait on it; null otherwise
    };

    // Requests keyed by the correlation id of their answers.
    using PendingMap = std::map<std::string, PendingRequest>;

    // A frame that waits for the connection to open, with the pending_ key of
    // its request; an unsubscribe frame has none.
    struct QueuedFrame {
        std::string                frame;
        std::optional<std::string> key;
    };

    std::shared_ptr<IWsConnection>   conn_;
    MessageIdentifier                identifier_;
    std::shared_ptr<IWsErrorHandler> error_handler_;
    std::function<void(WsClose)> disconnect_cb_;
    std::atomic<int64_t>             next_req_id_{1};
    std::atomic<bool>                connected_{false};

    // send_mu_ is held while a frame is sent, and by the flush from before it
    // sets connected_ until it has sent the backlog, so that no frame overtakes
    // the backlog. queue_mu_ guards send_queue_ and the decision to queue a
    // frame, and is never held while a frame is sent: a request made from the
    // close callback, which a transport may run inside a send, or while a send
    // waits for a lock that the transport holds around that callback, finds
    // connected_ cleared and queues under queue_mu_ alone. Where locks nest,
    // the order is send_mu_, queue_mu_, pending_mu_.
    std::mutex               send_mu_;
    std::mutex               queue_mu_;
    std::vector<QueuedFrame> send_queue_;

    // The number of the connection that the last flush opened (or that init()
    // found open), which every send names, so that the transport refuses a
    // frame once that connection has closed. Guarded by send_mu_. It is read
    // from the transport only at the open, never at a send: a send that read it
    // there could take the number of a connection that has opened since its
    // frame was decided.
    std::uint64_t connection_{0};

    // The closes so far. The close moves it under pending_mu_, in the hold in
    // which it clears connected_ and takes the requests out; a request reads it
    // under pending_mu_ as it is registered, and a cancel() as it begins. A
    // frame whose count has moved since it was decided is of a connection that
    // has closed, and goes out on no other (enqueue_or_send).
    std::atomic<std::uint64_t> closes_{0};

    // The requests that wait for their answers, keyed by string correlation id.
    // Kraken stringifies its int64_t req_id; Binance uses its id string directly.
    std::mutex pending_mu_;
    PendingMap pending_;

    // Builds a subscription's push message from a frame, given parsed and as the text the connection delivered, and
    // hands it to the subscriber's callback. The text is valid for the call only.
    using PushCallback = std::function<void(const json&, std::string_view)>;

    // The push callback of each acknowledged subscription, keyed by route key.
    using SubscriptionMap = std::map<std::string, PushCallback>;

    // subs_mu_ guards subscriptions_, and no other lock of this client is
    // taken while it is held. A callback that leaves the map, by
    // cancel_subscription or by the acknowledgement of a subscribe that
    // installs another under its route key, is destroyed after subs_mu_ is
    // released: what it captured is the caller's, and its destructor may use
    // this client.
    std::mutex      subs_mu_;
    SubscriptionMap subscriptions_;

    int64_t gen_req_id();

    // A request that has been registered and sent: its id, and the future that
    // its handler sets.
    template<typename Answer>
    struct Sent {
        int64_t             id{0};
        std::future<Answer> future;
    };

    // The bodies of execute_async and subscribe_async, which also return the id
    // that execute and subscribe need to give the request up. Each makes the
    // request's answer and fail handlers, and registers them with wake.
    template<typename Req>
    Sent<WsResponse<typename Req::response_type>>
    send_request(Req req, std::shared_ptr<std::condition_variable> wake);

    template<typename Req>
    Sent<std::pair<WsResponse<typename Req::response_type>, SubscriptionHandle>>
    send_subscribe(Req req,
                   std::function<void(typename Req::push_type)> callback,
                   std::shared_ptr<std::condition_variable> wake);

    // Registers request as the one that waits for the answer to id, then sends
    // frame, or queues it with the request's key. A send that throws removes
    // the request again before the exception reaches the caller.
    void register_and_send(int64_t id, PendingRequest request, const std::string& frame);

    // Waits on wake, up to timeout, for another call to take request id out of
    // pending_, and returns true once one has: that call sets the request's
    // future. Otherwise removes the request, so that no later answer reaches
    // it, and returns false; the request, with what it captured, is destroyed
    // after pending_mu_ is released. The wait's last look and the removal are
    // one hold of pending_mu_, under which every other call takes a request,
    // so the request is either taken first or found by nothing.
    bool answered_within(int64_t id,
                         std::condition_variable& wake,
                         std::chrono::milliseconds timeout);

    // Notifies request's wake, if set, then runs its fail handler with error.
    // The caller has taken request out of pending_ and released pending_mu_.
    // A throw from the handler is reported to the error handler.
    void fail_request(const PendingRequest& request, std::string_view error);

    // Sends frame on connection_ when the connection is open, and queues it with
    // key otherwise. When connected_ reads false it decides under queue_mu_
    // alone, so that it never waits for a send. Otherwise it decides and sends
    // under one hold of send_mu_, so that no flush comes between the two. A
    // frame is neither sent nor queued once closes_ has moved from closes_seen,
    // the count when it was decided: a close has come since, which ended the
    // connection that the frame was for, and connection_ may name one opened
    // since. So a frame decided while a connection was open goes out on it or
    // on none, and one decided while none was is queued for the next open. A
    // frame that the transport refuses, because connection_ has closed since,
    // is sent nowhere; that close settles its request.
    void enqueue_or_send(const std::string& frame, std::optional<std::string_view> key, std::uint64_t closes_seen);

    // Runs when the connection opens. Under send_mu_, so that no request
    // overtakes the backlog, it reads the number of the connection that has
    // opened into connection_; then it sets connected_ and takes the queued
    // frames off the queue, both under queue_mu_, and sends them in order on
    // that connection with queue_mu_ released; none is sent twice. A frame
    // whose request is no longer in pending_ is dropped. A frame whose send
    // throws has not been sent: its request is taken out of pending_, and the
    // flush goes on. Once send_mu_ is released, each such request fails with
    // "send failed: ..." and the error handler is told; an unsubscribe frame's
    // failure is only told. A throw from a send does not escape. A frame that
    // the transport refuses, because the connection has closed during the
    // flush, is sent nowhere; that close settles its request.
    void on_open_handler();

    // Runs when the connection closes. In one hold of pending_mu_ it moves
    // closes_, clears connected_, so that a request made from here on, by a
    // released callback's destructor or by the disconnect callback, is queued
    // under queue_mu_ alone, and takes every request out of pending_. Then it
    // fails each with "connection closed" and destroys it, after releasing
    // pending_mu_, and runs the disconnect callback. It takes no other lock: a
    // transport may run it inside a send, or while a send waits for a lock
    // that the transport holds around it.
    void on_close_handler(WsClose close);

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
