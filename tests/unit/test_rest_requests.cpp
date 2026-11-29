// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/kraken/rest_api.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

using namespace exchange::kraken::rest;

// ---------------------------------------------------------------------------
// Public requests — verify path, method, and query parameters.
// ---------------------------------------------------------------------------

TEST(PublicRequests, GetServerTime_Path) {
    GetServerTimeRequest req;
    auto http = req.build();
    EXPECT_EQ(http.path, "/0/public/Time");
    EXPECT_EQ(http.method, HttpRequest::Method::GET);
    EXPECT_TRUE(http.query.empty());
}

TEST(PublicRequests, GetSystemStatus_Path) {
    GetSystemStatusRequest req;
    auto http = req.build();
    EXPECT_EQ(http.path, "/0/public/SystemStatus");
    EXPECT_EQ(http.method, HttpRequest::Method::GET);
}

TEST(PublicRequests, GetTicker_NoPairs) {
    GetTickerRequest req;
    auto http = req.build();
    EXPECT_EQ(http.path, "/0/public/Ticker");
    EXPECT_EQ(http.method, HttpRequest::Method::GET);
    EXPECT_TRUE(http.query.empty());
}

TEST(PublicRequests, GetTicker_WithPair) {
    GetTickerRequest req;
    req.pairs = {"XBTUSD"};
    auto http = req.build();
    EXPECT_EQ(http.path, "/0/public/Ticker");
    EXPECT_EQ(http.query, "pair=XBTUSD");
}

TEST(PublicRequests, GetTicker_MultiplePairs) {
    GetTickerRequest req;
    req.pairs = {"XBTUSD", "ETHUSD"};
    auto http = req.build();
    EXPECT_EQ(http.query, "pair=XBTUSD,ETHUSD");
}

TEST(PublicRequests, GetOHLC_Path) {
    GetOHLCRequest req;
    req.pair = "XBTUSD";
    auto http = req.build();
    EXPECT_EQ(http.path, "/0/public/OHLC");
    EXPECT_EQ(http.method, HttpRequest::Method::GET);
    EXPECT_NE(http.query.find("pair=XBTUSD"), std::string::npos);
}

TEST(PublicRequests, GetOrderBook_Path) {
    GetOrderBookRequest req;
    req.pair = "XBTUSD";
    auto http = req.build();
    EXPECT_EQ(http.path, "/0/public/Depth");
    EXPECT_EQ(http.method, HttpRequest::Method::GET);
    EXPECT_NE(http.query.find("pair=XBTUSD"), std::string::npos);
}

TEST(PublicRequests, GetRecentTrades_Path) {
    GetRecentTradesRequest req;
    req.pair = "XBTUSD";
    auto http = req.build();
    EXPECT_EQ(http.path, "/0/public/Trades");
    EXPECT_EQ(http.method, HttpRequest::Method::GET);
}

TEST(PublicRequests, GetAssetInfo_Path) {
    GetAssetInfoRequest req;
    auto http = req.build();
    EXPECT_EQ(http.path, "/0/public/Assets");
    EXPECT_EQ(http.method, HttpRequest::Method::GET);
}

TEST(PublicRequests, GetAssetPairs_Path) {
    GetAssetPairsRequest req;
    auto http = req.build();
    EXPECT_EQ(http.path, "/0/public/AssetPairs");
    EXPECT_EQ(http.method, HttpRequest::Method::GET);
}

// ---------------------------------------------------------------------------
// Private requests — verify path, method, required headers, and nonce in body.
// ---------------------------------------------------------------------------

// Minimal test credentials (signing will produce valid-format headers even with dummy keys).
static KrakenCredentials make_dummy_creds() {
    // The secret must be valid base64; "dGVzdA==" decodes to "test".
    return KrakenCredentials{"test-api-key", "dGVzdA=="};
}

TEST(PrivateRequests, GetAccountBalance_Path) {
    GetAccountBalanceRequest req;
    auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.path, "/0/private/Balance");
    EXPECT_EQ(http.method, HttpRequest::Method::POST);
}

TEST(PrivateRequests, PrivateRequest_HasAuthHeaders) {
    GetAccountBalanceRequest req;
    auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.headers.count("API-Key"), 1u);
    EXPECT_EQ(http.headers.at("API-Key"), "test-api-key");
    EXPECT_EQ(http.headers.count("API-Sign"), 1u);
    EXPECT_FALSE(http.headers.at("API-Sign").empty());
    EXPECT_EQ(http.headers.at("Content-Type"), "application/x-www-form-urlencoded");
}

TEST(PrivateRequests, PrivateRequest_HasNonceInBody) {
    GetAccountBalanceRequest req;
    auto http = req.build(make_dummy_creds());
    EXPECT_NE(http.body.find("nonce="), std::string::npos);
}

TEST(PrivateRequests, GetOpenOrders_Path) {
    GetOpenOrdersRequest req;
    auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.path, "/0/private/OpenOrders");
}

TEST(PrivateRequests, GetClosedOrders_Path) {
    GetClosedOrdersRequest req;
    auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.path, "/0/private/ClosedOrders");
}

