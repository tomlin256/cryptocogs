// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/revolutx/ws.hpp
// Revolut X WebSocket: market data only (the order_book and tickers channels). The venue has no order entry and no private
// channel over WebSocket; orders go over REST (rest_api.hpp). Bodies are in src/revolutx/ws.cpp.
//
// Namespace: exchange::revolutx::ws
//
// Wire model (the venue's guide and its AsyncAPI contract; the frames are in tests/unit/revolutx_ws_example_json.hpp):
//   - One endpoint, WS_URL. The HTTP upgrade is signed, for market data too: the three X-Revx-* headers over
//     timestamp + "GET" + "/api/ws/1.0" (revolutx_ws_headers). The key needs the ws.md.read scope. The venue refuses a
//     timestamp more than 30 s old or 5 s ahead with 409, so the headers are made for each handshake, not once:
//     IxWsConnection::set_header_provider.
//   - A request is {"action": "subscribe" | "unsubscribe", "args": {...}} and has no request id. The caller-chosen
//     args.subscription_id does that work: a subscribe writes the client's req_id there, the acknowledgement echoes it
//     in data.subscription_id, and every push of the subscription carries it. So a caller cannot name its own
//     subscription_id, and two subscriptions of one channel and symbol are two streams, each with its own callback.
//   - The acknowledgement is {"data": {"status": "accepted", "subscription_id", "symbol"}, "metadata": {"channel",
//     "type": "subscription_ack", "sent_at"}}. An unsubscribe is acknowledged the same way with status "unsubscribed".
//   - A refusal is flat: {"code", "message", "error_id", "channel"}, with "subscription_id" when the venue has one and
//     "violations" for a request that fails validation. The codes are text and the venue adds to them.
//   - A push is {"data": {...}, "metadata": {"channel", "type": "snapshot" | "delta" | "resync", ...}}.
//   - Order book: a snapshot, then deltas. data.seq is a 64-bit integer, and each delta's is the one before plus one. A
//     level is {price, quantity, count}; quantity "0" means the price has left the book's window. A delta in which no
//     level changed has no bids and no asks, and its seq still advances. There is no checksum. On a gap in seq the
//     caller cancels the subscription and subscribes again; nothing here does that for it.
//   - Tickers: a snapshot per symbol, with last_price and, when the venue has them, bid, ask and mid. No sequence.
//   - A resync (reason in data.reason) says: stop applying deltas, and wait for the next snapshot. The subscription stays.
//   - Keepalive: the venue closes a connection it has heard nothing on for 20 s, and any connection after 24 hours. The
//     client sends WebSocket Ping frames: IxWsConnection::set_ping_interval(WS_PING_INTERVAL).
//   - Limits: 30 subscriptions and 50 streams a connection; 2 connections per API client and per IP. The venue's
//     documentation names the close code of one too many, WS_CLOSE_CONNECTION_LIMIT (1008). Whether it closes the
//     connection after the upgrade or refuses the upgrade is not known: the first reaches the close callback as
//     WsClose::code, the second the error handler's on_handshake_refused with the HTTP status.
//   - A subscription ends with its connection. After a close the caller subscribes again on the next one.
//
// list_subscriptions is not modelled: its answer carries nothing that ties it to a request.
//
// This header does not include ix_ws_connection.hpp. With the real transport:
//
//   auto conn = std::make_shared<exchange::ws::IxWsConnection>(std::string(WS_URL));
//   conn->set_header_provider([creds] { return revolutx_ws_headers(creds); });
//   conn->set_ping_interval(WS_PING_INTERVAL);
//   auto client = make_revolutx_ws_client(conn, [](const RevolutXWsError& e) { /* report it */ });
//   conn->connect();

#include "exchange/revolutx/auth.hpp"
#include "exchange/common/ws_client.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace exchange::revolutx::ws {

using json = nlohmann::json;

// ── Re-export common client types ────────────────────────────────────────────

using exchange::ws::IWsConnection;
using exchange::ws::IWsErrorHandler;
using exchange::ws::RateLimitedWsErrorHandler;
using exchange::ws::WsResponse;
using exchange::ws::SubscriptionHandle;
using exchange::ws::ExchangeWsClient;
using exchange::ws::MessageIdentifier;
using exchange::ws::WsRequestBase;
using exchange::ws::FrameDescriptor;
using exchange::ws::FrameKind;
using exchange::ws::BaseWsResponse;

using exchange::revolutx::rest::RevolutXAuth;
using exchange::revolutx::rest::RevolutXCredentials;

// ── Endpoint ──────────────────────────────────────────────────────────────────

inline constexpr std::string_view WS_URL  = "wss://revx.revolut.com/api/ws/1.0";
inline constexpr std::string_view WS_PATH = "/api/ws/1.0";  // what the handshake's signature covers

// The interval the venue suggests between Ping frames; it closes a connection silent for 20 s.
inline constexpr std::chrono::seconds WS_PING_INTERVAL{10};

