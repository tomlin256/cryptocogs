// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// exchange/kraken/ws_api.hpp
// Kraken WebSocket v2 API — request/response types and message identification.
// All member/function bodies are defined in src/kraken/ws_api.cpp (non-template)
// and kraken/ws_api.inl (template).
//
// Each type follows the page of its method or channel under docs.kraken.com/exchange/api-reference/spot-websocket-v2/ (read
// 2026-11-29): a member has the wire name of its field, an optional member is written only when it is set, and a field that
// the page marks deprecated is not offered. Where the page and the venue disagree, the comment at the type says which one it
// follows and what was measured.
//
// Namespace: exchange::kraken::ws

#include "exchange/common/ws.hpp"
#include "exchange/kraken/types.hpp"

#include <nlohmann/json.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace exchange::kraken::ws {

using json = nlohmann::json;

// ── Re-export common scaffold types ──────────────────────────────────────────

using exchange::ws::WsRequestBase;
using exchange::ws::WsResponse;
using exchange::ws::SubscriptionHandle;
using exchange::ws::FrameDescriptor;
using exchange::ws::FrameKind;
using exchange::ws::BaseWsResponse;

// Method-call typed request base (re-export from common scaffold).
template<typename R>
using TypedWsRequest = exchange::ws::TypedWsRequest<R>;

// ── Forward declarations ──────────────────────────────────────────────────────

struct AddOrderResponse;
struct AmendOrderResponse;
struct CancelOrderResponse;
struct CancelAllResponse;
struct CancelAllOrdersAfterResponse;
struct BatchAddResponse;
struct BatchCancelResponse;
struct EditOrderResponse;
struct PongMessage;

// ── Response base ─────────────────────────────────────────────────────────────

struct BaseResponse : exchange::ws::BaseWsResponse {
    std::string              method;
    std::optional<int64_t>   req_id;
    std::optional<std::string> time_in;
    std::optional<std::string> time_out;

    static void parse_base(const json& j, BaseResponse& r);
};

// ── Authentication credentials ────────────────────────────────────────────────

struct KrakenWsCredentials {
    std::string token;

    json to_json() const;
};

// ── 1. ADD ORDER ──────────────────────────────────────────────────────────────

struct AddOrderRequest : TypedWsRequest<AddOrderResponse> {
    OrderType   order_type{};   // {} = the first enumerator, so a bare request is defined
    Side        side{};
    double      order_qty{0.0};
    std::string symbol;
    std::string token;

    std::optional<TickPrice> limit_price;
    std::optional<PriceType> limit_price_type;
    std::optional<Triggers>   triggers;
    std::optional<Conditional> conditional;
    std::optional<TimeInForce>   time_in_force;
    std::optional<bool>          margin;
    std::optional<bool>          post_only;
    std::optional<bool>          reduce_only;
    std::optional<std::string>   effective_time;
    std::optional<std::string>   expire_time;
    std::optional<std::string>   deadline;
    std::optional<std::string>   cl_ord_id;
    std::optional<int64_t>       order_userref;
    std::optional<double>        display_qty;
    std::optional<FeePreference> fee_preference;
    std::optional<StpType>       stp_type;
    std::optional<double>        cash_order_qty;
    std::optional<bool>          validate;
    std::optional<std::string>   sender_sub_id;

    json to_json() const;
};

struct AddOrderResponse : BaseResponse {
    std::optional<std::string> order_id;
    std::optional<std::string> cl_ord_id;
    std::optional<int64_t>     order_userref;
    std::optional<std::vector<std::string>> warnings;

    static AddOrderResponse from_json(const json& j);
};

// ── 2. AMEND ORDER ───────────────────────────────────────────────────────────

