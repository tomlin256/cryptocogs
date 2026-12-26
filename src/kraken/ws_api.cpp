// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/kraken/ws_api.hpp"

#include <algorithm>
#include <array>
#include <clocale>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace exchange::kraken::ws {

namespace {

// The value at `key` when the object has it, and nothing otherwise.
template<typename T>
std::optional<T> get_optional(const json& j, const std::string_view key) {
    const auto it = j.find(key);
    if (it == j.end()) return std::nullopt;
    return it->template get<T>();
}

// Calls digit(c) for each character of text that the venue's book checksum is made of: every one but the decimal point
// and the zeros before the first other digit.
template<typename Digit>
void for_each_checksum_digit(const std::string_view text, const Digit& digit) {
    bool leading = true;
    for (const char c : text) {
        if (c == '.' || (leading && c == '0')) continue;
        leading = false;
        digit(c);
    }
}

// The table of the CRC-32 of IEEE 802.3 (polynomial 0xEDB88320, reflected), a byte at a time.
constexpr std::array<std::uint32_t, 256> kCrc32Table = [] {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t byte = 0; byte < 256; ++byte) {
        std::uint32_t crc = byte;
        for (int bit = 0; bit < 8; ++bit) crc = (crc & 1U) != 0U ? (crc >> 1U) ^ 0xEDB88320U : crc >> 1U;
        table[byte] = crc;
    }
    return table;
}();

// A CRC-32 in the making: starts at 0xFFFFFFFF, takes bytes, and is inverted at the end.
std::uint32_t crc32_add(const std::uint32_t crc, const char c) {
    return kCrc32Table[(crc ^ static_cast<unsigned char>(c)) & 0xFFU] ^ (crc >> 8U);
}

// The levels of a side that the venue's checksum covers.
constexpr std::size_t kChecksumLevels = 10;

// ── The numbers of a frame's levels, as the venue printed them ───────────────

enum class Side : std::uint8_t { Bids, Asks };

// One number that a walk of a frame's text found: the level it belongs to, by the place of the level in the message, which
// of the level's two numbers it is, and its token in the text.
struct LevelNumber {
    std::size_t      data_index{0};
    Side             side{Side::Bids};
    std::size_t      level_index{0};
    bool             second{false};
    std::string_view token;
};

// The members of a level type that its two numbers are read into, and the wire names of the two.
template<typename Level>
struct LevelMembers {
    std::string_view   first_key;
    double Level::*    first;
    WireNumber Level::* first_text;
    std::string_view   second_key;
    double Level::*    second;
    WireNumber Level::* second_text;
};