// The close code of a connection beyond the limit of two (per API client, and per IP): what WsClose::code holds in the
// close callback then. Reconnecting at once only repeats it; WsReconnectSession::scheduleReconnect takes a longer wait.
inline constexpr std::uint16_t WS_CLOSE_CONNECTION_LIMIT = 1008;

// The headers of one handshake: X-Revx-API-Key, X-Revx-Timestamp (clock(), in milliseconds; the system clock when clock is
// empty) and X-Revx-Signature, the base64 Ed25519 signature of timestamp + "GET" + WS_PATH. Made anew for each handshake,
// since the venue refuses a timestamp more than 30 s old. Throws what RevolutXAuth's constructor throws: std::invalid_argument
// for an empty API key, std::runtime_error for a key that is not an Ed25519 PEM.
std::map<std::string, std::string> revolutx_ws_headers(const RevolutXCredentials& creds, RevolutXAuth::ClockFn clock = {});

// ── Errors ────────────────────────────────────────────────────────────────────

// One entry of an error's "violations": what is wrong with the request, and where.
struct RevolutXWsViolation {
    std::string message;
    std::string location;   // source.location: "body" for a request's JSON
    std::string pointer;    // source.pointer: a JSON Pointer into the request, "/args/limit"
    std::string parameter;  // source.parameter, when the venue names one
};

// The venue's flat error frame. from_json never throws: a field that is absent, or is not of the type the contract gives it,
// is left empty, so that an error is reported with whatever of it could be read.
struct RevolutXWsError {
    std::string                      code;             // "validation_error", "subscription_conflict", ...: text, and the venue adds to it
    std::string                      message;
    std::string                      error_id;
    std::string                      channel;          // "order_book", "tickers" or "subscriptions"
    std::optional<std::string>       subscription_id;  // present when the venue could tie the error to a subscription
    std::vector<RevolutXWsViolation> violations;
    static RevolutXWsError from_json(const json& j);
};

// ── Push events ───────────────────────────────────────────────────────────────
//
// One event type per channel: a subscription has one callback, and the snapshots, deltas and resyncs of its stream all arrive
// on it. `kind` says which the event is, and which of the other members it has. Each from_json takes the whole frame and
// throws (nlohmann::json's exception, std::invalid_argument for a metadata.type that is none of the three) when a field the
// contract requires for that kind is absent; the client then reports the frame to its IWsErrorHandler and skips the callback.

enum class RevolutXWsEventKind : std::uint8_t { Snapshot, Delta, Resync };

std::string         to_string(RevolutXWsEventKind kind);                 // "snapshot", "delta", "resync"
RevolutXWsEventKind revolutx_ws_event_kind_from_string(std::string_view text);  // throws std::invalid_argument

// One price level. The text is the venue's, so that a book can be held exactly; the doubles are the same values parsed.
struct RevolutXWsBookLevel {
    std::string  price_text;
    std::string  quantity_text;
    double       price{0.0};
    double       quantity{0.0};  // 0 removes the level
    std::int64_t count{0};       // the orders at the price
    static RevolutXWsBookLevel from_json(const json& j);
};

struct RevolutXOrderBookEvent {
    RevolutXWsEventKind              kind{};
    std::string                      symbol;           // "BTC-USD", the request's form
    std::string                      subscription_id;
    std::optional<std::int64_t>      seq;              // Snapshot and Delta. A delta's is the one before plus one
    std::vector<RevolutXWsBookLevel> bids;             // Snapshot: the whole side, best first. Delta: the changed levels, or none
    std::vector<RevolutXWsBookLevel> asks;
    std::optional<int>               limit;            // Snapshot and Delta: the levels a side
    std::string                      reason;           // Resync: "source_unavailable", "sequence_gap", "bootstrap", "update"
    std::string                      source_event_generated_at;  // Snapshot and Delta: ISO 8601 UTC, the venue's text
    std::string                      sent_at;                    // ISO 8601 UTC, the venue's text
    static RevolutXOrderBookEvent from_json(const json& frame);
};

// The tickers channel sends snapshots and resyncs, and a frame of it called a delta is refused (std::invalid_argument).
struct RevolutXTickerEvent {
    RevolutXWsEventKind   kind{};
    std::string           symbol;
    std::string           subscription_id;
    std::optional<double> last_price;  // Snapshot: always
    std::optional<double> bid;         // Snapshot: when the venue has one
    std::optional<double> ask;
    std::optional<double> mid;
    std::string           reason;      // Resync: "source_unavailable"
    std::string           source_event_generated_at;  // Snapshot
    std::string           sent_at;
    static RevolutXTickerEvent from_json(const json& frame);
};

// ── Subscribe acknowledgement ────────────────────────────────────────────────
//
// What settles a subscribe: the venue's acknowledgement (success, when its status is "accepted"), or its error frame for
// that subscription_id (not success: `error` is "<code>: <message>" and `rejection` is the whole error).
struct RevolutXSubscribeAck : BaseWsResponse {
    std::string                    status;           // "accepted"
    std::string                    subscription_id;
    std::string                    symbol;           // the requested symbol, or the ticker symbols joined by commas
    std::string                    channel;
    std::string                    sent_at;
    std::optional<RevolutXWsError> rejection;
    static RevolutXSubscribeAck from_json(const json& j);
};