// Names its order by order_id or by cl_ord_id ("Either order_id or cl_ord_id is required"): to_json() throws
// std::invalid_argument when neither is set. The trigger is amended through trigger_price and trigger_price_type, not a
// triggers object; symbol is required for non-crypto pairs (xStocks).
struct AmendOrderRequest : TypedWsRequest<AmendOrderResponse> {
    std::string token;
    std::optional<std::string> order_id;
    std::optional<std::string> cl_ord_id;
    std::optional<double>    order_qty;
    std::optional<double>    display_qty;
    std::optional<TickPrice> limit_price;
    std::optional<PriceType> limit_price_type;
    std::optional<TickPrice> trigger_price;
    std::optional<PriceType> trigger_price_type;
    std::optional<bool>      post_only;
    std::optional<std::string> deadline;
    std::optional<std::string> symbol;

    json to_json() const;
};

struct AmendOrderResponse : BaseResponse {
    std::optional<std::string> amend_id;
    std::optional<std::string> order_id;
    std::optional<std::string> cl_ord_id;
    std::optional<std::vector<std::string>> warnings;

    static AmendOrderResponse from_json(const json& j);
};

// ── 3. CANCEL ORDER ───────────────────────────────────────────────────────────

// Cancels one order, named by exactly one of order_id, cl_ord_id and order_userref; to_json() throws std::invalid_argument
// for none or more than one (the page: each "cannot be combined with" the others). The page takes a list of each, and
// "when cancelling multiple orders, there will be a stream of individual order responses", one per order with the same
// req_id; the client resolves a request with its first answer (#83). So a request names one order, and its one answer is
// the whole answer: several orders go through BatchCancelRequest, or a request each.
struct CancelOrderRequest : TypedWsRequest<CancelOrderResponse> {
    std::string token;
    std::optional<std::string> order_id;
    std::optional<std::string> cl_ord_id;
    std::optional<int64_t>     order_userref;

    json to_json() const;
};

struct CancelOrderResponse : BaseResponse {
    std::optional<std::string> order_id;
    std::optional<std::string> cl_ord_id;
    std::optional<std::vector<std::string>> warnings;

    static CancelOrderResponse from_json(const json& j);
};

// ── 4. CANCEL ALL ─────────────────────────────────────────────────────────────

struct CancelAllRequest : TypedWsRequest<CancelAllResponse> {
    std::string token;

    json to_json() const;
};

struct CancelAllResponse : BaseResponse {
    std::optional<int32_t> count;
    std::optional<std::vector<std::string>> warnings;

    static CancelAllResponse from_json(const json& j);
};

// ── 5. CANCEL ALL ORDERS AFTER (dead man's switch) ───────────────────────────

// The method is cancel_all_orders_after (the page's slug is cancel_after): all orders are cancelled when timeout seconds pass
// without another request; timeout 0 disables the timer. The answer's times are currentTime and triggerTime, in camel case.
struct CancelAllOrdersAfterRequest : TypedWsRequest<CancelAllOrdersAfterResponse> {
    std::string token;
    int32_t     timeout{60};

    json to_json() const;
};

struct CancelAllOrdersAfterResponse : BaseResponse {
    std::optional<std::string> current_time;   // wire: currentTime
    std::optional<std::string> trigger_time;   // wire: triggerTime

    static CancelAllOrdersAfterResponse from_json(const json& j);
};

// ── 6. BATCH ADD ──────────────────────────────────────────────────────────────

struct BatchAddRequest : TypedWsRequest<BatchAddResponse> {
    std::string token;
    std::string symbol;
    std::optional<std::string> deadline;
    std::optional<bool>        validate;
    std::vector<OrderParams> orders;

    json to_json() const;
};

// The symbol, deadline and validate are the batch's, at the top level: an order of the batch does not carry them.
struct BatchAddResult {
    std::string              order_id;
    std::optional<std::string> cl_ord_id;
    std::optional<int64_t>   order_userref;
    std::optional<std::vector<std::string>> warnings;
};

// The answer's result is the list of orders itself, in the order of the request.
struct BatchAddResponse : BaseResponse {
    std::optional<std::vector<BatchAddResult>> orders;

    static BatchAddResponse from_json(const json& j);
};

// ── 7. BATCH CANCEL ───────────────────────────────────────────────────────────

