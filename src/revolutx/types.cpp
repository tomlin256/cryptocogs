// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/revolutx/types.hpp"

#include <chrono>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace exchange::revolutx {

namespace {

// "Unknown Revolut X <what>: <s>".
[[noreturn]] void throw_unknown(const std::string_view what, const std::string_view s) {
    std::string msg = "Unknown Revolut X ";
    msg.append(what).append(": ").append(s);
    throw std::invalid_argument(msg);
}

} // namespace

// ── Side ─────────────────────────────────────────────────────────────────────

std::string_view revolutx_side_to_string(const Side v) {
    switch (v) {
        case Side::Buy:  return "buy";
        case Side::Sell: return "sell";
    }
    throw std::invalid_argument("Side has a value with no Revolut X name");
}

Side revolutx_side_from_string(const std::string_view s) {
    if (s == "buy")  return Side::Buy;
    if (s == "sell") return Side::Sell;
    throw_unknown("side", s);
}

// ── TimeInForce ──────────────────────────────────────────────────────────────

std::string_view revolutx_tif_to_string(const TimeInForce v) {
    switch (v) {
        case TimeInForce::GTC: return "gtc";
        case TimeInForce::IOC: return "ioc";
        case TimeInForce::FOK: return "fok";
        case TimeInForce::GTD: throw std::invalid_argument("TimeInForce not supported by Revolut X: GTD");
    }
    throw std::invalid_argument("TimeInForce has a value with no Revolut X name");
}

TimeInForce revolutx_tif_from_string(const std::string_view s) {
    if (s == "gtc") return TimeInForce::GTC;
    if (s == "ioc") return TimeInForce::IOC;
    if (s == "fok") return TimeInForce::FOK;
    throw_unknown("time in force", s);
}

// ── Order type ───────────────────────────────────────────────────────────────

std::string_view revolutx_order_type_to_string(const RevolutXOrderType v) {
    switch (v) {
        case RevolutXOrderType::Market:      return "market";
        case RevolutXOrderType::Limit:       return "limit";
        case RevolutXOrderType::Conditional: return "conditional";
        case RevolutXOrderType::Tpsl:        return "tpsl";
        case RevolutXOrderType::Twap:        return "twap";
    }
    throw std::invalid_argument("RevolutXOrderType has a value with no name");
}

RevolutXOrderType revolutx_order_type_from_string(const std::string_view s) {
    if (s == "market")      return RevolutXOrderType::Market;
    if (s == "limit")       return RevolutXOrderType::Limit;
    if (s == "conditional") return RevolutXOrderType::Conditional;
    if (s == "tpsl")        return RevolutXOrderType::Tpsl;
    if (s == "twap")        return RevolutXOrderType::Twap;
    throw_unknown("order type", s);
}

// ── Order status ─────────────────────────────────────────────────────────────

std::string_view revolutx_order_status_to_string(const RevolutXOrderStatus v) {
    switch (v) {
        case RevolutXOrderStatus::PendingNew:      return "pending_new";
        case RevolutXOrderStatus::New:             return "new";
        case RevolutXOrderStatus::PartiallyFilled: return "partially_filled";
        case RevolutXOrderStatus::Filled:          return "filled";
        case RevolutXOrderStatus::Cancelled:       return "cancelled";
        case RevolutXOrderStatus::Rejected:        return "rejected";
        case RevolutXOrderStatus::Replaced:        return "replaced";
    }
    throw std::invalid_argument("RevolutXOrderStatus has a value with no name");
}

RevolutXOrderStatus revolutx_order_status_from_string(const std::string_view s) {
    if (s == "pending_new")      return RevolutXOrderStatus::PendingNew;
    if (s == "new")              return RevolutXOrderStatus::New;
    if (s == "partially_filled") return RevolutXOrderStatus::PartiallyFilled;
    if (s == "filled")           return RevolutXOrderStatus::Filled;
    if (s == "cancelled")        return RevolutXOrderStatus::Cancelled;
    if (s == "rejected")         return RevolutXOrderStatus::Rejected;
    if (s == "replaced")         return RevolutXOrderStatus::Replaced;
    throw_unknown("order status", s);
}

// ── Execution instruction ────────────────────────────────────────────────────

std::string_view revolutx_execution_instruction_to_string(const RevolutXExecutionInstruction v) {
    switch (v) {
        case RevolutXExecutionInstruction::AllowTaker: return "allow_taker";
        case RevolutXExecutionInstruction::PostOnly:   return "post_only";
    }
    throw std::invalid_argument("RevolutXExecutionInstruction has a value with no name");
}

RevolutXExecutionInstruction revolutx_execution_instruction_from_string(const std::string_view s) {
    if (s == "allow_taker") return RevolutXExecutionInstruction::AllowTaker;
    if (s == "post_only")   return RevolutXExecutionInstruction::PostOnly;
    throw_unknown("execution instruction", s);
}

// ── Trigger direction ────────────────────────────────────────────────────────

std::string_view revolutx_trigger_direction_to_string(const RevolutXTriggerDirection v) {
    switch (v) {
        case RevolutXTriggerDirection::Ge: return "ge";
        case RevolutXTriggerDirection::Le: return "le";
    }
    throw std::invalid_argument("RevolutXTriggerDirection has a value with no name");
}

RevolutXTriggerDirection revolutx_trigger_direction_from_string(const std::string_view s) {
    if (s == "ge") return RevolutXTriggerDirection::Ge;
    if (s == "le") return RevolutXTriggerDirection::Le;
    throw_unknown("trigger direction", s);
}

// ── REST errors ──────────────────────────────────────────────────────────────

std::optional<std::chrono::milliseconds> revolutx_retry_after(const exchange::rest::HttpResponse& response) {
    return exchange::rest::retry_after(response, std::chrono::milliseconds{1});
}

namespace detail {

std::vector<std::string> revolutx_error_texts(const int http_status, const std::string_view body) {
    const std::string status = "HTTP " + std::to_string(http_status);

    // allow_exceptions = false: a body that is not JSON parses to a discarded value.
    const json j = json::parse(body, nullptr, false);
    if (j.is_object() && j.contains("message") && j.at("message").is_string()) {
        std::vector<std::string> out{j.at("message").get<std::string>(), status};
        if (j.contains("error_id") && j.at("error_id").is_string())
            out.push_back("error_id " + j.at("error_id").get<std::string>());
        return out;
    }

    std::string text = status;
    if (!body.empty()) text.append(": ").append(body);
    return {std::move(text)};
}

} // namespace detail

} // namespace exchange::revolutx
