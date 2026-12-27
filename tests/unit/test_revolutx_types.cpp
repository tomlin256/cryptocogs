// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================
//
// Verifies exchange/revolutx/types.hpp: every enumerator to its wire string and
// back, the refusal of a string the venue's reference does not list, the
// underlying type of each enum, and parse_revolutx_response on each body shape
// the venue answers with (data, a bare array, a bare map, no body, the error
// object, and a body that is not the error object).

#include "exchange/revolutx/types.hpp"

#include "assert_has_value.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

using namespace exchange::revolutx;

static_assert(std::is_same_v<std::underlying_type_t<RevolutXOrderType>, std::uint8_t>);
static_assert(std::is_same_v<std::underlying_type_t<RevolutXOrderStatus>, std::uint8_t>);
static_assert(std::is_same_v<std::underlying_type_t<RevolutXExecutionInstruction>, std::uint8_t>);
static_assert(std::is_same_v<std::underlying_type_t<RevolutXTriggerDirection>, std::uint8_t>);

namespace {

// What a callable throws as std::invalid_argument, as text; "" when it throws nothing.
template<typename F>
std::string invalid_argument_text(F&& f) {
    try {
        std::forward<F>(f)();
    } catch (const std::invalid_argument& e) {
        return e.what();
    }
    return "";
}

// Three result types, one for each shape of a success body.
struct DataResult {
    std::string id;
    static DataResult from_json(const json& j) { return {j.at("data").at("id").get<std::string>()}; }
};
struct ArrayResult {
    std::vector<std::string> currencies;
    static ArrayResult from_json(const json& j) {
        ArrayResult r;
        for (const auto& e : j) r.currencies.push_back(e.at("currency").get<std::string>());
        return r;
    }
};
struct MapResult {
    std::vector<std::string> keys;
    static MapResult from_json(const json& j) {
        MapResult r;
        for (const auto& [key, value] : j.items()) r.keys.push_back(key);
        return r;
    }
};
// A result with no fields, as a cancel's: from_json would throw on any body, so a 204 must not reach it.
struct EmptyResult {
    static EmptyResult from_json(const json& j) {
        std::ignore = j.at("never").get<int>();
        return {};
    }
};

constexpr std::string_view ERROR_BODY =
    R"({"error_id":"7d85b5e7-d0f0-4696-b7b5-a300d0d03a5e","message":"No such pair: BTC-BTC","timestamp":3318215482991})";

} // namespace

// ── Side ─────────────────────────────────────────────────────────────────────

TEST(RevolutXSide, RoundTrip) {
    EXPECT_EQ(revolutx_side_to_string(Side::Buy), "buy");
    EXPECT_EQ(revolutx_side_to_string(Side::Sell), "sell");
    EXPECT_EQ(revolutx_side_from_string("buy"), Side::Buy);
    EXPECT_EQ(revolutx_side_from_string("sell"), Side::Sell);
}

TEST(RevolutXSide, AnUnknownStringThrowsAndIsNamed) {
    // "BUYI" is the side of an order-book level, which is its own field and not a Side.
    EXPECT_EQ(invalid_argument_text([] { revolutx_side_from_string("BUYI"); }), "Unknown Revolut X side: BUYI");
    EXPECT_EQ(invalid_argument_text([] { revolutx_side_from_string(""); }), "Unknown Revolut X side: ");
}

// ── TimeInForce ──────────────────────────────────────────────────────────────

TEST(RevolutXTimeInForce, RoundTrip) {
    EXPECT_EQ(revolutx_tif_to_string(TimeInForce::GTC), "gtc");
    EXPECT_EQ(revolutx_tif_to_string(TimeInForce::IOC), "ioc");
    EXPECT_EQ(revolutx_tif_to_string(TimeInForce::FOK), "fok");
    EXPECT_EQ(revolutx_tif_from_string("gtc"), TimeInForce::GTC);
    EXPECT_EQ(revolutx_tif_from_string("ioc"), TimeInForce::IOC);
    EXPECT_EQ(revolutx_tif_from_string("fok"), TimeInForce::FOK);
}

TEST(RevolutXTimeInForce, GtdHasNoWireString) {
    EXPECT_EQ(invalid_argument_text([] { revolutx_tif_to_string(TimeInForce::GTD); }),
              "TimeInForce not supported by Revolut X: GTD");
}