// orders holds Kraken order IDs or order_userref values, as strings, and is required; cl_ord_ids holds client identifiers.
struct BatchCancelRequest : TypedWsRequest<BatchCancelResponse> {
    std::string token;
    std::vector<std::string>                orders;       // wire: orders
    std::optional<std::vector<std::string>> cl_ord_ids;   // wire: cl_ord_id

    json to_json() const;
};

struct BatchCancelResponse : BaseResponse {
    std::optional<int32_t> count;
    std::optional<std::vector<std::string>> warnings;

    static BatchCancelResponse from_json(const json& j);
};

// ── 8. EDIT ORDER ─────────────────────────────────────────────────────────────

// order_id and symbol are required (the symbol cannot be edited). order_userref is put on the edited order: it does not
// name the order to edit.
struct EditOrderRequest : TypedWsRequest<EditOrderResponse> {
    std::string token;
    std::string order_id;
    std::string symbol;
    std::optional<double>        order_qty;
    std::optional<double>        display_qty;
    std::optional<TickPrice>     limit_price;
    std::optional<Triggers>      triggers;
    std::optional<bool>          post_only;
    std::optional<bool>          reduce_only;
    std::optional<std::string>   deadline;
    std::optional<FeePreference> fee_preference;
    std::optional<int64_t>       order_userref;
    std::optional<bool>          validate;

    json to_json() const;
};

struct EditOrderResponse : BaseResponse {
    std::optional<std::string> order_id;
    std::optional<std::string> original_order_id;
    std::optional<std::vector<std::string>> warnings;

    static EditOrderResponse from_json(const json& j);
};

// ── 9. SUBSCRIPTIONS ─────────────────────────────────────────────────────────

enum class SubscribeChannel : std::uint8_t {
    Ticker,
    Book,
    Level3,
    OHLC,
    Trade,
    Instrument,
    Executions,
    Balances
};

std::string to_string(SubscribeChannel ch);

// What updates a ticker: a trade (`trades`, the venue's default) or a change to the best bid or offer (`bbo`).
enum class EventTrigger : std::uint8_t { Trades, Bbo };

std::string to_string(EventTrigger t);

// `users: all` on a master account: the executions and balances streams carry its subaccounts' events too, with no snapshot.
enum class UserScope : std::uint8_t { All };

std::string to_string(UserScope u);

// One subscribe request for every channel. Each member is documented for the channels named beside it, and the venue
// refuses a parameter its channel does not take; SubscribeResponse carries the refusal.
//
// executions: the page deprecates `snapshot` ("Use snap_orders or snap_trades"), so to_json() throws std::invalid_argument
// when it is set on that channel. The same page gives snap_trades "Default: false" while its Snapshot section says "By
// default, the snapshot response contains all open orders and latest 50 trades": set snap_trades to get the snapshot you
// want rather than rely on either.
struct SubscribeRequest : WsRequestBase {
    SubscribeChannel channel{};
    std::optional<std::vector<std::string>> symbols;   // ticker, book, level3, ohlc, trade
    std::optional<std::string> token;                  // level3, executions, balances
    std::optional<int32_t>     depth;                  // book (10, 25, 100, 500, 1000), level3 (10, 100, 1000)
    std::optional<int32_t>     interval;               // ohlc, in minutes
    std::optional<bool>        snapshot;               // every channel but executions
    std::optional<EventTrigger>   event_trigger;             // ticker
    std::optional<bool>           include_tokenized_assets;  // instrument
    std::optional<ExecutionVenue> execution_venue;           // instrument
    std::optional<bool>           snap_orders;               // executions: open orders in the snapshot
    std::optional<bool>           snap_trades;               // executions: the last 50 fills in the snapshot
    std::optional<bool>           order_status;              // executions: every status transition, not only open and close
    std::optional<bool>           ratecounter;               // executions: the rate-limit counter in the stream
    std::optional<bool>           rebased;                   // executions, balances: xStocks in underlying equity terms
    std::optional<UserScope>      users;                     // executions, balances: master accounts only

    json to_json() const;
};