TEST(PrivateRequests, AddOrder_Path) {
    AddOrderRequest req;
    req.pair            = "XBTUSD";
    req.order.ordertype = exchange::OrderType::Limit;
    req.order.type      = exchange::Side::Buy;
    req.order.volume    = exchange::kraken::TickPrice::from(0.001, 8);
    req.order.price     = RestPrice::absolute(exchange::kraken::TickPrice::from(30000.0, 4));
    auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.path, "/0/private/AddOrder");
    EXPECT_EQ(http.method, HttpRequest::Method::POST);
    EXPECT_NE(http.body.find("pair=XBTUSD"), std::string::npos);
    EXPECT_NE(http.body.find("ordertype=limit"), std::string::npos);
    EXPECT_NE(http.body.find("type=buy"), std::string::npos);
}

TEST(PrivateRequests, CancelOrder_Path) {
    CancelOrderRequest req;
    req.txid = "OABC123";
    auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.path, "/0/private/CancelOrder");
    EXPECT_NE(http.body.find("txid=OABC123"), std::string::npos);
}

TEST(PrivateRequests, GetWebSocketsToken_Path) {
    GetWebSocketsTokenRequest req;
    auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.path, "/0/private/GetWebSocketsToken");
}

// ---------------------------------------------------------------------------
// Type system — verify response_type is linked correctly at compile time.
// ---------------------------------------------------------------------------

TEST(TypeSystem, PublicRequestResponseType) {
    // If this compiles, the type alias is correctly linked.
    static_assert(std::is_same_v<GetServerTimeRequest::response_type, ServerTime>);
    static_assert(std::is_same_v<GetTickerRequest::response_type, TickerResult>);
    static_assert(std::is_same_v<GetOHLCRequest::response_type, OHLCResult>);
    static_assert(std::is_same_v<GetOrderBookRequest::response_type, OrderBookResult>);
    static_assert(std::is_same_v<GetRecentTradesRequest::response_type, RecentTradesResult>);
    SUCCEED();
}

TEST(TypeSystem, PrivateRequestResponseType) {
    static_assert(std::is_same_v<GetAccountBalanceRequest::response_type, AccountBalanceResult>);
    static_assert(std::is_same_v<AddOrderRequest::response_type, AddOrderResult>);
    static_assert(std::is_same_v<CancelOrderRequest::response_type, CancelOrderResult>);
    static_assert(std::is_same_v<GetWebSocketsTokenRequest::response_type, WebSocketsTokenResult>);
    SUCCEED();
}

TEST(TypeSystem, PublicRequestIsBaseOf) {
    static_assert(std::is_base_of_v<PublicRequest, GetServerTimeRequest>);
    static_assert(std::is_base_of_v<PublicRequest, GetTickerRequest>);
    SUCCEED();
}

TEST(TypeSystem, PrivateRequestIsBaseOf) {
    static_assert(std::is_base_of_v<PrivateRequest, GetAccountBalanceRequest>);
    static_assert(std::is_base_of_v<PrivateRequest, AddOrderRequest>);
    SUCCEED();
}

// ---------------------------------------------------------------------------
// Account data — every documented parameter, under its documented name (the Spot REST OpenAPI document, read 2026-11-29).
// ---------------------------------------------------------------------------

namespace {

std::string url_decode(const std::string& raw) {
    std::string out;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '%' && i + 2 < raw.size()) {
            out += static_cast<char>(std::stoi(raw.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += raw[i];
        }
    }
    return out;
}

// The fields of a form body, decoded, less the nonce.
std::map<std::string, std::string> form_fields(const std::string& body) {
    std::map<std::string, std::string> fields;
    std::size_t pos = 0;
    while (pos < body.size()) {
        const std::size_t amp = body.find('&', pos);
        const std::string pair = body.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
        const std::size_t eq = pair.find('=');
        fields[url_decode(pair.substr(0, eq))] = url_decode(pair.substr(eq + 1));
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    fields.erase("nonce");
    return fields;
}

// A JSON body less its nonce, which must be a string.
json json_body(const HttpRequest& http) {
    EXPECT_EQ(http.headers.at("Content-Type"), "application/json");
    json body = json::parse(http.body);
    EXPECT_TRUE(body.contains("nonce") && body["nonce"].is_string());
    body.erase("nonce");
    return body;
}

using Fields = std::map<std::string, std::string>;

template<typename T> concept HasOfs    = requires(T r) { r.ofs; };
template<typename T> concept HasClOrdId = requires(T r) { r.cl_ord_id; };
template<typename T> concept HasAclass = requires(T r) { r.aclass; };
template<typename T> concept HasTrades = requires(T r) { r.trades; };

} // namespace

// ofs is deprecated ("use with_cursor and cursor"), the Ledgers aclass too (the {asset, aclass} form of asset), and the
// QueryLedgers trades ("do not rely on this parameter"): none is offered.
static_assert(!HasOfs<GetClosedOrdersRequest>);
static_assert(!HasOfs<GetTradesHistoryRequest>);
static_assert(!HasOfs<GetLedgersRequest>);
static_assert(!HasAclass<GetLedgersRequest>);
static_assert(!HasTrades<QueryLedgersRequest>);

TEST(KrakenRestAccountData, NothingButTheNonceWhenNothingIsSet) {
    const auto creds = make_dummy_creds();
    EXPECT_TRUE(form_fields(GetAccountBalanceRequest{}.build(creds).body).empty());
    EXPECT_TRUE(form_fields(GetOpenOrdersRequest{}.build(creds).body).empty());
    EXPECT_TRUE(form_fields(GetClosedOrdersRequest{}.build(creds).body).empty());
    EXPECT_TRUE(form_fields(GetTradesHistoryRequest{}.build(creds).body).empty());
    EXPECT_TRUE(form_fields(GetLedgersRequest{}.build(creds).body).empty());
    EXPECT_TRUE(GetOpenOrdersRequest{}.build(creds).query.empty());
}

// account_id is a query parameter: it is in the URL, encoded, and not in the body.
TEST(KrakenRestAccountData, AccountIdGoesInTheQuery) {
    GetAccountBalanceRequest req;
    req.account_id        = "AA00 TEST/1";
    req.rebase_multiplier = exchange::kraken::RebaseMultiplier::Base;
    const auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.path, "/0/private/Balance");
    EXPECT_EQ(http.query, "account_id=AA00%20TEST%2F1");
    EXPECT_EQ(form_fields(http.body), (Fields{{"rebase_multiplier", "base"}}));
}

