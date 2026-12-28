// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/common/ix_ws_connection.hpp
// IxWsConnection — ixwebsocket concrete implementation of IWsConnection.
// Also provides the URL-based make_exchange_ws_client() overload.
//
// Include this header (in addition to ws_client.hpp) when you want the real
// ixwebsocket transport.  Unit tests that use a mock connection should include
// only ws_client.hpp to avoid pulling in ixwebsocket.
//
// DECLARATIVE-HEADER CARVE-OUT (plan declarative-headers, decision D1): unlike every other
// header, this one keeps its implementation inline. It is the only header that
// #includes <ixwebsocket/...>, and ixwebsocket is (a) fetched only under
// CRYPTOCOGS_BUILD_TESTS and (b) deliberately not installed (plan install-and-package-config). Moving
// these bodies to a .cpp would force a library that links ixwebsocket and would
// break downstream consumers that use IxWsConnection header-only (linking their
// own ixwebsocket). Keeping it header-only preserves the "core static libs are
// ixwebsocket-free" invariant and the install contract.

#include "exchange/common/ws_client.hpp"

#include <ixwebsocket/IXWebSocket.h>
#include <ixwebsocket/IXWebSocketHttpHeaders.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

namespace exchange::ws {

// ─────────────────────────────────────────────────────────────────────────────
// IxWsConnection  —  ixwebsocket implementation of IWsConnection
// ─────────────────────────────────────────────────────────────────────────────
//
// Each connection is an ix::WebSocket of its own, which makes no other. An
// ix::WebSocket that reconnects keeps the bytes that a write could not deliver
// on one connection, and writes them first on the next, and a send that has
// passed its checks can write on a connection opened after them; a fresh
// ix::WebSocket for each connection keeps every frame on the connection that
// it was handed to, or on none.
//
// Reconnection is ixwebsocket's own: each ix::WebSocket tries to connect at
// once, and again after each failure with ixwebsocket's backoff (100 ms,
// doubling, at most 10 s), reporting each failure to the error callback, until
// it opens. When a connection closes, the next ix::WebSocket starts once the
// close callback has returned, unless set_reconnect_after_close(false) leaves
// that to the next connect(). Its open callback runs after the I/O thread of
// the connection before it has ended, so no callback of the closed connection
// runs at the same time as the open callback, or any later callback, of the
// next. The error callbacks of the next one's failed attempts can: while the
// closed connection's I/O thread still delivers frames that it had read, the
// next one may already be trying to connect.
//
// Three options, each set before connect():
//
// Reconnection after a close (set_reconnect_after_close), on unless turned
// off, is for a caller that decides itself when to connect again. The next
// connection that this class starts of its own accord waits for nothing, so a
// venue that accepts a connection and then closes it, as over a limit, would
// be called again at once, whatever wait the caller had in mind. A caller of
// WsReconnectSession (reconnect_session.hpp) turns it off.
//
// A header provider (set_header_provider) is for a venue that signs its
// handshake with the time, and refuses a signature that is too old. Headers
// fixed at construction would be refused at every reconnect of a long-lived
// connection. The provider is called for each handshake attempt: when an
// ix::WebSocket is started, and after each of its failed attempts, for its
// next. So the headers of a first attempt are as old as its TCP and TLS
// connect, and those of a retry are older by ixwebsocket's backoff, 10 s at
// most; ixwebsocket takes the headers before it connects, so they cannot be
// made later than that.
//
// A ping interval (set_ping_interval) is for a venue that closes a connection
// it has heard nothing on: ixwebsocket then sends a WebSocket Ping frame when
// the connection opens, and again whenever that long has passed since the last.

class IxWsConnection : public IWsConnection {
public:
    // The handshake headers of one attempt, by name.
    using HeaderProvider = std::function<std::map<std::string, std::string>()>;

    // extra_headers lets a caller add or override handshake headers. The only
    // override that currently matters is "Host": ixwebsocket otherwise emits
    // "Host: <host>:443" for wss, which some gateways (Crypto.com) reject with
    // HTTP 400 — supplying "Host" suppresses ixwebsocket's auto value.
    explicit IxWsConnection(std::string url,
                            std::map<std::string, std::string> extra_headers = {})
        : url_(std::move(url)), extra_headers_(std::move(extra_headers)) {}