// The unsubscribe that SubscriptionHandle::cancel() sends; TypedSubscribeRequest::unsubscribe_json builds it from the
// subscription. Kraken matches an unsubscribe to a subscription by every parameter that made it. Measured on the public
// endpoint, 2026-11-29: without the book's depth (25), the OHLC interval (5), the ticker's event_trigger (bbo), the
// instrument's execution_venue or its include_tokenized_assets, the unsubscribe was answered "Subscription ... not Found";
// with them it succeeded. The instrument page does not list its two on the unsubscribe; they are sent because the venue
// needs them.
struct UnsubscribeRequest {
    SubscribeChannel channel{};
    std::optional<std::vector<std::string>> symbols;
    std::optional<std::string> token;
    std::optional<int32_t>        depth;
    std::optional<int32_t>        interval;
    std::optional<EventTrigger>   event_trigger;
    std::optional<bool>           include_tokenized_assets;
    std::optional<ExecutionVenue> execution_venue;
    std::optional<int64_t> req_id;

    json to_json() const;
};

// The answer to a subscribe or an unsubscribe; Kraken sends one for each symbol. A member is set when the venue sent the
// field. `warnings` names fields of the channel that the venue has deprecated: the ohlc and instrument acknowledgements
// carried one each on 2026-11-29.
struct SubscribeResponse : BaseResponse {
    std::optional<std::string> channel;
    std::optional<std::string> symbol;
    std::optional<bool>        snapshot;
    std::optional<int32_t>     depth;
    std::optional<int32_t>     interval;
    std::optional<std::string> event_trigger;
    std::optional<bool>        snap_orders;
    std::optional<bool>        snap_trades;
    std::optional<int32_t>     maxratecount;
    std::optional<std::vector<std::string>> warnings;

    static SubscribeResponse from_json(const json& j);
};

template<typename PushMsg, SubscribeChannel Ch>
struct TypedSubscribeRequest : SubscribeRequest {
    using push_type     = PushMsg;
    using response_type = SubscribeResponse;
    static constexpr SubscribeChannel channel_value = Ch;

    TypedSubscribeRequest();                 // sets channel = Ch; defined in ws_api.inl
    std::string route_key() const;           // defined in ws_api.inl
    json        unsubscribe_json() const;    // defined in ws_api.inl
};

// ── 10. MARKET DATA - Ticker ──────────────────────────────────────────────────

struct TickerData {
    std::string symbol;
    double      bid{0.0};
    double      bid_qty{0.0};
    double      ask{0.0};
    double      ask_qty{0.0};
    double      last{0.0};
    double      volume{0.0};
    double      vwap{0.0};
    double      low{0.0};
    double      high{0.0};
    double      change{0.0};
    double      change_pct{0.0};
    std::string timestamp;

    static TickerData from_json(const json& j);
};

struct TickerMessage {
    std::string channel;
    std::string type;
    std::vector<TickerData> data;

    static TickerMessage from_json(const json& j);
};

// ── 11. MARKET DATA - Book ────────────────────────────────────────────────────

// A number of a frame as the venue printed it, trailing zeros included. Empty when the value was not read from a frame's
// text. The text is held inline, so a WireNumber allocates nothing.
class WireNumber {
public:
    // The longest text a WireNumber holds, in characters.
    static constexpr std::size_t kMaxSize = 31;

    WireNumber() = default;

    // Throws std::length_error naming the text when it is longer than kMaxSize.
    explicit WireNumber(std::string_view text);

    bool empty() const noexcept;

    // The text as it was given: "36430436.79559571".
    std::string_view text() const noexcept;

    // Appends the text without its decimal point and its leading zeros, which is what the venue's book checksum is made
    // of: "3643043679559571" for the text above, and "5006000" for "0.05006000". Appends nothing for an empty number and
    // for a zero.
    void append_digits(std::string& out) const;

private:
    std::array<char, kMaxSize> text_{};
    std::uint8_t               size_{0};
};

struct BookEntry {
    double price{0.0};
    double qty{0.0};
};

struct BookData {
    std::string             symbol;
    std::vector<BookEntry>  bids;
    std::vector<BookEntry>  asks;
    std::optional<unsigned int> checksum;   // of the book after this message; BookTextSubscribeRequest is how to check it
    std::string             timestamp;