TEST(RevolutXTimeInForce, AnUnknownStringThrowsAndIsNamed) {
    EXPECT_EQ(invalid_argument_text([] { revolutx_tif_from_string("GTC"); }), "Unknown Revolut X time in force: GTC");
}

// ── Order type ───────────────────────────────────────────────────────────────

TEST(RevolutXOrderTypeTest, RoundTrip) {
    const std::vector<std::pair<RevolutXOrderType, std::string_view>> all{
        {RevolutXOrderType::Market, "market"},           {RevolutXOrderType::Limit, "limit"},
        {RevolutXOrderType::Conditional, "conditional"}, {RevolutXOrderType::Tpsl, "tpsl"},
        {RevolutXOrderType::Twap, "twap"}};
    for (const auto& [value, wire] : all) {
        EXPECT_EQ(revolutx_order_type_to_string(value), wire);
        EXPECT_EQ(revolutx_order_type_from_string(wire), value);
    }
}

TEST(RevolutXOrderTypeTest, AnUnknownStringThrowsAndIsNamed) {
    EXPECT_EQ(invalid_argument_text([] { revolutx_order_type_from_string("stop"); }), "Unknown Revolut X order type: stop");
}

// ── Order status ─────────────────────────────────────────────────────────────

TEST(RevolutXOrderStatusTest, RoundTrip) {
    const std::vector<std::pair<RevolutXOrderStatus, std::string_view>> all{
        {RevolutXOrderStatus::PendingNew, "pending_new"},
        {RevolutXOrderStatus::New, "new"},
        {RevolutXOrderStatus::PartiallyFilled, "partially_filled"},
        {RevolutXOrderStatus::Filled, "filled"},
        {RevolutXOrderStatus::Cancelled, "cancelled"},
        {RevolutXOrderStatus::Rejected, "rejected"},
        {RevolutXOrderStatus::Replaced, "replaced"}};
    for (const auto& [value, wire] : all) {
        EXPECT_EQ(revolutx_order_status_to_string(value), wire);
        EXPECT_EQ(revolutx_order_status_from_string(wire), value);
    }
}

TEST(RevolutXOrderStatusTest, AnUnknownStringThrowsAndIsNamed) {
    // The American spelling is not the venue's.
    EXPECT_EQ(invalid_argument_text([] { revolutx_order_status_from_string("canceled"); }),
              "Unknown Revolut X order status: canceled");
}

// ── Execution instruction ────────────────────────────────────────────────────

TEST(RevolutXExecutionInstructionTest, RoundTrip) {
    EXPECT_EQ(revolutx_execution_instruction_to_string(RevolutXExecutionInstruction::AllowTaker), "allow_taker");
    EXPECT_EQ(revolutx_execution_instruction_to_string(RevolutXExecutionInstruction::PostOnly), "post_only");
    EXPECT_EQ(revolutx_execution_instruction_from_string("allow_taker"), RevolutXExecutionInstruction::AllowTaker);
    EXPECT_EQ(revolutx_execution_instruction_from_string("post_only"), RevolutXExecutionInstruction::PostOnly);
}

TEST(RevolutXExecutionInstructionTest, AnUnknownStringThrowsAndIsNamed) {
    EXPECT_EQ(invalid_argument_text([] { revolutx_execution_instruction_from_string("reduce_only"); }),
              "Unknown Revolut X execution instruction: reduce_only");
}

// ── Trigger direction ────────────────────────────────────────────────────────

TEST(RevolutXTriggerDirectionTest, RoundTrip) {
    EXPECT_EQ(revolutx_trigger_direction_to_string(RevolutXTriggerDirection::Ge), "ge");
    EXPECT_EQ(revolutx_trigger_direction_to_string(RevolutXTriggerDirection::Le), "le");
    EXPECT_EQ(revolutx_trigger_direction_from_string("ge"), RevolutXTriggerDirection::Ge);
    EXPECT_EQ(revolutx_trigger_direction_from_string("le"), RevolutXTriggerDirection::Le);
}

TEST(RevolutXTriggerDirectionTest, AnUnknownStringThrowsAndIsNamed) {
    EXPECT_EQ(invalid_argument_text([] { revolutx_trigger_direction_from_string("gt"); }),
              "Unknown Revolut X trigger direction: gt");
}

// ── parse_revolutx_response: successes ───────────────────────────────────────

TEST(ParseRevolutXResponse, ADataBody) {
    const auto resp = parse_revolutx_response<DataResult>(200, R"({"data":{"id":"abc"},"metadata":{"timestamp":1}})");
    EXPECT_TRUE(resp.ok);
    EXPECT_TRUE(resp.errors.empty());
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->id, "abc");
}

