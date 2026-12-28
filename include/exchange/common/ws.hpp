// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/common/ws.hpp
// Exchange-agnostic WebSocket layer types.
//
// IWsConnection     — abstract transport interface (no ixwebsocket dependency).
// IWsErrorHandler   — strategy interface for connection/parse errors.
// WsResponse<T>     — uniform response envelope (ok, error, result).
// SubscriptionHandle— returned by subscribe(); call cancel() to unsubscribe.
// BaseWsResponse    — minimal base for method-call responses with success/error.
// WsRequestBase     — carries the client-assigned correlation id (req_id).
// TypedWsRequest<R> — links a method-call request type to its response type.
// FrameDescriptor   — result of MessageIdentifier: classifies an inbound frame.
// MessageIdentifier — per-exchange function: json → FrameDescriptor.
//
// Subscribe-request concept (structural contract, not a base class):
//   using push_type     = <push message type>;
//   using response_type = <ack type>;
//   int64_t req_id;                    // inherited from WsRequestBase
//   std::string route_key() const;     // routing key for push callbacks
//   json to_json() const;              // SUBSCRIBE wire frame
//   json unsubscribe_json() const;     // matching UNSUBSCRIBE frame
//
// Push-type concept: static PushMsg from_json(const json&), or, for a type that needs the frame's text as well,
// static PushMsg from_frame(const json&, std::string_view raw), which the client then calls instead (ws_client.hpp).