    // Stops every ix::WebSocket first (disconnect()), joining each I/O thread,
    // so that the four callbacks below are alive for any call those threads
    // make, a final close included: one may run on an I/O thread while this
    // destructor runs, as in disconnect(). Whatever the callbacks capture must
    // outlive the connection. If an I/O thread of this connection drops the
    // last reference to it, that thread joins itself: see the ownership
    // warning on the URL factory below.
    ~IxWsConnection() override { disconnect(); }

    IxWsConnection(const IxWsConnection&)            = delete;
    IxWsConnection& operator=(const IxWsConnection&) = delete;
    IxWsConnection(IxWsConnection&&)                 = delete;
    IxWsConnection& operator=(IxWsConnection&&)      = delete;

    // Starts making a connection, unless one is open or being made, or
    // disconnect() is under way: a connect() while it runs, from the close
    // callback that it reports or from another thread, does nothing. After
    // disconnect() it starts afresh: nothing of an earlier connection is sent.
    void connect() override {
        const std::lock_guard<std::mutex> lk(mu_);
        if (disconnecting_ || connecting_ || current_)
            return;
        stopping_   = false;
        connecting_ = start_locked();
    }

    // Stops every ix::WebSocket and joins its I/O thread on the caller's
    // thread, and starts no other until a connect() made after it returns: one
    // made while it runs does nothing. The open connection's close callback
    // runs when ixwebsocket delivers its Close, which it does unless the stop
    // lands between two turns of its I/O loop. One disconnect() runs at a
    // time: a second, from another thread, waits for the first to return and
    // then finds nothing to stop. A callback of this connection must not call
    // it: on an I/O thread, that thread would join itself.
    void disconnect() override {
        const std::lock_guard<std::mutex> one_at_a_time(disconnect_mu_);
        // No allocation here, since the destructor calls this.
        std::array<std::shared_ptr<ix::WebSocket>, 3> sockets;
        {
            const std::lock_guard<std::mutex> lk(mu_);
            stopping_      = true;
            disconnecting_ = true;
            // The open connection stays in current_ while it is stopped, so
            // that its close is still reported; the others leave their slots,
            // so that nothing else stops them as well.
            sockets[0] = std::move(connecting_);
            sockets[1] = std::move(retired_);
            sockets[2] = current_;
        }
        for (const auto& ws : sockets) {
            if (ws)
                ws->stop();
        }
        const std::lock_guard<std::mutex> lk(mu_);
        open_ = false;
        current_.reset();
        retired_.reset();
        disconnecting_ = false;
    }

    bool is_connected() const override {
        const std::lock_guard<std::mutex> lk(mu_);
        return open_;
    }

    std::uint64_t connection() const override {
        const std::lock_guard<std::mutex> lk(mu_);
        return opened_;
    }

    // Hands msg to the ix::WebSocket of connection `connection` when that is
    // the open one (IWsConnection::send). mu_ is not held while ixwebsocket
    // sends: ixwebsocket may run the close callback on its I/O thread
    // while the send waits for a lock that it holds around that
    // callback, and the close callback takes mu_. Of ixwebsocket's failures,
    // a connection that is closing or closed, a write that fails (ixwebsocket
    // then closes the connection) and text that is not UTF-8 (it closes the
    // connection with 1007) return false. A frame that it could not compress
    // throws std::runtime_error, which needs per-message deflate, which this
    // class never enables. A frame that ixwebsocket buffers because the socket
    // is full returns true, and is lost if its connection closes first.
    bool send(const std::string& msg, const std::uint64_t connection) override {
        std::shared_ptr<ix::WebSocket> ws;
        {
            const std::lock_guard<std::mutex> lk(mu_);
            if (!open_ || connection != opened_)
                return false;
            ws = current_;
        }
        const ix::WebSocketSendInfo sent = ws->send(msg);
        if (sent.success)
            return true;
        if (sent.compressionError)
            throw std::runtime_error("ixwebsocket could not compress the frame");
        return false;
    }

