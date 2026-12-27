// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/revolutx/types.hpp
// Revolut X enums, their wire-string converters and the REST response parser.
// Non-template bodies are in src/revolutx/types.cpp, the parser's in types.inl.
//
// Namespace: exchange::revolutx
//
// Enums. Side and TimeInForce are the canonical ones (exchange/common/types.hpp),
// re-exported here with revolutx_* converters: the venue writes them in lower
// case ("buy", "gtc"). The canonical OrderType has no conditional, tpsl or twap,
// and the canonical OrderStatus has no rejected or replaced, so the adapter has
// its own RevolutXOrderType and RevolutXOrderStatus, and two enums the canonical
// set has no counterpart of: RevolutXExecutionInstruction and
// RevolutXTriggerDirection.
//
// Every from_string throws std::invalid_argument, naming the string, for one the
// venue's reference does not list: a value is never guessed. So a status or a
// type the venue adds later fails the parse of the response that carries it.
//
// The REST envelope. The venue has no one envelope:
//   - a success is a 2xx whose body is {"data": ..., "metadata": ...}, a bare
//     array (/balances) or a bare map (/configuration/currencies, /pairs); a
//     cancel answers 204 with no body at all;
//   - an error is a non-2xx with {"error_id": uuid, "message": text,
//     "timestamp": ms}.
// parse_revolutx_response maps both onto exchange::rest::RestResponse<T>.

#include "exchange/common/rest.hpp"
#include "exchange/common/types.hpp"

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace exchange::revolutx {

using json = nlohmann::json;

using exchange::Side;
using exchange::TimeInForce;

// ── Side: "buy" / "sell" ─────────────────────────────────────────────────────

std::string_view revolutx_side_to_string(Side v);
Side             revolutx_side_from_string(std::string_view s);

// ── TimeInForce: "gtc" / "ioc" / "fok" ───────────────────────────────────────
//
// A response field only: an order request cannot set it (a limit order is gtc, a
// market order ioc). to_string throws std::invalid_argument for the canonical
// GTD, which the venue does not have.

std::string_view revolutx_tif_to_string(TimeInForce v);
TimeInForce      revolutx_tif_from_string(std::string_view s);

// ── Order type: "market" / "limit" / "conditional" / "tpsl" / "twap" ─────────

enum class RevolutXOrderType : std::uint8_t { Market, Limit, Conditional, Tpsl, Twap };

std::string_view  revolutx_order_type_to_string(RevolutXOrderType v);
RevolutXOrderType revolutx_order_type_from_string(std::string_view s);

// ── Order status ─────────────────────────────────────────────────────────────
//
// "pending_new" / "new" / "partially_filled" / "filled" / "cancelled" /
// "rejected" / "replaced".

enum class RevolutXOrderStatus : std::uint8_t {
    PendingNew,
    New,
    PartiallyFilled,
    Filled,
    Cancelled,
    Rejected,
    Replaced
};

std::string_view    revolutx_order_status_to_string(RevolutXOrderStatus v);
RevolutXOrderStatus revolutx_order_status_from_string(std::string_view s);

// ── Execution instruction: "allow_taker" / "post_only" ───────────────────────

enum class RevolutXExecutionInstruction : std::uint8_t { AllowTaker, PostOnly };

std::string_view             revolutx_execution_instruction_to_string(RevolutXExecutionInstruction v);
RevolutXExecutionInstruction revolutx_execution_instruction_from_string(std::string_view s);

// ── Trigger direction: "ge" (at or above) / "le" (at or below) ───────────────

enum class RevolutXTriggerDirection : std::uint8_t { Ge, Le };

std::string_view         revolutx_trigger_direction_to_string(RevolutXTriggerDirection v);
RevolutXTriggerDirection revolutx_trigger_direction_from_string(std::string_view s);

// ── REST response parser ─────────────────────────────────────────────────────
//
// `body` is the response's text as the transport read it.
//
//   2xx, a body      ok, result = T::from_json(the whole parsed body): each T
//                    reads its own shape ("data", a bare array, a bare map).
//   2xx, no body     ok, result = T{} (the 204 of a cancel).
//   anything else    not ok. For the venue's error object, errors is
//                    {message, "HTTP <status>", "error_id <uuid>"}, so that
//                    first_error() is the venue's message. For any other body
//                    (a proxy's HTML page, nothing at all) errors is
//                    {"HTTP <status>: <the body's text>"}: it is not parsed as
//                    a result.
//
// Throws what json::parse and T::from_json throw for a 2xx body that is not the
// JSON T expects; RevolutXRestClient turns that into a response that is not ok.

// It sets http_status and leaves retry_after empty: it is not given the headers.
template<typename T>
exchange::rest::RestResponse<T> parse_revolutx_response(int http_status, std::string_view body);

// The venue's Retry-After, which is a number of milliseconds (it comes with a 429). Empty when the response has no such
// header, or one that is not a number.
std::optional<std::chrono::milliseconds> revolutx_retry_after(const exchange::rest::HttpResponse& response);

// The whole of one HTTP response as a RestResponse<T>, which is what RevolutXRestClient answers with: the response above
// for the status and the body, with retry_after from the headers. It does not throw for a body that cannot be parsed:
// that is a response that is not ok, whose one error is "request failed: " and what the parse threw, with http_status
// and retry_after still set.
template<typename T>
exchange::rest::RestResponse<T> parse_revolutx_response(const exchange::rest::HttpResponse& response);

namespace detail {

// The errors of a response that is not a 2xx, as described above.
std::vector<std::string> revolutx_error_texts(int http_status, std::string_view body);

} // namespace detail

} // namespace exchange::revolutx

#include "exchange/revolutx/types.inl"