    static BookData from_json(const json& j);
};

struct BookMessage {
    std::string channel;
    std::string type;
    std::vector<BookData> data;

    static BookMessage from_json(const json& j);
};

// ── 11a. MARKET DATA - Book, with each number as the venue printed it ────────
//
// The venue's checksum of a book is made of the digits of its levels as printed, and a double does not hold them for
// every quantity: one printed with 8 decimals has more digits than a double keeps from 2^26 units. A caller that checks
// the checksum subscribes with BookTextSubscribeRequest in place of BookSubscribeRequest: the same subscription, whose
// messages carry each level's two texts beside its two doubles. It costs a second read of every frame (one walk of its
// text, no allocation) and 64 bytes a level, which is why it is a type of its own and BookMessage does not pay it. A
// client holds one callback for the book channel, so a client subscribes with the one request type or the other.

// A price level with its two numbers as the venue printed them. A level of a BookTextMessage has both texts; one built
// by hand has the texts it was given.
struct BookTextEntry {
    double     price{0.0};
    double     qty{0.0};
    WireNumber price_text;
    WireNumber qty_text;
};

struct BookTextData {
    std::string                symbol;
    std::vector<BookTextEntry> bids;
    std::vector<BookTextEntry> asks;
    std::optional<unsigned int> checksum;   // of the book after this message: book_checksum gives the same for a book kept right
    std::string                timestamp;
};

struct BookTextMessage {
    std::string channel;
    std::string type;
    std::vector<BookTextData> data;

    // The message of a frame, given parsed (j) and as the text it was parsed from (raw): what BookMessage::from_json(j)
    // reads, with each level's price_text and qty_text read from raw. The client builds a subscription's messages with
    // it. Throws std::runtime_error naming the symbol and the number unless every level has both texts and each text
    // parses to the double beside it, and std::length_error for a number longer than a WireNumber holds; the client
    // reports either to the error handler's on_malformed_frame. So a level's text is the venue's, or the frame is
    // refused.
    static BookTextMessage from_frame(const json& j, std::string_view raw);
};

// The checksum Kraken sends with a book message, for a book whose levels are best first: the CRC-32 of the digits
// (WireNumber::append_digits) of the first ten asks and then the first ten bids, each level's price and then its
// quantity. A side with fewer than ten levels gives the ones it has. nullopt when one of those levels carries no text.
// The book is the caller's: it applies each update to the levels it keeps (a level with a zero quantity is a removal),
// cuts each side to the subscribed depth, and compares this with the checksum of the message.
std::optional<std::uint32_t> book_checksum(std::span<const BookTextEntry> asks, std::span<const BookTextEntry> bids);

// ── 12. MARKET DATA - Level3 (individual orders) ─────────────────────────────
//
// The level3 channel needs a token, and is on an endpoint of its own (LEVEL3_WS_URL, wss://ws-l3.kraken.com/v2, from its
// page). A snapshot lists the orders in the book; an update lists order events, each with its `event`.

struct Level3Order {
    std::optional<std::string> event;   // updates only: add, modify, delete
    std::string order_id;
    double      limit_price{0.0};
    double      order_qty{0.0};         // what is left of the order and visible in the book
    std::string timestamp;

    static Level3Order from_json(const json& j);
};

struct Level3Data {
    std::string              symbol;
    std::vector<Level3Order> bids;
    std::vector<Level3Order> asks;
    std::optional<unsigned int> checksum;   // CRC32 of the top 10 price levels
    std::string              timestamp;

    static Level3Data from_json(const json& j);
};

struct Level3Message {
    std::string channel;
    std::string type;
    std::vector<Level3Data> data;

    static Level3Message from_json(const json& j);
};

// ── 12a. MARKET DATA - Level3, with each number as the venue printed it ──────
//
// Level3TextSubscribeRequest is to Level3SubscribeRequest what BookTextSubscribeRequest is to BookSubscribeRequest: the
// same subscription, whose orders carry limit_price and order_qty as printed. There is no checksum function for level3:
// the channel needs a token, so its rule has not been measured against the venue.

