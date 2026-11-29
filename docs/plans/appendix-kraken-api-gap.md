# Appendix: the Kraken API as documented, against the typed API

The measurement behind [plan kraken-api-as-documented](kraken-api-as-documented.md). Each row names a typed request, response or
message of `exchange::kraken` and what Kraken documents for it that the type cannot send or does not read, at `1696513` (v2.2.1).
A step of the plan is done when the rows it names read "—", or name only what the plan's decisions leave out.

## Sources

- **REST:** Kraken's Spot REST OpenAPI document, `https://docs.kraken.com/openapi/spot-rest.yaml` (`info.version` 1.1.0, 78 paths),
  downloaded 2026-11-29. It is the source of the pages under `docs.kraken.com/api-reference/`. The authentication guide
  (`docs.kraken.com/exchange/guides/rest/authentication.md`) adds `otp`, which no request body of the document lists.
- **WebSocket:** the 19 Spot WebSocket v2 reference pages (`docs.kraken.com/exchange/api-reference/spot-websocket-v2/<page>`, each
  also served as Markdown at `<page>.md`), downloaded 2026-11-29: `add_order`, `amend_order`, `cancel_order`, `cancel_all`,
  `cancel_after`, `batch_add`, `batch_cancel`, `edit_order`, `ping`, and the channels `ticker`, `book`, `level3`, `ohlc`, `trade`,
  `instrument`, `executions`, `balances`, `status`, `heartbeat`.
- **A second reading** where a page and the code disagree on a shape: the request and response examples on the same page, and
  Kraken's Go SDK (`github.com/krakenfx/api-go`, `pkg/spot/rest.go`), which signs `req.URL.RequestURI()`, the path with its query.

## How it was measured