// ── Subscribe requests ────────────────────────────────────────────────────────
//
// to_json() refuses a request the venue would refuse for a missing field, with std::invalid_argument that names the field:
// subscribe() and subscribe_async() then throw it and send nothing. The client assigns req_id, which goes out as the
// subscription_id.

// One symbol's order book, `limit` levels a side.
struct RevolutXOrderBookSubscribe : WsRequestBase {
    using push_type     = RevolutXOrderBookEvent;
    using response_type = RevolutXSubscribeAck;

    std::string symbol;    // "BTC-USD"
    int         limit{0};  // required: 1 to 50

    std::string route_key() const;         // "order_book:<req_id>"
    json        to_json() const;
    json        unsubscribe_json() const;
};

// The tickers of one or more symbols, on one subscription.
struct RevolutXTickersSubscribe : WsRequestBase {
    using push_type     = RevolutXTickerEvent;
    using response_type = RevolutXSubscribeAck;

    std::vector<std::string> symbols;  // required: "BTC-USD", "ETH-USD", ...; sent joined by commas

    std::string route_key() const;         // "tickers:<req_id>"
    json        to_json() const;
    json        unsubscribe_json() const;
};

// ── Frame descriptor (MessageIdentifier) ──────────────────────────────────────
//
// An acknowledgement (metadata.type "subscription_ack") and an error that names a subscription are MethodResponses
// correlated by that subscription_id; a snapshot, delta or resync is a PushMessage routed by "<channel>:<subscription_id>".
// Anything else is Unknown: an error with no subscription_id (RevolutXErrorTap reports it), a subscription list, a frame
// that is not an object. An "unsubscribed" acknowledgement is a MethodResponse that no request waits for, and the client
// drops it. Never throws.
FrameDescriptor revolutx_frame_descriptor(const json& j);

// ── Error tap ─────────────────────────────────────────────────────────────────
//
// An IWsConnection decorator that reports the venue's error frames. ExchangeWsClient drops a frame its descriptor calls
// Unknown, and a MethodResponse that no request waits for; an error frame can be either (one with no subscription_id; one
// that answers an unsubscribe, or arrives after its subscribe timed out). So every frame that is a JSON object with a text
// "code" is handed to the error callback, and then, like every other frame, forwarded untouched: an error that answers a
// subscribe still waiting reaches the callback and settles that subscribe too. Every other member forwards to the wrapped
// connection.
//
// The callback runs on the transport's thread. An exception from it is caught and given to the IWsErrorHandler's
// on_malformed_frame with the frame, and the frame is still forwarded.
//
// Lifetime: the handler installed on the wrapped connection owns what it needs and does not refer to the tap, so the tap may
// be destroyed while the connection still delivers frames.

using RevolutXWsErrorCallback = std::function<void(const RevolutXWsError&)>;

class RevolutXErrorTap : public IWsConnection {
public:
    // Throws std::invalid_argument when inner, on_error or error_handler is empty.
    RevolutXErrorTap(std::shared_ptr<IWsConnection>   inner,
                     RevolutXWsErrorCallback          on_error,
                     std::shared_ptr<IWsErrorHandler> error_handler);

    void          connect() override;
    void          disconnect() override;
    bool          is_connected() const override;
    std::uint64_t connection() const override;
    bool          send(const std::string& msg, std::uint64_t connection) override;

    void set_on_message(MessageCb cb) override;
    void set_on_open(OpenCb cb) override;
    void set_on_close(CloseCb cb) override;
    void set_on_error(ErrorCb cb) override;

private:
    struct Relay;  // what the handler installed on the wrapped connection owns (ws.cpp)

    std::shared_ptr<IWsConnection>   inner_;
    RevolutXWsErrorCallback          on_error_;
    std::shared_ptr<IWsErrorHandler> error_handler_;
};

// ── Client alias and factory ──────────────────────────────────────────────────
//
// RevolutXWsClient is the generic ExchangeWsClient. The factory puts conn behind a RevolutXErrorTap and binds
// revolutx_frame_descriptor. on_error receives every error frame of the venue (see the tap), and is required: with none the
// factory throws std::invalid_argument, as it does for a null conn, since an error with nowhere to go would be lost. A null
// error_handler becomes a RateLimitedWsErrorHandler. The caller keeps conn, configures it and calls conn->connect().

using RevolutXWsClient = ExchangeWsClient;

std::shared_ptr<RevolutXWsClient>
make_revolutx_ws_client(std::shared_ptr<IWsConnection>   conn,
                        RevolutXWsErrorCallback          on_error,
                        std::shared_ptr<IWsErrorHandler> error_handler = nullptr);

} // namespace exchange::revolutx::ws