struct Level3TextOrder {
    std::optional<std::string> event;   // updates only: add, modify, delete
    std::string order_id;
    double      limit_price{0.0};
    double      order_qty{0.0};         // what is left of the order and visible in the book
    std::string timestamp;
    WireNumber  limit_price_text;
    WireNumber  order_qty_text;
};

struct Level3TextData {
    std::string                  symbol;
    std::vector<Level3TextOrder> bids;
    std::vector<Level3TextOrder> asks;
    std::optional<unsigned int>  checksum;   // CRC32 of the top 10 price levels
    std::string                  timestamp;
};

struct Level3TextMessage {
    std::string channel;
    std::string type;
    std::vector<Level3TextData> data;

    // The message of a frame, given parsed (j) and as the text it was parsed from (raw): what Level3Message::from_json(j)
    // reads, with each order's limit_price_text and order_qty_text read from raw, under the checks of
    // BookTextMessage::from_frame. An order that the venue sends without one of the two numbers is refused.
    static Level3TextMessage from_frame(const json& j, std::string_view raw);
};

// ── 13. MARKET DATA - Trades ──────────────────────────────────────────────────

struct TradeData {
    std::string symbol;
    double      price{0.0};
    double      qty{0.0};
    std::string side;
    std::string ord_type;
    int64_t     trade_id{0};
    std::string timestamp;

    static TradeData from_json(const json& j);
};

struct TradeMessage {
    std::string channel;
    std::string type;
    std::vector<TradeData> data;

    static TradeMessage from_json(const json& j);
};

// ── 14. MARKET DATA - OHLC ────────────────────────────────────────────────────

// The page deprecates the candle's `timestamp` ("use interval_begin"); it is not read.
struct OHLCData {
    std::string symbol;
    double      open{0.0};
    double      high{0.0};
    double      low{0.0};
    double      close{0.0};
    double      vwap{0.0};
    double      volume{0.0};
    int64_t     trades{0};
    std::string interval_begin;
    std::optional<int32_t> interval;

    static OHLCData from_json(const json& j);
};

struct OHLCMessage {
    std::string channel;
    std::string type;
    std::vector<OHLCData> data;

    static OHLCMessage from_json(const json& j);
};

// ── 15. MARKET DATA - Instrument ─────────────────────────────────────────────

struct AssetInfo {
    std::string id;
    std::string status;
    std::optional<int32_t> precision;
    std::optional<int32_t> precision_display;
    std::optional<bool>    borrowable;
    std::optional<double>  collateral_value;
    std::optional<double>  margin_rate;
    std::optional<double>  multiplier;    // tokenised assets: the fixed conversion rate of the token
    std::optional<std::string> class_;    // wire name "class", a keyword: currency, tokenized_asset

    static AssetInfo from_json(const json& j);
};

struct InstrumentInfo {
    std::string symbol;
    std::string base;
    std::string quote;
    std::string status;
    double      qty_increment{0.0};
    double      qty_min{0.0};
    double      price_increment{0.0};
    double      cost_min{0.0};
    std::optional<double>  margin_initial;        // marginable pairs only: the initial margin requirement, in percent
    std::optional<int32_t> position_limit_long;
    std::optional<int32_t> position_limit_short;
    std::optional<bool>    has_index;
    std::optional<int32_t> cost_precision;
    std::optional<int32_t> qty_precision;
    std::optional<bool>    marginable;
    std::optional<int32_t> price_precision;
    std::optional<int32_t> ws_display_price_precision;

    static InstrumentInfo from_json(const json& j);
};

struct InstrumentMessage {
    std::string channel;
    std::string type;
    std::vector<AssetInfo>      assets;
    std::vector<InstrumentInfo> pairs;

    static InstrumentMessage from_json(const json& j);
};

// ── 16. USER DATA - Executions ────────────────────────────────────────────────

// One fee of a trade event.
struct ExecutionFee {
    std::string asset;
    double      qty{0.0};
};