TEST(KrakenRestAccountData, ExtendedAndTradeBalance) {
    GetExtendedBalanceRequest ex;
    ex.rebase_multiplier = exchange::kraken::RebaseMultiplier::Rebased;
    ex.account_id        = "W1";
    const auto ex_http = ex.build(make_dummy_creds());
    EXPECT_EQ(ex_http.query, "account_id=W1");
    EXPECT_EQ(form_fields(ex_http.body), (Fields{{"rebase_multiplier", "rebased"}}));

    GetTradeBalanceRequest tb;
    tb.asset             = "ZUSD";
    tb.rebase_multiplier = exchange::kraken::RebaseMultiplier::Base;
    EXPECT_EQ(form_fields(tb.build(make_dummy_creds()).body), (Fields{{"asset", "ZUSD"}, {"rebase_multiplier", "base"}}));
}

TEST(KrakenRestAccountData, OpenOrders) {
    GetOpenOrdersRequest req;
    req.trades            = true;
    req.userref           = 42;
    req.cl_ord_id         = "6d1b345e-2821-40e2-ad83-4ecb18a06876";
    req.consolidate_taker = false;
    req.with_cursor       = true;
    req.limit             = 100;
    req.cursor            = "next-page";
    req.rebase_multiplier = exchange::kraken::RebaseMultiplier::Rebased;
    req.account_id        = "W1";
    const auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.path, "/0/private/OpenOrders");
    EXPECT_EQ(http.query, "account_id=W1");
    EXPECT_EQ(form_fields(http.body), (Fields{{"trades", "true"}, {"userref", "42"},
                                              {"cl_ord_id", "6d1b345e-2821-40e2-ad83-4ecb18a06876"},
                                              {"consolidate_taker", "false"}, {"with_cursor", "true"}, {"limit", "100"},
                                              {"cursor", "next-page"}, {"rebase_multiplier", "rebased"}}));
}

// start and end are a unix timestamp or an id, never a formatted double ("1695728276.000000").
TEST(KrakenRestAccountData, ClosedOrders) {
    GetClosedOrdersRequest req;
    req.trades            = false;
    req.userref           = 7;
    req.cl_ord_id         = "9cc788d8-9c00-4b25-94d3-26d93603948d";
    req.start             = int64_t{1695728276};
    req.end               = std::string("OQCLML-BW3P3-BUCMWZ");
    req.with_cursor       = false;
    req.cursor            = "c1";
    req.closetime         = "open";
    req.consolidate_taker = true;
    req.without_count     = true;
    req.rebase_multiplier = exchange::kraken::RebaseMultiplier::Base;
    const auto http = req.build(make_dummy_creds());
    EXPECT_EQ(form_fields(http.body), (Fields{{"trades", "false"}, {"userref", "7"},
                                              {"cl_ord_id", "9cc788d8-9c00-4b25-94d3-26d93603948d"},
                                              {"start", "1695728276"}, {"end", "OQCLML-BW3P3-BUCMWZ"},
                                              {"with_cursor", "false"}, {"cursor", "c1"}, {"closetime", "open"},
                                              {"consolidate_taker", "true"}, {"without_count", "true"},
                                              {"rebase_multiplier", "base"}}));
}

TEST(KrakenRestAccountData, QueryOrders) {
    QueryOrdersRequest req;
    req.txids             = {"OBCMZD-JIEE7-77TH3F", "OMMDB2-FSB6Z-7W3HPO"};
    req.userref           = 3;
    req.cl_ord_id         = "c-1";
    req.consolidate_taker = false;
    req.rebase_multiplier = exchange::kraken::RebaseMultiplier::Rebased;
    EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body),
              (Fields{{"txid", "OBCMZD-JIEE7-77TH3F,OMMDB2-FSB6Z-7W3HPO"}, {"userref", "3"}, {"cl_ord_id", "c-1"},
                      {"consolidate_taker", "false"}, {"rebase_multiplier", "rebased"}}));
}

TEST(KrakenRestAccountData, TradesHistory) {
    GetTradesHistoryRequest req;
    req.type              = "closed position";
    req.start             = std::string("TCWJEG-FL4SZ-3FKGH6");
    req.end               = int64_t{1688667796};
    req.without_count     = true;
    req.consolidate_taker = false;
    req.ledgers           = true;
    req.rebase_multiplier = exchange::kraken::RebaseMultiplier::Base;
    req.aclass            = exchange::kraken::AssetClass::EquityPair;
    req.pair              = "TSLAxUSD";
    req.limit             = 50;
    req.with_cursor       = true;
    req.cursor            = "c2";
    EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body),
              (Fields{{"type", "closed position"}, {"start", "TCWJEG-FL4SZ-3FKGH6"}, {"end", "1688667796"},
                      {"without_count", "true"}, {"consolidate_taker", "false"}, {"ledgers", "true"},
                      {"rebase_multiplier", "base"}, {"aclass", "equity_pair"}, {"pair", "TSLAxUSD"}, {"limit", "50"},
                      {"with_cursor", "true"}, {"cursor", "c2"}}));
}

