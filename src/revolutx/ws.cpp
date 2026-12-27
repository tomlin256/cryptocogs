// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/revolutx/ws.hpp"

#include <exception>
#include <stdexcept>
#include <utility>

namespace exchange::revolutx::ws {

namespace {

constexpr std::string_view ORDER_BOOK_CHANNEL = "order_book";
constexpr std::string_view TICKERS_CHANNEL    = "tickers";

// The text at `key` of object j, or "" when j is not an object, has no such key, or holds something else there. Never throws.
std::string text_or_empty(const json& j, const std::string_view key) {
    if (!j.is_object())
        return {};
    const auto it = j.find(key);
    if (it == j.end() || !it->is_string())
        return {};
    return it->get<std::string>();
}

// The object at `key` of object j, or null. Never throws.
const json& object_or_null(const json& j, const std::string_view key) {
    static const json null_json;
    if (!j.is_object())
        return null_json;
    const auto it = j.find(key);
    return it != j.end() && it->is_object() ? *it : null_json;
}

// A venue error frame: an object with a text "code".
bool is_error_frame(const json& j) {
    if (!j.is_object())
        return false;
    const auto code = j.find("code");
    return code != j.end() && code->is_string();
}

std::optional<double> optional_decimal(const json& data, const std::string_view key) {
    const auto it = data.find(key);
    if (it == data.end() || it->is_null())
        return std::nullopt;
    return std::stod(it->get<std::string>());
}

std::vector<RevolutXWsBookLevel> levels(const json& side) {
    std::vector<RevolutXWsBookLevel> out;
    out.reserve(side.size());
    for (const auto& level : side)
        out.push_back(RevolutXWsBookLevel::from_json(level));
    return out;
}

json subscribe_frame(json args) {
    json j;
    j["action"] = "subscribe";
    j["args"]   = std::move(args);
    return j;
}

json unsubscribe_frame(const std::string_view channel, const std::int64_t req_id) {
    json j;
    j["action"]                  = "unsubscribe";
    j["args"]["channel"]         = channel;
    j["args"]["subscription_id"] = std::to_string(req_id);
    return j;
}

std::string route(const std::string_view channel, const std::string_view subscription_id) {
    return std::string(channel).append(":").append(subscription_id);
}

} // namespace

// ── Handshake headers ─────────────────────────────────────────────────────────

std::map<std::string, std::string> revolutx_ws_headers(const RevolutXCredentials& creds, RevolutXAuth::ClockFn clock) {
    exchange::rest::HttpRequest upgrade;
    upgrade.method = exchange::rest::HttpRequest::Method::GET;
    upgrade.path   = std::string(WS_PATH);
    RevolutXAuth(creds, std::move(clock)).sign(upgrade);
    return upgrade.headers;
}

// ── Errors ────────────────────────────────────────────────────────────────────

RevolutXWsError RevolutXWsError::from_json(const json& j) {
    RevolutXWsError e;
    e.code     = text_or_empty(j, "code");
    e.message  = text_or_empty(j, "message");
    e.error_id = text_or_empty(j, "error_id");
    e.channel  = text_or_empty(j, "channel");
    if (!j.is_object())
        return e;
    if (const auto id = j.find("subscription_id"); id != j.end() && id->is_string())
        e.subscription_id = id->get<std::string>();
    if (const auto all = j.find("violations"); all != j.end() && all->is_array()) {
        for (const auto& item : *all) {
            const json&         source = object_or_null(item, "source");
            RevolutXWsViolation v;
            v.message   = text_or_empty(item, "message");
            v.location  = text_or_empty(source, "location");
            v.pointer   = text_or_empty(source, "pointer");
            v.parameter = text_or_empty(source, "parameter");
            e.violations.push_back(std::move(v));
        }
    }
    return e;
}

// ── Push events ───────────────────────────────────────────────────────────────

std::string to_string(const RevolutXWsEventKind kind) {
    switch (kind) {
        case RevolutXWsEventKind::Snapshot: return "snapshot";
        case RevolutXWsEventKind::Delta:    return "delta";
        case RevolutXWsEventKind::Resync:   return "resync";
    }
    throw std::invalid_argument("Unknown RevolutXWsEventKind");
}

RevolutXWsEventKind revolutx_ws_event_kind_from_string(const std::string_view text) {
    if (text == "snapshot") return RevolutXWsEventKind::Snapshot;
    if (text == "delta")    return RevolutXWsEventKind::Delta;
    if (text == "resync")   return RevolutXWsEventKind::Resync;
    throw std::invalid_argument(std::string("Unknown Revolut X WebSocket event type: ").append(text));
}

RevolutXWsBookLevel RevolutXWsBookLevel::from_json(const json& j) {
    RevolutXWsBookLevel level;
    level.price_text    = j.at("price").get<std::string>();
    level.quantity_text = j.at("quantity").get<std::string>();
    level.price         = std::stod(level.price_text);
    level.quantity      = std::stod(level.quantity_text);
    level.count         = j.at("count").get<std::int64_t>();
    return level;
}

RevolutXOrderBookEvent RevolutXOrderBookEvent::from_json(const json& frame) {
    const json& data     = frame.at("data");
    const json& metadata = frame.at("metadata");

    RevolutXOrderBookEvent e;
    e.kind            = revolutx_ws_event_kind_from_string(metadata.at("type").get<std::string>());
    e.symbol          = data.at("symbol").get<std::string>();
    e.subscription_id = data.at("subscription_id").get<std::string>();
    e.sent_at         = metadata.value("sent_at", std::string{});

    if (e.kind == RevolutXWsEventKind::Resync) {
        e.reason = data.at("reason").get<std::string>();
        return e;
    }

    e.seq                       = data.at("seq").get<std::int64_t>();
    e.limit                     = metadata.at("limit").get<int>();
    e.source_event_generated_at = metadata.value("source_event_generated_at", std::string{});
    if (e.kind == RevolutXWsEventKind::Snapshot) {
        e.bids = levels(data.at("bids"));
        e.asks = levels(data.at("asks"));
    } else {
        // A delta in which no level changed has neither array.
        if (const auto bids = data.find("bids"); bids != data.end())
            e.bids = levels(*bids);
        if (const auto asks = data.find("asks"); asks != data.end())
            e.asks = levels(*asks);
    }
    return e;
}

RevolutXTickerEvent RevolutXTickerEvent::from_json(const json& frame) {
    const json& data     = frame.at("data");
    const json& metadata = frame.at("metadata");

    RevolutXTickerEvent e;
    e.kind = revolutx_ws_event_kind_from_string(metadata.at("type").get<std::string>());
    if (e.kind == RevolutXWsEventKind::Delta)
        throw std::invalid_argument("Revolut X tickers channel: a delta frame, and the channel has none");
    e.symbol          = data.at("symbol").get<std::string>();
    e.subscription_id = data.at("subscription_id").get<std::string>();
    e.sent_at         = metadata.value("sent_at", std::string{});

    if (e.kind == RevolutXWsEventKind::Resync) {
        e.reason = data.at("reason").get<std::string>();
        return e;
    }

    e.last_price                = std::stod(data.at("last_price").get<std::string>());
    e.bid                       = optional_decimal(data, "bid");
    e.ask                       = optional_decimal(data, "ask");
    e.mid                       = optional_decimal(data, "mid");
    e.source_event_generated_at = metadata.value("source_event_generated_at", std::string{});
    return e;
}

// ── Subscribe acknowledgement ────────────────────────────────────────────────

RevolutXSubscribeAck RevolutXSubscribeAck::from_json(const json& j) {
    RevolutXSubscribeAck ack;
    if (is_error_frame(j)) {
        RevolutXWsError rejection = RevolutXWsError::from_json(j);
        ack.success         = false;
        ack.error           = std::string(rejection.code).append(": ").append(rejection.message);
        ack.subscription_id = rejection.subscription_id.value_or(std::string{});
        ack.channel         = rejection.channel;
        ack.rejection       = std::move(rejection);
        return ack;
    }
    const json& data     = j.at("data");
    const json& metadata = j.at("metadata");
    ack.status           = data.at("status").get<std::string>();
    ack.subscription_id  = data.at("subscription_id").get<std::string>();
    ack.symbol           = data.value("symbol", std::string{});
    ack.channel          = metadata.at("channel").get<std::string>();
    ack.sent_at          = metadata.value("sent_at", std::string{});
    ack.success          = ack.status == "accepted";
    if (!ack.success)
        ack.error = std::string("the acknowledgement's status is \"").append(ack.status).append("\", not \"accepted\"");
    return ack;
}

// ── Subscribe requests ────────────────────────────────────────────────────────

std::string RevolutXOrderBookSubscribe::route_key() const { return route(ORDER_BOOK_CHANNEL, std::to_string(req_id)); }

json RevolutXOrderBookSubscribe::to_json() const {
    if (symbol.empty())
        throw std::invalid_argument("RevolutXOrderBookSubscribe: symbol is required and is empty");
    if (limit < 1 || limit > 50)
        throw std::invalid_argument("RevolutXOrderBookSubscribe: limit is required, from 1 to 50, and is " +
                                    std::to_string(limit));
    json args;
    args["channel"]         = ORDER_BOOK_CHANNEL;
    args["symbol"]          = symbol;
    args["limit"]           = limit;
    args["subscription_id"] = std::to_string(req_id);
    return subscribe_frame(std::move(args));
}

json RevolutXOrderBookSubscribe::unsubscribe_json() const { return unsubscribe_frame(ORDER_BOOK_CHANNEL, req_id); }

std::string RevolutXTickersSubscribe::route_key() const { return route(TICKERS_CHANNEL, std::to_string(req_id)); }

json RevolutXTickersSubscribe::to_json() const {
    if (symbols.empty())
        throw std::invalid_argument("RevolutXTickersSubscribe: symbols is required and is empty");
    std::string joined;
    for (const std::string& symbol : symbols) {
        if (symbol.empty())
            throw std::invalid_argument("RevolutXTickersSubscribe: symbols holds an empty symbol");
        if (symbol.find(',') != std::string::npos)
            throw std::invalid_argument("RevolutXTickersSubscribe: symbols holds \"" + symbol +
                                        "\", which has a comma: give each symbol as an element of its own");
        if (!joined.empty())
            joined.push_back(',');
        joined.append(symbol);
    }
    json args;
    args["channel"]         = TICKERS_CHANNEL;
    args["symbols"]         = joined;
    args["subscription_id"] = std::to_string(req_id);
    return subscribe_frame(std::move(args));
}

json RevolutXTickersSubscribe::unsubscribe_json() const { return unsubscribe_frame(TICKERS_CHANNEL, req_id); }

// ── Frame descriptor ──────────────────────────────────────────────────────────

FrameDescriptor revolutx_frame_descriptor(const json& j) {
    FrameDescriptor d;
    if (!j.is_object())
        return d;  // Unknown

    if (is_error_frame(j)) {
        const std::string id = text_or_empty(j, "subscription_id");
        if (!id.empty()) {
            d.kind           = FrameKind::MethodResponse;
            d.correlation_id = id;
        }
        return d;  // with no subscription_id: Unknown, and the tap has reported it
    }

    const std::string type = text_or_empty(object_or_null(j, "metadata"), "type");
    const std::string id   = text_or_empty(object_or_null(j, "data"), "subscription_id");
    if (id.empty())
        return d;  // Unknown

    if (type == "subscription_ack") {
        d.kind           = FrameKind::MethodResponse;
        d.correlation_id = id;
    } else if (type == "snapshot" || type == "delta" || type == "resync") {
        d.kind      = FrameKind::PushMessage;
        d.route_key = route(text_or_empty(object_or_null(j, "metadata"), "channel"), id);
    }
    return d;
}

// ── Error tap ─────────────────────────────────────────────────────────────────

// What the callback installed on the wrapped connection owns. That callback lives inside the connection and can outlive the
// tap (the factory gives the client the only reference to the tap, while the caller keeps the connection), so it does not
// refer to the tap: it carries its own copies.
struct RevolutXErrorTap::Relay {
    MessageCb                        forward;
    RevolutXWsErrorCallback          on_error;
    std::shared_ptr<IWsErrorHandler> error_handler;