    // Has `provider` called for each handshake attempt, as the class comment
    // says. What it returns is added to the constructor's extra_headers, and
    // replaces one of the same name. Call it before connect(): a connection
    // that is already being made keeps the headers it has until its next
    // attempt. The provider runs on the thread that calls connect() or on an
    // I/O thread, sometimes with this connection's lock held, so it must not
    // call this connection; whatever it captures must outlive the connection.
    // If it throws from connect(), connect() throws the same and starts
    // nothing; if it throws on an I/O thread, the error callback is told
    // ("could not make the handshake headers: ...") and the attempt that
    // follows uses the headers of the one before.
    void set_header_provider(HeaderProvider provider) {
        const std::lock_guard<std::mutex> lk(mu_);
        header_provider_ = std::move(provider);
    }

    // Has every connection made from now on send WebSocket Ping frames, one
    // when it opens and one whenever `interval` has passed since the last.
    // Call it before connect(). Throws std::invalid_argument for an interval
    // that is not positive: ixwebsocket reads zero as "no pings", which is what
    // not calling this means.
    void set_ping_interval(const std::chrono::seconds interval) {
        if (interval <= std::chrono::seconds::zero())
            throw std::invalid_argument("IxWsConnection::set_ping_interval: the interval must be positive");
        if (interval > std::chrono::seconds(std::numeric_limits<int>::max()))
            throw std::invalid_argument("IxWsConnection::set_ping_interval: the interval is more seconds than an int holds");
        const std::lock_guard<std::mutex> lk(mu_);
        ping_interval_secs_ = static_cast<int>(interval.count());
    }

    // Whether a connection that closes is followed by the next of its own
    // accord (true, the default) or only by a connect() (false). With false,
    // a close leaves this connection closed, and nothing is sent to the server,
    // until connect() is called: from any thread, the close callback included.
    // Nobody else reconnects it, so a caller that passes false must. An
    // attempt that fails before it has opened is tried again with
    // ixwebsocket's backoff in either case. Call it before connect().
    void set_reconnect_after_close(const bool reconnect) {
        const std::lock_guard<std::mutex> lk(mu_);
        reconnect_after_close_ = reconnect;
    }

    void set_on_message(MessageCb cb) override { msg_cb_   = std::move(cb); }
    void set_on_open(OpenCb cb)       override { open_cb_  = std::move(cb); }
    void set_on_close(CloseCb cb)     override { close_cb_ = std::move(cb); }
    void set_on_error(ErrorCb cb)     override { error_cb_ = std::move(cb); }

private:
    // The constructor's headers, with the provider's on top when there is one.
    std::map<std::string, std::string> handshake_headers(const HeaderProvider& provider) const {
        std::map<std::string, std::string> headers = extra_headers_;
        if (provider) {
            for (auto& [name, value] : provider())
                headers[name] = std::move(value);
        }
        return headers;
    }

    // On the I/O thread of an ix::WebSocket whose attempt to connect has just
    // failed, before ixwebsocket waits and tries again: gives it the headers of
    // that next attempt, when there is a provider to ask.
    void refresh_headers(const ix::WebSocket* const ws) {
        std::shared_ptr<ix::WebSocket> attempt;
        HeaderProvider                 provider;
        {
            const std::lock_guard<std::mutex> lk(mu_);
            if (!header_provider_ || connecting_.get() != ws)
                return;
            attempt  = connecting_;
            provider = header_provider_;
        }
        // This runs inside ixwebsocket, on a thread that nothing here may end
        // with an exception.
        try {
            const auto headers = handshake_headers(provider);
            attempt->setExtraHeaders(ix::WebSocketHttpHeaders(headers.begin(), headers.end()));
        } catch (const std::exception& e) {
            report_error(std::string("could not make the handshake headers: ").append(e.what()));
        }
    }

    // Tells the error callback of an error that is not a refused upgrade.
    void report_error(std::string reason) {
        if (error_cb_) error_cb_(WsError{.reason = std::move(reason), .http_status = std::nullopt});
    }

    // ixwebsocket's account of a failed attempt to connect as a WsError. Its
    // http_status is the status of the server's answer to the upgrade, and 0
    // when the attempt got no answer.
    static WsError error_of(const ix::WebSocketErrorInfo& info) {
        WsError error;
        error.reason = info.reason;
        if (info.http_status != 0)
            error.http_status = info.http_status;
        return error;
    }