TEST(KrakenRestAccountData, QueryTradesAndOpenPositions) {
    QueryTradesRequest trades;
    trades.txids   = {"THVRQM-33VKH-UCI7BS"};
    trades.ledgers = true;
    EXPECT_EQ(form_fields(trades.build(make_dummy_creds()).body),
              (Fields{{"txid", "THVRQM-33VKH-UCI7BS"}, {"ledgers", "true"}}));

    GetOpenPositionsRequest positions;
    positions.docalcs           = false;
    positions.consolidation     = true;
    positions.rebase_multiplier = exchange::kraken::RebaseMultiplier::Rebased;
    EXPECT_EQ(form_fields(positions.build(make_dummy_creds()).body),
              (Fields{{"docalcs", "false"}, {"consolidation", "market"}, {"rebase_multiplier", "rebased"}}));
}

TEST(KrakenRestAccountData, LedgersInAForm) {
    GetLedgersRequest req;
    req.assets        = std::vector<std::string>{"XXBT", "ZUSD"};
    req.type          = "trade";
    req.start         = int64_t{1688444262};
    req.end           = std::string("L4UESK-KG3EQ-UFO4T5");
    req.with_cursor   = true;
    req.without_count = true;
    const auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.headers.at("Content-Type"), "application/x-www-form-urlencoded");
    EXPECT_EQ(form_fields(http.body), (Fields{{"asset", "XXBT,ZUSD"}, {"type", "trade"}, {"start", "1688444262"},
                                              {"end", "L4UESK-KG3EQ-UFO4T5"}, {"with_cursor", "true"},
                                              {"without_count", "true"}}));
}

// The list form of `asset` is a list of objects, which a form cannot carry: the body is JSON, with typed values.
TEST(KrakenRestAccountData, LedgersListFormIsAJsonBody) {
    GetLedgersRequest req;
    req.assets_by_class = std::vector<LedgerAssetFilter>{{"TSLAx", exchange::kraken::AssetClass::TokenizedAsset},
                                                         {"ZUSD", exchange::kraken::AssetClass::Currency}};
    req.start       = int64_t{1688444262};
    req.with_cursor = true;
    req.account_id  = "W1";
    const auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.path, "/0/private/Ledgers");
    EXPECT_EQ(http.query, "account_id=W1");
    EXPECT_EQ(http.headers.at("Content-Type"), "application/json");
    json body = json::parse(http.body);
    ASSERT_TRUE(body.contains("nonce"));
    EXPECT_TRUE(body["nonce"].is_string());
    body.erase("nonce");
    EXPECT_EQ(body, json::parse(R"({"asset":[{"asset":"TSLAx","aclass":"tokenized_asset"},{"asset":"ZUSD","aclass":"currency"}],
                                    "start":1688444262,"with_cursor":true})"));
}

TEST(KrakenRestAccountData, LedgersRefusesBothFormsOfAsset) {
    GetLedgersRequest req;
    req.assets          = std::vector<std::string>{"XXBT"};
    req.assets_by_class = std::vector<LedgerAssetFilter>{{"TSLAx", exchange::kraken::AssetClass::TokenizedAsset}};
    EXPECT_THROW(std::ignore = req.build(make_dummy_creds()), std::invalid_argument);
}

TEST(KrakenRestAccountData, QueryLedgers) {
    QueryLedgersRequest req;
    req.ids               = {"L4UESK-KG3EQ-UFO4T5", "LMKZCZ-Z3GVL-CXKK4H"};
    req.rebase_multiplier = exchange::kraken::RebaseMultiplier::Base;
    EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body),
              (Fields{{"id", "L4UESK-KG3EQ-UFO4T5,LMKZCZ-Z3GVL-CXKK4H"}, {"rebase_multiplier", "base"}}));
}

// ---------------------------------------------------------------------------
// Trading — the REST order with AddOrder's names, and exact decimals.
// ---------------------------------------------------------------------------

using exchange::kraken::TickPrice;
using exchange::kraken::OrderType;
using exchange::kraken::Side;

// EditOrder documents no cl_ord_id.
static_assert(!HasClOrdId<EditOrderRequest>);

// The enums that rest_api.hpp declares.
static_assert(std::is_same_v<std::underlying_type_t<OrderFlag>, std::uint8_t>);
static_assert(std::is_same_v<std::underlying_type_t<RestPrice::Offset>, std::uint8_t>);

TEST(KrakenRestPrice, EachForm) {
    EXPECT_EQ(RestPrice::absolute(TickPrice::from(30000.5, 1)).str(), "30000.5");
    EXPECT_EQ(RestPrice::plus(TickPrice::from(1.5, 1)).str(), "+1.5");
    EXPECT_EQ(RestPrice::minus(TickPrice::from(2, 0)).str(), "-2");
    EXPECT_EQ(RestPrice::either(TickPrice::from(3, 0)).str(), "#3");
    EXPECT_EQ(RestPrice::plus(TickPrice::from(1.5, 1), true).str(), "+1.5%");
    EXPECT_EQ(RestPrice::minus(TickPrice::from(2, 0), true).str(), "-2%");
    EXPECT_THROW(std::ignore = RestPrice::plus(TickPrice::from(-1, 0)).str(), std::invalid_argument);
}

