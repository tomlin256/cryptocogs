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
    req.params.order_type = exchange::OrderType::Limit;
    req.params.side       = exchange::Side::Buy;
    req.params.symbol     = "XBTUSD";
    req.params.order_qty  = 0.001;
    req.params.limit_price = exchange::kraken::TickPrice::from(30000.0, 4);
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

// The fields of a form body, decoded, less the nonce.
std::map<std::string, std::string> form_fields(const std::string& body) {
    std::map<std::string, std::string> fields;
    std::size_t pos = 0;
    while (pos < body.size()) {
        const std::size_t amp = body.find('&', pos);
        const std::string pair = body.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
        const std::size_t eq = pair.find('=');
        std::string value;
        const std::string raw = pair.substr(eq + 1);
        for (std::size_t i = 0; i < raw.size(); ++i) {
            if (raw[i] == '%' && i + 2 < raw.size()) {
                value += static_cast<char>(std::stoi(raw.substr(i + 1, 2), nullptr, 16));
                i += 2;
            } else {
                value += raw[i];
            }
        }
        fields[pair.substr(0, eq)] = value;
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    fields.erase("nonce");
    return fields;
}

using Fields = std::map<std::string, std::string>;

template<typename T> concept HasOfs    = requires(T r) { r.ofs; };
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