    void on_message(const std::string& raw) const;
};

void RevolutXErrorTap::Relay::on_message(const std::string& raw) const {
    // A frame that does not parse is not an error frame: the client reports it when it is forwarded.
    const json j = json::parse(raw, nullptr, /*allow_exceptions=*/false);
    if (is_error_frame(j)) {
        // On the transport's thread, where nothing catches an exception.
        try {
            on_error(RevolutXWsError::from_json(j));
        } catch (const std::exception& e) {
            error_handler->on_malformed_frame(raw, e);
        } catch (...) {
            const std::runtime_error e("non-std::exception thrown by the Revolut X WebSocket error callback");
            error_handler->on_malformed_frame(raw, e);
        }
    }
    if (forward)
        forward(raw);
}

RevolutXErrorTap::RevolutXErrorTap(std::shared_ptr<IWsConnection>   inner,
                                   RevolutXWsErrorCallback          on_error,
                                   std::shared_ptr<IWsErrorHandler> error_handler)
    : inner_(std::move(inner))
    , on_error_(std::move(on_error))
    , error_handler_(std::move(error_handler))
{
    if (!inner_)
        throw std::invalid_argument("RevolutXErrorTap: the connection is null");
    if (!on_error_)
        throw std::invalid_argument("RevolutXErrorTap: the error callback is empty, and the venue's errors would be lost");
    if (!error_handler_)
        throw std::invalid_argument("RevolutXErrorTap: the error handler is null");
}

void          RevolutXErrorTap::connect()            { inner_->connect(); }
void          RevolutXErrorTap::disconnect()         { inner_->disconnect(); }
bool          RevolutXErrorTap::is_connected() const { return inner_->is_connected(); }
std::uint64_t RevolutXErrorTap::connection() const   { return inner_->connection(); }

bool RevolutXErrorTap::send(const std::string& msg, const std::uint64_t connection) {
    return inner_->send(msg, connection);
}

void RevolutXErrorTap::set_on_message(MessageCb cb) {
    const auto relay = std::make_shared<const Relay>(Relay{std::move(cb), on_error_, error_handler_});
    inner_->set_on_message([relay](const std::string& raw) { relay->on_message(raw); });
}

void RevolutXErrorTap::set_on_open(OpenCb cb)   { inner_->set_on_open(std::move(cb)); }
void RevolutXErrorTap::set_on_close(CloseCb cb) { inner_->set_on_close(std::move(cb)); }
void RevolutXErrorTap::set_on_error(ErrorCb cb) { inner_->set_on_error(std::move(cb)); }

// ── Client factory ────────────────────────────────────────────────────────────

std::shared_ptr<RevolutXWsClient>
make_revolutx_ws_client(std::shared_ptr<IWsConnection>   conn,
                        RevolutXWsErrorCallback          on_error,
                        std::shared_ptr<IWsErrorHandler> error_handler) {
    if (!conn)
        throw std::invalid_argument("make_revolutx_ws_client: the connection is null");
    if (!on_error)
        throw std::invalid_argument(
            "make_revolutx_ws_client: the error callback is empty; give one, or the venue's errors that name no "
            "subscription would be lost");
    if (!error_handler)
        error_handler = std::make_shared<RateLimitedWsErrorHandler>();
    auto tap = std::make_shared<RevolutXErrorTap>(std::move(conn), std::move(on_error), error_handler);
    return exchange::ws::make_exchange_ws_client(std::move(tap), revolutx_frame_descriptor, std::move(error_handler));
}

} // namespace exchange::revolutx::ws