    // Makes, configures and starts the ix::WebSocket of the next connection.
    // It reconnects of its own accord until it has opened, and not after.
    std::shared_ptr<ix::WebSocket> start_locked() {
        auto ws = std::make_shared<ix::WebSocket>();
        ws->setUrl(url_);
        const auto headers = handshake_headers(header_provider_);
        if (!headers.empty())
            ws->setExtraHeaders(ix::WebSocketHttpHeaders(headers.begin(), headers.end()));
        if (ping_interval_secs_ > 0)
            ws->setPingInterval(ping_interval_secs_);
        const ix::WebSocket* const raw = ws.get();
        ws->setOnMessageCallback([this, raw](const ix::WebSocketMessagePtr& msg) { on_ix_message(raw, msg); });
        ws->start();
        return ws;
    }

    // ixwebsocket's account of a close as a WsClose. It reports 1006 for a
    // connection that ended with no close frame and 1005 for a close frame
    // with no code: neither is a code that a frame carried, so both read as
    // no code, and its reason text tells the two apart.
    static WsClose close_of(const ix::WebSocketCloseInfo& info) {
        constexpr std::uint16_t no_status_received = 1005;
        constexpr std::uint16_t abnormal_closure   = 1006;
        WsClose close;
        if (info.code != no_status_received && info.code != abnormal_closure)
            close.code = info.code;
        close.reason    = info.reason;
        close.from_peer = info.remote;
        return close;
    }

    void on_ix_message(const ix::WebSocket* const ws, const ix::WebSocketMessagePtr& msg) {
        switch (msg->type) {
            case ix::WebSocketMessageType::Open:
                on_open(ws);
                break;
            case ix::WebSocketMessageType::Close:
                on_close(ws, close_of(msg->closeInfo));
                break;
            case ix::WebSocketMessageType::Message:
                if (msg_cb_)   msg_cb_(msg->str);
                break;
            case ix::WebSocketMessageType::Error:
                if (error_cb_) error_cb_(error_of(msg->errorInfo));
                refresh_headers(ws);
                break;
            default:
                break;
        }
    }

    // On the I/O thread of the ix::WebSocket that has opened, which is
    // connecting_ unless disconnect() has taken it. It reconnects no more, the
    // I/O thread of the connection before it is joined, and only then is it
    // published, numbered and reported.
    void on_open(const ix::WebSocket* const ws) {
        std::shared_ptr<ix::WebSocket> previous;
        {
            const std::lock_guard<std::mutex> lk(mu_);
            if (stopping_ || connecting_.get() != ws)
                return;  // disconnect() stops it, and its open is not reported
            connecting_->disableAutomaticReconnection();
            previous = std::move(retired_);
        }
        if (previous)
            previous->stop();
        {
            const std::lock_guard<std::mutex> lk(mu_);
            if (stopping_ || connecting_.get() != ws)
                return;
            current_ = std::move(connecting_);
            open_    = true;
            ++opened_;
        }
        if (open_cb_) open_cb_();
    }

    // On the I/O thread, even after a failed write from another thread.
    // The connection is unpublished before the close
    // callback runs, so that a send for it is refused from then on, and the
    // next connection starts after the callback has returned, unless
    // disconnect() is under way or set_reconnect_after_close(false) leaves it
    // to connect().
    void on_close(const ix::WebSocket* const ws, WsClose close) {
        {
            const std::lock_guard<std::mutex> lk(mu_);
            if (current_.get() != ws)
                return;  // a connection whose open was not reported
            open_    = false;
            retired_ = std::move(current_);
        }
        if (close_cb_) close_cb_(std::move(close));
        // This runs inside ixwebsocket, on a thread that nothing here may end
        // with an exception: a next connection that cannot be started is
        // reported to the error callback instead.
        try {
            const std::lock_guard<std::mutex> lk(mu_);
            if (reconnect_after_close_ && !stopping_ && !connecting_ && !current_)
                connecting_ = start_locked();
        } catch (const std::exception& e) {
            report_error(std::string("could not start the next connection: ").append(e.what()));
        }
    }

    std::string                        url_;
    std::map<std::string, std::string> extra_headers_;

    // Held by disconnect() for the whole of its run, so that two never run at
    // once: the second would stop again the connection that the first leaves
    // in current_ while it stops it, and the first would let connect() start
    // a connection again while the second still runs. Nothing that a callback
    // may call takes it (connect(), send(), connection(), is_connected()), and
    // nothing takes it while holding mu_: disconnect() holds it while it joins
    // the I/O threads that run the callbacks.
    std::mutex disconnect_mu_;