#include "exchange/common/cxx_standard.hpp"

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace exchange::ws {

using json = nlohmann::json;

// ── Forward declarations ─────────────────────────────────────────────────────

class ExchangeWsClient;

// ── How a connection ended ───────────────────────────────────────────────────

// What a transport's close callback is given.
struct WsClose {
    // The status code of the close frame that ended the connection, the
    // peer's or this side's. Empty when no close frame carried one: the
    // connection dropped with no close frame, or the close frame had no code.
    // 1005 and 1006, which RFC 6455 keeps for those two cases and which never
    // travel in a frame, are never reported here.
    std::optional<std::uint16_t> code;
    // The close frame's reason text, or the transport's words for a close
    // that had none.
    std::string reason;
    // The peer's close frame ended the connection. False for a close that
    // this side began (disconnect(), a ping that went unanswered) and for a
    // drop.
    bool from_peer{false};
};

// "[code 1008] <reason>", "[code 1008]" when the reason is empty, and the
// reason alone when there is no code: one line for a log.
std::string to_string(const WsClose& close);

// What a transport's error callback is given.
struct WsError {
    std::string reason;
    // The HTTP status with which the server answered the WebSocket upgrade
    // when it refused it. Empty for every other error, a connection that
    // could not be made included.
    std::optional<int> http_status;
};

// ── Transport interface ──────────────────────────────────────────────────────
//
// A transport has one connection open at a time, and may open another after
// one closes: of its own accord, as IxWsConnection does unless told not to, or
// on connect(). It numbers them, and every frame names the connection that it is for: a
// transport sends it on that connection or on none, so a frame meant for a
// connection that has closed never goes out on the next one. A transport of
// your own implements this interface: IxWsConnection (ix_ws_connection.hpp)
// is one, and HeartbeatResponder (cryptocom/heartbeat_connection.hpp) one that
// wraps another.

class IWsConnection {
public:
    using MessageCb = std::function<void(const std::string&)>;
    using OpenCb    = std::function<void()>;
    using CloseCb   = std::function<void(WsClose close)>;
    using ErrorCb   = std::function<void(const WsError& error)>;

    virtual ~IWsConnection() = default;

    virtual void connect()                    = 0;
    virtual void disconnect()                 = 0;
    virtual bool is_connected() const         = 0;

    // The number of the connection that is open, or of the last one that was:
    // 0 before any has opened, then 1, 2, and so on. It changes before the
    // open callback of the connection that it names runs, so the open callback
    // reads the number of its own connection. ExchangeWsClient reads it there,
    // and names that connection in every frame it sends until the next open.
    virtual std::uint64_t connection() const = 0;

    // Sends msg on the connection numbered `connection` and returns true. A
    // frame handed to a connection is lost if that connection closes before
    // it has been written. Returns false when that connection is not open, or
    // stops being open during the send: nothing of the frame goes out on any
    // other connection, ever, though a write that fails part way may have put
    // some of it on that one; that connection has closed or is closing, and
    // its close callback has run or will run, or disconnect() has ended it.
    // Throws, having sent nothing, when the frame cannot be sent for any other
    // reason, the connection staying open: ExchangeWsClient relies on
    // that when it removes the handler of a request whose send threw, and when
    // it settles with "send failed" a request whose queued frame's send threw
    // as the connection opened. A transport may run the close callback inside
    // send, or on its own thread while a send waits for a lock that the
    // transport holds around that callback, as ixwebsocket does when a write
    // fails: while it sends, ExchangeWsClient holds no lock that its close
    // callback, or a request made from that callback, needs.
    virtual bool send(const std::string& msg, std::uint64_t connection) = 0;

    virtual void set_on_message(MessageCb cb) = 0;
    virtual void set_on_open(OpenCb cb)       = 0;
    virtual void set_on_close(CloseCb cb)     = 0;
    virtual void set_on_error(ErrorCb cb)     = 0;
};

// ── Error handler interface ──────────────────────────────────────────────────

class IWsErrorHandler {
public:
    virtual ~IWsErrorHandler() = default;
    virtual void on_malformed_frame(const std::string& raw,
                                    const std::exception& e) = 0;
    virtual void on_connection_error(const std::string& reason) = 0;
    // The server refused the WebSocket upgrade with this HTTP status
    // (WsError::http_status). A client reports such an error here and not to
    // on_connection_error; a handler that does not override this hears of it
    // there, as text.
    virtual void on_handshake_refused(int http_status, const std::string& reason);
};

// Tells `handler` of a transport's error: on_handshake_refused when the error
// has an HTTP status, on_connection_error otherwise. What a client's error
// callback does with what the transport gives it.
void report_connection_error(IWsErrorHandler& handler, const WsError& error);

class RateLimitedWsErrorHandler : public IWsErrorHandler {
public:
    explicit RateLimitedWsErrorHandler(
        std::chrono::milliseconds interval = std::chrono::seconds{60});

    void on_malformed_frame(const std::string& raw,
                            const std::exception& e) override;
    void on_connection_error(const std::string& reason) override;

private:
    int64_t               interval_us_;
    std::atomic<uint64_t> count_{0};
    std::atomic<int64_t>  last_logged_us_{0};
};

// ── Response types ───────────────────────────────────────────────────────────

template<typename T>
struct WsResponse {
    bool ok{false};
    std::optional<std::string> error;
    std::optional<T>           result;
};

// Minimal base for response types that carry a success/error flag.
// ExchangeWsClient::detail::make_ws_response checks std::is_base_of_v<BaseWsResponse, T>
// to determine how to derive ok: from success/error for subtypes, or always-true otherwise.
struct BaseWsResponse {
    bool                       success{false};
    std::optional<std::string> error;
};

// ── SubscriptionHandle ───────────────────────────────────────────────────────

class SubscriptionHandle {
public:
    SubscriptionHandle() = default;

    bool is_active() const;  // defined in src/exchange/common/ws.cpp

    // Remove the push callback and send the pre-built unsubscribe frame.
    // Idempotent — safe to call from any thread, including after the client
    // is destroyed (the weak_ptr guards against use-after-free). The frame
    // goes out on the connection that is open when cancel() is called, or,
    // when none is, it is queued for the next to open, and it never goes out
    // on a later one: when that connection closes before the frame goes out,
    // the frame is dropped, since the subscription ended with it. The callback
    // is destroyed once the frame has been sent, queued or dropped, with no
    // lock of the client held: the destructor of what it captured may use the
    // client (cancel another subscription, subscribe, make a request), and a
    // frame that it sends follows the unsubscribe frame. When the send throws,
    // cancel() throws the transport's exception: the handle is inactive and
    // the callback removed, and the callback is destroyed as the exception
    // leaves, with no lock held.
    void cancel();

private:
    std::shared_ptr<std::atomic<bool>> active_;
    std::weak_ptr<ExchangeWsClient>    client_;
    std::string                        route_key_;
    std::string                        unsub_json_;

    friend class ExchangeWsClient;

    SubscriptionHandle(std::shared_ptr<std::atomic<bool>> active,
                       std::weak_ptr<ExchangeWsClient>    client,
                       std::string                        route_key,
                       std::string                        unsub_json)
        : active_(std::move(active))
        , client_(std::move(client))
        , route_key_(std::move(route_key))
        , unsub_json_(std::move(unsub_json))
    {}
};

// ── Frame classification ─────────────────────────────────────────────────────

enum class FrameKind : std::uint8_t { MethodResponse, PushMessage, Unknown };

struct FrameDescriptor {
    FrameKind kind{FrameKind::Unknown};
    // MethodResponse: string correlation id (Kraken stringifies its int req_id;
    // Binance uses its UUID/int id directly).
    std::optional<std::string> correlation_id;
    // PushMessage: the routing key the push callback was registered under.
    std::string route_key;
};

// Per-exchange function that classifies an inbound JSON frame and extracts the
// ids needed for dispatch.  Passed to ExchangeWsClient at construction.
using MessageIdentifier = std::function<FrameDescriptor(const json&)>;

// ── Request scaffold ─────────────────────────────────────────────────────────

// Carries the client-assigned correlation slot.  ExchangeWsClient assigns
// req_id before calling to_json(); each exchange's to_json() renders it in
// the wire position/format that exchange uses.
struct WsRequestBase {
    int64_t req_id{0};
};

// Links a method-call request to its single response type.
// All method-call request structs inherit TypedWsRequest<Resp> and provide
// a to_json() that emits req_id in the exchange-specific wire location.
template<typename R>
struct TypedWsRequest : WsRequestBase {
    using response_type = R;
};

} // namespace exchange::ws