Scratch scripts, not committed: for REST, each documented parameter of an endpoint against the keys its `build()` writes, and each
property of a documented response object against the keys its `from_json` reads; for WebSocket, the field tree of each page
(read from the page's compiled MDX) against the keys each `to_json` writes and each `from_json` reads. A name counts as handled
when the function that owns that object uses it. Every row below was then read against the source by hand, and the findings
under **Shapes and formats** were found that way: a script that matches names does not see a key sent in the wrong place or
written with six decimals.

Subscribes and unsubscribes were sent to Kraken's public WebSocket (`wss://ws.kraken.com/v2`, 2026-11-29) by a scratch script;
what Kraken answered is under F21 and F26.

## REST requests

Documented parameters that the request type cannot send (`(query)`: in the URL; the rest are in the body). "Deprecated, sent":
the type sends a parameter that Kraken marks deprecated. `otp` (every private request, from the authentication guide) is not
repeated in each row.

| Request | Endpoint | Documented, not sendable | Deprecated, sent | Sent, not documented |
|---|---|---|---|---|
| `GetServerTimeRequest` | `/public/Time` | — | — | — |
| `GetSystemStatusRequest` | `/public/SystemStatus` | — | — | — |
| `GetAssetInfoRequest` | `/public/Assets` | `assetVersion` (query, integer 1) | — | — |
| `GetAssetPairsRequest` | `/public/AssetPairs` | `assetVersion` (query, integer 1), `aclass_base` (query, currency/tokenized_asset), `country_code` (query, string), `execution_venue` (query, international/bitnomial_exchange, a comma list) | — | — |
| `GetTickerRequest` | `/public/Ticker` | `assetVersion` (query), `asset_class` (query, tokenized_asset/forex) | — | — |
| `GetOHLCRequest` | `/public/OHLC` | `assetVersion` (query), `asset_class` (query, tokenized_asset) | — | — |
| `GetOrderBookRequest` | `/public/Depth` | `assetVersion` (query), `asset_class` (query, tokenized_asset) | — | — |
| `GetRecentTradesRequest` | `/public/Trades` | `assetVersion` (query), `asset_class` (query, tokenized_asset) | — | — |
| `GetAccountBalanceRequest` | `/private/Balance` | `account_id` (query), `rebase_multiplier` (rebased/base) | — | — |
| `GetExtendedBalanceRequest` | `/private/BalanceEx` | `account_id` (query), `rebase_multiplier` | — | — |
| `GetTradeBalanceRequest` | `/private/TradeBalance` | `account_id` (query), `rebase_multiplier` | — | — |
| `GetOpenOrdersRequest` | `/private/OpenOrders` | `account_id` (query), `cl_ord_id`, `consolidate_taker` (bool), `with_cursor` (bool), `limit` (integer), `cursor` (string), `rebase_multiplier` | — | — |
| `GetClosedOrdersRequest` | `/private/ClosedOrders` | `account_id` (query), `cl_ord_id`, `with_cursor`, `cursor`, `consolidate_taker`, `without_count` (bool), `rebase_multiplier` | `ofs` | — |
| `QueryOrdersRequest` | `/private/QueryOrders` | `account_id` (query), `userref` (integer), `cl_ord_id`, `consolidate_taker`, `rebase_multiplier` | — | — |
| `GetTradesHistoryRequest` | `/private/TradesHistory` | `account_id` (query), `without_count`, `consolidate_taker`, `ledgers` (bool), `rebase_multiplier`, `aclass` (forex/equity_pair/futures_contract/synthetic_pair/external_pair), `pair`, `limit`, `with_cursor`, `cursor` | `ofs` | — |
| `QueryTradesRequest` | `/private/QueryTrades` | `account_id` (query), `ledgers`, `rebase_multiplier` | — | — |
| `GetOpenPositionsRequest` | `/private/OpenPositions` | `account_id` (query), `rebase_multiplier` | — | — |
| `GetLedgersRequest` | `/private/Ledgers` | `account_id` (query), `with_cursor`, `cursor`, `without_count`, `rebase_multiplier`; the `{asset, aclass}` list form of `asset` | `aclass`, `ofs` | — |
| `QueryLedgersRequest` | `/private/QueryLedgers` | `account_id` (query), `rebase_multiplier` | `trades` | — |
| `AddOrderRequest` | `/private/AddOrder` | `asset_class` (tokenized_asset), `price2`, `trigger` (index/last), `reduce_only`, `stptype` (cancel-newest/cancel-oldest/cancel-both), `starttm`, `broker`; and see F2 to F4 | — | — |
| `AddOrderBatchRequest` | `/private/AddOrderBatch` | `asset_class`, `broker`; per order `displayvol`, `price2`, `trigger`, `leverage`, `reduce_only`, `stptype`, `oflags`, `timeinforce`, `starttm`, `expiretm` (F5) | — | — |
| `EditOrderRequest` | `/private/EditOrder` | `asset_class`, `cancel_response` (bool) | — | `cl_ord_id` (F11) |
| `AmendOrderRequest` | `/private/AmendOrder` | `pair`, `post_only` (bool) | — | — |
| `CancelOrderRequest` | `/private/CancelOrder` | `cl_ord_id` | — | — |
| `CancelAllOrdersRequest` | `/private/CancelAll` | — | — | — |
| `CancelAllOrdersAfterRequest` | `/private/CancelAllOrdersAfter` | — | — | — |
| `CancelOrderBatchRequest` | `/private/CancelOrderBatch` | `cl_ord_ids`; `orders` has another shape (F6) | — | — |
| `GetWebSocketsTokenRequest` | `/private/GetWebSocketsToken` | — | — | — |
| `GetDepositMethodsRequest` | `/private/DepositMethods` | `aclass` (currency/tokenized_asset), `rebase_multiplier` | — | — |
| `GetDepositAddressesRequest` | `/private/DepositAddresses` | `aclass`, `amount` | — | — |
| `WithdrawRequest` | `/private/Withdraw` | `aclass`, `rebase_multiplier` | — | — |
| `CancelWithdrawalRequest` | `/private/WithdrawCancel` | — | — | — |
| `CreateSubaccountRequest` | `/private/CreateSubaccount` | — | — | — |
| `AllocateEarnRequest` | `/private/Earn/Allocate` | — | — | — |
| `DeallocateEarnRequest` | `/private/Earn/Deallocate` | — | — | — |

81 parameters in 26 of the 35 requests, ten more in each order of `AddOrderBatch`, and `otp` in all 27 private requests.

## REST responses

Documented fields that the result type does not read (`?`: documented as nullable). A positional array (a ticker's `a`, a trade,
a candle, a book level) counts each documented position as a field; the scripts read names only, so these were read by hand. A
row is omitted when its type reads every documented field: `ServerTime`, the OHLC candles and book levels,
`AccountBalanceResult`, `ExtendedBalance`, `AddOrderResult`, `AddOrderBatchResult`, `AmendOrderResult`, `CancelOrderResult`,
`CancelAllAfterResult`, `CancelOrderBatchResult`, `WebSocketsTokenResult`, `WithdrawResult` and the three `bool` results.

| Type | Read from | Documented, not read | Read as non-null, documented nullable | Deprecated, kept |
|---|---|---|---|---|
| `SystemStatus` | `/public/SystemStatus` | `upcoming_maintenance[]` (`event_id`, `title`, `expected_start_utc`, `expected_end_utc`, `time_to_start_s`, `phase`, `affected_services[]`, `order_submission`, `recommended_action`, `cancel_before_utc`, `source_url`), `emergency[]` (`event_id`, `title`, `incident_status`, `impact`, `affected_services[]`, `started_at_utc`, `next_steps[]` of `applies_to[]`, `type`, `expected_at_utc`, and `source_url`) | — | — |
| `TickerInfo` | `/public/Ticker` | the whole-lot and lot volumes of `a` and `b`, and the lot volume of `c`: five positions | — | — |
| `PublicTrade` | `/public/Trades` | `trade_id`, the seventh position | — | — |
| `AssetInfo` | `/public/Assets` | `collateral_value`, `margin_rate`, `status` | — | — |
| `AssetPairInfo` | `/public/AssetPairs` | `aclass_base`, `aclass_quote`, `execution_venue`, `cost_decimals`, `lot_multiplier`, `leverage_buy[]`, `leverage_sell[]`, `fee_volume_currency`, `margin_call`, `margin_stop`, `tick_size`, `status`, `long_position_limit`, `short_position_limit` | — | `fees`, `fees_maker` (members that nothing fills, F10) |
| `TradeBalance` | `/private/TradeBalance` | `mfo`, `uv` | `ml` (F8) | — |
| `OrderInfo` | the order objects of `/private/OpenOrders`, `ClosedOrders`, `QueryOrders` | `refid`?, `cl_ord_id`?, `time_in_force` (gtc/ioc/gtd/fok), `displayvol`, `displayvolremain`, `ext_ord_id`, `link_id`, `reduce_only`, `trigger` (last/index), `margin`, `sender_sub_id`? | `userref` (F8) | — |
| `OrderDescription` | the same, `descr` | `aclass` | — | — |
| `OpenOrdersResult`, `ClosedOrdersResult`, `TradesHistoryResult`, `LedgersResult` | their endpoints | `cursor`? with `next`? | `LedgersResult::count` (F8) | — |
| `TradeInfo` | the trade objects of `/private/TradesHistory`, `QueryTrades` | `postxid`, `leverage`, `ledgers[]`, `trade_id`, `maker`, `aclass`, `ext_exec_id`, `tradeordertype`, `trades[]` | — | — |
| `PositionInfo` | `/private/OpenPositions` | `class`, `posstatus` | — | — |
| `LedgerEntry` | `/private/QueryLedgers` | `amount_token` (the `Ledgers` objects have none) | — | — |
| `EditOrderResult` | `/private/EditOrder` | `status`, `volume`, `price`, `price2`, `orders_cancelled`, `error_message`, `newuserref`, `olduserref` | — | — |
| `CancelAllResult` | `/private/CancelAll` | `pending` | — | — |
| `DepositMethod` | `/private/DepositMethods` | `fee-percentage`, `address-setup-fee`, `minimum` | — | — |
| `DepositAddress` | `/private/DepositAddresses` | `tag` | — | — |

90 fields in 19 types (a list and each of its fields count one each), and 3 nullable fields read as if they were not.

## WebSocket methods

| Method | Type | Request: documented, not sendable | Request: sent, not documented | Response: documented, not read | Response: read, not documented |
|---|---|---|---|---|---|
| `add_order` | `AddOrderRequest` | `time_in_force` `fok` (F24) | — | — | — |
| `amend_order` | `AmendOrderRequest` | `trigger_price`, `trigger_price_type`, `symbol` | `triggers` (F19) | `amend_id` | — |
| `cancel_order` | `CancelOrderRequest` | `order_userref` (a list of integers) | — | `order_id`, `cl_ord_id`, `warnings` of the one documented result (F16) | `orders_cancelled[]` (F16) |
| `cancel_all` | `CancelAllRequest` | — | — | `warnings` | — |
| `cancel_all_orders_after` (page `cancel_after`) | `CancelOnDisconnectRequest` | the method name (F13) | the method name `cancel_after` (F13) | `currentTime`, `triggerTime` | `current_time`, `trigger_time` (F13) |
| `batch_add` | `BatchAddRequest` | `fok` per order (F24) | `symbol`, and `deadline` and `validate` when set, in each order (F20) | `result[]` with `order_id`, `cl_ord_id`, `order_userref`, `warnings` (F15) | `result.orders`, and `success` and `error` per order (F15) |
| `batch_cancel` | `BatchCancelRequest` | `orders` (required) | `order_id` (F14) | `count`, `warnings` | `orders_cancelled` (F14) |
| `edit_order` | `EditOrderRequest` | `symbol` (required; `order_id` is required too, and optional in the type), `fee_preference`, `order_userref`, `reduce_only`, `validate` | `cl_ord_id`, `new_cl_ord_id` (F18) | — | `cl_ord_id` (F18) |
| `ping` | `PingRequest` | — | — | — | — |

## WebSocket channels

The subscribe request is one type, `SubscribeRequest`, for every channel; its acknowledgement is `SubscribeResponse`, which reads
`channel` and `symbol`; `TypedSubscribeRequest::unsubscribe_json` sends `channel`, `symbol` and `token`.

| Channel | Subscribe: documented, not sendable | Ack: documented, not read | Unsubscribe: documented, not sent | Message: documented, not read | Message: read, not documented or deprecated |
|---|---|---|---|---|---|
| `ticker` | `event_trigger` (bbo/trades) | `snapshot`, `warnings` | `event_trigger` (F21) | `timestamp` | — |
| `book` | — | `depth`, `snapshot`, `warnings` | `depth` (F21) | `timestamp` | — |
| `level3` | — | `depth`, `snapshot`, `warnings` | `depth` | no typed message (F25): `symbol`, `checksum`, `timestamp`, and `bids[]`, `asks[]` of `event` (updates), `order_id`, `limit_price`, `order_qty`, `timestamp` | — |
| `ohlc` | — | `snapshot`, `interval`, `warnings` | `interval` (F21) | — | `timestamp` (deprecated: `interval_begin`) |
| `trade` | — | `snapshot`, `warnings` | — | — | — |
| `instrument` | `include_tokenized_assets` (bool), `execution_venue` (international/bitnomial-exchange) | `snapshot`, `warnings` | — | assets: `multiplier`, `class`; pairs: `marginable`, `price_precision`, `ws_display_price_precision`; and `margin_initial` is a float read into `int32_t` (F22) | — |
| `executions` | `snap_orders`, `snap_trades`, `order_status`, `rebased`, `ratecounter`, `users` (all) | `snap_orders`, `snap_trades`, `maxratecount`, `warnings` | — | `amended`, `cash_order_qty`, `contingent` (`order_type`, `trigger_price`, `trigger_price_type`, `limit_price`, `limit_price_type`), `cum_cost`, `display_qty`, `display_qty_remain`, `effective_time`, `expire_time`, `ext_ord_id`, `ext_exec_id`, `fees[]` as a list, `fee_usd_equiv`, `liquidated`, `margin_borrow`, `no_mpp`, `ord_ref_id`, `position_status`, `ratecount`, `reduce_only`, `sender_sub_id`, `trade_id`, `triggers` (`reference`, `price`, `price_type`, `actual_price`, `peak_price`, `last_price`, `status`, `timestamp`), `user`, and `sequence` on the message | `leaves_qty`, and the `fee` and `fee_currency` fallback (F23); the subscribe request offers deprecated `snapshot_trades` and `snapshot` (#66) |
| `balances` | `rebased`, `users` | `snapshot`, `warnings` | — | snapshot: `asset_class`, `wallets[]` (`balance`, `type`, `id`); update: `asset_class`, `amount`, `fee`, `ledger_id`, `ref_id`, `timestamp`, `type`, `subtype`, `category`, `wallet_type`, `wallet_id`, `user`; `sequence` on the message | `hold_trade` (F23) |
| `status` | — | — | — | `api_version`, `connection_id`, `upcoming_maintenance[]`, `emergency[]` (the fields of the REST `SystemStatus` row) | — |
| `heartbeat` | — | — | — | — | — |

## Shapes and formats

Findings that a missing name does not describe. Each was read in the source and on the page named.

| | Where | What the code does | What Kraken documents |
|---|---|---|---|
| F1 | REST `apply_order_params_to_rest`, `AddOrderBatchRequest`, `EditOrderRequest`, `AmendOrderRequest` | Sizes and prices go through `std::to_string(double)`, which prints six decimals: measured, `1e-08` is sent as `"0.000000"` and `0.12345678` as `"0.123457"`; `start` and `end` go out as `"1695728276.000000"` | Decimal strings; `CLAUDE.md`: a price or size sent as text is an exact decimal from `TickPrice` |
| F2 | REST `apply_order_params_to_rest` | `margin = true` sends `leverage=5` | `leverage` is "amount of leverage desired"; WebSocket's `margin` is "the maximum leverage for the pair (maximum is leverage of 5)" |
| F3 | REST `apply_order_params_to_rest` | A triggered order's `price` is overwritten by the trigger price, and `price2` is never sent, so a stop-loss-limit loses its limit | `price` is the trigger and `price2` the limit for the `*-limit` types; either may be relative (`+`, `-`, `#`, a `%` suffix), and a trailing stop must be |
| F4 | REST `apply_order_params_to_rest` | Drops `reduce_only`, `effective_time`, `fee_preference`, `stp_type`, `cash_order_qty`, `limit_price_type`, `triggers.reference`, `triggers.price_type` and `sender_sub_id` without a word, and writes `oflags` once (`post`), where several flags are a comma list | `reduce_only`, `starttm`, `oflags` (`post`, `fcib`, `fciq`, `viqc`), `stptype`, `trigger` |
| F5 | REST `AddOrderBatchRequest::build` | Sends `ordertype`, `type`, `volume`, `price`, `cl_ord_id`, `userref` per order | Sixteen per-order fields |
| F6 | REST `CancelOrderBatchRequest::build` | `"orders": ["O1", "O2"]` | `orders` is a list of `{"txid": …}`, and `cl_ord_ids` a list of `{"cl_ord_id": …}` |
| F7 | `kraken_tif_to_string`, `kraken_tif_from_string` | Write `gtc`/`gtd`/`ioc`, throw on FOK in both directions, and read lower case only; a comment says that Kraken has no fill-or-kill | REST requests `GTC`/`IOC`/`GTD`/`FOK`; REST orders answer `gtc`/`ioc`/`gtd`/`fok`; WebSocket requests `gtc`/`gtd`/`ioc`/`fok`; `executions` answers `GTC`/`GTD`/`IOC`/`FOK` |
| F8 | `OrderInfo::from_json`, `TradeBalance::from_json`, `LedgersResult::from_json` | `userref`, `ml` and `count` are read with `get<>()`, which throws `type_error` on `null`, losing the whole response | All three are nullable (`count` is `null` with `without_count`) |
| F9 | REST `GetClosedOrdersRequest`, `GetTradesHistoryRequest`, `GetLedgersRequest` | `start` and `end` are `double` | "Starting unix timestamp or order tx ID of results" |
| F10 | REST `AssetPairInfo` | `fees` and `fees_maker` are declared and nothing fills them | Both deprecated |
| F11 | REST `EditOrderRequest` | Sends `cl_ord_id` | EditOrder documents no `cl_ord_id` |
| F12 | `KrakenAuth::sign` | Signs `req.path` | A request with a query (`account_id`) is signed over the path and its query: Kraken's Go SDK signs `URL.RequestURI()` |
| F13 | WS `CancelOnDisconnectRequest`, `identify_message` | `"method": "cancel_after"`, and the response keys `current_time` and `trigger_time` | `"method": "cancel_all_orders_after"` in the request and the response, with `currentTime` and `triggerTime`. Kraken documents cancel-on-disconnect as a FIX feature |
| F14 | WS `BatchCancelRequest`, `BatchCancelResponse` | `"order_id": [...]`; reads `result.orders_cancelled` | `"orders": [...]` (required: Kraken `order_id`s or `order_userref`s, as strings) and `cl_ord_id`; the result is `{"count": 3}` |
| F15 | WS `BatchAddResponse` | Reads `result.orders[]`, each with `success` and `error` | `result` is the list itself: `[{"order_id": …, "order_userref": 1}, …]` |
| F16 | WS `CancelOrderResponse` | Reads `result.orders_cancelled[]` | `result` is one object, and "when cancelling multiple orders, there will be a stream of individual order responses"; the client (`common/ws_client.cpp`) resolves a request with its first answer and drops the rest |
| F17 | WS `CancelOrderRequest` | Sends `order_id` and `cl_ord_id` together when both are set | Each "cannot be combined with" the others |
| F18 | WS `EditOrderRequest`, `EditOrderResponse` | Optional `order_id`, no `symbol`; sends `cl_ord_id` and `new_cl_ord_id`; reads `cl_ord_id` | `order_id` and `symbol` required; neither `cl_ord_id` nor `new_cl_ord_id` exists |
| F19 | WS `AmendOrderRequest` | Sends a `triggers` object | `trigger_price` and `trigger_price_type` |
| F20 | WS `BatchAddRequest` (`OrderParams::to_json`) | Each order carries `symbol` (`tests/example_checks/kraken_example_ws_frames.txt` shows it), and `deadline` and `validate` when set | `symbol`, `deadline` and `validate` are at the top level only |
| F21 | `TypedSubscribeRequest::unsubscribe_json` | Sends `channel`, `symbol`, `token` | Measured live: after `book` at depth 25, an unsubscribe without `depth` is answered `"Subscription with depth 10 not Found BTC/USD"`; `ohlc` at interval 5 without `interval`, and `ticker` with `event_trigger` `bbo` without it, are answered `"Subscription Not Found"`; each succeeds with the parameter. So `SubscriptionHandle::cancel()` fails for every book depth but 10 and every OHLC interval but the default |
| F22 | WS `InstrumentInfo::margin_initial` | `int32_t` | A float ("initial margin requirement, in percent") |
| F23 | WS `ExecutionData`, `BalanceData` | Read `leaves_qty`, a singular `fee` and `fee_currency`, and `hold_trade` | None is documented; balances carry `wallets[]` |
| F24 | WS `AddOrderRequest`, `OrderParams` | FOK throws (F7) | `fok`: "available for `limit` orders only" |
| F25 | WS level3 | `SubscribeChannel::Level3` and `MessageKind::Level3` exist; no message type and no `TypedSubscribeRequest` alias | A snapshot and updates of individual orders, with a CRC32 checksum |
| F26 | WS `SubscribeResponse` | Drops `warnings` | Measured live: the `ohlc` ack carries `"warnings":["timestamp is deprecated, use interval_begin"]` and the `instrument` ack `"warnings":["tick_size is deprecated, use price_increment"]` |
| F27 | `tests/unit/ws_client_example_json.hpp` | The method responses and the `executions` and `balances` frames are synthetic (its header says so) and were written to the code's shapes | So the tests of F13 to F16 and F23 pass |

## Endpoints the library has no request for

46 of the 81 operations of the OpenAPI document. A new request type changes no existing type, so these are not a major release's
work (plan decision D7).

| Tag | Count | Operations |
|---|---|---|
| Account Data | 9 | `CreditLines`, `OrderAmends`, `TradeVolume`, `AddExport`, `ExportStatus`, `RetrieveExport`, `RemoveExport`, `GetApiKeyInfo`, `ListWalletAccounts` |
| Algo Trading | 5 | `AddStrategy`, `CancelStrategy`, `GetOpenStrategies`, `QueryStrategies`, `GetClosedStrategies` |
| Earn | 4 | `Earn/AllocateStatus`, `Earn/DeallocateStatus`, `Earn/Strategies`, `Earn/Allocations` |
| Funding | 6 | `DepositStatus`, `WithdrawMethods`, `WithdrawAddresses`, `WithdrawInfo`, `WithdrawStatus`, `WalletTransfer`: all deprecated |
| Market Data | 4 | `MaintenanceSchedule`, `GroupedBook`, `Spread`, and the private `Level3` |
| Subaccounts | 1 | `AccountTransfer` |
| Transparency | 2 | `PreTrade`, `PostTrade` |
| funding-beta | 15 | the `/funding/v1` and `/funding/v2` operations (fees, addresses, deposits, withdrawals, methods, networks, limits) |
