# The Kraken API as documented: every typed request, response and message held to Kraken's docs, released as v3.0.0

**Status:** Approved as written (2026-11-29), so D1 to D8 stand at their defaults. **Done (2026-11-29).** The milestone's eight
issues are closed, and so is the milestone. Of #83, #84, #85 and #86, which the work opened outside it, #83 and #84 are open.
Released in [v3.0.0](https://github.com/tomlin256/cryptocogs/releases/tag/v3.0.0) (2026-11-29).

Closes [#66](https://github.com/tomlin256/cryptocogs/issues/66), [#67](https://github.com/tomlin256/cryptocogs/issues/67), and
[#77](https://github.com/tomlin256/cryptocogs/issues/77), [#78](https://github.com/tomlin256/cryptocogs/issues/78),
[#79](https://github.com/tomlin256/cryptocogs/issues/79), [#80](https://github.com/tomlin256/cryptocogs/issues/80),
[#81](https://github.com/tomlin256/cryptocogs/issues/81) and [#82](https://github.com/tomlin256/cryptocogs/issues/82), which Step 0
opened in this milestone, one for each step that #66 and #67 do not cover.

**Milestone:** [Kraken API as documented (major release)](https://github.com/tomlin256/cryptocogs/milestone/6): "The typed Kraken
requests and responses cover what the venue documents, and use its current parameter names where it has deprecated the old ones.
Each addition changes the layout of a public type, which is a major release, so they are meant to ship together." Its two issues
are a small part of what that sentence covers. Rob chose the whole API for this major (2026-11-29), over the two issues alone and
over two areas.

**The measurement:** [appendix kraken-api-gap](appendix-kraken-api-gap.md), one row per type, and the findings F1 to F27.
**Not here:** the 46 documented operations the library has no request for (D7); a common WebSocket client that delivers several
answers to one request (D4); Kraken's FIX, Futures and WebSocket v1 APIs; the other three venues.

## Problem

Measured at `1696513` (v2.2.1) against Kraken's docs as downloaded on 2026-11-29: the Spot REST OpenAPI document
(`openapi/spot-rest.yaml`, version 1.1.0) and the 19 Spot WebSocket v2 reference pages.

| Area | Types | Documented, and not covered by the type | Found by reading, not by name |
|---|---|---|---|
| REST requests | 35 | 81 parameters in 26 requests, 10 per order of `AddOrderBatch`, `otp` on all 27 private requests; 5 deprecated parameters offered | F1 to F6, F9, F11, F12 |
| REST responses | 34 results and the objects in them | 90 fields in 19 types; 3 nullable fields read as non-null; 2 deprecated members that nothing fills | F8, F10 |
| WebSocket methods | 9 | 23 parameters and fields, and `fok`; 16 names sent or read that the pages do not have | F13 to F20, F24 |
| WebSocket channels | 10 | 11 subscribe parameters, 8 acknowledgement fields, 4 unsubscribe parameters, about 100 message fields; `level3` has no message type | F21 to F23, F25, F26 |

The names alone undersell it. Some of what the library sends today is wrong, and three of these were measured:

- **Sizes and prices sent as text have six decimals** (F1). `std::to_string(double)` prints `%f`: a REST order for `0.12345678`
  BTC is sent as `volume=0.123457`, and one for `0.00000001` as `0.000000`. `CLAUDE.md` already says that a price or size sent as
  text is an exact decimal from `TickPrice`; the REST order, amend and edit requests predate that rule.
- **A subscription with a non-default depth, interval or trigger cannot be cancelled** (F21). `SubscriptionHandle::cancel()` sends
  `channel`, `symbol` and `token`. Sent to Kraken's public WebSocket: an unsubscribe without `depth` after a book subscription at
  depth 25 is answered `"Subscription with depth 10 not Found BTC/USD"`, and the same for an OHLC interval of 5 and a ticker on
  `bbo`; each succeeds with the parameter.
- **Kraken's warnings are dropped** (F26). The OHLC acknowledgement says `"warnings":["timestamp is deprecated, use
  interval_begin"]`, and `OHLCData` reads `timestamp`; the instrument acknowledgement says `tick_size` is deprecated.
  `SubscribeResponse` reads `channel` and `symbol` only.

And four WebSocket methods do not have the shape their pages document: the dead man's switch sends `"method":"cancel_after"`
where the method is `cancel_all_orders_after` (F13), `batch_cancel` sends `order_id` where the key is `orders` (F14), and the
answers of `batch_add` and `cancel_order` are read from keys that the documented answers do not have (F15, F16). Their tests pass
because the fixtures are synthetic and were written to the code (F27). The REST order request loses a stop-limit's limit price,
sends a leverage of 5 for any margin order, and drops nine order fields without a word (F2 to F4).

### What the two issues say, and what holds (`1696513`)

- **#66.** `SubscribeRequest` has `snapshot` and `snapshot_trades` and no `snap_orders` or `snap_trades`
  (`include/exchange/kraken/ws_api.hpp:278`, `src/kraken/ws_api.cpp:319`): holds. The executions page lists, besides the two, four
  more parameters the type cannot send (`order_status`, `rebased`, `ratecounter`, `users`) and four acknowledgement fields. The
  contradiction #66 names holds too: the page gives `snap_trades` "Default: false", and its *Snapshot / Update* section says "By
  default, the snapshot response contains all open orders and latest 50 trades". A private subscription cannot be made from here, so
  the header comment names the contradiction (R8).
- **#67.** `GetClosedOrdersRequest` and `QueryOrdersRequest` have no `cl_ord_id`, and `OrderInfo::from_json`
  (`src/kraken/types.cpp:235`) does not read it: holds. `GetOpenOrdersRequest` lacks it as well, and the three requests lack eight
  more parameters (the appendix); `OrderInfo` lacks ten more fields, and reads the nullable `userref` with `get<int64_t>()`, which
  throws on `null` (F8).

### What I checked (2026-11-29, `1696513`)

- **The docs.** The OpenAPI document and the Markdown of each WebSocket page, downloaded into a scratch directory; Kraken's
  authentication guide for `otp` and the signature; Kraken's Go SDK for how a request with a query is signed (F12).
- **The comparison.** Scratch scripts compared each documented name with the keys each `build()` and `to_json()` writes and each
  `from_json()` reads; each row was then read in the source, which is how F1 to F27 were found. The live answers of F21 and F26
  came from two runs of a scratch script on `wss://ws.kraken.com/v2`. The scripts stay in the scratch directory: each step runs them
  again and records that its rows read "—".
- **What the tests hold.** `tests/unit/ws_client_example_json.hpp` says that its method responses and its `executions` and
  `balances` frames are synthetic; they have the code's shapes (F27). No test reads an `OrderInfo` (a benchmark builds one): the
  REST response tests cover the envelope, the time, the ticker, balances, add order, the token, earn, cancel and two enum
  converters; the request tests check paths, queries and two bodies.
- **Green at the start.** `debug-macos-arm64`: up to date, **602 of 602** (7.6 s with `-j8`).
- **Environment.** Docker Desktop is running (29.6.2); 38 GB of disk are free; `CLAUDE.md` is 19918 bytes of 21000.

## How an addition is made

Rules for every step, so that a step's work is the rows of its tables and not a fresh design each time.

- **R1. Names.** A new member has its wire name. A member that already exists keeps its name (`pairs` for `pair`, `txids` for
  `txid`, `order_ids` for `order_id`), and a new list member of that kind follows it (`cl_ord_ids`). A wire name that is not an
  identifier gets the nearest one (`close[ordertype]` is `close.ordertype`; `fee-percentage` is `fee_percentage`).
- **R2. Optional unless required.** A member is `std::optional<T>` unless its page marks it required, and is not written when unset
  (`docs/agent-add-exchange.md` §4). A required member is a plain member, so a request without it does not compile to a frame the
  venue refuses.
- **R3. Request types.** `bool`; `int32_t` or `int64_t` as documented; `std::string` for identifiers, free text and timestamps; an
  `enum class E : std::uint8_t` with `{}` initialisers and a `to_string` for a documented closed set (`CLAUDE.md`, *Coding
  conventions*); `TickPrice` for a size or price sent as text, and for REST prices a `RestPrice` (D3), which adds the documented
  relative forms.
- **R4. Response types.** The representation the type already uses for a field of the same kind: in REST, numbers in strings to
  `double` through `std::stod`, enumerations through the Kraken converters; in `ExecutionData`, `std::string` for enumerations, as
  its seven existing ones are (`exec_type`, `side`, `order_type`, `order_status`, `liquidity_ind`, `fee_ccy_pref`,
  `time_in_force`). A documented-nullable field is `std::optional` and `null` reads as unset, through one helper per
  JSON kind in `src/kraken/` that no header declares.
- **R5. One converter per spelling.** Where the docs spell a value differently by transport or direction (F7: time in force; the
  self-trade-prevention values `cancel_newest` in WebSocket and `cancel-newest` in REST; `execution_venue` with a hyphen in WebSocket
  and an underscore in REST), each spelling has its own converter, and each is tested against its page.
- **R6. Refuse what the docs forbid.** A combination the docs forbid (F17) or a deprecated name on a channel where it is deprecated
  (`snapshot` on `executions`) is a `std::invalid_argument` from `to_json()` or `build()` that names the field and what to use
  instead; nothing is sent.
- **R7. Tests from the pages.** A request is tested against the request example on its page (the JSON, quoted, with the page named),
  a response or message against the response examples there; the synthetic fixtures of F27 are replaced by them, and a public
  channel or endpoint is also tested against a live capture where Steps 1, 2 and 6 make one. Every new member has a set and an unset
  case; every removed member a `requires`-expression test that it is gone, so that it cannot come back by accident.
- **R8. Comments say the wire.** The comment at the top of each touched header says what its types send and read and which page
  each came from, and names where the docs contradict themselves (#66's default, F7's spellings).

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. Deprecated names leave the typed API.** *Default:* removed in this major, each with its replacement added in the same step:
  `SubscribeRequest::snapshot_trades` (`snap_trades`); `ofs` on `GetClosedOrdersRequest`, `GetTradesHistoryRequest` and
  `GetLedgersRequest` (`with_cursor`, `cursor`, and `cursor` on their results); `GetLedgersRequest::aclass` (the `{asset, aclass}`
  list form of `asset`, which needs a JSON body, as `AddOrderBatch` and `CancelOrderBatch` send); `QueryLedgersRequest::trades`
  ("deprecated, do not rely on this parameter", no replacement); `AssetPairInfo::fees` and `fees_maker` (F10); `OHLCData::timestamp`
  (`interval_begin`, which it reads already). `SubscribeRequest::snapshot` stays, because the seven other channels document it, and
  R6 refuses it on `executions`. *Alternative:* keep each as a `[[deprecated]]` member until the next major. Our targets compile
  with `-Werror=deprecated-declarations`, so no test or example could set them, and a caller's build warns at each use.
- **D2. Undocumented names leave too.** *Default:* a member that sends or reads a name its page does not have is removed, or renamed
  to the documented name: REST `EditOrderRequest::cl_ord_id` (F11); WebSocket `EditOrderRequest::cl_ord_id` and `new_cl_ord_id`
  and `EditOrderResponse::cl_ord_id` (F18), `AmendOrderRequest::triggers` (F19), `BatchCancelRequest::order_ids` (F14),
  `CancelOrderResponse::orders_cancelled` with `CancelOrderResult` (F16), `BatchCancelResponse::orders_cancelled` (`count`, F14),
  `BatchAddResult::success` and `error` (F15), `OrderParams::symbol`, `deadline` and `validate` (F20: `BatchAddRequest` has its own),
  `ExecutionData::leaves_qty` and its fallback to a singular `fee` and `fee_currency`, and `BalanceData::hold_trade` (F23).
  `ExecutionData::fee` and `fee_currency` stay, summed from the documented `fees[]`, beside the list itself. *Alternative:* keep the
  three reads of F23, in case the venue sends the fields although its page does not list them; the private channels cannot be read
  from here, so nothing would show whether it does.
- **D3. REST orders are REST-shaped.** *Default:* `AddOrderRequest` and `AddOrderBatchRequest` stop taking `OrderParams`, the
  WebSocket order, and take a `RestOrder` with the AddOrder names and meanings: `ordertype`, `type`, `volume`, `displayvol`,
  `price`, `price2`, `trigger`, `leverage`, `reduce_only`, `stptype`, `oflags` (a list of the four live flags), `timeinforce`,
  `starttm`, `expiretm`, `userref`, `cl_ord_id`. `AddOrderRequest` adds `pair`, `close` (`ordertype`, `price`, `price2`),
  `asset_class`, `deadline`, `validate` and `broker`. A price is a `RestPrice`: a `TickPrice` and the documented relative forms
  (`+`, `-` and `#` before it, `%` after it; a trailing stop must use one). `apply_order_params_to_rest` goes, and with it F2 to F4.
  *Cost:* two public types and an enum; every REST order call site (the README's order block, `kraken_example`'s demonstration of
  one `OrderParams` sent both ways, and the README sentence that says so). *Alternative:* keep `OrderParams` on REST and map every
  field: `price` and `price2` by order type, `trigger`, `oflags` as a list, `starttm`; add the REST-only fields (`leverage`,
  `asset_class`, `broker`, `close`, relative prices) to it or beside it; refuse a field with no REST form (`sender_sub_id`, a
  `margin` with no leverage). The same tests and more code: a mapping to hold, and one type whose fields mean different things on
  the two transports.
- **D4. A WebSocket `cancel_order` names one order.** *Default:* `CancelOrderRequest` takes exactly one of `order_id`, `cl_ord_id`
  and `order_userref`, one value (R6 refuses none or two), because the venue answers each order separately (F16) and the client
  resolves a request with one answer. Several orders go through `BatchCancelRequest`, whose one answer is a count, or one request
  each. Step 0 opened [#83](https://github.com/tomlin256/cryptocogs/issues/83) (no milestone) for the common client to deliver
  several answers to one `req_id`. *Alternative (a):* keep the three lists and say in the header that the future resolves with the
  first order's answer; the venue still cancels every order. *Alternative (b):* teach `ExchangeWsClient` to hold a request open for
  *n* answers: a change to `common/`, which no adapter edits, and to its API; a plan of its own.
- **D5. `account_id` and `otp` are in.** *Default:* `account_id` on the 11 account-data requests, sent as `?account_id=` and signed
  over the path and its query (F12); `otp` a member of `PrivateRequest`, so every private request can send it, in a form body and
  in the JSON bodies. Neither can be run from here; the signature over `path?query` is pinned by a known answer computed with
  `openssl dgst` and not with this library, as `Sign_KnownAnswers` in `test_kraken_auth.cpp` pins the others. *Alternative:* both
  out, with an issue. Each is a layout change, so the release that adds them later is another major.
- **D6. The dead man's switch is named for its method.** *Default:* the WebSocket `CancelOnDisconnectRequest` and
  `CancelOnDisconnectResponse` become `CancelAllOrdersAfterRequest` and `CancelAllOrdersAfterResponse`, as their REST counterparts
  are named, and `MessageKind::CancelOnDisconnectResponse` becomes `CancelAllOrdersAfterResponse`: the method is
  `cancel_all_orders_after`, and Kraken documents cancel-on-disconnect as a FIX feature (F13). *Alternative:* keep the names and
  fix the method only.
- **D7. Endpoints the library lacks are not in this plan.** *Default:* the 46 operations of the appendix's last table (6 of them
  deprecated, 15 a beta funding API) get one issue, [#84](https://github.com/tomlin256/cryptocogs/issues/84), `enhancement`, no
  milestone: a new request type changes no existing layout, so each is a minor release. *Alternative:* a second plan in this
  milestone, released with this one.
- **D8. The release.** *Default:* v3.0.0 after Step 8, its notes carrying a migration table: every member removed or renamed, and
  what replaces it. `find_package(cryptocogs 3)`. *Alternative:* no release until you ask for one.

## Steps

Commits go straight to `main` and are pushed after each checkpoint; the CI runs they start are read in passing and not waited
for. No commit message carries a closing keyword: each issue is closed by hand after its closing comment, and every text posted is
audited with `check_public_leaks.py --tree` first. A checkout can hold another session's files (`.DS_Store` is untracked now):
commits are made by explicit path.

**The checkpoint of a code step.** `debug-macos-arm64` with the clang-tidy gate on (`-DCRYPTOCOGS_CLANG_TIDY=clang-tidy`, off again
after the step): full build and ctest, no warning. In `ubuntu-dev` (GCC 13.3, `clang-tidy-23`): `debug-linux-arm64` with the gate
on, full build and ctest, and `release-`, `asan-` and `tsan-linux-arm64` built. GCC 15.2 in the throwaway container of
`docs/dev-recipes.md`: `release-`, `asan-` and `tsan-linux-arm64` built. The comparison scripts run again and the step's rows read
"—". Then commit, fetch, push, and close the step's issues with their comments. Each step starts from the green of the step before.

### Step 0 — Approval

You approve or edit. Then: commit this plan and its appendix (`docs(plan): kraken-api-as-documented approved as written`, status
line changed), push (documentation only: no CI run), comment on #66 and #67 with the plan's URL, and open eight issues, each body
naming this plan and quoting its rows of the appendix:

| Issue | Labels | Milestone | Closed by |
|---|---|---|---|
| #77 Kraken WS: subscriptions cannot send most documented parameters, cannot cancel a non-default depth, interval or trigger, and drop the acknowledgement's warnings | `bug`, `enhancement` | this one | Step 1, with #66 |
| #78 Kraken WS: channel messages do not read the documented fields, and level3 has no message type | `enhancement` | this one | Step 2 |
| #79 Kraken WS: trading methods do not have the documented shapes | `bug` | this one | Step 3 |
| #80 Kraken REST: account-data requests and results lack documented parameters and fields, and three nullable fields throw | `bug`, `enhancement` | this one | Step 4, with #67 |
| #81 Kraken REST: trading requests send sizes and prices with six decimals and drop order fields | `bug` | this one | Step 5 |
| #82 Kraken REST: market-data, funding, earn and subaccount requests and results lack documented parameters and fields; no request can send an OTP | `enhancement` | this one | Step 6 |
| #83 Common WS client: a second answer to one `req_id` is dropped (D4) | `enhancement` | none | — |
| #84 Kraken REST: 46 documented operations have no typed request (D7) | `enhancement` | none | — |

The repository has kind labels only, so no issue has an area. *Done when:* the plan, the appendix and the ten issues link each
other.

### Step 1 — WebSocket subscriptions (#66, #77)

*Covers:* the subscribe, acknowledgement and unsubscribe columns of the channel table; F21; F26.

*Change.*
- `SubscribeRequest`: `event_trigger` (ticker), `include_tokenized_assets` and `execution_venue` (instrument), `snap_orders`,
  `snap_trades`, `order_status`, `ratecounter` (executions), `rebased` and `users` (executions and balances); `snapshot_trades`
  removed (D1); `snapshot` refused on `executions` (R6). The comment above it says which channel documents which member, and #66's
  contradiction.
- `SubscribeResponse`: `snapshot`, `warnings`, `depth`, `interval`, `event_trigger`, `snap_orders`, `snap_trades`, `maxratecount`.
- `UnsubscribeRequest`: `depth`, `interval`, `event_trigger`; `TypedSubscribeRequest::unsubscribe_json` copies them (F21).
- `kraken_example`: its executions subscription uses `snap_orders` and `snap_trades`; `kraken_example_ws_frames.txt` is regenerated
  and the diff read.

*Tests.* In a new `test_kraken_ws_subscriptions.cpp`: for each of the eight channels, the subscribe example of its page equals
`to_json()` of the same request; each new member set and unset; `snapshot` on `executions` throws, naming `snap_orders`;
`snapshot_trades` is gone. The unsubscribe frames of the three live cases of F21 carry their parameter, and in `test_ws_client.cpp`
`SubscriptionHandle::cancel()` sends it over `MockWsConnection`. `SubscribeResponse` reads each page's acknowledgement examples and
the live ones (the `ohlc` and `instrument` warnings, the book at depth 25).

*Live, once.* A scratch program linked to the library subscribes to the book at depth 25, OHLC at interval 5 and the ticker on
`bbo` through `KrakenWsClient` over `IxWsConnection`, cancels each through its handle, and records each answer: every unsubscribe
succeeds.

*Done when:* the step's rows read "—", the three cancels succeed live, the checkpoint is green, and #66 and #77 are closed.

### Step 2 — WebSocket channel messages (#78)

*Covers:* the message columns of the channel table; F22, F23, F25.

*Change.*
- `ExecutionData`: the 23 names of its row (`contingent` and `triggers` are two new structs of 5 and 8 fields, and `fees` a list);
  `leaves_qty` and the singular fallback removed (D2); `ExecutionsMessage::sequence`.
- `BalanceData`: the snapshot's `asset_class` and `wallets[]` (a new struct), the update's ledger fields; `hold_trade` removed (D2);
  `BalancesMessage::sequence`.
- `InstrumentInfo` and `AssetInfo`: the five fields of their row; `margin_initial` a `double` (F22).
- `StatusMessage`: `api_version`, `connection_id`, `upcoming_maintenance[]` and `emergency[]`, as three structs in `types.hpp`
  shared with the REST `SystemStatus` of Step 6 (the two pages document the same objects).
- `TickerData` and `BookData`: `timestamp`. `OHLCData::timestamp` removed (D1).
- Level3 (F25): `Level3Order`, `Level3Data`, `Level3Message` and the `Level3SubscribeRequest` alias.

*Tests.* In `test_ws_responses.cpp`: each message type reads the examples of its page; the synthetic `executions` and `balances`
fixtures are replaced by the documented ones (F27); `margin_initial` reads `0.2` as `0.2`; the removed members are gone. A live
capture of the ticker, book, instrument and status frames is read through the new types (public channels). In `test_ws_client.cpp`
a level3 frame reaches a `Level3SubscribeRequest`'s callback over `MockWsConnection`. Level3 needs a token and is not run live.

*Done when:* the step's rows read "—", the checkpoint is green, and its issue is closed.

### Step 3 — WebSocket trading methods (#79)

*Covers:* the methods table; F13 to F20, F24.

*Change.* The rows of the table, and:
- `CancelAllOrdersAfterRequest` and `…Response` (D6), sending and reading `cancel_all_orders_after`, reading `currentTime` and
  `triggerTime`; `identify_message()` maps the method.
- `BatchCancelRequest` sends `orders` and `cl_ord_id`; `BatchCancelResponse` reads `count` and `warnings`.
- `BatchAddResponse` reads the documented list; `CancelOrderRequest` names one order (D4), `CancelOrderResponse` reads the one
  documented result; `CancelAllResponse` reads `warnings`.
- `EditOrderRequest`: `order_id` and `symbol` required (R2), `fee_preference`, `order_userref`, `reduce_only`, `validate`; the
  undocumented members removed (D2). `AmendOrderRequest`: `trigger_price`, `trigger_price_type`, `symbol`; `triggers` removed.
  `AmendOrderResponse::amend_id`.
- Time in force: the WebSocket spelling writes `fok` (F24); `OrderParams` loses `symbol`, `deadline` and `validate` (D2, F20).
- `kraken_example`: the dead man's switch and the batch as renamed and reshaped; the frames file regenerated and the diff read.

*Tests.* In `test_ws_responses.cpp` and a new `test_kraken_ws_methods.cpp`: `to_json()` of each method equals the request example of
its page; each response example of each page parses; the synthetic method fixtures are replaced (F27); `identify_message()` and
`kraken_frame_descriptor()` classify the documented `cancel_all_orders_after` answer; each R6 refusal throws; `fok` is written and
read.

*Done when:* the step's rows read "—", the checkpoint is green, and its issue is closed. Nothing is run live: every method is
private.

### Step 4 — REST account data (#67, #80)

*Covers:* the eleven account-data rows of both REST tables; F8, F9, F12; `account_id` (D5).

*Change.*
- The parameters of the eleven rows: `cl_ord_id`, `userref`, `consolidate_taker`, `with_cursor`, `cursor`, `limit`,
  `without_count`, `ledgers`, `aclass`, `pair`, `rebase_multiplier` and `account_id`, as each row lists them; `ofs`, the Ledgers
  `aclass` and the QueryLedgers `trades` removed (D1); the `{asset, aclass}` form of the Ledgers `asset`.
- `start` and `end`: a timestamp or an id (F9), never a formatted `double`.
- The results: `OrderInfo` (eleven fields), `OrderDescription::aclass`, `TradeInfo` (nine), `PositionInfo` (two),
  `LedgerEntry::amount_token`, `TradeBalance` (`mfo`, `uv`), `cursor` on the four paged results; `userref`, `ml` and `count` read
  `null` as unset (F8, R4).
- `KrakenAuth::sign` signs the path and, when there is one, `?` and the query (F12).

*Tests.* In `test_rest_requests.cpp`: each request's body has each new parameter under its documented name and nothing when it is
unset; `account_id` is in the query, and in `test_kraken_auth.cpp` the signature over `path?query` equals a known answer computed
with `openssl dgst`; `start` as an integer and as a transaction id; the Ledgers list form in a JSON body. In
`test_rest_responses.cpp`: each result reads the documented example of its endpoint, and the three nullable fields read `null`.

*Done when:* the step's rows read "—", the checkpoint is green, and #67 and #80 are closed. Nothing is run live: every request
is private.

### Step 5 — REST trading (#81)

*Covers:* the rows of `AddOrder`, `AddOrderBatch`, `EditOrder`, `AmendOrder`, `CancelOrder`, `CancelOrderBatch` and `CancelAll`;
F1 to F7, F11.

*Change.*
- `RestOrder`, `RestPrice` and the order-flag enum (D3); `AddOrderRequest` and `AddOrderBatchRequest` take them;
  `apply_order_params_to_rest` removed.
- `EditOrderRequest` and `AmendOrderRequest`: sizes are `TickPrice` and prices `RestPrice` (F1); `asset_class` and
  `cancel_response`, and `pair` and `post_only`; `cl_ord_id` removed from the edit (F11).
- `CancelOrderRequest::cl_ord_id`; `CancelOrderBatchRequest` sends `orders` and `cl_ord_ids` as their documented objects (F6).
- `EditOrderResult` (eight fields), `CancelAllResult::pending`.
- Time in force (F7): REST requests in upper case with FOK; REST orders and `executions` read in the case their pages give.
- The README's REST order block (`tests/readme_snippets/kraken_rest_add_order.cpp` first) and the REST half of `kraken_example`.

*Tests.* In `test_rest_requests.cpp`: a limit, a stop-loss-limit (`price` the trigger, `price2` the limit) and a trailing stop
(`+1.5%`); volumes of `0.00000001` and `0.12345678` sent as written; `oflags=post,fciq`; `starttm` of `+60` sent as `%2B60`; the
batch's JSON body per order; the cancel batch's objects; `RestPrice::str()` for each form. In `test_rest_responses.cpp`: the
documented examples of the edit and cancel-all results.

*Done when:* the step's rows read "—", F1 to F7 and F11 are gone, the checkpoint is green, and its issue is closed.

### Step 6 — REST market data, funding, earn, subaccounts, and `otp` (#82)

*Covers:* the remaining REST rows; F10; `otp` (D5).

*Change.* The public requests' `assetVersion`, `aclass_base`, `country_code`, `execution_venue` and `asset_class`; `TickerInfo` (five
volumes), `PublicTrade::trade_id`, `AssetInfo` (three fields), `AssetPairInfo` (fourteen; `fees` and `fees_maker` removed, D1),
`SystemStatus` (the structs of Step 2); the funding
requests' `aclass`, `amount` and `rebase_multiplier`; `DepositMethod` (three), `DepositAddress::tag`; `PrivateRequest::otp`, sent by
`make_private_request` and by every JSON body (the batches, and the Ledgers list form of Step 4).

*Tests.* Each public request's query with each new parameter; each result against the documented example and against a live
response captured once (Assets, AssetPairs with `country_code` and `aclass_base`, SystemStatus); `otp` in a form body and in each
JSON body, absent when unset.

*Live, once.* Each public request with each new parameter, through the library from a scratch program, against `api.kraken.com`:
the status and the first line of each answer recorded.

*Done when:* every row of the appendix reads "—" or names only what D4 and D7 leave out, the checkpoint is green, and its issue is
closed.

### Step 7 — The prose

The README's Kraken sections (the sentence that one `OrderParams` serves both transports; the subscription parameters; the level3
sentence; the dead man's switch), the comment at the top of each header that Steps 1 to 6 changed (R8), and
`docs/agent-add-exchange.md` where it names a Kraken type that changed. The migration table for the release notes, written into
this plan's *Outcome* from the diff of `include/` (`git diff 1696513 -- include`): every member removed or renamed, and what
replaces it.
*Done when:* every C++ block of the README is held (`test_readme_snippets`) and no README or header text names a member that is
gone.

### Step 8 — Record, and the milestone

This plan's *Outcome*: commits, figures measured at each checkpoint, what differed from the plan. Status line to Done. Full ctest
(`test_plan_docs` reads the plans). Commit, fetch, push. The milestone is closed (`gh api -X PATCH
repos/tomlin256/cryptocogs/milestones/6 -f state=closed`) if none of its issues is open, and read back.

### Step 9 — Release v3.0.0 (D8)

As `docs/dev-recipes.md` says: `sizeof` and `alignof` of the public Kraken types at `v2.2.1` and at the bump, which the notes list;
the bump commit (`project(CRYPTOCOGS VERSION 3.0.0 …)`, the README's `GIT_TAG` and `find_package(cryptocogs 3)` lines, and the
sentence of `CLAUDE.md` that says `find_package(cryptocogs 2)`); the gate on the Mac and in `ubuntu-dev`; the annotated tag; the
GitHub Release with the migration table, its text audited first; CI read after.

### Step 10 — After the push

Not blocking. `asan-macos-arm64` and `tsan-macos-arm64`, full suites, with the options of `CLAUDE.md`. Each push's CI runs read once
they have finished. A finding gets its own issue.

## Designs I rejected

- **One subscribe type per channel**, so that `event_trigger` compiles on the ticker only. Eight types that repeat `symbols`, `token`
  and `snapshot`, and a change to every alias; the venue already refuses a parameter its channel does not take, and
  `SubscribeResponse` reads that answer and its warnings now.
- **Generating the types from the OpenAPI document.** It covers REST and not WebSocket, the generator would be code to own and test,
  and the library's choices (`TickPrice`, the enums, the namespaces, R1's names) would have to be taught to it.
- **A committed check that compares the types with the docs.** It needs the docs, either fetched (tests have no network) or copied
  into this public repository and kept current. The scratch scripts run at each checkpoint instead, and the *Outcome* records them.
- **Fixing the shapes and leaving the names.** Each name is a layout change too; leaving them makes the next release another major.

## Self-review — risks and assumptions

- **Nothing private can be run from here.** Every change to a private request, method or channel is held to the documented examples
  only; where a page is wrong, the code will be wrong the same way. That is the milestone's bar ("as documented"), and the public
  paths run live in Steps 1, 2 and 6.
- **The docs contradict themselves** (F7's four spellings of time in force, #66's default, a hyphen against an underscore in
  `execution_venue` and the self-trade-prevention values). Each spelling has its own converter and its own test (R5), and the
  header comment says which page gave it.
- **The docs move.** Cursor paging, xStocks and the status lists were added after the library was written; the appendix is dated,
  and what Kraken adds after 2026-11-29 is not in this plan.
- **The documented examples are examples.** Some are plainly hand-made (`"ORDERX-IDXXX-XXXXX1"`). They are the bar for a private
  path; where a live public frame exists, the test reads that too.
- **Callers break,** by design (D1 to D4, D6). The migration table lists every member that moved.
- **Size.** Six code steps, each with the full checkpoint (three compilers, five configurations). Each step is one area with its own
  tables, so a step can be reviewed against its rows.
- **D4 removes a capability:** a WebSocket cancel of several orders in one request.
- **The frames file and README snippets change** in Steps 1, 3 and 5; each regeneration's diff is read.
- **clang-tidy 23** reads every new optional through `ASSERT_HAS_VALUE` (`CLAUDE.md`, *Tests*).
- **`CLAUDE.md`** (19918 of 21000 bytes) changes at the release only, by one number.
- **This plan names no plan path that does not exist,** because `test_plan_docs` reads every file for `docs/plans/<x>`.
- **Hash and date assumptions:** every figure is at `1696513`, 2026-11-29; each step measures again.

## Outcome

Each step adds its record here when it is done.

### Step 0

`3f84946` `docs(plan): kraken-api-as-documented approved as written`: the plan and its appendix, pushed (documentation only, so no
CI run). Issues opened, each body naming this plan and quoting its rows: #77 WS subscriptions (`bug`, `enhancement`), #78 WS
channel messages (`enhancement`), #79 WS trading methods (`bug`), #80 REST account data (`bug`, `enhancement`), #81 REST trading
(`bug`) and #82 REST market data, funding, earn and `otp` (`enhancement`), all in the milestone; #83 the common client's second
answer and #84 the 46 operations (`enhancement`, no milestone). Comments with the plan's URL on #66 and #67. The repository has
kind labels only, so no issue has an area. Every text passed `check_public_leaks.py --tree` (exit 0) before it was posted, and the
labels and milestones were read back with `gh issue list`.

### Step 1 — WebSocket subscriptions (#66, #77)

*Start from green.* `debug-macos-arm64` at `e1b631f`: the **602 of 602** of *What I checked*; nothing but documentation changed
since.

*Measured first* (scratch scripts on `wss://ws.kraken.com/v2`, 2026-11-29):
- `execution_venue` is spelled `bitnomial-exchange` on WebSocket, as the instrument page says: `bitnomial_exchange` is answered
  `"EGeneral:Invalid arguments:execution_venue"`. REST spells it with the underscore (AssetPairs), so `ExecutionVenue` has a
  converter per transport (R5).
- An instrument unsubscribe without `execution_venue` after a subscription with `bitnomial-exchange`, and one without
  `include_tokenized_assets` after a subscription that set it, are answered "Subscription Not Found"; each succeeds with the
  parameter. The page lists neither on the unsubscribe.
- A book at the default depth 10 and OHLC at the default interval unsubscribe without the parameter.

*The change.*
- `SubscribeRequest`: `event_trigger` (a new `EventTrigger`), `include_tokenized_assets`, `execution_venue` (a new
  `ExecutionVenue` in `types.hpp`, with `kraken_ws_execution_venue_to_string`), `snap_orders`, `snap_trades`, `order_status`,
  `ratecounter`, `rebased` and `users` (a new `UserScope`); `snapshot_trades` removed; `to_json()` throws on `snapshot` set on
  `executions`. The comment above the type says which channel documents which member, and names #66's contradiction.
- `SubscribeResponse`: `snapshot`, `depth`, `interval`, `event_trigger`, `snap_orders`, `snap_trades`, `maxratecount`, `warnings`.
- `UnsubscribeRequest` and `TypedSubscribeRequest::unsubscribe_json`: `depth`, `interval`, `event_trigger`, and the measured
  `include_tokenized_assets` and `execution_venue`.
- The comment at the top of `ws_api.hpp` says what every type of it follows (R8).
- `kraken_example`'s executions subscription: `kraken_example_ws_frames.txt` changed by that one line.

*Tests.* `test_kraken_ws_subscriptions` (new, 31 tests): the subscribe example of each of the eight channels' pages, each new
member set and unset, the refusal for both values of `snapshot`, `snapshot` written on the other channels, a concept that holds
`snapshot_trades` gone; the three live cases of F21, the instrument's two, and the pages' unsubscribe examples; the pages'
acknowledgements and the live ones (depth 25, `bbo`, the refusal). In `test_ws_client`,
`Cancel.UnsubscribeCarriesTheParametersOfTheSubscription` over `MockWsConnection`, its requests moved into `subscribe_async` for
GCC 15's false positive (`docs/dev-recipes.md`). The two new enums of `ws_api.hpp` and `ExecutionVenue` are pinned to
`std::uint8_t`.

*Live, once.* A scratch program, linked to the library and tapping the connection, subscribed through `KrakenWsClient` over
`IxWsConnection` to the book at depth 25, OHLC at interval 5, the ticker on `bbo` and the instrument on `bitnomial-exchange`: four
acknowledgements, and `SubscribeResponse::warnings` read the OHLC one's "timestamp is deprecated, use interval_begin". Each was
cancelled through its handle, and the four unsubscribes were answered `"success":true`.

*Checkpoint.*
- `debug-macos-arm64` with the gate (LLVM 23): no warning; **746 of 746** (23.9 s with `-j8`): the 713 of the gate before, 32
  tests and one clang-tidy unit.
- `ubuntu-dev` (GCC 13.3, `clang-tidy-23`): `debug-linux-arm64` with the gate, 35 objects, no warning, **746 of 746** (47.6 s
  with `-j6`); `release-`, `asan-` and `tsan-linux-arm64` built, 35 objects each, no warning.
- GCC 15.2 (a throwaway `ubuntu:26.04` container, CMake 4.2.3, a copy of the working tree, the dependencies of
  `debug-linux-arm64`, `-j4`): `release-`, `asan-` and `tsan-linux-arm64` built in full, 156, 158 and 157 objects, no warning.
- The comparison scripts: the subscribe, acknowledgement and unsubscribe columns of the channel table read "—".

Committed as `9f08a7b` and pushed; #66 and #77 are closed with their comments.

*What differed from the plan.*
- The instrument unsubscribe sends two members that its page does not list there, because the venue needs them. They are
  documented members of the subscription, not undocumented names (D2 is about those).
- #85 (`bug`, no milestone): `ExchangeWsClient::execute_async` and `subscribe_async` register a request's pending entry before
  they call its `to_json()`, so a request that R6 refuses leaves one behind. Found while placing the refusal; it is `common/`
  code, so not fixed here.
- #83 gained a comment: Kraken answers a subscription to several symbols with one acknowledgement per symbol (the pages show two
  for two), so the client resolves a subscribe with the first symbol's answer.
- A live ticker frame carries `trades`, which the ticker page does not list; it is not read (D2).

### Step 2 — WebSocket channel messages (#78)

*Start from green.* `9f08a7b`, the Step 1 checkpoint.

*Measured first.* Frames captured from the public endpoint (2026-11-29) for the fixtures: a ticker snapshot (with `timestamp`, and
a `trades` that the page does not list), a book update (with `timestamp`), the instrument snapshot (3787 assets and 1793 pairs; a
tokenised asset with `class` and `multiplier`, and `underlying_symbol` and `max_collateral_usd_value`, which the page does not
list) and a status frame (`upcoming_maintenance` and `emergency` empty).

*The change.*
- `ExecutionData`: the 23 names of its row, with `contingent` (`ExecutionContingent`) and `triggers` (`ExecutionTriggers`) as
  structs and `fees` as a list of `ExecutionFee`; `fee` and `fee_currency` stay, summed from `fees`; `leaves_qty` and the
  singular fallback removed. `ExecutionsMessage::sequence`.
- `BalanceData`: `asset_class`, `wallets` (`BalanceWallet`), and an update's `amount`, `fee`, `ledger_id`, `ref_id`, `timestamp`,
  `type`, `subtype`, `category`, `wallet_type`, `wallet_id`, `user`; `hold_trade` removed. `BalancesMessage::sequence`.
- `InstrumentInfo`: `marginable`, `price_precision`, `ws_display_price_precision`; `margin_initial` a `std::optional<double>`.
  `AssetInfo`: `multiplier`, and `class` as `class_` (R1: `class` is a keyword).
- `StatusMessage`: `api_version`, `connection_id` (`std::uint64_t`: the page's example is 13834774380200032777),
  `upcoming_maintenance` and `emergency`, read through `MaintenanceWindow`, `IncidentStep` and `Incident` in `types.hpp`; the two
  times the page documents as "string | null" go through a helper of `types.cpp` that reads `null` as unset (R4).
- `TickerData::timestamp`, `BookData::timestamp`; `OHLCData::timestamp` removed.
- `Level3Order`, `Level3Data`, `Level3Message`, `Level3SubscribeRequest`. The sections of `ws_api.hpp` and `ws_api.cpp` are
  renumbered around level3.
- The examples: OHLC lines print `interval_begin`, `private_ws` prints a balance's wallets, and `kraken_example`'s executions
  frame loses `leaves_qty`.

*Tests.* In `test_ws_responses.cpp`, 13 more: the status channel's live frame and the page's maintenance example, and its two
times read as `null`; the live ticker and book timestamps; the level3 snapshot and update examples and `identify_message()` on
level3; the instrument's live snapshot (`margin_initial` 0.1, a tokenised asset's `class_` and `multiplier`, a pair that is not
marginable); the executions page's three updates and a frame with every field that they lack; that a singular `fee` is not read;
the balances page's snapshot and deposit update; concepts that hold `OHLCData::timestamp`, `ExecutionData::leaves_qty` and
`BalanceData::hold_trade` gone. In `test_ws_client.cpp`, a level3 frame reaches a `Level3SubscribeRequest`'s callback. The
synthetic `executions`, `balances` and instrument fixtures are replaced, by the pages' examples and by the live capture.

*Live, once.* Through the library, a scratch program read the status frame (`api_version` v2, a `connection_id`, both lists
empty), the ticker's and the book's `timestamp`, and the instrument snapshot through `InstrumentMessage`: 3787 assets (2922 of
them tokenised, with a `multiplier`), 1793 pairs, and 291 with a `margin_initial`, every one of them a fraction, which the
`int32_t` truncated.

*Checkpoint.*
- `debug-macos-arm64` with the gate: no warning; **759 of 759**.
- `ubuntu-dev`: `debug-linux-arm64` with the gate, 35 objects, no warning, **759 of 759** (49.0 s with `-j6`); `release-`, `asan-`
  and `tsan-linux-arm64` built, 35 objects each, no warning.
- GCC 15.2 (as in Step 1): `release-`, `asan-` and `tsan-linux-arm64` built in full, 156, 158 and 157 objects, no warning.
- The comparison scripts: the message columns of the channel table read "—", once the script read the level3 types and the
  status structs of `types.cpp`.

Committed as `ec21b65` and pushed; #78 is closed with its comment.

*What differed from the plan.*
- Fields that a live frame or a page's example carries and the page's field list does not (`trades` on the ticker,
  `underlying_symbol` and `max_collateral_usd_value` on a tokenised asset, `limit_price_type` in the executions page's first
  example) are not read (D2). A fixture comment says which.
- The status structs keep the venue's strings for their enumerations (phase, impact, the services), so that a value the venue adds
  does not make the status unreadable; R4 gives no precedent for new types.

### Step 3 — WebSocket trading methods (#79)

*Start from green.* `ec21b65`, the Step 2 checkpoint.

*The change.*
- `CancelAllOrdersAfterRequest` and `CancelAllOrdersAfterResponse` (D6) send and read `cancel_all_orders_after`, the answer's
  `currentTime` and `triggerTime` into the existing `current_time` and `trigger_time` (R1); `MessageKind` and
  `identify_message()` follow.
- `BatchCancelRequest`: `orders` (a plain member, R2) and `cl_ord_ids` (wire `cl_ord_id`); `BatchCancelResponse`: `count`,
  `warnings`. `BatchAddResponse` reads `result` as the list; `BatchAddResult` loses `success` and `error`.
- `CancelOrderRequest`: one `order_id`, `cl_ord_id` or `order_userref` (D4), written as a list of one, and `to_json()` refuses
  none or two; `CancelOrderResponse`: `order_id`, `cl_ord_id`, `warnings`; `CancelOrderResult` removed. `CancelAllResponse`:
  `warnings`.
- `EditOrderRequest`: `order_id` and `symbol` plain members, `reduce_only`, `fee_preference`, `order_userref`, `validate`;
  `cl_ord_id` and `new_cl_ord_id` removed, and `EditOrderResponse::cl_ord_id`.
- `AmendOrderRequest`: `trigger_price`, `trigger_price_type`, `symbol`; `triggers` removed; `to_json()` refuses a request that
  names no order. `AmendOrderResponse::amend_id`.
- `kraken_tif_to_string` writes `fok` and `kraken_tif_from_string` reads it; the comment that Kraken has no fill-or-kill is gone.
- `OrderParams::to_json()` writes neither `symbol` nor `deadline` nor `validate` (F20).
- `kraken_example`: the dead man's switch renamed, a one-order cancel; the frames file changed in those two lines.

*Tests.* `test_kraken_ws_methods` (new, 21 tests): the request examples of the pages (add_order's three, amend_order's two,
cancel_order's with one order, cancel_all, cancel_all_orders_after, batch_add, batch_cancel, edit_order, ping), `fok`, the
classification of the `cancel_all_orders_after` answer by `identify_message()` and `kraken_frame_descriptor()`, and the three
refusals. In `test_ws_responses.cpp` the synthetic method fixtures are replaced by the pages' response examples (and add_order's
error example), and nine concepts hold the removed members gone. `test_order_type.cpp` holds the lower-case spelling both ways.

*Checkpoint.*
- `debug-macos-arm64` with the gate: no warning; **782 of 782**.
- `ubuntu-dev`: `debug-linux-arm64` with the gate, 36 objects, no warning, **782 of 782** (54.7 s with `-j6`); `release-`,
  `asan-` and `tsan-linux-arm64` built, 36 objects each, no warning.
- GCC 15.2: the three trees built in full, 157, 159 and 158 objects, no warning.
- The comparison scripts: every row of the methods table reads "—".

Committed as `0d36e00` and pushed; #79 is closed with its comment. Nothing was run live: every method is private.

*What differed from the plan.*
- `OrderParams` keeps its `symbol`, `deadline` and `validate` members until Step 5: the REST AddOrder reads them, and Step 5
  replaces it with `RestOrder`. Step 3 stops the batch from writing them, which is F20.
- `AmendOrderRequest` refuses a request that names no order ("Either order_id or cl_ord_id is required"), a refusal the plan's R6
  did not list.

### Step 4 — REST account data (#67, #80)

*Start from green.* `0d36e00`, the Step 3 checkpoint.

*Measured first.* The known answer for the signature over a path and its query: `openssl dgst` and the system `base64` reproduce
`Sign_KnownAnswers`' documented `/0/private/Balance` answer exactly, and give
`waKZYdAfKGFINuBEaZyS03FnwX1LZUXcuGs5ZRPye+/ovew5gLs9QngfqB9HHmAQatJKSu9JzCiY+j38aMNKDA==` for
`/0/private/Balance?account_id=AA00-TEST` with the same nonce and body.

*The change.*
- `PrivateRequest::make_private_request` takes an optional `account_id`, sent as `?account_id=<encoded>`; a new
  `make_private_json_request` sends a JSON body (the nonce a top-level string), for a parameter that is a list of objects.
  `KrakenAuth::sign` signs `path?query` when there is a query (F12).
- The eleven requests: the parameters of their rows; `rebase_multiplier` as a new `RebaseMultiplier`, TradesHistory's `aclass` as a
  new `AssetClass` (both in `types.hpp`); `start` and `end` as `TimeOrId`, a `std::variant<int64_t, std::string>` (F9); the
  Ledgers list form as `assets_by_class` (`LedgerAssetFilter`), refused beside `assets`; `ofs`, the Ledgers `aclass` and the
  QueryLedgers `trades` removed (D1). A set bool is sent as "true" or "false" (the `trades` that was sent only when true too).
- The results: `OrderInfo` (eleven fields; `time_in_force` read in either case), `OrderDescription::aclass`, `TradeInfo` (nine),
  `PositionInfo::posstatus` and `class_`, `LedgerEntry::amount_token`, `TradeBalance::mfo` and `uv`, a `PageCursor` on the four
  paged results; `userref`, `refid`, `cl_ord_id`, `sender_sub_id`, `reason`, `ml` and `count` read `null` as unset (F8, R4), and
  `LedgersResult::count` is optional.
- The comment at the top of `rest_api.hpp` says what its types follow (R8), and the account-data section what its requests send.

*Tests.* In `test_rest_requests.cpp`, 12 more: each request with every new parameter and with none, `account_id` in the query
and encoded, `start` and `end` as a timestamp and as an id, the Ledgers form and its JSON list form, the refusal of both; concepts
that hold `ofs`, the Ledgers `aclass` and the QueryLedgers `trades` gone. In `test_kraken_auth.cpp`, the known answer. In
`test_rest_responses.cpp`, 14 more: the document's example of each of the eleven endpoints parsed whole, the nulls, the cursor,
every order, trade, position and ledger field that no example carries. In `test_order_type.cpp`, the two enums.

*Checkpoint.*
- `debug-macos-arm64` with the gate: no warning; **810 of 810**.
- `ubuntu-dev`: `debug-linux-arm64` with the gate, 39 objects, no warning, **810 of 810** (49.1 s with `-j6`); `release-`,
  `asan-` and `tsan-linux-arm64` built, 39 objects each, no warning.
- GCC 15.2: the three trees built in full, 157, 159 and 158 objects, no warning.
- The comparison scripts: the eleven account-data rows of both REST tables read "—" (Ledgers' list form shows its per-item
  `aclass`, which is not the deprecated parameter).

Committed as `f3b5ae6` and pushed; #67 and #80 are closed with their comments. Nothing was run live: every request is private.

*What differed from the plan.*
- Two defects that the appendix did not list, found by testing against the document's examples (R7): the QueryOrders example
  has `"reason":null`, which the schema does not mark nullable and the old parser threw on; and the BalanceEx example gives the
  amounts as numbers where the schema says strings, which `std::stod` of a string could not read. Both are read now.
- The existing string members `closetime` (ClosedOrders) and `type` (TradesHistory, Ledgers) stay strings (R1); R3's enums are
  for new members.

### Step 5 — REST trading (#81)

*Start from green.* `f3b5ae6`, the Step 4 checkpoint.

*The change.*
- The trading section of `rest_api.hpp`: `RestPrice` (`absolute`, and `plus`, `minus` and `either` with a percent form; `str()`
  refuses an offset of a negative value), `OrderFlag` with its `to_string`, `RestOrder` (AddOrder's sixteen order fields) and
  `RestClose`. `AddOrderRequest` has a `pair`, a `RestOrder`, a `close`, `asset_class`, `deadline`, `validate` and `broker`;
  `AddOrderBatchRequest` a `pair` and `RestOrder`s with the batch's four, in a JSON body. `apply_order_params_to_rest` is removed
  (D3).
- `EditOrderRequest` and `AmendOrderRequest` take `TickPrice` sizes and `RestPrice` prices (F1), with `asset_class` and
  `cancel_response`, and `pair` and `post_only`; the edit's `cl_ord_id` is removed (F11). `CancelOrderRequest` has an optional
  `txid` and a `cl_ord_id`, exactly one of which is sent; `CancelOrderBatchRequest` sends its objects (F6).
- `OrderParams` loses `symbol`, `deadline` and `validate`: it is the WebSocket batch's order, and those are the batch's.
  `kraken_rest_tif_to_string` (GTC, GTD, IOC, FOK) and `kraken_rest_stp_type_to_string` (with hyphens) are in `types.hpp` (F7, R5).
- The results: `BatchOrderResult` (`descr_close`, a string `txid`), `EditOrderResult` (a string `txid` and the eight fields),
  `CancelAllResult::pending`.
- The README's REST order block and its snippet, the README sentence that said one `OrderParams` serves both transports, the REST
  half of `kraken_example`, and `bench_kraken_rest.cpp`.

*Tests.* In `test_rest_requests.cpp`, 14 more: `RestPrice::str()` in each form; the authentication guide's order; the two
volumes; a stop-loss-limit and a trailing stop at `+1.5%`; every field of AddOrder (`oflags=post,fciq`, `starttm` as `%2B60` in
the body, the `close[...]` keys); upper-case FOK; each refusal; the batch's JSON body; EditOrder, AmendOrder, CancelOrder and
CancelOrderBatch with every field. `form_fields` decodes the keys too. In `test_rest_responses.cpp`, 3 more: the document's
examples of AddOrderBatch (two), EditOrder (two), AmendOrder, CancelAll, CancelOrderBatch and CancelAllOrdersAfter.
`test_kraken_ws_methods.cpp` holds `symbol`, `deadline` and `validate` gone from `OrderParams` with `requires`-expressions, and
`test_client.cpp` executes the new order.

*Checkpoint.*
- `debug-macos-arm64`: no warning; **714 of 714**; with the gate and the benchmarks, **834 of 834**, and `kraken_benchmarks` runs.
  The benchmarks were built locally for the first time in this plan: `clang-tidy.yml` builds them, and its runs for Steps 1
  to 3 are green.
- `ubuntu-dev`: `debug-linux-arm64` with the gate and the benchmarks, 63 objects, no warning, **834 of 834** (51.3 s); `release-`,
  `asan-` and `tsan-linux-arm64` built, 36 objects each, no warning.
- GCC 15.2: the three trees, and a debug tree with the benchmarks, built in full: 157, 159, 158 and 184 objects, no warning.
- The comparison scripts, which now read the JSON builders and `put_order`: the seven trading rows have "—" in the first two
  columns, and the four results read every field. The third column lists, for AddOrderBatch, the sixteen fields of each order
  object and, for CancelOrderBatch, `txid` and `cl_ord_id`: the script compares them with the top-level parameters, and each is
  documented under `orders[]` or `cl_ord_ids[]`.

Committed as `53e5e6d` and pushed; #81 is closed with its comment. Nothing was run live: every request is private.

*What differed from the plan.*
- Two parse failures that the appendix did not list, found with the document's examples (R7): an AddOrderBatch order's `txid`
  and EditOrder's `txid` are strings, which the parsers read as lists, so both documented answers threw. `txids` is `txid` in
  both results.
- `OrderParams` lost `symbol`, `deadline` and `validate`, which the plan did not name: with REST orders on `RestOrder`, nothing
  sent them.
- `test_client.cpp` and a Step 3 test in `test_kraken_ws_methods.cpp` used the removed members, and were found by the first build.

### Step 6 — REST market data, funding, earn, subaccounts, and `otp` (#82)

*Start from green.* `53e5e6d`, the Step 5 checkpoint, and `b806550`, its record.

*Measured first.* The public parameters against `api.kraken.com` with curl, 2026-11-29. `execution_venue=bitnomial-exchange` (the
WebSocket spelling) is answered "EGeneral:Invalid arguments", and `bitnomial_exchange` with the venue's pairs. Assets' `margin_rate`
is a string (`"0.01"` for XXBT, `"0.02"` for TSLAx) where the document gives a number. The TSLAx asset also carries
`max_collateral_balance_usd_value` and `token_multiplier`, which the document does not list and nothing reads. A `country_code` of
`ZZ` is "EGeneral:Invalid arguments".

*The change.*
- `PrivateRequest::otp`, sent by `make_private_request` and `make_private_json_request` when it is set (D5).
- The public requests: `assetVersion` (an `int32_t`; the document supports only 1) on Assets, AssetPairs, Ticker, OHLC, Depth and
  Trades; AssetPairs' `aclass_base` (`AssetClass`), `country_code` (encoded) and `execution_venues` (R1: a list beside `pairs`), sent
  as `execution_venue`, a comma list in the spelling of a new `kraken_rest_execution_venue_to_string` (R5); `asset_class`
  (`AssetClass`) on Ticker, OHLC, Depth and Trades. One helper, `append_query`, builds the queries.
- The results: `SystemStatus` (`upcoming_maintenance` and `emergency`, in the structs of Step 2), `TickerInfo` (five volumes),
  `PublicTrade::trade_id`, `AssetInfo` (three), `AssetPairInfo` (fourteen; `fees` and `fees_maker` removed, F10, D1).
- Funding: `aclass` on the three requests, `rebase_multiplier` on DepositMethods and Withdraw, `amount` (`TickPrice`) on
  DepositAddresses, and a set `new` sent as "true" or "false"; `DepositMethod` (three, each read as a string or as the JSON text
  of a number), `DepositAddress::tag` and `memo`.
- The JSON key helpers that this plan added (`get_nullable`, `get_decimal`, `get_optional`, the level3 `read_orders`,
  `check_amend_price`, and the tests' `parse_ok`) take `std::string_view`, not `const char*`. The same pattern in code older
  than the plan is #86.

*Tests.* In `test_rest_requests.cpp`, 9 more: each public query with each new parameter and with none, the comma list in the REST
spelling, `country_code` encoded, an empty venue list not sent; the three funding bodies; `otp` in two form bodies and in each JSON
body (the two batches and the Ledgers list form), and absent when unset. In `test_rest_responses.cpp`, 10 more: the document's
examples of SystemStatus (three), Assets, AssetPairs, Ticker, Trades, DepositMethods and DepositAddresses, and the live answers of
SystemStatus, Assets (XXBT and TSLAx), AssetPairs (a pair on each venue, and TSLAxUSD with `aclass_base`), Ticker and Trades
(TSLAxUSD with `asset_class`); `requires`-expressions that hold `fees` and `fees_maker` gone. In `test_order_type.cpp`, 2 more:
the venue's two spellings, and REST's spellings of time in force and self-trade prevention, which Step 5 tested only through
AddOrder's body.

*Live, once.* Each public request with each new parameter, through the library, from a scratch program against `api.kraken.com`
(2026-11-29). Every one answered ok:
- `assetVersion=1` gave the keys `BTC` and `BTC/USD` on Assets, AssetPairs (base `BTC`, quote `USD`, `fee_volume_currency` `USD`),
  Ticker, OHLC, Depth and Trades.
- `asset_class=tokenized_asset` answered for TSLAxUSD on Ticker, OHLC (475 daily candles), Depth and Trades (with a `trade_id`);
  Ticker's `asset_class=forex` with no pair answered 1466 tickers.
- AssetPairs' `execution_venue=bitnomial_exchange` answered 29 pairs, all on that venue, and `international,bitnomial_exchange`
  one pair of each. `country_code` answered 1295 pairs for `US` and 1429 for `GB`, of 1437 with none (with curl, the xStock
  pairs, `aclass_base=tokenized_asset`, are 356 for each of `US`, `GB` and `FR`).
- `pair=TSLAxUSD` is found only with `aclass_base=tokenized_asset`: without it, "EQuery:Unknown asset pair".

*Checkpoint.*
- `debug-macos-arm64`: no warning; **735 of 735**; with the gate and the benchmarks, **855 of 855**.
- `ubuntu-dev`: `debug-linux-arm64` with the gate and the benchmarks, 38 objects, no warning, **855 of 855** (52.4 s); `release-`,
  `asan-` and `tsan-linux-arm64` built, 36 objects each, no warning.
- GCC 15.2: the three trees and the debug tree with the benchmarks, built in full: 157, 159, 158 and 184 objects, no warning.
- The comparison scripts, taught `append_query` and `read_cursor`: no documented request parameter that a type cannot send, and
  every documented field read except AssetPairs' deprecated `lot`, `fees` and `fees_maker`. The cells that are not "—" are those
  that Steps 4 and 5 explain: the per-item fields of the Ledgers list form and of the two batches.

Committed as `8de843c` and pushed; #82 is closed with its comment.

*What differed from the plan.*
- The DepositMethods example has `"limit":false`, which the appendix did not name: the old parser read `limit` as a string and threw
  on the document's own example. `limit` is optional, and false reads as unset.
- The DepositAddresses example has an address with `memo`, where the schema has `tag` ("tags for XRP deposit addresses and memos
  for STX"): both are read, and the comment at the type says why.
- A first probe reported that `country_code=US` left out TSLAxUSD. The request had no `aclass_base=tokenized_asset`, without which
  no xStock pair is found; the comment at `GetAssetPairsRequest` says so.
- `execution_venue` is the member `execution_venues` (R1).
- The `std::string_view` change to the plan's helpers was not planned.

### Step 7 — The prose

*Start from green.* `8de843c`, the Step 6 checkpoint, and `ccaf065`, its record.

*The change.*
- The README's Kraken sections:
  - the channel table has `Level3` (`Level3SubscribeRequest`, `Level3Message`), where a sentence said that level3 has no typed
    request or message; which endpoint each private channel is on;
  - the subscription parameters, under the pages' names; the refusal of `snapshot` on `executions`; the unsubscribe that
    `cancel()` sends;
  - a table of the WebSocket trading methods, with the one-order `CancelOrderRequest` (#83) and the dead man's switch;
  - what the REST requests send (the document's names, `otp`, `account_id`, the xStock parameters), and the rows that the REST
    tables lacked (`QueryOrdersRequest`, `QueryTradesRequest`, `QueryLedgersRequest`, `CreateSubaccountRequest`).
  Step 5 rewrote the sentence that one `OrderParams` serves both transports.
- The comment at the top of `types.hpp`, which said that its order structs are shared between REST and WebSocket (R8). The other
  headers' comments were rewritten by the steps that changed them: `ws_api.hpp` in Steps 1 and 2, `rest_api.hpp` and the
  signature in `auth.hpp` in Step 4.
- `ws_client.hpp` has `LEVEL3_WS_URL`, `wss://ws-l3.kraken.com/v2`. The level3 page names an endpoint of its own, and the
  comment that Step 2 wrote said "the authenticated endpoint"; the comment is corrected, and the README names the constant.
- `docs/agent-add-exchange.md` names no Kraken type that changed, and is unchanged.

*Tests.* In `test_kraken_ws_subscriptions.cpp`, 1 more: the three endpoints, as the pages name them.

*Checkpoint.*
- `debug-macos-arm64`: no warning; **736 of 736**; with the gate and the benchmarks, **856 of 856**. `test_readme_snippets`
  holds every C++ block of the README, and no README or header text names a member that is gone (a `grep` for each name of the
  migration table below; the hits are REST members of the same name that remain, `hold_trade` and `orders_cancelled`).
- `ubuntu-dev`: `debug-linux-arm64` with the gate and the benchmarks, no warning, **856 of 856** (52.0 s); `release-`, `asan-`
  and `tsan-linux-arm64` built, no warning.
- GCC 15.2: the three trees and the debug tree with the benchmarks, built in full: 157, 159, 158 and 184 objects, no warning.

### Step 8 — Record, and the milestone

The commits, one for each step: Step 0 `3f84946` and `e1b631f`, Step 1 `9f08a7b`, Step 2 `ec21b65`, Step 3 `0d36e00`, Step 4
`f3b5ae6`, Step 5 `53e5e6d`, Step 6 `8de843c`, Step 7 `7f1216c`; the records of Steps 1 to 6 are `f82381c`, `b806550` and
`ccaf065`. Each step's checkpoint is in its record: green on Apple clang with the clang-tidy gate, on GCC 13.3 with the gate in
`ubuntu-dev`, and in the three trees of the workflows (and, from Step 5, a debug tree with the benchmarks) on GCC 15.2, with no
warning anywhere. `debug-macos-arm64` went from 602 tests to 736, and from 746 to 856 with the gate. CI on `main`: both
workflows green for each of the six commits of Steps 1 to 6; Step 7's runs had not finished when this was written.

The milestone's eight issues (#66, #67, #77 to #82) are closed, each after a comment that says what changed and how it was
tested; the milestone is closed with them. Four issues that the work opened outside it are open: #83 (the common client resolves
a request with its first answer, the reason for D4), #84 (the 46 operations of D7), #85 (a request whose `to_json()` throws
leaves a pending entry in the common client) and #86 (`const char*` for read-only text, in code older than this plan).

*What differed from the plan*, over all the steps: the defects found by testing against the documents' own examples (R7), which
the appendix had not listed, are in the records of Steps 2, 4, 5 and 6, and each is fixed; Step 7 added `LEVEL3_WS_URL`, the one
change to code in a step of prose.

### Step 9 — Release v3.0.0 (D8)

*Before the notes* (`docs/dev-recipes.md`).
- `git log v2.2.1..HEAD`: every commit since the tag is this plan's, besides `1696513`, the docs commit that marked the plans of
  v2.2.1 released. The tag is `4ce070b`; this plan measured at `1696513`, which has the same `include/` and `src/`.
- `git diff v2.2.1 -- include` changes only the Kraken headers. The eight issues that the release fixes are closed; #57 and
  #69, which the v2.2.1 notes list as open, are open still, and this release does not touch them.
- The layout: a generated program printed `sizeof` and `alignof` of each struct of the Kraken headers at `v2.2.1` (`git archive`
  into a scratch directory) and at the bump, with Apple clang (libc++, arm64). 78 of the 130 types that both versions have
  change size, none changes alignment, 3 are gone and 17 are new; the notes list them.

*The release.*
- `decaf29` `chore: bump version to 3.0.0`: the `project(...)` line; the README's `GIT_TAG`, its two `find_package(cryptocogs 3)`
  lines and a sentence on moving from 2.x; the sentence of `CLAUDE.md`.
- The gate on `decaf29`, no warning anywhere: `debug-macos-arm64` with the clang-tidy gate and the benchmarks, **856 of 856**;
  `release-macos-arm64`, **736 of 736**; in `ubuntu-dev`, `debug-linux-arm64` with the gate and the benchmarks, **856 of 856**
  (the bump recompiles nothing), and the `release-`, `asan-` and `tsan-linux-arm64` trees built; with GCC 15.2, the three trees
  and a debug tree with the benchmarks, built in full.
- The annotated tag `v3.0.0` on `decaf29`, whose message starts `v3.0.0 - The Kraken API as documented`; `gh api` shows the tag
  object pointing at the bump.
- The [GitHub Release](https://github.com/tomlin256/cryptocogs/releases/tag/v3.0.0), marked Latest: the migration table,
  what was sent or read wrongly, what is added, the layout, the issues that stay open, and the gate. Its text and the tag's
  passed `check_public_leaks.py` (exit 0) first.
- The notes say that an AddOrderBatch order carried six of its sixteen fields (`ordertype`, `type`, `volume`, `price`,
  `cl_ord_id`, `userref`): the message of the Step 5 commit, `53e5e6d`, says four.

### Step 10 — After the push

- On `decaf29`, with the options of `CLAUDE.md`, no warning in either build:
  - `asan-macos-arm64` (`ASAN_OPTIONS=detect_stack_use_after_return=1:strict_string_checks=1`,
    `UBSAN_OPTIONS=print_stacktrace=1`): **739 of 739**;
  - `tsan-macos-arm64` (`TSAN_OPTIONS=second_deadlock_stack=1`), configured here for the first time: **738 of 738**.
- CI on `main`: both workflows green for each commit of Steps 1 to 7, and for the release commit `decaf29`. On `decaf29`,
  `CMake on a single platform` is one job of 14 steps with no annotation, and `clang-tidy` is one job of 9 steps with no annotation. The docs commits start no
  run, and the nightly `sanitizers.yml` covers the x86_64 sanitizer trees.
- No finding, so no issue.

### Migration from v2.2.1

From `git diff 1696513 -- include`, compared member by member: every public member that is removed, renamed or retyped, and
what replaces it. New members, types and converters are not listed; the header comments say what each sends and reads.

**REST** (`exchange::kraken::rest`)

| v2.2.1 | v3.0.0 |
|---|---|
| `AddOrderRequest::params` (`OrderParams`) | `pair` and `order`, a `RestOrder` with AddOrder's names (`ordertype`, `type`, `volume`, `price`, `price2`, `trigger`, `oflags`, `timeinforce`, ...) |
| `AddOrderBatchRequest::orders` (`std::vector<OrderParams>`) | `std::vector<RestOrder>` |
| `apply_order_params_to_rest` | gone: `build()` writes the order |
| `EditOrderRequest::volume`, `display_vol` (`double`) | `TickPrice` |
| `EditOrderRequest::price`, `price2`; `AmendOrderRequest::limit_price`, `trigger_price` (`double`) | `RestPrice`: absolute, or relative with `+`, `-` or `#`, in the quote currency or in percent |
| `AmendOrderRequest::order_qty`, `display_qty` (`double`) | `TickPrice` |
| `EditOrderRequest::cl_ord_id` | gone: EditOrder does not document it |
| `EditOrderResult::txids`, `BatchOrderResult::txids` (`std::vector<std::string>`) | `txid` (`std::optional<std::string>`): the answers carry a string |
| `CancelOrderRequest::txid` (`std::string`) | `std::optional<std::string>`, beside `cl_ord_id`: set exactly one |
| `start`, `end` of `GetClosedOrdersRequest`, `GetTradesHistoryRequest` and `GetLedgersRequest` (`double`) | `TimeOrId`: a unix timestamp or an id |
| `ofs` of the same three | gone (deprecated): `with_cursor`, `cursor`, and the result's `cursor` |
| `GetLedgersRequest::aclass` | gone (deprecated): `assets_by_class`, a list of `{asset, aclass}` |
| `QueryLedgersRequest::trades` | gone (deprecated) |
| `LedgersResult::count` (`int32_t`) | `std::optional<int32_t>`: null reads as unset |
| `AssetPairInfo::fees`, `fees_maker` | gone (deprecated: always empty) |
| `DepositMethod::limit` (`std::string`) | `std::optional<std::string>`: unset for `false`, the document's "no limit" |

**Shared** (`exchange::kraken`)

| v2.2.1 | v3.0.0 |
|---|---|
| `OrderParams::symbol`, `deadline`, `validate` | gone: `OrderParams` is an order of a WebSocket `BatchAddRequest`, which has the three |

**WebSocket** (`exchange::kraken::ws`)

| v2.2.1 | v3.0.0 |
|---|---|
| `CancelOnDisconnectRequest`, `CancelOnDisconnectResponse`, `MessageKind::CancelOnDisconnectResponse` | `CancelAllOrdersAfterRequest`, `CancelAllOrdersAfterResponse`, `MessageKind::CancelAllOrdersAfterResponse` (the method `cancel_all_orders_after`) |
| `CancelOrderRequest::order_ids`, `cl_ord_ids` | `order_id`, `cl_ord_id` or `order_userref`: one order per request (#83); several go in a `BatchCancelRequest` |
| `CancelOrderResponse::orders_cancelled`, `CancelOrderResult` | `order_id`, `cl_ord_id` and `warnings` of the one order |
| `BatchCancelRequest::order_ids` | `orders` (required), beside `cl_ord_ids` |
| `BatchCancelResponse::orders_cancelled` | `count` |
| `BatchAddResult::success`, `error` | gone: they are the response's; an order has `order_id`, `cl_ord_id`, `order_userref`, `warnings` |
| `AmendOrderRequest::triggers` | `trigger_price` and `trigger_price_type` |
| `EditOrderRequest::order_id` (optional) | `std::string` (required), with `symbol` |
| `EditOrderRequest::cl_ord_id`, `new_cl_ord_id`; `EditOrderResponse::cl_ord_id` | gone: edit_order does not document them |
| `SubscribeRequest::snapshot_trades` | `snap_trades`, beside `snap_orders`; `snapshot` on `executions` is refused (deprecated) |
| `ExecutionData::leaves_qty` | gone: the executions page does not document it |
| `BalanceData::hold_trade` | gone: the balances page does not document it (`wallets` has the balance of each wallet) |
| `InstrumentInfo::margin_initial` (`int32_t`) | `std::optional<double>`: every value measured is a fraction |
| `OHLCData::timestamp` | gone (deprecated): `interval_begin` |

**What is sent and read differently, with the same members**
- REST sizes and prices are exact decimals: `std::to_string` sent `0.12345678` as `0.123457` and `0.00000001` as `0.000000`.
- A REST order's `leverage` is what is set: a set `margin` sent `leverage=5`. A set REST bool is sent when false too.
- REST time in force is upper case, with FOK; WebSocket writes `fok`.
- The REST signature covers the query, for `account_id`.
- An unsubscribe carries the subscription's parameters (depth, interval, event trigger, venue), without which Kraken answered
  "Subscription ... not Found".
- `KrakenWsClient` resolves a request with its first answer, as before: hence one order per `CancelOrderRequest` (#83).