TEST(ParseRevolutXResponse, ABareArray) {
    const auto resp = parse_revolutx_response<ArrayResult>(200, R"([{"currency":"BTC"},{"currency":"USD"}])");
    EXPECT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->currencies, (std::vector<std::string>{"BTC", "USD"}));
}

TEST(ParseRevolutXResponse, ABareMap) {
    const auto resp = parse_revolutx_response<MapResult>(200, R"({"BTC":{"scale":8},"ETH":{"scale":8}})");
    EXPECT_TRUE(resp.ok);
    ASSERT_HAS_VALUE(resp.result);
    EXPECT_EQ(resp.result->keys, (std::vector<std::string>{"BTC", "ETH"}));
}

TEST(ParseRevolutXResponse, A204WithNoBodyIsOkWithADefaultResult) {
    const auto resp = parse_revolutx_response<EmptyResult>(204, "");
    EXPECT_TRUE(resp.ok);
    EXPECT_TRUE(resp.errors.empty());
    EXPECT_TRUE(resp.result.has_value());
}

TEST(ParseRevolutXResponse, A2xxBodyThatIsNotJsonThrows) {
    EXPECT_THROW(parse_revolutx_response<DataResult>(200, "<html>"), json::parse_error);
}

TEST(ParseRevolutXResponse, A2xxBodyOfAnotherShapeThrows) {
    EXPECT_THROW(parse_revolutx_response<DataResult>(200, R"({"unexpected":1})"), json::out_of_range);
}

// ── parse_revolutx_response: errors ──────────────────────────────────────────

TEST(ParseRevolutXResponse, EachDocumentedErrorStatusCarriesTheMessageTheStatusAndTheErrorId) {
    for (const int status : {400, 401, 403, 404, 409, 429, 500, 503}) {
        const auto resp = parse_revolutx_response<DataResult>(status, ERROR_BODY);
        EXPECT_FALSE(resp.ok) << status;
        EXPECT_FALSE(resp.result.has_value()) << status;
        ASSERT_EQ(resp.errors.size(), 3U) << status;
        EXPECT_EQ(resp.errors[0], "No such pair: BTC-BTC");
        EXPECT_EQ(resp.errors[1], "HTTP " + std::to_string(status));
        EXPECT_EQ(resp.errors[2], "error_id 7d85b5e7-d0f0-4696-b7b5-a300d0d03a5e");
        EXPECT_EQ(resp.first_error(), "No such pair: BTC-BTC");
    }
}

TEST(ParseRevolutXResponse, AnErrorObjectWithNoErrorId) {
    const auto resp = parse_revolutx_response<DataResult>(403, R"({"message":"Forbidden"})");
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.errors, (std::vector<std::string>{"Forbidden", "HTTP 403"}));
}

TEST(ParseRevolutXResponse, AnErrorBodyThatIsNotJsonIsReportedAsItsText) {
    const auto resp = parse_revolutx_response<DataResult>(502, "<html><body>Bad Gateway</body></html>");
    EXPECT_FALSE(resp.ok);
    EXPECT_FALSE(resp.result.has_value());
    EXPECT_EQ(resp.errors, (std::vector<std::string>{"HTTP 502: <html><body>Bad Gateway</body></html>"}));
}

TEST(ParseRevolutXResponse, AnErrorBodyThatIsJsonButNotTheErrorObjectIsReportedAsItsText) {
    // A body a result type would accept is still not a result when the status is not a 2xx.
    const auto resp = parse_revolutx_response<DataResult>(500, R"({"data":{"id":"abc"}})");
    EXPECT_FALSE(resp.ok);
    EXPECT_FALSE(resp.result.has_value());
    EXPECT_EQ(resp.errors, (std::vector<std::string>{R"(HTTP 500: {"data":{"id":"abc"}})"}));
}

TEST(ParseRevolutXResponse, AnErrorWithNoBodyIsItsStatus) {
    const auto resp = parse_revolutx_response<DataResult>(504, "");
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.errors, (std::vector<std::string>{"HTTP 504"}));
}

TEST(ParseRevolutXResponse, AStatusBelow200IsNotASuccess) {
    const auto resp = parse_revolutx_response<DataResult>(0, "");
    EXPECT_FALSE(resp.ok);
    EXPECT_EQ(resp.errors, (std::vector<std::string>{"HTTP 0"}));
}