// The order of the authentication guide's example: its payload, less the nonce.
TEST(KrakenRestAddOrder, TheAuthenticationGuidesOrder) {
    AddOrderRequest req;
    req.pair            = "XBTUSD";
    req.order.ordertype = OrderType::Limit;
    req.order.type      = Side::Buy;
    req.order.volume    = TickPrice::from(1.25, 2);
    req.order.price     = RestPrice::absolute(TickPrice::from(37500, 0));
    EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body),
              (Fields{{"ordertype", "limit"}, {"pair", "XBTUSD"}, {"price", "37500"}, {"type", "buy"}, {"volume", "1.25"}}));
}

// A volume is sent as the exact decimal it is: std::to_string printed 0.12345678 as 0.123457 and 0.00000001 as 0.000000.
TEST(KrakenRestAddOrder, VolumesAreExactDecimals) {
    for (const auto& [volume, wire] : {std::pair{0.12345678, "0.12345678"}, std::pair{0.00000001, "0.00000001"}}) {
        AddOrderRequest req;
        req.pair         = "XBTUSD";
        req.order.volume = TickPrice::from(volume, 8);
        EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body).at("volume"), wire);
    }
}

// A stop-loss-limit's price is its trigger and price2 its limit; a trailing stop's price is relative.
TEST(KrakenRestAddOrder, TriggeredOrdersUsePriceAndPrice2) {
    AddOrderRequest stop;
    stop.pair            = "XBTUSD";
    stop.order.ordertype = OrderType::StopLossLimit;
    stop.order.type      = Side::Sell;
    stop.order.volume    = TickPrice::from(1, 0);
    stop.order.price     = RestPrice::absolute(TickPrice::from(25000, 0));
    stop.order.price2    = RestPrice::absolute(TickPrice::from(24900, 0));
    stop.order.trigger   = exchange::kraken::TriggerReference::Index;
    const Fields f = form_fields(stop.build(make_dummy_creds()).body);
    EXPECT_EQ(f.at("ordertype"), "stop-loss-limit");
    EXPECT_EQ(f.at("price"), "25000");
    EXPECT_EQ(f.at("price2"), "24900");
    EXPECT_EQ(f.at("trigger"), "index");

    AddOrderRequest trailing;
    trailing.pair            = "XBTUSD";
    trailing.order.ordertype = OrderType::TrailingStop;
    trailing.order.volume    = TickPrice::from(1, 0);
    trailing.order.price     = RestPrice::plus(TickPrice::from(1.5, 1), true);
    EXPECT_EQ(form_fields(trailing.build(make_dummy_creds()).body).at("price"), "+1.5%");
}

TEST(KrakenRestAddOrder, EveryDocumentedField) {
    AddOrderRequest req;
    req.pair              = "TSLAxUSD";
    req.order.ordertype   = OrderType::Iceberg;
    req.order.type        = Side::Buy;
    req.order.volume      = TickPrice::from(10, 0);
    req.order.displayvol  = TickPrice::from(1, 0);
    req.order.price       = RestPrice::absolute(TickPrice::from(200.25, 2));
    req.order.leverage    = "2";
    req.order.reduce_only = true;
    req.order.stptype     = exchange::kraken::StpType::CancelBoth;
    req.order.oflags      = {OrderFlag::Post, OrderFlag::Fciq};
    req.order.timeinforce = exchange::TimeInForce::GTD;
    req.order.starttm     = "+60";
    req.order.expiretm    = "+3600";
    req.order.cl_ord_id   = "arb-20240509-00010";
    req.close             = RestClose{OrderType::StopLossLimit, RestPrice::absolute(TickPrice::from(190, 0)),
                                      RestPrice::absolute(TickPrice::from(189, 0))};
    req.asset_class       = exchange::kraken::AssetClass::TokenizedAsset;
    req.deadline          = "2026-11-29T12:00:00Z";
    req.validate          = true;
    req.broker            = "AA00 BROKER";
    const auto http = req.build(make_dummy_creds());
    EXPECT_EQ(form_fields(http.body),
              (Fields{{"pair", "TSLAxUSD"}, {"ordertype", "iceberg"}, {"type", "buy"}, {"volume", "10"},
                      {"displayvol", "1"}, {"price", "200.25"}, {"leverage", "2"}, {"reduce_only", "true"},
                      {"stptype", "cancel-both"}, {"oflags", "post,fciq"}, {"timeinforce", "GTD"}, {"starttm", "+60"},
                      {"expiretm", "+3600"}, {"cl_ord_id", "arb-20240509-00010"}, {"close[ordertype]", "stop-loss-limit"},
                      {"close[price]", "190"}, {"close[price2]", "189"}, {"asset_class", "tokenized_asset"},
                      {"deadline", "2026-11-29T12:00:00Z"}, {"validate", "true"}, {"broker", "AA00 BROKER"}}));
    // The page: "URL encoding of the + character changes it to a space, so please use %2b": the body has it encoded.
    EXPECT_NE(http.body.find("starttm=%2B60"), std::string::npos) << http.body;
}

TEST(KrakenRestAddOrder, TimeInForceIsUpperCaseWithFok) {
    AddOrderRequest req;
    req.pair              = "XBTUSD";
    req.order.timeinforce = exchange::TimeInForce::FOK;
    EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body).at("timeinforce"), "FOK");
}

