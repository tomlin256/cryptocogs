# Kraken book levels carry the numbers as the venue printed them

**Status:** Done, and released in v5.2.0 (2026-12-26). The design was revised while it was built: see "Revision"
below, which replaces D2 and the release's version.

Closes [#121](https://github.com/tomlin256/cryptocogs/issues/121).

## Problem

The Kraken WebSocket v2 `book` channel sends a `checksum` with every message: the CRC-32 of the top ten asks and
then the top ten bids, each level's price and then its quantity as the venue printed them, with the decimal point
and the leading zeros removed. The library delivers the checksum (`BookData::checksum`) and each level as two
doubles (`BookEntry`), read from a parsed `nlohmann::json` that keeps no text of a number. A double does not hold
the digits of every quantity the venue prints, so a caller cannot check the checksum the library hands it. #121
has the rule, the cause and the measurements; the two that set this design:

- At 8 printed decimals, a double holds a quantity's digits only below 2^26 units (67,108,864). Above, two
  quantities the venue prints differently parse to one double.
- A four-minute run of the public endpoint held levels of up to 53,261,939.26326634 units, and a rebuild from the
  doubles got 207 of 1,887 checksums wrong.

How far it reaches, measured on the public REST endpoint the same day (`AssetPairs` for `lot_decimals`, `Ticker`
for the last price), over the 621 USD pairs that were online:

| A level worth less than | Pairs where it passes what a double holds |
|---|---|
| 1,000 USD | 0 |
| 10,000 USD | 10 |
| 100,000 USD | 30 |
| 1,000,000 USD | 71 |

The lowest was `FLOKI/USD` (8 lot decimals, last price 0.00001523): a level of 1,022 USD. `lot_decimals` is 8 for
184 of the pairs and 5 for 437.

## Design

**D1. `WireNumber`: a number's text, held inline.** A new type in `exchange::kraken::ws`
(`include/exchange/kraken/ws_api.hpp`, bodies in `src/kraken/ws_api.cpp`):

```cpp
// A number of a frame as the venue printed it. Empty when the value was not read from a frame's text.
class WireNumber {
public:
    static constexpr std::size_t kMaxSize = 31;

    WireNumber() = default;
    // Throws std::length_error naming the text when it is longer than kMaxSize.
    explicit WireNumber(std::string_view text);

    bool             empty() const noexcept;
    std::string_view text() const noexcept;          // "36430436.79559571"
    // The text without its decimal point and its leading zeros, which is what the venue's checksum is
    // made of: "3643043679559571"; "0.05006000" gives "5006000". Appends nothing for an empty number.
    void             append_digits(std::string& out) const;

private:
    std::array<char, kMaxSize> text_{};
    std::uint8_t               size_{0};
};
```

It is text, not an integer of digits, because the length is the venue's: a 64-bit integer overflows at 1.8e11
units of an 8-decimal quantity, which is a level of 2.8 million USD on the lowest-priced pair measured above, and
31 characters is 22 digits before the point of such a quantity. It is inline, so a level allocates nothing. The
text keeps the point, so a caller can also read the exact decimal value from it.

**D2. The levels gain the two texts; the doubles stay.**

```cpp
struct BookEntry {
    double     price{0.0};
    double     qty{0.0};
    WireNumber price_text;
    WireNumber qty_text;
};
```

`Level3Order` gains `limit_price_text` and `order_qty_text` the same way. Every present reader of `price` and
`qty` is unchanged, and `{price, qty}` still initialises a level. `sizeof(BookEntry)` goes from 16 to 80, which
is a layout change to a public type: the release is a major, 6.0.0.

**D3. The common client hands a push type the frame's text when the type asks for it.** Today a push is built
with `PushMsg::from_json(j)`. A push type may instead declare

```cpp
static PushMsg from_frame(const json& j, std::string_view raw);
```

and the client calls that one when it exists (a `requires` in `send_subscribe`, `ws_client.inl`), with the text
`on_raw_message` was given. The stored push callback becomes `void(const json&, std::string_view)`; that type is
private to the client. A push type without `from_frame` is built as today, so no other venue and no other Kraken
channel changes. Method responses are not given the text: no response carries a checksum.

**D4. `BookMessage::from_frame` reads the texts from the frame, and proves each one.** It builds the message
with `from_json`, then walks the frame's text once: each `"price"` and `"qty"` key, in order, with the number
token after it, is written into the levels. The walk follows the text: it notes each `"symbol"`, `"bids"` and
`"asks"` key it passes, so a level is matched by its place in its own array, whatever order the venue writes the
arrays in. Then it checks, and throws `std::runtime_error` naming the symbol and the token when a check fails:

- the walk found exactly as many prices and quantities as the message has levels, and
- each text parses to exactly the double beside it.

A throw from `from_frame` reaches the error handler's `on_malformed_frame` with the frame, as a throw from
`from_json` does. So a level's text is either the venue's or the frame is refused: a format the walk misreads
cannot deliver a wrong or a missing text silently. A JSON string cannot hold the bytes `"price":` (a quote inside
a string is written `\"`), so a symbol or a timestamp cannot be taken for a key. Whitespace around the colon is
accepted.

Why a walk over the text and not a second parse. Measured in a scratch program (Apple clang, `-O2`, an Apple
silicon Mac) on frames of the captured run, 200,000 repetitions each:

| | Snapshot, 10 + 10 levels (1,029 bytes) | Update (231 bytes) |
|---|---|---|
| `json::parse`, as today | 6,170 ns, 105 allocations | 1,465 ns, 41 allocations |
| Added by a walk over the text with the parse-back check | 942 ns, 0 allocations | 177 ns, 0 allocations |
| Added by `json::sax_parse` keeping `number_float`'s text | 3,803 ns, 8 allocations | 859 ns, 8 allocations |

The walk adds 12 % to an update's parse and allocates nothing; the SAX pass adds 59 % and eight allocations a
frame. A single pass that builds the DOM and keeps the text needs nlohmann's `detail::json_sax_dom_parser`, which
is not public API. These numbers are a scratch program's; step 3 replaces them with the benchmark's.

`BookData::from_json` and `BookMessage::from_json` stay, for a caller that has no text: the levels' texts are
then empty, and the comment at `BookEntry` says so.

**D5. The venue's checksum rule lives in the library.**

```cpp
// The checksum Kraken sends with a book message, for a book whose levels are best first: the CRC-32 of
// the digits of the first ten asks and then the first ten bids, each level's price and then its quantity.
// nullopt when one of those levels carries no text.
std::optional<std::uint32_t> book_checksum(std::span<const BookEntry> asks, std::span<const BookEntry> bids);
```

The rule is the venue's, the fixture that proves it is here, and a caller that keeps a book should not have to
write it again. The CRC-32 (IEEE 802.3, table-driven) is a private function in `src/kraken/`; no new dependency.
The library does not keep a book or compare the checksum itself: the merge and what to do about a mismatch are
the caller's.

**D6. `level3`.** `Level3Message::from_frame` fills `limit_price_text` and `order_qty_text` by the same walk
(keys `"limit_price"` and `"order_qty"`) with the same checks. No checksum function for `level3`: its channel
needs a token, so its rule cannot be measured here without credentials, and an unmeasured rule is not shipped.

## Steps

Each step: build and `ctest` on Apple clang (`debug-macos-arm64`) and on GCC in the container
(`release-linux-arm64`), checkpoint commit `(plan kraken-book-wire-digits, step N)`, push.

1. **`WireNumber`.** Tests, new `tests/unit/test_kraken_wire_number.cpp`: empty by default; `text()` returns what
   was given; `append_digits` for `36430436.79559571`, `0.05006000`, `48429.0`, `5`, `0.00000000` (appends
   nothing: a zero quantity is a removal and is never a level of a book) and an empty number; 31 characters accepted, 32 throw naming the text;
   `static_assert(sizeof(WireNumber) == 32)`.
2. **The client hands over the frame's text.** `ws_client.hpp`, `ws_client.inl`, `ws_client.cpp`. Tests in
   `tests/unit/test_ws_client.cpp`: a push type with `from_frame` receives the exact text the connection
   delivered; a push type without it is built by `from_json` as before; a `from_frame` that throws is reported
   to `on_malformed_frame` with the frame and the client goes on to the next frame.
3. **The book's texts.** `BookEntry`, `BookMessage::from_frame`, the walk and its checks. A fixture of real
   frames, `tests/unit/data/kraken_book_large_qty.jsonl`: a snapshot and a contiguous run of updates from the
   public endpoint that holds levels above 2^25 units (the run #121 measures, or a fresh one shown to hold
   them). Tests in `tests/unit/test_ws_responses.cpp`: a frame whose quantity has 17 significant digits gives
   every digit back while its double does not; every level of every fixture frame has both texts and each
   parses to its double; a number the venue prints without a point; a removal (`0.00000000`); `from_json` leaves
   the texts empty; a frame with a level's `qty` key missing, and one whose text does not parse to the double
   (built by hand), throw naming the symbol. In `tests/unit/test_ws_client.cpp`: a book subscription over the
   mock connection delivers the texts. Benchmarks in `tests/benchmarks/bench_kraken_ws.cpp`: `BM_BookFromFrame`
   at the depths of `BM_BookFromJson`, and `BM_OnRawMessage_BookPush`; their numbers go under "As built" beside
   the scratch ones. If the walk costs more than a quarter of `BM_BookFromJson` at depth 10, stop and tell Rob.
4. **`book_checksum`.** Tests: the CRC-32 of `"123456789"` is `0xCBF43926` and of the empty string 0; the
   fixture merged in the test (a zero quantity removes, each side cut to ten), every frame's `checksum`
   reproduced, the snapshot's included; a book with eleven levels a side uses ten; a level without text gives
   `nullopt`; a hand-built book with a level above 2^26 units gives the CRC-32 of the string the rule spells
   out.
5. **`level3`.** `Level3Order`'s two texts and `Level3Message::from_frame`. Tests beside the existing
   `Level3` ones: the texts of the documented example frame, and the two refusals of step 3.
6. **Docs.** The comment blocks at `BookEntry`, `Level3Order` and the push-type concept in `ws_client.hpp`;
   `docs/agent-add-exchange.md` gains the line that a push type which needs a frame's text declares
   `from_frame`; `README.md` only where it shows a book level. `CLAUDE.md` is not touched: no new rule, command
   or trap.
7. **Release 6.0.0.** As `docs/dev-recipes.md` "Releasing" and "Before the release notes": the `sizeof` table
   (`BookEntry` 16 to 80, `Level3Order`), the gates on the Mac and in the container, the tag and the GitHub
   Release. The notes say what a caller that builds a `BookEntry` or reads `sizeof` must know. Then this plan is
   marked released.

## Revision (2026-12-26): the texts are opt-in

Step 3's benchmark tripped its own stop rule: built as D2 to D4 say, the walk added 1,381 ns to
`BM_BookFromJson`'s 499 ns at depth 10 (277 %, against "a quarter"), and 352 ns to the 1,830 ns of a real two-level
update through the client, for every caller of the book channel, whether or not it checks a checksum. Rob's
decision: the texts are opt-in. This replaces D2, D4's last paragraph, D6's types and step 7's version:

- `BookEntry`, `BookData`, `BookMessage`, `Level3Order`, `Level3Data` and `Level3Message` are as in 5.1.0: same
  members, same size, built by `from_json`, no walk. A `BookSubscribeRequest` costs what it did.
- `BookTextSubscribeRequest` is the same subscription (same frames out, same route key) whose messages are
  `BookTextMessage`: `BookTextData` and `BookTextEntry`, which is `price`, `qty`, `price_text`, `qty_text`.
  `BookTextMessage` has `from_frame` only, so a level of one always has both texts. `book_checksum` takes
  `BookTextEntry`. `Level3TextSubscribeRequest`, `Level3TextMessage`, `Level3TextData` and `Level3TextOrder` are
  the same for `level3`.
- A client holds one callback for a route key, and both request types route on the channel's name, so a client
  subscribes to a channel with the one request type or the other.
- No public type changed layout, so the release is a minor: 5.2.0.

Steps 1, 2 and 4 stand. Steps 3 and 5 were committed in the first form and reworked in one commit after them.

## As built

**The cost of the texts**, measured with the benchmarks (Apple clang, Release, an Apple silicon Mac, median of 5),
on `make_book_json`'s frames, whose prices are printed with 17 significant digits:

| Depth (levels a side) | `BM_JsonParse_BookRaw` | `BM_BookFromJson` | `BM_BookTextFromFrame` | Paid for the texts |
|---|---|---|---|---|
| 10 | 4,832 ns | 438 ns | 1,886 ns | 1,448 ns |
| 50 | 20,156 ns | 1,679 ns | 8,039 ns | 6,360 ns |
| 100 | 38,889 ns | 3,173 ns | 15,682 ns | 12,509 ns |
| 500 | 192,621 ns | 15,290 ns | 77,140 ns | 61,850 ns |

A real two-level update through the client: `BM_OnRawMessage_BookPush` 1,716 ns, `BM_OnRawMessage_BookTextPush`
2,046 ns. About 850 ns of the 1,448 at depth 10 is the parse-back check (forty `std::strtod` calls); the rest is
the walk and the two texts written into each level. Only a subscription made with a `…Text…` request pays it.

**Deviations.**

- `BookData::from_json` read a level's `price` and `qty` with `operator[]` on a `const json`, which is an assertion
  in a debug build and undefined otherwise when the key is missing. It reads them with `at()`, so a level without
  one throws `json::out_of_range` (step 3's "a frame with a level's `qty` key missing" needed a defined outcome).
- The walk reads every string to its closing quote and follows the nesting, instead of searching for the bytes of
  a key: a key is told from a string value by the colon after it.
- A `level3` order that the venue sends without `limit_price` or `order_qty` is refused by
  `Level3TextMessage::from_frame`; `Level3Message::from_json` reads 0 for it, as before.
- A third benchmark, `BM_JsonParse_BookRaw`, gives the parse that precedes both messages.
- The two forms of each type are read from a parsed frame by one template each in `src/kraken/ws_api.cpp`.

## Outcome

Released as [v5.2.0](https://github.com/tomlin256/cryptocogs/releases/tag/v5.2.0), a minor: `sizeof` of
`BookEntry`, `BookData`, `BookMessage`, `Level3Order`, `Level3Data`, `Level3Message` and `ExchangeWsClient` is as
at v5.1.0 (Apple clang with libc++, GCC 13 with libstdc++).

- #121's "done when": `BookFromFrame.AQuantityOfSeventeenDigitsKeepsEveryDigitThatItsDoubleDoesNot`;
  `BookChecksum.ReproducesEveryChecksumOfTheCapturedRun` (1,888 messages, 2,708 levels, from the texts alone);
  `level3` has the texts through `Level3TextSubscribeRequest`.
- Gates before the tag, all green: `debug-`, `asan-` and `tsan-macos-arm64` built and tested; the clang-tidy tests
  on the Mac (benchmarks on); in the container (GCC 13) `release-` and `asan-linux-arm64` built and tested,
  `tsan-linux-arm64` and the benchmarks built. CI (GCC 15.2, clang-tidy) was green for each step commit seen.
- Left for later: the `tsan-linux` tests, which only CI's nightly run can execute; GCC 15 was not built locally.
- Not closed here, as planned: a `level3` checksum function.

## Self-review

- **Risk: the walk reads a format, not JSON.** It is safe only because of D4's two checks, so they are the first
  thing tested, on every frame of the fixture. The cost of a venue change the walk cannot follow is every book
  frame refused, loudly, until a release; the cost without the checks would be wrong digits, silently.
- **Risk: a parse-back that is not exact.** The check parses the text with `std::strtod`, which is what
  nlohmann's lexer parses a number with, so the two agree by construction; step 3 confirms that in nlohmann's
  source at the pinned tag. If they ever disagreed, every frame would be refused and the fixture tests would
  show it before a release.
- **Risk: 31 characters.** A longer number throws and the frame is refused. The longest in the captured run is
  17; 31 is 22 digits before the point at 8 decimals.
- **Cost: a level is five times larger.** A depth-1000 snapshot is 2,000 levels: 160 KB where it was 32 KB,
  copied once into the callback's argument. Callers that keep `BookEntry` values pay it per level kept.
- **Cost: a major release** for two members. A side structure that kept `BookEntry` at 16 bytes (the texts in a
  parallel vector of `BookData`) would avoid the major and make every caller pair the two by index; the plan
  takes the major.
- **Assumption: the venue prints a book number once, as the checksum uses it.** The fixture's 1,887 updates
  agree. If a frame ever disagrees, step 4's fixture test is where it shows.
- **Not closed here: a `level3` checksum function** (D6), for want of a measurement that needs credentials.
- **Not touched:** the other venues (none sends a book checksum the library delivers), method responses, and
  #101, which D3 does not depend on: the callback's type changes, not how callbacks are keyed.