bool is_json_space(const char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

bool is_number_char(const char c) {
    return (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E';
}

// Walks the text of a frame that json::parse accepted, once, and calls found(LevelNumber) for each number that is the value
// of first_key or of second_key in an object of the "bids" or the "asks" array of an object of the root's "data" array. It
// follows the text's own nesting and reads every string to its closing quote, so a key is told from a string that holds
// the same characters, and a level is placed by where it stands in its own array, in whatever order the venue writes the
// keys. It reads no number itself: whoever uses a token checks it against the parsed frame.
template<typename Found>
void walk_level_numbers(const std::string_view raw, const std::string_view first_key, const std::string_view second_key,
                        const Found& found) {
    // The nesting of the levels: the root is 1 deep, its "data" array 2, an object of it 3, that object's "bids" or "asks"
    // array 4, a level 5.
    std::size_t         depth = 0;
    bool                in_data = false;
    std::optional<Side> side;
    std::size_t         data_count = 0;
    std::size_t         level_count = 0;
    std::size_t         i = 0;
    const auto skip_space = [&raw, &i] {
        while (i < raw.size() && is_json_space(raw[i])) ++i;
    };
    while (i < raw.size()) {
        const char c = raw[i];
        if (c == '{') {
            if (depth == 2 && in_data) ++data_count;
            if (depth == 4 && side) ++level_count;
            ++depth;
            ++i;
        } else if (c == '[') {
            ++depth;
            ++i;
        } else if (c == '}' || c == ']') {
            if (depth > 0) --depth;
            if (c == ']' && depth == 1) in_data = false;
            if (c == ']' && depth == 3) side.reset();
            ++i;
        } else if (c == '"') {
            std::size_t end = i + 1;
            while (end < raw.size() && raw[end] != '"') end += raw[end] == '\\' ? 2 : 1;
            end = std::min(end, raw.size());
            const std::string_view name = raw.substr(i + 1, end - (i + 1));
            i = std::min(end + 1, raw.size());
            skip_space();
            if (i >= raw.size() || raw[i] != ':') continue;   // a string that is a value
            ++i;
            skip_space();
            if (i >= raw.size()) break;
            if (raw[i] == '[') {
                if (depth == 1 && name == "data") {
                    in_data = true;
                } else if (depth == 3 && in_data && (name == "bids" || name == "asks")) {
                    side        = name == "bids" ? Side::Bids : Side::Asks;
                    level_count = 0;
                }
            } else if (depth == 5 && side && (name == first_key || name == second_key)) {
                const std::size_t begin = i;
                while (i < raw.size() && is_number_char(raw[i])) ++i;
                found(LevelNumber{data_count - 1, *side, level_count - 1, name == second_key,
                                  raw.substr(begin, i - begin)});
            }
        } else {
            ++i;
        }
    }
}

// The character that std::strtod reads as the decimal point: the locale's, '.' in the "C" locale.
char locale_decimal_point() {
    const std::lconv* const locale = std::localeconv();
    return locale != nullptr && locale->decimal_point != nullptr ? *locale->decimal_point : '.';
}

// Whether text is a number that nlohmann's parser reads as value. The parser reads a number with a point or an exponent by
// std::strtod, having written the locale's decimal point (point) for the '.', and this does the same, so the two agree in
// any locale; a number without either it reads as an integer, which converts to the double that std::strtod gives.
bool parses_to(const WireNumber& text, const double value, const char point) {
    std::array<char, WireNumber::kMaxSize + 1> buffer{};
    const std::string_view                     digits = text.text();
    std::ranges::copy(digits, buffer.begin());
    if (point != '.')
        std::ranges::replace(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(digits.size()), '.', point);
    char*        end    = nullptr;
    const double parsed = std::strtod(buffer.data(), &end);
    return !digits.empty() && end == buffer.data() + digits.size() && parsed == value;
}

std::runtime_error frame_text_error(const std::string_view channel, const std::string_view symbol,
                                    const std::string_view key, const std::string_view problem,
                                    const std::string_view token) {
    std::string what = "kraken ";
    what.append(channel).append(" frame");
    if (!symbol.empty()) what.append(" for ").append(symbol);
    what.append(": \"").append(key).append("\" ").append(problem);
    if (!token.empty()) what.append(": ").append(token);
    return std::runtime_error(what);
}

// Writes into each level of data the text of its two numbers, read from raw, the text of the frame that data was parsed
// from. Throws std::runtime_error naming the symbol and the token unless every level ends with both texts and each text
// parses to the double beside it; a number longer than a WireNumber holds throws its std::length_error. So a level's text
// is the venue's, or the frame is refused.
template<typename Data, typename Level>
void read_level_texts(const std::string_view raw, std::vector<Data>& data, const LevelMembers<Level>& members,
                      const std::string_view channel) {
    walk_level_numbers(raw, members.first_key, members.second_key, [&](const LevelNumber& number) {
        const std::string_view key = number.second ? members.second_key : members.first_key;
        if (number.data_index >= data.size())
            throw frame_text_error(channel, "", key, "is in the frame's text for a level the parsed frame has not", number.token);
        Data&               entry  = data[number.data_index];
        std::vector<Level>& levels = number.side == Side::Bids ? entry.bids : entry.asks;
        if (number.level_index >= levels.size())
            throw frame_text_error(channel, entry.symbol, key, "is in the frame's text for a level the parsed frame has not",
                                   number.token);
        levels[number.level_index].*(number.second ? members.second_text : members.first_text) = WireNumber(number.token);
    });
    const char point = locale_decimal_point();
    const auto check = [&](const Data& entry, const Level& level, const std::string_view key, const double Level::* value,
                           const WireNumber Level::* text) {
        if ((level.*text).empty())
            throw frame_text_error(channel, entry.symbol, key, "of a level was not found as a number in the frame's text", "");
        if (!parses_to(level.*text, level.*value, point))
            throw frame_text_error(channel, entry.symbol, key, "in the frame's text is not the number that was parsed",
                                   (level.*text).text());
    };
    for (const Data& entry : data) {
        for (const std::vector<Level>* const levels : {&entry.bids, &entry.asks}) {
            for (const Level& level : *levels) {
                check(entry, level, members.first_key, members.first, members.first_text);
                check(entry, level, members.second_key, members.second, members.second_text);
            }
        }
    }
}

} // namespace

// ── Response base ─────────────────────────────────────────────────────────────

void BaseResponse::parse_base(const json& j, BaseResponse& r) {
    if (j.contains("method"))   r.method   = j["method"].get<std::string>();
    if (j.contains("success"))  r.success  = j["success"].get<bool>();
    if (j.contains("req_id"))   r.req_id   = j["req_id"].get<int64_t>();
    if (j.contains("error"))    r.error    = j["error"].get<std::string>();
    if (j.contains("time_in"))  r.time_in  = j["time_in"].get<std::string>();
    if (j.contains("time_out")) r.time_out = j["time_out"].get<std::string>();
}

// ── Authentication credentials ────────────────────────────────────────────────

json KrakenWsCredentials::to_json() const {
    json j;
    j["token"] = token;
    return j;
}

// ── 1. ADD ORDER ──────────────────────────────────────────────────────────────

json AddOrderRequest::to_json() const {
    json params;
    params["order_type"] = kraken_order_type_to_string(order_type);
    params["side"]       = to_string(side);
    params["order_qty"]  = order_qty;
    params["symbol"]     = symbol;
    params["token"]      = token;

    if (limit_price)      params["limit_price"]      = limit_price->to_json();
    if (limit_price_type) params["limit_price_type"] = to_string(*limit_price_type);
    if (triggers)         params["triggers"]         = triggers->to_json();
    if (conditional)      params["conditional"]      = conditional->to_json();
    if (time_in_force)    params["time_in_force"]    = kraken_tif_to_string(*time_in_force);
    if (margin)           params["margin"]           = *margin;
    if (post_only)        params["post_only"]        = *post_only;
    if (reduce_only)      params["reduce_only"]      = *reduce_only;
    if (effective_time)   params["effective_time"]   = *effective_time;
    if (expire_time)      params["expire_time"]      = *expire_time;
    if (deadline)         params["deadline"]         = *deadline;
    if (cl_ord_id)        params["cl_ord_id"]        = *cl_ord_id;
    if (order_userref)    params["order_userref"]    = *order_userref;
    if (display_qty)      params["display_qty"]      = *display_qty;
    if (fee_preference)   params["fee_preference"]   = to_string(*fee_preference);
    if (stp_type)         params["stp_type"]         = to_string(*stp_type);
    if (cash_order_qty)   params["cash_order_qty"]   = *cash_order_qty;
    if (validate)         params["validate"]         = *validate;
    if (sender_sub_id)    params["sender_sub_id"]    = *sender_sub_id;

    json msg;
    msg["method"] = "add_order";
    msg["params"] = params;
    msg["req_id"] = req_id;
    return msg;
}

AddOrderResponse AddOrderResponse::from_json(const json& j) {
    AddOrderResponse r;
    parse_base(j, r);
    if (j.contains("result") && r.success) {
        const auto& res = j["result"];
        if (res.contains("order_id"))      r.order_id      = res["order_id"].get<std::string>();
        if (res.contains("cl_ord_id"))     r.cl_ord_id     = res["cl_ord_id"].get<std::string>();
        if (res.contains("order_userref")) r.order_userref = res["order_userref"].get<int64_t>();
        if (res.contains("warnings"))      r.warnings      = res["warnings"].get<std::vector<std::string>>();
    }
    return r;
}

// ── 2. AMEND ORDER ───────────────────────────────────────────────────────────

json AmendOrderRequest::to_json() const {
    if (!order_id && !cl_ord_id)
        throw std::invalid_argument("AmendOrderRequest: set order_id or cl_ord_id (the order to amend)");
    json params;
    params["token"] = token;
    if (order_id)           params["order_id"]           = *order_id;
    if (cl_ord_id)          params["cl_ord_id"]          = *cl_ord_id;
    if (order_qty)          params["order_qty"]          = *order_qty;
    if (display_qty)        params["display_qty"]        = *display_qty;
    if (limit_price)        params["limit_price"]        = limit_price->to_json();
    if (limit_price_type)   params["limit_price_type"]   = to_string(*limit_price_type);
    if (trigger_price)      params["trigger_price"]      = trigger_price->to_json();
    if (trigger_price_type) params["trigger_price_type"] = to_string(*trigger_price_type);
    if (post_only)          params["post_only"]          = *post_only;
    if (deadline)           params["deadline"]           = *deadline;
    if (symbol)             params["symbol"]             = *symbol;

    json msg;
    msg["method"] = "amend_order";
    msg["params"] = params;
    msg["req_id"] = req_id;
    return msg;
}

AmendOrderResponse AmendOrderResponse::from_json(const json& j) {
    AmendOrderResponse r;
    parse_base(j, r);
    if (j.contains("result") && r.success) {
        const auto& res = j["result"];
        if (res.contains("amend_id"))  r.amend_id  = res["amend_id"].get<std::string>();
        if (res.contains("order_id"))  r.order_id  = res["order_id"].get<std::string>();
        if (res.contains("cl_ord_id")) r.cl_ord_id = res["cl_ord_id"].get<std::string>();
        if (res.contains("warnings"))  r.warnings  = res["warnings"].get<std::vector<std::string>>();
    }
    return r;
}

// ── 3. CANCEL ORDER ───────────────────────────────────────────────────────────

json CancelOrderRequest::to_json() const {
    const int named = int{order_id.has_value()} + int{cl_ord_id.has_value()} + int{order_userref.has_value()};
    if (named != 1)
        throw std::invalid_argument(
            "CancelOrderRequest: set exactly one of order_id, cl_ord_id and order_userref (the page: they cannot be combined)");
    json params;
    params["token"] = token;
    if (order_id)      params["order_id"]      = json::array({*order_id});
    if (cl_ord_id)     params["cl_ord_id"]     = json::array({*cl_ord_id});
    if (order_userref) params["order_userref"] = json::array({*order_userref});

    json msg;
    msg["method"] = "cancel_order";
    msg["params"] = params;
    msg["req_id"] = req_id;
    return msg;
}

CancelOrderResponse CancelOrderResponse::from_json(const json& j) {
    CancelOrderResponse r;
    parse_base(j, r);
    if (j.contains("result") && r.success) {
        const auto& res = j["result"];
        if (res.contains("order_id"))  r.order_id  = res["order_id"].get<std::string>();
        if (res.contains("cl_ord_id")) r.cl_ord_id = res["cl_ord_id"].get<std::string>();
        if (res.contains("warnings"))  r.warnings  = res["warnings"].get<std::vector<std::string>>();
    }
    return r;
}

// ── 4. CANCEL ALL ─────────────────────────────────────────────────────────────

json CancelAllRequest::to_json() const {
    json msg;
    msg["method"] = "cancel_all";
    msg["params"]["token"] = token;
    msg["req_id"] = req_id;
    return msg;
}

CancelAllResponse CancelAllResponse::from_json(const json& j) {
    CancelAllResponse r;
    parse_base(j, r);
    if (j.contains("result") && r.success) {
        const auto& res = j["result"];
        if (res.contains("count"))    r.count    = res["count"].get<int32_t>();
        if (res.contains("warnings")) r.warnings = res["warnings"].get<std::vector<std::string>>();
    }
    return r;
}

// ── 5. CANCEL ALL ORDERS AFTER (dead man's switch) ───────────────────────────

json CancelAllOrdersAfterRequest::to_json() const {
    json msg;
    msg["method"] = "cancel_all_orders_after";
    msg["params"]["token"]   = token;
    msg["params"]["timeout"] = timeout;
    msg["req_id"] = req_id;
    return msg;
}

CancelAllOrdersAfterResponse CancelAllOrdersAfterResponse::from_json(const json& j) {
    CancelAllOrdersAfterResponse r;
    parse_base(j, r);
    if (j.contains("result") && r.success) {
        const auto& res = j["result"];
        if (res.contains("currentTime")) r.current_time = res["currentTime"].get<std::string>();
        if (res.contains("triggerTime")) r.trigger_time = res["triggerTime"].get<std::string>();
    }
    return r;
}

// ── 6. BATCH ADD ──────────────────────────────────────────────────────────────

json BatchAddRequest::to_json() const {
    json params;
    params["token"]  = token;
    params["symbol"] = symbol;
    if (deadline) params["deadline"] = *deadline;
    if (validate) params["validate"] = *validate;

    json arr = json::array();
    for (const auto& o : orders) arr.push_back(o.to_json());
    params["orders"] = arr;

    json msg;
    msg["method"] = "batch_add";
    msg["params"] = params;
    msg["req_id"] = req_id;
    return msg;
}

BatchAddResponse BatchAddResponse::from_json(const json& j) {
    BatchAddResponse r;
    parse_base(j, r);
    if (j.contains("result") && j["result"].is_array() && r.success) {
        std::vector<BatchAddResult> v;
        v.reserve(j["result"].size());
        for (const auto& item : j["result"]) {
            BatchAddResult br;
            if (item.contains("order_id"))      br.order_id      = item["order_id"].get<std::string>();
            if (item.contains("cl_ord_id"))     br.cl_ord_id     = item["cl_ord_id"].get<std::string>();
            if (item.contains("order_userref")) br.order_userref = item["order_userref"].get<int64_t>();
            if (item.contains("warnings"))      br.warnings      = item["warnings"].get<std::vector<std::string>>();
            v.push_back(std::move(br));
        }
        r.orders = std::move(v);
    }
    return r;
}

// ── 7. BATCH CANCEL ───────────────────────────────────────────────────────────

json BatchCancelRequest::to_json() const {
    json params;
    params["token"]  = token;
    params["orders"] = orders;
    if (cl_ord_ids && !cl_ord_ids->empty()) params["cl_ord_id"] = *cl_ord_ids;

    json msg;
    msg["method"] = "batch_cancel";
    msg["params"] = params;
    msg["req_id"] = req_id;
    return msg;
}

BatchCancelResponse BatchCancelResponse::from_json(const json& j) {
    BatchCancelResponse r;
    parse_base(j, r);
    if (j.contains("result") && r.success) {
        const auto& res = j["result"];
        if (res.contains("count"))    r.count    = res["count"].get<int32_t>();
        if (res.contains("warnings")) r.warnings = res["warnings"].get<std::vector<std::string>>();
    }
    return r;
}

// ── 8. EDIT ORDER ─────────────────────────────────────────────────────────────

json EditOrderRequest::to_json() const {
    json params;
    params["token"]    = token;
    params["order_id"] = order_id;
    params["symbol"]   = symbol;
    if (order_qty)      params["order_qty"]      = *order_qty;
    if (display_qty)    params["display_qty"]    = *display_qty;
    if (limit_price)    params["limit_price"]    = limit_price->to_json();
    if (triggers)       params["triggers"]       = triggers->to_json();
    if (post_only)      params["post_only"]      = *post_only;
    if (reduce_only)    params["reduce_only"]    = *reduce_only;
    if (deadline)       params["deadline"]       = *deadline;
    if (fee_preference) params["fee_preference"] = to_string(*fee_preference);
    if (order_userref)  params["order_userref"]  = *order_userref;
    if (validate)       params["validate"]       = *validate;

    json msg;
    msg["method"] = "edit_order";
    msg["params"] = params;
    msg["req_id"] = req_id;
    return msg;
}

EditOrderResponse EditOrderResponse::from_json(const json& j) {
    EditOrderResponse r;
    parse_base(j, r);
    if (j.contains("result") && r.success) {
        const auto& res = j["result"];
        if (res.contains("order_id"))          r.order_id          = res["order_id"].get<std::string>();
        if (res.contains("original_order_id")) r.original_order_id = res["original_order_id"].get<std::string>();
        if (res.contains("warnings"))          r.warnings          = res["warnings"].get<std::vector<std::string>>();
    }
    return r;
}

// ── 9. SUBSCRIPTIONS ─────────────────────────────────────────────────────────

std::string to_string(SubscribeChannel ch) {
    switch (ch) {
        case SubscribeChannel::Ticker:     return "ticker";
        case SubscribeChannel::Book:       return "book";
        case SubscribeChannel::Level3:     return "level3";
        case SubscribeChannel::OHLC:       return "ohlc";
        case SubscribeChannel::Trade:      return "trade";
        case SubscribeChannel::Instrument: return "instrument";
        case SubscribeChannel::Executions: return "executions";
        case SubscribeChannel::Balances:   return "balances";
    }
    throw std::invalid_argument("Unknown channel");
}

std::string to_string(EventTrigger t) {
    switch (t) {
        case EventTrigger::Trades: return "trades";
        case EventTrigger::Bbo:    return "bbo";
    }
    throw std::invalid_argument("Unknown EventTrigger");
}

std::string to_string(UserScope u) {
    switch (u) {
        case UserScope::All: return "all";
    }
    throw std::invalid_argument("Unknown UserScope");
}

json SubscribeRequest::to_json() const {
    if (channel == SubscribeChannel::Executions && snapshot.has_value())
        throw std::invalid_argument(
            "SubscribeRequest: the executions channel deprecates snapshot; set snap_orders and snap_trades instead");

    json params;
    params["channel"] = to_string(channel);
    if (symbols && !symbols->empty()) params["symbol"] = *symbols;
    if (token)           params["token"]           = *token;
    if (depth)           params["depth"]           = *depth;
    if (interval)        params["interval"]        = *interval;
    if (snapshot.has_value())                 params["snapshot"]                 = *snapshot;
    if (event_trigger)                        params["event_trigger"]            = to_string(*event_trigger);
    if (include_tokenized_assets.has_value()) params["include_tokenized_assets"] = *include_tokenized_assets;
    if (execution_venue) params["execution_venue"] = kraken_ws_execution_venue_to_string(*execution_venue);
    if (snap_orders.has_value())              params["snap_orders"]              = *snap_orders;
    if (snap_trades.has_value())              params["snap_trades"]              = *snap_trades;
    if (order_status.has_value())             params["order_status"]             = *order_status;
    if (ratecounter.has_value())              params["ratecounter"]              = *ratecounter;
    if (rebased.has_value())                  params["rebased"]                  = *rebased;
    if (users)                                params["users"]                    = to_string(*users);

    json msg;
    msg["method"] = "subscribe";
    msg["params"] = params;
    msg["req_id"] = req_id;
    return msg;
}

json UnsubscribeRequest::to_json() const {
    json params;
    params["channel"] = to_string(channel);
    if (symbols && !symbols->empty()) params["symbol"] = *symbols;
    if (token)    params["token"]    = *token;
    if (depth)    params["depth"]    = *depth;
    if (interval) params["interval"] = *interval;
    if (event_trigger)                        params["event_trigger"]            = to_string(*event_trigger);
    if (include_tokenized_assets.has_value()) params["include_tokenized_assets"] = *include_tokenized_assets;
    if (execution_venue) params["execution_venue"] = kraken_ws_execution_venue_to_string(*execution_venue);

    json msg;
    msg["method"] = "unsubscribe";
    msg["params"] = params;
    if (req_id) msg["req_id"] = *req_id;
    return msg;
}

SubscribeResponse SubscribeResponse::from_json(const json& j) {
    SubscribeResponse r;
    parse_base(j, r);
    if (j.contains("result")) {
        const auto& res = j["result"];
        if (res.contains("channel"))       r.channel       = res["channel"].get<std::string>();
        if (res.contains("symbol"))        r.symbol        = res["symbol"].get<std::string>();
        if (res.contains("snapshot"))      r.snapshot      = res["snapshot"].get<bool>();
        if (res.contains("depth"))         r.depth         = res["depth"].get<int32_t>();
        if (res.contains("interval"))      r.interval      = res["interval"].get<int32_t>();
        if (res.contains("event_trigger")) r.event_trigger = res["event_trigger"].get<std::string>();
        if (res.contains("snap_orders"))   r.snap_orders   = res["snap_orders"].get<bool>();
        if (res.contains("snap_trades"))   r.snap_trades   = res["snap_trades"].get<bool>();
        if (res.contains("maxratecount"))  r.maxratecount  = res["maxratecount"].get<int32_t>();
        if (res.contains("warnings"))      r.warnings      = res["warnings"].get<std::vector<std::string>>();
    }
    return r;
}

// ── 10. MARKET DATA - Ticker ──────────────────────────────────────────────────

TickerData TickerData::from_json(const json& j) {
    TickerData t;
    t.symbol     = j.value("symbol", "");
    t.bid        = j.value("bid", 0.0);
    t.bid_qty    = j.value("bid_qty", 0.0);
    t.ask        = j.value("ask", 0.0);
    t.ask_qty    = j.value("ask_qty", 0.0);
    t.last       = j.value("last", 0.0);
    t.volume     = j.value("volume", 0.0);
    t.vwap       = j.value("vwap", 0.0);
    t.low        = j.value("low", 0.0);
    t.high       = j.value("high", 0.0);
    t.change     = j.value("change", 0.0);
    t.change_pct = j.value("change_pct", 0.0);
    t.timestamp  = j.value("timestamp", "");
    return t;
}

TickerMessage TickerMessage::from_json(const json& j) {
    TickerMessage m;
    m.channel = j.value("channel", "");
    m.type    = j.value("type", "");
    if (j.contains("data")) {
        m.data.reserve(j["data"].size());
        for (const auto& item : j["data"])
            m.data.push_back(TickerData::from_json(item));
    }
    return m;
}

// ── 11. MARKET DATA - Book ────────────────────────────────────────────────────

WireNumber::WireNumber(const std::string_view text) {
    if (text.size() > kMaxSize) {
        std::string what = "WireNumber: a number of ";
        what.append(std::to_string(text.size()))
            .append(" characters is longer than the ")
            .append(std::to_string(kMaxSize))
            .append(" a WireNumber holds: ")
            .append(text);
        throw std::length_error(what);
    }
    std::ranges::copy(text, text_.begin());
    size_ = static_cast<std::uint8_t>(text.size());
}

bool WireNumber::empty() const noexcept { return size_ == 0; }

std::string_view WireNumber::text() const noexcept { return {text_.data(), size_}; }

void WireNumber::append_digits(std::string& out) const {
    for_each_checksum_digit(text(), [&out](const char c) { out.push_back(c); });
}

namespace {

// The book and level3 types come in two forms, without and with the texts of their numbers, which hold the same parsed
// members under the same names: each form is read from a parsed frame by the one template.

template<typename Data>
Data parse_book_data(const json& j) {
    using Level = typename decltype(Data::bids)::value_type;
    Data b;
    b.symbol = j.value("symbol", "");
    const auto read_levels = [&j](const std::string_view key, std::vector<Level>& out) {
        const auto it = j.find(key);
        if (it == j.end()) return;
        out.reserve(it->size());
        for (const auto& item : *it) {
            Level level;
            level.price = item.at("price").template get<double>();
            level.qty   = item.at("qty").template get<double>();
            out.push_back(level);
        }
    };
    read_levels("bids", b.bids);
    read_levels("asks", b.asks);
    b.checksum  = get_optional<unsigned int>(j, "checksum");
    b.timestamp = j.value("timestamp", "");
    return b;
}

template<typename Order>
Order parse_level3_order(const json& j) {
    Order o;
    o.event       = get_optional<std::string>(j, "event");
    o.order_id    = j.value("order_id", "");
    o.limit_price = j.value("limit_price", 0.0);
    o.order_qty   = j.value("order_qty", 0.0);
    o.timestamp   = j.value("timestamp", "");
    return o;
}

template<typename Data>
Data parse_level3_data(const json& j) {
    using Order = typename decltype(Data::bids)::value_type;
    Data d;
    d.symbol = j.value("symbol", "");
    const auto read_orders = [&j](const std::string_view key, std::vector<Order>& out) {
        const auto it = j.find(key);
        if (it == j.end()) return;
        out.reserve(it->size());
        for (const auto& item : *it) out.push_back(parse_level3_order<Order>(item));
    };
    read_orders("bids", d.bids);
    read_orders("asks", d.asks);
    d.checksum  = get_optional<unsigned int>(j, "checksum");
    d.timestamp = j.value("timestamp", "");
    return d;
}

// A book or level3 message: its channel, its type, and each object of "data" as parse_data reads it.
template<typename Message, typename ParseData>
Message parse_message(const json& j, const ParseData& parse_data) {
    Message m;
    m.channel = j.value("channel", "");
    m.type    = j.value("type", "");
    if (const auto it = j.find("data"); it != j.end()) {
        m.data.reserve(it->size());
        for (const auto& item : *it) m.data.push_back(parse_data(item));
    }
    return m;
}

} // namespace

BookData BookData::from_json(const json& j) { return parse_book_data<BookData>(j); }

BookMessage BookMessage::from_json(const json& j) { return parse_message<BookMessage>(j, BookData::from_json); }

BookTextMessage BookTextMessage::from_frame(const json& j, const std::string_view raw) {
    BookTextMessage m = parse_message<BookTextMessage>(j, parse_book_data<BookTextData>);
    read_level_texts(raw, m.data,
                     LevelMembers<BookTextEntry>{"price", &BookTextEntry::price, &BookTextEntry::price_text,
                                                 "qty", &BookTextEntry::qty, &BookTextEntry::qty_text},
                     "book");
    return m;
}

std::optional<std::uint32_t> book_checksum(const std::span<const BookTextEntry> asks,
                                           const std::span<const BookTextEntry> bids) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const std::span<const BookTextEntry> side : {asks, bids}) {
        for (const BookTextEntry& level : side.first(std::min(side.size(), kChecksumLevels))) {
            if (level.price_text.empty() || level.qty_text.empty()) return std::nullopt;
            const auto add = [&crc](const char c) { crc = crc32_add(crc, c); };
            for_each_checksum_digit(level.price_text.text(), add);
            for_each_checksum_digit(level.qty_text.text(), add);
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

// ── 12. MARKET DATA - Level3 (individual orders) ─────────────────────────────

Level3Order Level3Order::from_json(const json& j) { return parse_level3_order<Level3Order>(j); }

Level3Data Level3Data::from_json(const json& j) { return parse_level3_data<Level3Data>(j); }

Level3Message Level3Message::from_json(const json& j) { return parse_message<Level3Message>(j, Level3Data::from_json); }

Level3TextMessage Level3TextMessage::from_frame(const json& j, const std::string_view raw) {
    Level3TextMessage m = parse_message<Level3TextMessage>(j, parse_level3_data<Level3TextData>);
    read_level_texts(raw, m.data,
                     LevelMembers<Level3TextOrder>{"limit_price", &Level3TextOrder::limit_price,
                                                   &Level3TextOrder::limit_price_text, "order_qty",
                                                   &Level3TextOrder::order_qty, &Level3TextOrder::order_qty_text},
                     "level3");
    return m;
}

// ── 13. MARKET DATA - Trades ──────────────────────────────────────────────────

TradeData TradeData::from_json(const json& j) {
    TradeData t;
    t.symbol    = j.value("symbol", "");
    t.price     = j.value("price", 0.0);
    t.qty       = j.value("qty", 0.0);
    t.side      = j.value("side", "");
    t.ord_type  = j.value("ord_type", "");
    t.trade_id  = j.value("trade_id", int64_t{0});
    t.timestamp = j.value("timestamp", "");
    return t;
}

TradeMessage TradeMessage::from_json(const json& j) {
    TradeMessage m;
    m.channel = j.value("channel", "");
    m.type    = j.value("type", "");
    if (j.contains("data")) {
        m.data.reserve(j["data"].size());
        for (const auto& item : j["data"])
            m.data.push_back(TradeData::from_json(item));
    }
    return m;
}

// ── 14. MARKET DATA - OHLC ────────────────────────────────────────────────────

OHLCData OHLCData::from_json(const json& j) {
    OHLCData o;
    o.symbol         = j.value("symbol", "");
    o.open           = j.value("open", 0.0);
    o.high           = j.value("high", 0.0);
    o.low            = j.value("low", 0.0);
    o.close          = j.value("close", 0.0);
    o.vwap           = j.value("vwap", 0.0);
    o.volume         = j.value("volume", 0.0);
    o.trades         = j.value("trades", int64_t{0});
    o.interval_begin = j.value("interval_begin", "");
    if (j.contains("interval")) o.interval = j["interval"].get<int32_t>();
    return o;
}

OHLCMessage OHLCMessage::from_json(const json& j) {
    OHLCMessage m;
    m.channel = j.value("channel", "");
    m.type    = j.value("type", "");
    if (j.contains("data")) {
        m.data.reserve(j["data"].size());
        for (const auto& item : j["data"])
            m.data.push_back(OHLCData::from_json(item));
    }
    return m;
}

// ── 15. MARKET DATA - Instrument ─────────────────────────────────────────────

AssetInfo AssetInfo::from_json(const json& j) {
    AssetInfo a;
    a.id     = j.value("id", "");
    a.status = j.value("status", "");
    if (j.contains("precision"))         a.precision         = j["precision"].get<int32_t>();
    if (j.contains("precision_display")) a.precision_display = j["precision_display"].get<int32_t>();
    if (j.contains("borrowable"))        a.borrowable        = j["borrowable"].get<bool>();
    if (j.contains("collateral_value"))  a.collateral_value  = j["collateral_value"].get<double>();
    if (j.contains("margin_rate"))       a.margin_rate       = j["margin_rate"].get<double>();
    a.multiplier = get_optional<double>(j, "multiplier");
    a.class_     = get_optional<std::string>(j, "class");
    return a;
}

InstrumentInfo InstrumentInfo::from_json(const json& j) {
    InstrumentInfo i;
    i.symbol          = j.value("symbol", "");
    i.base            = j.value("base", "");
    i.quote           = j.value("quote", "");
    i.status          = j.value("status", "");
    i.qty_increment   = j.value("qty_increment", 0.0);
    i.qty_min         = j.value("qty_min", 0.0);
    i.price_increment = j.value("price_increment", 0.0);
    i.cost_min        = j.value("cost_min", 0.0);
    i.margin_initial  = get_optional<double>(j, "margin_initial");
    if (j.contains("position_limit_long"))  i.position_limit_long  = j["position_limit_long"].get<int32_t>();
    if (j.contains("position_limit_short")) i.position_limit_short = j["position_limit_short"].get<int32_t>();
    if (j.contains("has_index"))            i.has_index            = j["has_index"].get<bool>();
    if (j.contains("cost_precision"))       i.cost_precision       = j["cost_precision"].get<int32_t>();
    if (j.contains("qty_precision"))        i.qty_precision        = j["qty_precision"].get<int32_t>();
    i.marginable                 = get_optional<bool>(j, "marginable");
    i.price_precision            = get_optional<int32_t>(j, "price_precision");
    i.ws_display_price_precision = get_optional<int32_t>(j, "ws_display_price_precision");
    return i;
}

InstrumentMessage InstrumentMessage::from_json(const json& j) {
    InstrumentMessage m;
    m.channel = j.value("channel", "");
    m.type    = j.value("type", "");
    if (j.contains("data") && j["data"].is_object()) {
        const auto& d = j["data"];
        if (d.contains("assets") && d["assets"].is_array()) {
            m.assets.reserve(d["assets"].size());
            for (const auto& item : d["assets"])
                m.assets.push_back(AssetInfo::from_json(item));
        }
        if (d.contains("pairs") && d["pairs"].is_array()) {
            m.pairs.reserve(d["pairs"].size());
            for (const auto& item : d["pairs"])
                m.pairs.push_back(InstrumentInfo::from_json(item));
        }
    }
    return m;
}

// ── 16. USER DATA - Executions ────────────────────────────────────────────────

ExecutionData ExecutionData::from_json(const json& j) {
    ExecutionData e;
    e.exec_id      = j.value("exec_id", "");
    e.exec_type    = j.value("exec_type", "");
    e.order_id     = j.value("order_id", "");
    e.symbol       = j.value("symbol", "");
    e.side         = j.value("side", "");
    e.order_type   = j.value("order_type", "");
    e.order_qty    = j.value("order_qty", 0.0);
    e.cum_qty      = j.value("cum_qty", 0.0);
    e.last_qty     = j.value("last_qty", 0.0);
    e.last_price   = j.value("last_price", 0.0);
    e.avg_price    = j.value("avg_price", 0.0);
    e.cost         = j.value("cost", 0.0);
    e.order_status = j.value("order_status", "");
    e.timestamp    = j.value("timestamp", "");
    if (j.contains("cl_ord_id"))     e.cl_ord_id     = j["cl_ord_id"].get<std::string>();
    if (j.contains("order_userref")) e.order_userref = j["order_userref"].get<int64_t>();
    // `fees` is a list of {asset, qty}; `fee` is its sum and `fee_currency` the asset of its first element.
    if (j.contains("fees") && j["fees"].is_array()) {
        std::vector<ExecutionFee> fees;
        fees.reserve(j["fees"].size());
        double total = 0.0;
        for (const auto& f : j["fees"]) {
            fees.push_back({.asset = f.value("asset", ""), .qty = f.value("qty", 0.0)});
            total += fees.back().qty;
        }
        if (!fees.empty()) {
            e.fee          = total;
            e.fee_currency = fees.front().asset;
        }
        e.fees = std::move(fees);
    }
    if (j.contains("liquidity_ind")) e.liquidity_ind = j["liquidity_ind"].get<std::string>();
    if (j.contains("fee_ccy_pref"))  e.fee_ccy_pref  = j["fee_ccy_pref"].get<std::string>();
    if (j.contains("limit_price"))   e.limit_price   = j["limit_price"].get<double>();
    if (j.contains("time_in_force")) e.time_in_force = j["time_in_force"].get<std::string>();
    if (j.contains("post_only"))     e.post_only     = j["post_only"].get<bool>();
    if (j.contains("margin"))        e.margin        = j["margin"].get<bool>();
    if (j.contains("reason"))        e.reason        = j["reason"].get<std::string>();
    e.amended            = get_optional<bool>(j, "amended");
    e.cash_order_qty     = get_optional<double>(j, "cash_order_qty");
    if (j.contains("contingent")) {
        const auto& c = j["contingent"];
        e.contingent = ExecutionContingent{
            .order_type         = get_optional<std::string>(c, "order_type"),
            .trigger_price      = get_optional<double>(c, "trigger_price"),
            .trigger_price_type = get_optional<std::string>(c, "trigger_price_type"),
            .limit_price        = get_optional<double>(c, "limit_price"),
            .limit_price_type   = get_optional<std::string>(c, "limit_price_type"),
        };
    }
    e.cum_cost           = get_optional<double>(j, "cum_cost");
    e.display_qty        = get_optional<double>(j, "display_qty");
    e.display_qty_remain = get_optional<double>(j, "display_qty_remain");
    e.effective_time     = get_optional<std::string>(j, "effective_time");
    e.expire_time        = get_optional<std::string>(j, "expire_time");
    e.ext_ord_id         = get_optional<std::string>(j, "ext_ord_id");
    e.ext_exec_id        = get_optional<std::string>(j, "ext_exec_id");
    e.fee_usd_equiv      = get_optional<double>(j, "fee_usd_equiv");
    e.liquidated         = get_optional<bool>(j, "liquidated");
    e.margin_borrow      = get_optional<bool>(j, "margin_borrow");
    e.no_mpp             = get_optional<bool>(j, "no_mpp");
    e.ord_ref_id         = get_optional<std::string>(j, "ord_ref_id");
    e.position_status    = get_optional<std::string>(j, "position_status");
    e.ratecount          = get_optional<int32_t>(j, "ratecount");
    e.reduce_only        = get_optional<bool>(j, "reduce_only");
    e.sender_sub_id      = get_optional<std::string>(j, "sender_sub_id");
    e.trade_id           = get_optional<int64_t>(j, "trade_id");
    if (j.contains("triggers")) {
        const auto& tr = j["triggers"];
        e.triggers = ExecutionTriggers{
            .reference    = get_optional<std::string>(tr, "reference"),
            .price        = get_optional<double>(tr, "price"),
            .price_type   = get_optional<std::string>(tr, "price_type"),
            .actual_price = get_optional<double>(tr, "actual_price"),
            .peak_price   = get_optional<double>(tr, "peak_price"),
            .last_price   = get_optional<double>(tr, "last_price"),
            .status       = get_optional<std::string>(tr, "status"),
            .timestamp    = get_optional<std::string>(tr, "timestamp"),
        };
    }
    e.user               = get_optional<std::string>(j, "user");
    return e;
}

ExecutionsMessage ExecutionsMessage::from_json(const json& j) {
    ExecutionsMessage m;
    m.channel = j.value("channel", "");
    m.type    = j.value("type", "");
    if (j.contains("data")) {
        m.data.reserve(j["data"].size());
        for (const auto& item : j["data"])
            m.data.push_back(ExecutionData::from_json(item));
    }
    m.sequence = get_optional<int64_t>(j, "sequence");
    return m;
}

// ── 17. USER DATA - Balances ──────────────────────────────────────────────────

BalanceData BalanceData::from_json(const json& j) {
    BalanceData b;
    b.asset       = j.value("asset", "");
    b.balance     = j.value("balance", 0.0);
    b.asset_class = get_optional<std::string>(j, "asset_class");
    if (j.contains("wallets")) {
        std::vector<BalanceWallet> wallets;
        wallets.reserve(j["wallets"].size());
        for (const auto& w : j["wallets"])
            wallets.push_back({.type = w.value("type", ""), .id = w.value("id", ""), .balance = w.value("balance", 0.0)});
        b.wallets = std::move(wallets);
    }
    b.amount      = get_optional<double>(j, "amount");
    b.fee         = get_optional<double>(j, "fee");
    b.ledger_id   = get_optional<std::string>(j, "ledger_id");
    b.ref_id      = get_optional<std::string>(j, "ref_id");
    b.timestamp   = get_optional<std::string>(j, "timestamp");
    b.type        = get_optional<std::string>(j, "type");
    b.subtype     = get_optional<std::string>(j, "subtype");
    b.category    = get_optional<std::string>(j, "category");
    b.wallet_type = get_optional<std::string>(j, "wallet_type");
    b.wallet_id   = get_optional<std::string>(j, "wallet_id");
    b.user        = get_optional<std::string>(j, "user");
    return b;
}

BalancesMessage BalancesMessage::from_json(const json& j) {
    BalancesMessage m;
    m.channel = j.value("channel", "");
    m.type    = j.value("type", "");
    if (j.contains("data")) {
        m.data.reserve(j["data"].size());
        for (const auto& item : j["data"])
            m.data.push_back(BalanceData::from_json(item));
    }
    m.sequence = get_optional<int64_t>(j, "sequence");
    return m;
}

// ── 18. ADMIN - Status / Heartbeat / Ping ────────────────────────────────────

StatusMessage StatusMessage::from_json(const json& j) {
    StatusMessage s;
    s.channel = j.value("channel", "");
    s.type    = j.value("type", "");
    if (j.contains("data") && !j["data"].empty()) {
        const auto& d = j["data"][0];
        s.system        = d.value("system", "");
        s.version       = d.value("version", "");
        s.api_version   = get_optional<std::string>(d, "api_version");
        s.connection_id = get_optional<std::uint64_t>(d, "connection_id");
        if (d.contains("upcoming_maintenance")) {
            s.upcoming_maintenance.reserve(d["upcoming_maintenance"].size());
            for (const auto& w : d["upcoming_maintenance"])
                s.upcoming_maintenance.push_back(MaintenanceWindow::from_json(w));
        }
        if (d.contains("emergency")) {
            s.emergency.reserve(d["emergency"].size());
            for (const auto& i : d["emergency"])
                s.emergency.push_back(Incident::from_json(i));
        }
    }
    return s;
}

json PingRequest::to_json() const {
    json msg;
    msg["method"] = "ping";
    msg["req_id"] = req_id;
    return msg;
}

PongMessage PongMessage::from_json(const json& j) {
    PongMessage p;
    p.method = j.value("method", "pong");
    if (j.contains("req_id")) p.req_id = j["req_id"].get<int64_t>();
    return p;
}

// ── Message Dispatcher ────────────────────────────────────────────────────────

MessageKind identify_message(const json& j) {
    if (j.contains("method")) {
        const auto m = j["method"].get<std::string>();
        if (m == "add_order")    return MessageKind::AddOrderResponse;
        if (m == "amend_order")  return MessageKind::AmendOrderResponse;
        if (m == "cancel_order") return MessageKind::CancelOrderResponse;
        if (m == "cancel_all")   return MessageKind::CancelAllResponse;
        if (m == "cancel_all_orders_after") return MessageKind::CancelAllOrdersAfterResponse;
        if (m == "batch_add")    return MessageKind::BatchAddResponse;
        if (m == "batch_cancel") return MessageKind::BatchCancelResponse;
        if (m == "edit_order")   return MessageKind::EditOrderResponse;
        if (m == "subscribe")    return MessageKind::SubscribeResponse;
        if (m == "unsubscribe")  return MessageKind::UnsubscribeResponse;
        if (m == "pong")         return MessageKind::Pong;
    }
    if (j.contains("channel")) {
        const auto ch = j["channel"].get<std::string>();
        if (ch == "ticker")      return MessageKind::Ticker;
        if (ch == "book")        return MessageKind::Book;
        if (ch == "level3")      return MessageKind::Level3;
        if (ch == "ohlc")        return MessageKind::OHLC;
        if (ch == "trade")       return MessageKind::Trade;
        if (ch == "instrument")  return MessageKind::Instrument;
        if (ch == "executions")  return MessageKind::Executions;
        if (ch == "balances")    return MessageKind::Balances;
        if (ch == "status")      return MessageKind::Status;
        if (ch == "heartbeat")   return MessageKind::Heartbeat;
    }
    return MessageKind::Unknown;
}

// ── Kraken frame descriptor ───────────────────────────────────────────────────

exchange::ws::FrameDescriptor kraken_frame_descriptor(const json& j) {
    exchange::ws::FrameDescriptor desc;

    if (j.contains("req_id") && j["req_id"].is_number_integer()) {
        desc.kind           = exchange::ws::FrameKind::MethodResponse;
        desc.correlation_id = std::to_string(j["req_id"].get<int64_t>());
        return desc;
    }

    if (j.contains("channel") && j["channel"].is_string()) {
        desc.kind      = exchange::ws::FrameKind::PushMessage;
        desc.route_key = j["channel"].get<std::string>();
        return desc;
    }

    return desc;  // kind == Unknown
}

} // namespace exchange::kraken::ws