TEST(KrakenRestAddOrder, RefusesWhatTheEndpointForbids) {
    AddOrderRequest both_ids;
    both_ids.pair            = "XBTUSD";
    both_ids.order.userref   = 1;
    both_ids.order.cl_ord_id = "c-1";
    EXPECT_THROW(std::ignore = both_ids.build(make_dummy_creds()), std::invalid_argument);

    AddOrderRequest both_fee_flags;
    both_fee_flags.pair         = "XBTUSD";
    both_fee_flags.order.oflags = {OrderFlag::Fcib, OrderFlag::Fciq};
    EXPECT_THROW(std::ignore = both_fee_flags.build(make_dummy_creds()), std::invalid_argument);
}

// A JSON body: each order an object, its values typed as the endpoint documents them.
TEST(KrakenRestAddOrderBatch, OrdersAreObjectsOfAJsonBody) {
    RestOrder first;
    first.ordertype = OrderType::Limit;
    first.type      = Side::Buy;
    first.volume    = TickPrice::from(1.2, 1);
    first.price     = RestPrice::absolute(TickPrice::from(40000, 0));
    first.userref   = 7;
    first.oflags    = {OrderFlag::Post};
    RestOrder second;
    second.ordertype   = OrderType::StopLossLimit;
    second.type        = Side::Sell;
    second.volume      = TickPrice::from(0.00000001, 8);
    second.price       = RestPrice::absolute(TickPrice::from(37000, 0));
    second.price2      = RestPrice::absolute(TickPrice::from(36000, 0));
    second.reduce_only = false;
    second.timeinforce = exchange::TimeInForce::IOC;
    second.cl_ord_id   = "6d1b345e-2821-40e2-ad83-4ecb18a06876";

    AddOrderBatchRequest req;
    req.pair        = "XBTUSD";
    req.orders      = {first, second};
    req.deadline    = "2026-11-29T12:00:00Z";
    req.validate    = false;
    req.asset_class = exchange::kraken::AssetClass::Currency;
    req.broker      = "B1";
    const auto http = req.build(make_dummy_creds());
    EXPECT_EQ(http.path, "/0/private/AddOrderBatch");
    EXPECT_EQ(json_body(http), json::parse(R"({"pair":"XBTUSD","deadline":"2026-11-29T12:00:00Z","validate":false,
        "asset_class":"currency","broker":"B1","orders":[
        {"ordertype":"limit","type":"buy","volume":"1.2","price":"40000","userref":7,"oflags":"post"},
        {"ordertype":"stop-loss-limit","type":"sell","volume":"0.00000001","price":"37000","price2":"36000",
         "reduce_only":false,"timeinforce":"IOC","cl_ord_id":"6d1b345e-2821-40e2-ad83-4ecb18a06876"}]})"));
}

// The batch documents GTC, IOC and GTD for an order, not FOK.
TEST(KrakenRestAddOrderBatch, FokIsRefused) {
    RestOrder order;
    order.timeinforce = exchange::TimeInForce::FOK;
    AddOrderBatchRequest req;
    req.pair   = "XBTUSD";
    req.orders = {order};
    EXPECT_THROW(std::ignore = req.build(make_dummy_creds()), std::invalid_argument);
}

TEST(KrakenRestEditOrder, EveryDocumentedField) {
    EditOrderRequest req;
    req.txid            = "OHYO67-6LP66-HMQ437";
    req.pair            = "XXBTZGBP";
    req.volume          = TickPrice::from(0.0003, 8);
    req.display_vol     = TickPrice::from(0.0001, 8);
    req.price           = RestPrice::either(TickPrice::from(2, 0), true);
    req.price2          = RestPrice::absolute(TickPrice::from(32500, 0));
    req.post_only       = true;
    req.deadline        = "2026-11-29T12:00:00Z";
    req.userref         = 9;
    req.validate        = false;
    req.cancel_response = true;
    req.asset_class     = exchange::kraken::AssetClass::TokenizedAsset;
    EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body),
              (Fields{{"txid", "OHYO67-6LP66-HMQ437"}, {"pair", "XXBTZGBP"}, {"volume", "0.00030000"},
                      {"displayvol", "0.00010000"}, {"price", "#2%"}, {"price2", "32500"}, {"oflags", "post"},
                      {"deadline", "2026-11-29T12:00:00Z"}, {"userref", "9"}, {"validate", "false"},
                      {"cancel_response", "true"}, {"asset_class", "tokenized_asset"}}));
}

TEST(KrakenRestAmendOrder, EveryDocumentedField) {
    AmendOrderRequest req;
    req.cl_ord_id     = "c-1";
    req.order_qty     = TickPrice::from(0.12345678, 8);
    req.display_qty   = TickPrice::from(0.01, 2);
    req.limit_price   = RestPrice::plus(TickPrice::from(5, 0), true);
    req.trigger_price = RestPrice::minus(TickPrice::from(10, 0));
    req.pair          = "TSLAx/USD";
    req.post_only     = false;
    req.deadline      = "2026-11-29T12:00:00Z";
    EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body),
              (Fields{{"cl_ord_id", "c-1"}, {"order_qty", "0.12345678"}, {"display_qty", "0.01"}, {"limit_price", "+5%"},
                      {"trigger_price", "-10"}, {"pair", "TSLAx/USD"}, {"post_only", "false"},
                      {"deadline", "2026-11-29T12:00:00Z"}}));
}