// The template from which the secondary close orders are made when the primary order fills.
struct ExecutionContingent {
    std::optional<std::string> order_type;
    std::optional<double>      trigger_price;
    std::optional<std::string> trigger_price_type;   // static, pct, quote
    std::optional<double>      limit_price;
    std::optional<std::string> limit_price_type;     // static, pct, quote
};

// The price trigger of a triggered order type, and its status.
struct ExecutionTriggers {
    std::optional<std::string> reference;      // index, last
    std::optional<double>      price;
    std::optional<std::string> price_type;     // static, pct, quote
    std::optional<double>      actual_price;   // the effective trigger price now
    std::optional<double>      peak_price;     // trailing stops: the peak or trough
    std::optional<double>      last_price;     // on activation: the last price that triggered the order
    std::optional<std::string> status;         // triggered, untriggered
    std::optional<std::string> timestamp;      // on activation
};

// One execution report. The fields a report carries depend on its exec_type, so each is optional but the ones every report
// has; an enumeration is kept as the venue's string. `fee` and `fee_currency` are not fields of the venue: they are the sum
// of `fees` and the asset of its first element (the page: "the fees are expressed in the quote currency only"). The
// deprecated fields (cancel_reason, stop_price, trigger, triggered_price) are not read.
struct ExecutionData {
    std::string exec_id;
    std::string exec_type;
    std::string order_id;
    std::string symbol;
    std::string side;
    std::string order_type;
    double      order_qty{0.0};
    double      cum_qty{0.0};
    double      last_qty{0.0};
    double      last_price{0.0};
    double      avg_price{0.0};
    double      cost{0.0};
    std::string order_status;
    std::string timestamp;
    std::optional<std::string> cl_ord_id;
    std::optional<int64_t>     order_userref;
    std::optional<double>      fee;            // the sum of `fees`
    std::optional<std::string> fee_currency;   // the asset of the first element of `fees`
    std::optional<std::string> liquidity_ind;  // "m" (maker) / "t" (taker)
    std::optional<std::string> fee_ccy_pref;   // "fciq" (quote) / "fcib" (base)
    std::optional<double>      limit_price;
    std::optional<std::string> time_in_force;
    std::optional<bool>        post_only;
    std::optional<bool>        margin;
    std::optional<std::string> reason;
    std::optional<bool>                      amended;
    std::optional<double>                    cash_order_qty;
    std::optional<ExecutionContingent>       contingent;
    std::optional<double>                    cum_cost;
    std::optional<double>                    display_qty;
    std::optional<double>                    display_qty_remain;
    std::optional<std::string>               effective_time;
    std::optional<std::string>               expire_time;
    std::optional<std::string>               ext_ord_id;
    std::optional<std::string>               ext_exec_id;
    std::optional<std::vector<ExecutionFee>> fees;
    std::optional<double>                    fee_usd_equiv;
    std::optional<bool>                      liquidated;
    std::optional<bool>                      margin_borrow;
    std::optional<bool>                      no_mpp;
    std::optional<std::string>               ord_ref_id;
    std::optional<std::string>               position_status;   // opened, closing, closed
    std::optional<int32_t>                   ratecount;         // with ratecounter on the subscription
    std::optional<bool>                      reduce_only;
    std::optional<std::string>               sender_sub_id;
    std::optional<int64_t>                   trade_id;
    std::optional<ExecutionTriggers>         triggers;
    std::optional<std::string>               user;              // with users=all on the subscription

    static ExecutionData from_json(const json& j);
};

struct ExecutionsMessage {
    std::string channel;
    std::string type;
    std::vector<ExecutionData> data;
    std::optional<int64_t> sequence;

    static ExecutionsMessage from_json(const json& j);
};

// ── 17. USER DATA - Balances ──────────────────────────────────────────────────

// One wallet of an asset in a balances snapshot.
struct BalanceWallet {
    std::string type;          // spot, earn
    std::string id;            // main, flex, bonded, flexible, liquid, locked, closed
    double      balance{0.0};
};