    // mu_ guards the members up to the callbacks. It is mutable because
    // is_connected() and connection() are const and read under it. Each
    // ix::WebSocket is in one slot at a time: connecting_ until it opens, then
    // current_ until it closes, then retired_ until the next one opens and
    // joins its I/O thread. Each is stopped once: by on_open() when it leaves
    // retired_, or by disconnect(), one at a time, which takes connecting_ and
    // retired_ out of their slots and leaves current_ in its slot until it has
    // stopped. No ix::WebSocket starts while disconnect() runs, so none opens
    // and takes the one that disconnect() is stopping from retired_.
    mutable std::mutex             mu_;
    bool                           stopping_{false};       // disconnect() has run, and connect() has not since
    bool                           disconnecting_{false};  // disconnect() is under way: connect() does nothing
    bool                           open_{false};           // current_ is open
    bool                           reconnect_after_close_{true};  // on_close() starts the next connection
    std::uint64_t                  opened_{0};        // the number of the last connection that opened
    std::shared_ptr<ix::WebSocket> connecting_;
    std::shared_ptr<ix::WebSocket> current_;
    std::shared_ptr<ix::WebSocket> retired_;
    HeaderProvider                 header_provider_;       // empty: the constructor's headers alone
    int                            ping_interval_secs_{0};  // 0: no pings

    MessageCb     msg_cb_;
    OpenCb        open_cb_;
    CloseCb       close_cb_;
    ErrorCb       error_cb_;
};

// ─────────────────────────────────────────────────────────────────────────────
// URL-based factory
// ─────────────────────────────────────────────────────────────────────────────
//
// Creates a fresh IxWsConnection, calls init() and connect().
// Phase 1 (on_open) fires asynchronously; subscribe/execute calls made before
// it fires are queued internally and flushed atomically on connect.
//
// ⚠ OWNERSHIP WARNING — prefer the conn-based factory for anything long-lived.
//
// This overload keeps the IxWsConnection alive solely through the returned
// client: the local `conn` below dies at return, so ExchangeWsClient::conn_ is
// the *only* owner of the connection, and therefore of its ix::WebSocket.
//
// That matters because ~IxWsConnection stops each ix::WebSocket, which JOINS
// that socket's own I/O thread — so destroying the connection *from* one of its
// I/O threads is a self-join (EDEADLK, "thread::join failed: Resource deadlock
// avoided"). And every inbound callback registered by ExchangeWsClient::init
// takes a temporary strong reference to the client on exactly that thread
// (`if (auto self = weak_self.lock())`). So if a consumer releases its client
// while a callback is in flight, the I/O thread is left holding the last
// reference, releases it at callback scope exit, and destroys the connection on
// itself. The exception escapes the thread function and terminates the
// process.
//
// Any consumer whose connection can drop or reconnect while it is running should
// instead:
//
//   1. build the IxWsConnection itself and keep a shared_ptr to it,
//   2. wrap it with make_exchange_ws_client(conn, identifier, error_handler),
//   3. register callbacks, then call conn->connect(),
//   4. on teardown: call conn->disconnect() first — it joins every I/O thread
//      on the *caller's* thread, so no callback can run, or hold a reference,
//      once it returns — and only then release the client and conn, in either
//      order.
//
// After disconnect() returns, every I/O thread of the connection has ended, and
// the connection holds no ix::WebSocket any more.
//
// Dropping conn without disconnect() is safe as well, as long as the drop happens
// on a thread of your own: ~IxWsConnection() stops every ix::WebSocket before it
// destroys the callbacks. What it cannot do is stop an ix::WebSocket from that
// socket's own I/O thread, which is the self-join described above.
//
// This overload remains fine for short-lived, single-shot request/response use
// where no callback can be in flight at teardown.

inline std::shared_ptr<ExchangeWsClient>
make_exchange_ws_client(const std::string&               url,
                        MessageIdentifier                 identifier,
                        std::shared_ptr<IWsErrorHandler>  error_handler = nullptr) {
    auto conn   = std::make_shared<IxWsConnection>(url);
    auto client = std::make_shared<ExchangeWsClient>(
        conn, std::move(identifier), std::move(error_handler));
    client->init();
    conn->connect();
    return client;
}

} // namespace exchange::ws