// "Either txid or cl_ord_id is required"; the prices take + and - (and %), not #.
TEST(KrakenRestAmendOrder, RefusesWhatTheEndpointForbids) {
    AmendOrderRequest no_order;
    no_order.limit_price = RestPrice::absolute(TickPrice::from(100, 0));
    EXPECT_THROW(std::ignore = no_order.build(make_dummy_creds()), std::invalid_argument);

    AmendOrderRequest hash;
    hash.txid        = "O1";
    hash.limit_price = RestPrice::either(TickPrice::from(1, 0));
    EXPECT_THROW(std::ignore = hash.build(make_dummy_creds()), std::invalid_argument);
}

TEST(KrakenRestCancelOrder, ByTxidOrClientIdButNotBoth) {
    CancelOrderRequest by_cl;
    by_cl.cl_ord_id = "c-1";
    EXPECT_EQ(form_fields(by_cl.build(make_dummy_creds()).body), (Fields{{"cl_ord_id", "c-1"}}));

    EXPECT_THROW(std::ignore = CancelOrderRequest{}.build(make_dummy_creds()), std::invalid_argument);
    CancelOrderRequest both;
    both.txid      = "O1";
    both.cl_ord_id = "c-1";
    EXPECT_THROW(std::ignore = both.build(make_dummy_creds()), std::invalid_argument);
}

// The orders and the client ids are lists of objects.
TEST(KrakenRestCancelOrderBatch, OrdersAndClientIdsAreObjects) {
    CancelOrderBatchRequest req;
    req.orders     = {"OG5V2Y-RYKVL-DT3V3B", "OP5V2Y-RYKVL-ET3V3B"};
    req.cl_ord_ids = std::vector<std::string>{"6d1b345e-2821-40e2-ad83-4ecb18a06876"};
    EXPECT_EQ(json_body(req.build(make_dummy_creds())),
              json::parse(R"({"orders":[{"txid":"OG5V2Y-RYKVL-DT3V3B"},{"txid":"OP5V2Y-RYKVL-ET3V3B"}],
                              "cl_ord_ids":[{"cl_ord_id":"6d1b345e-2821-40e2-ad83-4ecb18a06876"}]})"));
}

// ---------------------------------------------------------------------------
// Market data — the query of each public endpoint, with each documented parameter (the live answers to each are in
// test_rest_responses.cpp).
// ---------------------------------------------------------------------------

using exchange::kraken::AssetClass;
using exchange::kraken::ExecutionVenue;

TEST(KrakenRestMarketData, NothingNewIsSentWhenNothingNewIsSet) {
    EXPECT_TRUE(GetAssetInfoRequest{}.build().query.empty());
    EXPECT_TRUE(GetAssetPairsRequest{}.build().query.empty());
    EXPECT_TRUE(GetTickerRequest{}.build().query.empty());
    GetOHLCRequest ohlc;
    ohlc.pair = "XBTUSD";
    EXPECT_EQ(ohlc.build().query, "pair=XBTUSD");
    GetOrderBookRequest depth;
    depth.pair = "XBTUSD";
    EXPECT_EQ(depth.build().query, "pair=XBTUSD");
    GetRecentTradesRequest trades;
    trades.pair = "XBTUSD";
    EXPECT_EQ(trades.build().query, "pair=XBTUSD");
}

TEST(KrakenRestMarketData, Assets) {
    GetAssetInfoRequest req;
    req.assets       = std::vector<std::string>{"XBT", "TSLAx"};
    req.aclass       = "tokenized_asset";
    req.assetVersion = 1;
    EXPECT_EQ(req.build().query, "asset=XBT,TSLAx&aclass=tokenized_asset&assetVersion=1");
}

// execution_venue is a comma list in the REST spelling; country_code is encoded.
TEST(KrakenRestMarketData, AssetPairs) {
    GetAssetPairsRequest req;
    req.pairs            = std::vector<std::string>{"XBTUSD", "AAVEUSD:BTNL"};
    req.info             = "info";
    req.assetVersion     = 1;
    req.aclass_base      = AssetClass::Currency;
    req.country_code     = "GB";
    req.execution_venues = std::vector<ExecutionVenue>{ExecutionVenue::International, ExecutionVenue::BitnomialExchange};
    EXPECT_EQ(req.build().query, "pair=XBTUSD,AAVEUSD:BTNL&info=info&assetVersion=1&aclass_base=currency&country_code=GB"
                                 "&execution_venue=international,bitnomial_exchange");

    GetAssetPairsRequest xstocks;
    xstocks.aclass_base      = AssetClass::TokenizedAsset;
    xstocks.country_code     = "G&B";
    xstocks.execution_venues = std::vector<ExecutionVenue>{};
    EXPECT_EQ(xstocks.build().query, "aclass_base=tokenized_asset&country_code=G%26B");
}