// One asset of a snapshot, or one ledger transaction of an update. A snapshot entry has `wallets`; an update entry has the
// transaction's fields (`amount` to `user`). An enumeration is kept as the venue's string.
struct BalanceData {
    std::string asset;
    double      balance{0.0};
    std::optional<std::string>                asset_class;   // currency
    std::optional<std::vector<BalanceWallet>> wallets;
    std::optional<double>      amount;
    std::optional<double>      fee;
    std::optional<std::string> ledger_id;
    std::optional<std::string> ref_id;
    std::optional<std::string> timestamp;
    std::optional<std::string> type;          // deposit, withdrawal, trade, margin, adjustment, rollover, credit, transfer, ...
    std::optional<std::string> subtype;
    std::optional<std::string> category;
    std::optional<std::string> wallet_type;
    std::optional<std::string> wallet_id;
    std::optional<std::string> user;          // with users=all on the subscription

    static BalanceData from_json(const json& j);
};

struct BalancesMessage {
    std::string channel;
    std::string type;
    std::vector<BalanceData> data;
    std::optional<int64_t> sequence;

    static BalancesMessage from_json(const json& j);
};

// ── 18. ADMIN - Status / Heartbeat / Ping ────────────────────────────────────

// The status channel's message, flattened from its one data element.
struct StatusMessage {
    std::string channel;
    std::string type;
    std::string system;        // online, cancel_only, maintenance, post_only
    std::string version;
    std::optional<std::string>   api_version;
    std::optional<std::uint64_t> connection_id;   // the pages' example does not fit an int64_t
    std::vector<MaintenanceWindow> upcoming_maintenance;
    std::vector<Incident>          emergency;

    static StatusMessage from_json(const json& j);
};

struct PingRequest : TypedWsRequest<PongMessage> {
    json to_json() const;
};

struct PongMessage {
    std::string method;
    std::optional<int64_t> req_id;

    static PongMessage from_json(const json& j);
};

// ── Message Dispatcher ────────────────────────────────────────────────────────

enum class MessageKind : std::uint8_t {
    AddOrderResponse,
    AmendOrderResponse,
    CancelOrderResponse,
    CancelAllResponse,
    CancelAllOrdersAfterResponse,
    BatchAddResponse,
    BatchCancelResponse,
    EditOrderResponse,
    SubscribeResponse,
    UnsubscribeResponse,
    Pong,
    Ticker,
    Book,
    Level3,
    OHLC,
    Trade,
    Instrument,
    Executions,
    Balances,
    Status,
    Heartbeat,
    Unknown
};

MessageKind identify_message(const json& j);

// ── Per-channel typed subscribe request aliases ───────────────────────────────

using TickerSubscribeRequest     = TypedSubscribeRequest<TickerMessage,     SubscribeChannel::Ticker>;
using BookSubscribeRequest       = TypedSubscribeRequest<BookMessage,       SubscribeChannel::Book>;
using BookTextSubscribeRequest   = TypedSubscribeRequest<BookTextMessage,   SubscribeChannel::Book>;
using Level3SubscribeRequest     = TypedSubscribeRequest<Level3Message,     SubscribeChannel::Level3>;
using Level3TextSubscribeRequest = TypedSubscribeRequest<Level3TextMessage, SubscribeChannel::Level3>;
using TradeSubscribeRequest      = TypedSubscribeRequest<TradeMessage,      SubscribeChannel::Trade>;
using OHLCSubscribeRequest       = TypedSubscribeRequest<OHLCMessage,       SubscribeChannel::OHLC>;
using InstrumentSubscribeRequest = TypedSubscribeRequest<InstrumentMessage, SubscribeChannel::Instrument>;
using ExecutionsSubscribeRequest = TypedSubscribeRequest<ExecutionsMessage,  SubscribeChannel::Executions>;
using BalancesSubscribeRequest   = TypedSubscribeRequest<BalancesMessage,   SubscribeChannel::Balances>;

// ── Kraken frame descriptor ───────────────────────────────────────────────────

exchange::ws::FrameDescriptor kraken_frame_descriptor(const json& j);

} // namespace exchange::kraken::ws

#include "exchange/kraken/ws_api.inl"