TEST(KrakenRestMarketData, TickerOhlcDepthAndTrades) {
    GetTickerRequest xstock;
    xstock.pairs        = std::vector<std::string>{"TSLAxUSD"};
    xstock.assetVersion = 1;
    xstock.asset_class  = AssetClass::TokenizedAsset;
    EXPECT_EQ(xstock.build().query, "pair=TSLAxUSD&assetVersion=1&asset_class=tokenized_asset");
    GetTickerRequest every_pair_of_a_class;
    every_pair_of_a_class.asset_class = AssetClass::Forex;
    EXPECT_EQ(every_pair_of_a_class.build().query, "asset_class=forex");

    GetOHLCRequest ohlc;
    ohlc.pair         = "TSLAxUSD";
    ohlc.interval     = 1440;
    ohlc.assetVersion = 1;
    ohlc.asset_class  = AssetClass::TokenizedAsset;
    EXPECT_EQ(ohlc.build().query, "pair=TSLAxUSD&interval=1440&assetVersion=1&asset_class=tokenized_asset");

    GetOrderBookRequest depth;
    depth.pair         = "TSLAxUSD";
    depth.count        = 1;
    depth.assetVersion = 1;
    depth.asset_class  = AssetClass::TokenizedAsset;
    EXPECT_EQ(depth.build().query, "pair=TSLAxUSD&count=1&assetVersion=1&asset_class=tokenized_asset");

    GetRecentTradesRequest trades;
    trades.pair         = "TSLAxUSD";
    trades.count        = 1;
    trades.assetVersion = 1;
    trades.asset_class  = AssetClass::TokenizedAsset;
    EXPECT_EQ(trades.build().query, "pair=TSLAxUSD&count=1&assetVersion=1&asset_class=tokenized_asset");
}

// ---------------------------------------------------------------------------
// Funding — every documented parameter.
// ---------------------------------------------------------------------------

TEST(KrakenRestFunding, DepositMethods) {
    GetDepositMethodsRequest bare;
    bare.asset = "XBT";
    EXPECT_EQ(form_fields(bare.build(make_dummy_creds()).body), (Fields{{"asset", "XBT"}}));

    GetDepositMethodsRequest req;
    req.asset             = "TSLAx";
    req.aclass            = AssetClass::TokenizedAsset;
    req.rebase_multiplier = exchange::kraken::RebaseMultiplier::Base;
    EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body),
              (Fields{{"asset", "TSLAx"}, {"aclass", "tokenized_asset"}, {"rebase_multiplier", "base"}}));
}

// A set new is sent as true or false; the amount is an exact decimal.
TEST(KrakenRestFunding, DepositAddresses) {
    GetDepositAddressesRequest bare;
    bare.asset  = "XBT";
    bare.method = "Bitcoin";
    EXPECT_EQ(form_fields(bare.build(make_dummy_creds()).body), (Fields{{"asset", "XBT"}, {"method", "Bitcoin"}}));

    GetDepositAddressesRequest req;
    req.asset       = "XBT";
    req.method      = "Bitcoin Lightning";
    req.new_address = false;
    req.aclass      = AssetClass::Currency;
    req.amount      = TickPrice::from(0.00012345, 8);
    EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body),
              (Fields{{"asset", "XBT"}, {"method", "Bitcoin Lightning"}, {"new", "false"}, {"aclass", "currency"},
                      {"amount", "0.00012345"}}));
}

TEST(KrakenRestFunding, Withdraw) {
    WithdrawRequest req;
    req.asset             = "TSLAx";
    req.key               = "my-key";
    req.amount            = "1.5";
    req.aclass            = AssetClass::TokenizedAsset;
    req.rebase_multiplier = exchange::kraken::RebaseMultiplier::Rebased;
    EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body),
              (Fields{{"asset", "TSLAx"}, {"key", "my-key"}, {"amount", "1.5"}, {"aclass", "tokenized_asset"},
                      {"rebase_multiplier", "rebased"}}));
}

// ---------------------------------------------------------------------------
// otp — the authentication guide's one-time password, in every body when it is set.
// ---------------------------------------------------------------------------

TEST(KrakenRestOtp, InAFormBodyWhenSet) {
    GetAccountBalanceRequest req;
    EXPECT_TRUE(form_fields(req.build(make_dummy_creds()).body).empty());
    req.otp = "123456";
    EXPECT_EQ(form_fields(req.build(make_dummy_creds()).body), (Fields{{"otp", "123456"}}));

    CancelOrderRequest cancel;
    cancel.txid = "O1";
    cancel.otp  = "654321";
    EXPECT_EQ(form_fields(cancel.build(make_dummy_creds()).body), (Fields{{"txid", "O1"}, {"otp", "654321"}}));
}

// The JSON bodies: the two batches, and the list form of the Ledgers asset.
TEST(KrakenRestOtp, InEachJsonBodyWhenSet) {
    AddOrderBatchRequest batch;
    batch.pair   = "XBTUSD";
    batch.orders = {RestOrder{}};
    EXPECT_FALSE(json_body(batch.build(make_dummy_creds())).contains("otp"));
    batch.otp = "123456";
    EXPECT_EQ(json_body(batch.build(make_dummy_creds())).at("otp"), "123456");

    CancelOrderBatchRequest cancels;
    cancels.orders = {"O1"};
    EXPECT_FALSE(json_body(cancels.build(make_dummy_creds())).contains("otp"));
    cancels.otp = "123456";
    EXPECT_EQ(json_body(cancels.build(make_dummy_creds())).at("otp"), "123456");

    GetLedgersRequest ledgers;
    ledgers.assets_by_class = std::vector<LedgerAssetFilter>{LedgerAssetFilter{"TSLAx", AssetClass::TokenizedAsset}};
    EXPECT_FALSE(json_body(ledgers.build(make_dummy_creds())).contains("otp"));
    ledgers.otp = "123456";
    EXPECT_EQ(json_body(ledgers.build(make_dummy_creds())).at("otp"), "123456");
}
