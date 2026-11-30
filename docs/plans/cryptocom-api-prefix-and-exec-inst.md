# Crypto.com: `API_PREFIX` is a `std::string_view`, `exec_inst` is typed, and v4.0.0

**Status:** Approved as written (2026-11-30), so D1 to D3 stand at their defaults; D2 was settled with Rob after Step 1 and read
against Crypto.com's schema before the release (the *Outcome*). **Done (2026-11-30).** #87 is closed; #88, which the work opened,
is open. Released in [v4.0.0](https://github.com/tomlin256/cryptocogs/releases/tag/v4.0.0) (2026-11-30).

Closes [#87](https://github.com/tomlin256/cryptocogs/issues/87).

**Milestone:** none. #87 has none, and none of the four open milestones (fetched dependencies, CI, the tests' determinism, the
REST transport) is about the public types.

## Problem

`include/exchange/cryptocom/rest_api.hpp` declares two public text constants as `inline constexpr const char*`, the only two left
in the checkout outside a C interface. `test_read_only_text` names them as its one exception (`UNTIL_A_MAJOR`), until #87 is done.

| Line | Constant | Used |
|---|---|---|
| 54 | `API_PREFIX = "/exchange/v1/"` | `src/cryptocom/rest_api.cpp:45` (`endpoint`) and `:257` (`build_private`), each as `std::string(API_PREFIX)` |
| 296 | `EXEC_INST_POST_ONLY = "POST_ONLY"` | the comment above it tells a caller to write `req.exec_inst = {EXEC_INST_POST_ONLY}`; `tests/unit/test_cryptocom_rest_requests.cpp:173` does |

`CryptoComCreateOrderRequest::exec_inst` (line 307) is a `std::optional<std::vector<std::string>>`, sent as a JSON array of strings
and omitted when unset or empty (`rest_api.cpp:365`).

### What each design breaks (measured at `0011adc`)

Three `git archive` copies of `include`, `src` and `tests`, and each of the 107 units of `debug-macos-arm64`'s compile database
compiled against each copy with `-fsyntax-only` and the unit's own flags (`-Wall -Wextra -Wpedantic -Werror`, Apple clang):

| Copy | Change | Units that fail | The line |
|---|---|---|---|
| control | none | 0 of 107 | |
| views | both constants `inline constexpr std::string_view` | 1 | `test_cryptocom_rest_requests.cpp:173`: `no viable overloaded '='` |
| typed | `API_PREFIX` a view; `enum class ExecInst : std::uint8_t { PostOnly, SmartPostOnly }`; `exec_inst` a `std::optional<std::vector<ExecInst>>`; `EXEC_INST_POST_ONLY` removed; `src/` unchanged | 1 | `test_cryptocom_rest_requests.cpp:173`: `use of undeclared identifier 'EXEC_INST_POST_ONLY'` |

Both `API_PREFIX` lines of `src/` compile with a view unchanged: each builds a `std::string` from it.

**The trap in the typed copy.** `rest_api.cpp:365`, `params["exec_inst"] = *exec_inst;`, compiles unchanged and sends numbers. A
scratch program with that line, under the same flags, prints `{"exec_inst":[0,1]}`: nlohmann 3.12 writes an enum as its number
unless `JSON_DISABLE_ENUM_SERIALIZATION` is defined, and nothing here defines it. The venue would refuse the order. What catches it
is `CreateLimitOrder_PostOnly_SetsExecInstArray`, which asserts `["POST_ONLY"]`; `expect_signed_envelope` does not, because it
recomputes the signature from the body's own params.

**No design keeps callers' source and meets #87's bar** ("neither constant is a `const char*`, and `test_read_only_text` has no
exception for them"). A literal wrapper that converts to `std::string`, `std::string_view` and `const char*` keeps the three
spellings compiling, but its conversion is a `const char*`, so the gate keeps an exception. A typed field beside `exec_inst`, with
the old one deprecated, adds a member, and a layout change to a public type is a major here too (`CLAUDE.md`, *Releasing*).

### The venue's values for `exec_inst`

- `POST_ONLY`: read from the Exchange v1 reference by plan cryptocom-create-order-exec-inst.
- `SMART_POST_ONLY`: in Crypto.com's changelog for `private/create-order` and `private/create-order-list`, and in the rows of
  `get-open-orders`, `get-order-detail` and `get-order-history`, as a web search returned it.
- An isolated-margin value, which goes with `isolation_id`, `leverage` and `isolated_margin_amount`: margin, which the adapter
  does not cover (`README.md`, *Crypto.com*).

The reference table itself was not read for this plan: the docs moved from `exchange-docs.crypto.com` to
`exchange-developer.crypto.com`, and the fetch of the new page was refused in this session. Step 0 reads it.

**Green at the start.** `debug-macos-arm64`: 738 of 738 (7.6 s with `-j8`).

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. `exec_inst` is typed.** *Default:* `enum class ExecInst : std::uint8_t` in `exchange::cryptocom` (`types.hpp`, beside the
  other converters), `std::string cryptocom_exec_inst_to_string(ExecInst)`, and `exec_inst` a `std::optional<std::vector<ExecInst>>`
  (an optional field is a `std::optional`, `docs/agent-add-exchange.md` §4), still omitted when unset or empty.
  `EXEC_INST_POST_ONLY` goes. A caller writes `req.exec_inst = {ExecInst::PostOnly}`; a misspelt value is a compile error, not a
  refusal by the venue; and the field is typed as `side`, `type` and `time_in_force` of the same struct are, and as Kraken's
  `RestOrder::oflags` (`std::vector<OrderFlag>`). `API_PREFIX` becomes an `inline constexpr std::string_view`, as the text constants
  of `cryptocom/ws.hpp` are (`MARKET_WS_URL`, `WS_HOST`, `USER_BALANCE_CHANNEL`). *Cost:* the set is closed. A value Crypto.com adds later needs a release (an enumerator is additive, a
  minor), and a caller who sends another string today cannot. No `from_string`: no response is read for `exec_inst`.
  *Alternative:* both constants become `std::string_view` and `exec_inst` keeps `std::vector<std::string>`. The documented line
  then is `req.exec_inst = {std::string(EXEC_INST_POST_ONLY)}`, longer than `{"POST_ONLY"}`, so the constant saves nothing; the set
  stays open.
- **D2. The values are `PostOnly` and `SmartPostOnly`.** *Default:* both, so that the closed set loses no spot value that the
  changelog names; Step 0 reads the `private/create-order` table for their spelling and whether they may be sent together. If it
  says they exclude each other, `build()` refuses both with `std::invalid_argument`, as `RestOrder` refuses `fcib` with `fciq`, and
  a test holds it; otherwise the venue answers. If the page cannot be read, Step 0 stops and asks. *Alternative:* `PostOnly` alone,
  the one value read from the reference so far.
- **D3. The release is v4.0.0, at the end of this plan.** Both changes break callers' source. *Default:* `chore: bump version to
  4.0.0` after Step 3; the notes carry a migration table of three rows; `find_package(cryptocogs 4)`. #76 (the unused
  `TypedPublicRequest` and `TypedPrivateRequest` of `common/rest.hpp`) and #72 (the include sets of the public headers) each have a
  way out that breaks callers too, and each has its decision open; neither is in this plan, so a break they choose waits for the
  next major. *Alternative:* no release until #76 and #72 are decided, so that the three share a major; until then `main` carries
  a break under version 3.0.0.

## Rules for every step

- No comment records history (global rule): a comment says what the code is, and none cites #87 once Step 3 is done.
- A step that breaks callers' source is a `feat!:` commit with a `BREAKING CHANGE:` footer and `See #87.` (no closing keyword; the
  issue is closed by hand in Step 5).
- The checkpoint, as in plan read-only-text-string-view: `debug-macos-arm64` built, and its whole ctest; `build/bench-macos-arm64`
  (Debug with benchmarks and clang-tidy, as `clang-tidy.yml` builds) built, and the `clang_tidy_` tests of the units the step
  changed; then, never alongside a Mac build, `release-`, `asan-` and `tsan-linux-arm64` built and tested with GCC 13 in
  `ubuntu-dev`, with CI's sanitizer options. Commit by path after reading the diff of each file, `git fetch`, push.

## Steps

### Step 0 — Approval, the issues, the table (docs)

- Commit this plan as approved; comment on #87 with its URL.
- Read the `exec_inst` row of `private/create-order` at `exchange-developer.crypto.com` (D2), and quote it in the Outcome.
- Open an issue (`enhancement`, no milestone): "nlohmann writes an enum as its number: an enum assigned to a request's JSON
  instead of its converter's string compiles". Measured here: 21 public enums, no `to_json` for any; with
  `-DJSON_DISABLE_ENUM_SERIALIZATION=1` all 107 units compile and the trap above is `no viable overloaded '='`; a deleted
  `to_json(json&, ExecInst)` beside the enum makes a value and a vector of them fail the same way. The first changes every unit's
  definitions, and a caller's units would see the enum overloads that ours do not; the second is one declaration per enum that is
  sent. Both are a decision of their own.
- Each text passes `check_public_leaks.py --tree` (exit 0) before it is posted.
- **Done:** `test_plan_docs` passes; #87 names this plan; the row is quoted; the new issue exists and is linked from here.

### Step 1 — `API_PREFIX` is a `std::string_view`

- `include/exchange/cryptocom/rest_api.hpp:54`: `inline constexpr std::string_view API_PREFIX = "/exchange/v1/";`, and
  `#include <string_view>`.
- `src/cryptocom/rest_api.cpp:257`: `build_private`'s path is `endpoint(method)`, the helper of the public requests, which builds
  the same string (`std::string(API_PREFIX).append(method)`).
- **Tests** (`test_cryptocom_rest_requests.cpp`):
  - `static_assert(std::is_same_v<decltype(API_PREFIX), const std::string_view>)` and `static_assert(API_PREFIX == "/exchange/v1/")`.
  - The line changes the path of all eight private requests, and `expect_signed_envelope` (which asserts the path and the
    signature) reads three of them today: `GetOrderDetail`, `GetOpenOrders_WithInstrument` and `GetTrades_LimitSerialisedAsString`
    call it too, and `CancelAllOrders` and `GetOrderHistory`, which have no request test, get one each (the path, the method, the
    optional `instrument_name` and `limit` sent as strings, and omitted when unset).
  - Unchanged, and holding the value: the path of each public request test.
- **Done:** `test_read_only_text` counts 1 line of the constants that wait for a major (it counted 2); the checkpoint is green.

### Step 2 — `exec_inst` is a list of `ExecInst`, and `EXEC_INST_POST_ONLY` goes (D1, D2)

- `include/exchange/cryptocom/types.hpp`: `#include <cstdint>`; `enum class ExecInst : std::uint8_t { PostOnly, SmartPostOnly };`
  with a comment naming the wire string of each and why the isolated-margin value is not offered;
  `std::string cryptocom_exec_inst_to_string(ExecInst v);`, which returns `std::string` as its three siblings do; the conversion
  policy at the top gains `ExecInst`: to_string alone, as no response is read for it.
- `src/cryptocom/types.cpp`: a `switch`, and `throw std::invalid_argument("Unknown ExecInst")` after it, as
  `cryptocom_tif_to_string` has.
- `include/exchange/cryptocom/rest_api.hpp`: lines 294 to 296 go; line 307 is `std::optional<std::vector<ExecInst>> exec_inst;`, its
  comment saying that it is sent as a JSON array of the strings, in its order, and omitted when unset or empty.
- `src/cryptocom/rest_api.cpp:365`: `build()` writes a `json::array()` of `cryptocom_exec_inst_to_string(e)`, never the vector
  itself (the trap).
- **Tests:**
  - `test_cryptocom_types.cpp`: `static_assert` that `ExecInst`'s underlying type is `std::uint8_t` (`<cstdint>`, `<type_traits>`);
    `ExecInst_ToString` for both values; an unknown value (`static_cast<ExecInst>(2)`, defined for a fixed underlying type) throws
    `std::invalid_argument`.
  - `test_cryptocom_rest_requests.cpp`: `CreateLimitOrder_PostOnly_SetsExecInstArray` sets `{ExecInst::PostOnly}` and still expects
    `["POST_ONLY"]`; new: `SmartPostOnly` sends `["SMART_POST_ONLY"]`; an `exec_inst` set to an empty vector is omitted; and, if
    the table allows both together, both are sent in the order given, else D2's refusal and its test.
  - Unchanged, since the wire format is the same array of strings: `CryptoComParamsToStr.ArrayOfStrings_IteratesAndRecursesElementwise`
    and `CryptoComSign.ComposesHexHmacOfDocumentedDigest_WithExecInst`.
- **Done:** `test_read_only_text` counts the 7 lines of a C interface and 0 of the constants; a scratch copy with `build()` put back
  to `params["exec_inst"] = *exec_inst` compiles and fails `CreateLimitOrder_PostOnly_SetsExecInstArray`; the checkpoint is green.

### Step 3 — The gate has no exception

- `tests/cmake_checks/check_read_only_text.cmake`: `UNTIL_A_MAJOR`, its loop, its count and its paragraph of the header go; the
  status line says the files read and the lines of a C interface.
- `check_read_only_text_fixtures.cmake`: the accepted case `until_a_major` becomes a refused one, the two constants as `const char*`
  in `include/exchange/cryptocom/rest_api.hpp`, each line named; `views` no longer expects "and 0 of the constants"; the closing
  message no longer names them.
- **Done:** both tests pass on the checkout; a scratch copy of the check with `UNTIL_A_MAJOR` put back fails
  `test_read_only_text_fixtures` on the refused case; no C++ changes, so the checkpoint is the Mac's whole ctest and the three
  Linux trees' ctest.

### Step 4 — Release v4.0.0 (D3)

As `docs/dev-recipes.md` ("Releasing", "Before the release notes") and the global `git-github.md` say:

- `git log v3.0.0..HEAD` (besides this plan's: the docs commit that recorded v3.0.0, and the seven commits of plan
  read-only-text-string-view, which change nothing a caller compiles against), `git diff v3.0.0 -- include` with the access of each
  changed member, and `gh issue view` on #86 and #87.
- `sizeof` and `alignof` of `CryptoComCreateOrderRequest` and the other Crypto.com request types at `v3.0.0` and at the bump. The
  expectation is no change (an optional vector of either element has the same size); the release is a major for the source break.
- `chore: bump version to 4.0.0`: the `project(...)` line; the README's `GIT_TAG`, its two `find_package(cryptocogs 4)` lines, the
  `SameMajorVersion` sentence, and a sentence on moving from 3.x; the sentence of `CLAUDE.md` that says `find_package(cryptocogs 3)`.
- The gate on the bump, no warning anywhere: on the Mac, `debug-macos-arm64` with the clang-tidy gate and the benchmarks, and
  `release-macos-arm64`; in `ubuntu-dev`, `debug-linux-arm64` with the gate and the benchmarks, and the `release-`, `asan-` and
  `tsan-linux-arm64` trees; with GCC 15.2, CI's compiler, the three trees built (`docs/dev-recipes.md`).
- The annotated tag `v4.0.0` on the bump, its message starting `v4.0.0 - `; `gh api` shows it points at the bump. The GitHub Release,
  marked Latest: the migration table, the commits since `v3.0.0` under *Changed*, the layout, the gate. The tag's and the notes'
  text pass `check_public_leaks.py` (exit 0) first.
- CI is read after the tag; the docs commit of Step 5 is pushed only once the bump's run has finished.
- **Done:** `gh release list` shows v4.0.0 Latest, not a draft; `test_package_version` passes at 4.0.0.

### Step 5 — Outcome (docs)

- The Outcome: what each step measured; the release; left for later, `asan-` and `tsan-macos-arm64` full suites on the bump.
- #87: a closing comment (what was done, the release, the issue of Step 0), audited, then closed by hand.

## Self-review

- **The values of D2** come from a changelog through a search, not from the table. Step 0 reads the table before Step 2 writes
  them; a spelling the table does not have would be refused by the venue on every order that sends it.
- **The fetch was refused** in this session (WebFetch, `exchange-developer.crypto.com`). Step 0 needs it allowed, or the row pasted.
- **The trap** of the typed design compiles. Step 2's request tests assert the strings, and its mutation check proves that they
  catch the vector written whole. The class (any of the 21 enums) is the issue of Step 0, #88, not this plan's.
- **Callers break,** by design: three rows of the migration table, Crypto.com only. A project that asks for
  `find_package(cryptocogs 3)` is refused v4.0.0 and keeps building against 3.x until it changes that line.
- **A closed set** (D1) refuses what the venue adds until a release adds it, and offers no isolated margin.
- **Two private requests had no request test** (`CancelAllOrders`, `GetOrderHistory`), and three tests skipped the envelope check.
  Step 1 changes the path line that all eight share, so it adds those tests rather than leaving the gap to an issue.
- **GCC.** Only Apple clang compiled the measurement; each checkpoint builds the Linux trees with GCC 13, and the release with 15.2.
- **clang-tidy 23** reads the new code at each checkpoint (`bugprone-unchecked-optional-access` on `*exec_inst`, which `build()`
  reads after `exec_inst &&`).
- **`CLAUDE.md`** (20234 of 21000 bytes) changes at the release only, by one number.
- **This plan names no plan path that does not exist,** because `test_plan_docs` reads every file for `docs/plans/<x>`.
- **Another session's files** may be in the checkout: each commit is by path, after reading the diff of each file. The untracked
  `.DS_Store` is not this plan's.

## Not here

- Reading `exec_inst` from the order records (`CryptoComOrder`, the user order channel): no response is read for it, and a new
  member changes `CryptoComOrder`'s layout, a major of its own that #87 does not ask for.
- The `const std::string&` parameters of the public converters (`cryptocom_side_from_string` and the rest), as plan
  read-only-text-string-view left them: a pattern of its own.
- The isolated-margin value and its fields: margin is out of the adapter's scope.

## Outcome

Each step adds its record here when it is done.

### Step 0

`7515192` `docs(plan): cryptocom-api-prefix-and-exec-inst approved as written`, pushed (documentation only, so no CI run). #87 has a
comment with this plan's URL, what it changes and why that is a major. The issue of the enum class is
[#88](https://github.com/tomlin256/cryptocogs/issues/88) (`enhancement`, no milestone, as none of the open ones fits; the
repository has kind labels only, so no area), its body the three measurements and three ways out. Both texts passed
`check_public_leaks.py --tree` (exit 0) before they were posted; #88's label and milestone were read back with `gh issue view`.

**The table was not read.** `exchange-developer.crypto.com/exchange/v1/rest-ws/index.html` answers an automated fetch with HTTP
403, so the site's other pages were not tried. Two repositories of Crypto.com's own GitHub organisation list the values instead:

- `crypto-com/crypto-agent-trading`, `crypto-com-exchange/SKILL.md` at `92e80c5`: "`--exec-inst` | `POST_ONLY`,
  `SMART_POST_ONLY`, `REDUCE_ONLY`, `ISOLATED_MARGIN`".
- `crypto-com/cdcx-cli`, `plugins/cdcx-cli/skills/cdcx-place-limit-order/SKILL.md` at `4d1112e`:
  "`[--exec-inst POST_ONLY|REDUCE_ONLY|SMART_POST_ONLY|ISOLATED_MARGIN]`". Its TUI sends `["ISOLATED_MARGIN", "REDUCE_ONLY"]` to
  close an isolated position and `["REDUCE_ONLY"]` to close a cross-margin one, and its isolated-margin skill passes
  `--exec-inst ISOLATED_MARGIN --exec-inst POST_ONLY`: one array carries more than one value.

Neither says whether `POST_ONLY` and `SMART_POST_ONLY` may be sent together. `REDUCE_ONLY` is a fourth value, which the list under
*Problem* lacks; the CLI sends it to close a margin position, so it is out of scope as the isolated-margin value is. D2 waits for
Rob: the row pasted, or these sources taken for the spellings with the pair left to the venue, or `PostOnly` alone. Step 1 does
not depend on D2 and goes first.

### Step 1 — `API_PREFIX` is a `std::string_view`

`200997d` `feat!: Crypto.com API_PREFIX is a std::string_view`. `API_PREFIX` is an `inline constexpr std::string_view`, and
`build_private`'s path is `endpoint(method)`. The request tests gained two `static_assert`s (the type, `const std::string_view`,
and the value), `expect_signed_envelope` in `GetOrderDetail`, `GetOpenOrders_WithInstrument` and
`GetTrades_LimitSerialisedAsString`, and four tests: `CancelAllOrders_WithInstrument`, `CancelAllOrders_NoInstrument_EmptyParams`,
`GetOrderHistory_InstrumentAndLimit` and `GetOrderHistory_NoFilters_EmptyParams`, two for each request where the plan said one,
so that each filter is seen set and unset.

**Deviation: the gate changed in this step.** With `API_PREFIX` a view, the header of `check_read_only_text.cmake` still said that
it waited for a major as an exception. So `UNTIL_A_MAJOR` holds `EXEC_INST_POST_ONLY` alone and the header says so; the fixtures'
`until_a_major` case holds that one line and expects "1 of the constants", and a new refused case, `api_prefix`, has both
constants as `const char*` and must name line 1 and not line 2. A scratch copy of the check with `API_PREFIX` put back into
`UNTIL_A_MAJOR` fails `test_read_only_text_fixtures` on `api_prefix` ("was accepted, want refused"). Step 3 has one constant left
to take out, and turns `until_a_major` into a refused case beside `api_prefix`.

*Checkpoint:* `debug-macos-arm64` 742 of 742 (the 738 and four new tests); `test_read_only_text` counts the 7 lines of a C
interface and 1 of the constants (it counted 2); `build/bench-macos-arm64` built with no warning, and the 24 `clang_tidy_` tests
of the Crypto.com units, with the version, checks, units and canary tests, pass. In `ubuntu-dev` with GCC 13.3, `release-`,
`asan-` and `tsan-linux-arm64` recompiled 8 objects each with no warning and pass 742, 745 and 744 with CI's sanitizer options;
after the gate's change, the Mac passes 742 of 742 again and each Linux tree passes the two read-only text tests.

### D2, settled after Step 1, and the table read before the release

Rob chose the spellings of Crypto.com's own repositories (the record of Step 0): `ExecInst` is `PostOnly` and `SmartPostOnly`, the
two may be set together, `build()` sends them in the order given, and nothing refuses the pair, "since no source says they
exclude each other".

**The table, read after Step 2.** Rob asked for a fetch from the Mac with a browser's User-Agent. The URL of Step 0 answered 403
again, with an S3 `AccessDenied` body: the page is not there, and the 403 was never a refusal of automated clients, so the
inference of Step 0 that the site's other pages should not be tried was wrong. The reference in machine-readable form, which
Crypto.com's own CLI reads (`crypto-com/cdcx-cli`, `crates/cdcx-core/src/openapi/fetcher.rs`), is under
`https://exchange-developer.crypto.com/exchange/v1/openapi/`: `exchange-openapi.generated.yaml` (OpenAPI 3.0.3) and
`exchange-schema.generated.yaml`, both 200 on 2026-11-30. They say:

- `exec_inst` of `private/create-order` (`CreateOrderParamsBase`): an array of `ExecInstCreateOrder`, "Optional array of execution
  instructions. POST_ONLY and SMART_POST_ONLY mutually exclusive."
- `ExecInstCreateOrder`: `POST_ONLY`, `REDUCE_ONLY`, `SMART_POST_ONLY`, `ISOLATED_MARGIN`, `MARGIN_ORDER`; "Execution instruction
  for create-order. POST_ONLY and SMART_POST_ONLY mutually exclusive."
- The trading guide of the spec: "Execution instructions are passed as an array in `exec_inst`. Multiple instructions can be
  combined." `POST_ONLY`: "Order is rejected if it would take liquidity. Ensures maker fee." `SMART_POST_ONLY`: "If the order
  would take liquidity, it is repriced to the best maker level instead of being rejected." `REDUCE_ONLY`: "Order can only reduce
  an existing position, not increase or open a new position."

The spellings hold. The pair is the case that D2 itself decides: `build()` refuses it with `std::invalid_argument`, in either
order, as `RestOrder` refuses `fcib` with `fciq`, and a test holds it (`ea148ce`, before the release). `MARGIN_ORDER` is a fifth
value, of margin like `REDUCE_ONLY` and `ISOLATED_MARGIN`, and is not offered either.

`CreateLimitOrder_TwoExecInsts_SentInTheOrderGiven` of Step 2 sent the pair in reverse order; it became
`CreateLimitOrder_PostOnlyWithSmartPostOnly_Refused`, which expects the refusal in both orders. With the two values excluding
each other no accepted list has an order to keep, so the member's comment no longer says "in this order", and the sorting mutant
of Step 2 has nothing left to change. In a scratch copy, with a control run first: `build()` without the refusal (`if (false &&
…)`) fails the refusal test, and a refusal that looks only at the first value fails its second half ("throws nothing"). The
harness found the object to delete under a target name that does not exist (`exchange_cryptocom`; the target is `cryptocom`), so
the second mutant first ran in the same second as the build before it and compiled nothing; with the path fixed it compiled one
object and failed as above. The mutants of Step 2 each compiled one object, so they stand.

### Step 2 — `exec_inst` is a list of `ExecInst`, and `EXEC_INST_POST_ONLY` goes; with Step 3

`4ca9aa9` `feat!: Crypto.com exec_inst is a list of ExecInst, and the read-only text check has no exception`. `types.hpp` declares
`enum class ExecInst : std::uint8_t { PostOnly, SmartPostOnly }`, its comment naming each wire string and why `REDUCE_ONLY` and
`ISOLATED_MARGIN` are not offered, and `cryptocom_exec_inst_to_string`, a `switch` and then `std::invalid_argument`; the
conversion policy has its line. `CryptoComCreateOrderRequest::exec_inst` is a `std::optional<std::vector<ExecInst>>`, and
`build()` writes a `json::array()` of the strings, its comment citing #88. `EXEC_INST_POST_ONLY` is gone.

Tests: the `static_assert` on the underlying type, `ExecInst_ToString` and `ExecInst_ThrowsForAValueOutsideTheEnumerators`
(`test_cryptocom_types.cpp`); `CreateLimitOrder_PostOnly_SetsExecInstArray` with `{ExecInst::PostOnly}`, and three new request
tests: `CreateLimitOrder_SmartPostOnly_SetsExecInstArray`, `CreateLimitOrder_TwoExecInsts_SentInTheOrderGiven` (the two in reverse
enumerator order) and `CreateLimitOrder_EmptyExecInst_Omitted`. The two tests of `test_cryptocom_auth.cpp` that sign an
`exec_inst` are unchanged, as the wire format is.

Mutants, each in a scratch copy of the checkout built offline (`-DFETCHCONTENT_FULLY_DISCONNECTED=ON`, Crypto.com only), each
test run alone under `timeout 10`, after a control run in which the six create-order tests pass:

| Mutant | Builds | Fails |
|---|---|---|
| `build()` assigns the vector whole: `params["exec_inst"] = *exec_inst;` | yes, under `-Werror` | `PostOnly` (`[0]` for `["POST_ONLY"]`), `SmartPostOnly`, `TwoExecInsts` |
| an empty list is sent: `if (exec_inst)` | yes | `EmptyExecInst_Omitted` |
| the values are sorted before they are sent | yes | `TwoExecInsts` |
| the checker of `6610cc2`, whose `UNTIL_A_MAJOR` holds `EXEC_INST_POST_ONLY`, with the new fixtures | | `public_constants`: line 2 not named |
| `API_PREFIX EXEC_INST_POST_ONLY` added to `C_INTERFACES` | | `public_constants`: accepted |

The harness's first run did not apply the whole-vector mutant: it counted the multi-line text with `grep -cF`, which counts
lines (3), and refused. Counted with perl, the mutant applied.

**Deviation: Step 3 is in this commit.** With `EXEC_INST_POST_ONLY` gone, the header of `check_read_only_text.cmake` would have
said that it waits as an exception. So `UNTIL_A_MAJOR`, its loop, its count and its paragraph go, and the status line says the
files read and the lines of a C interface; in the fixtures, `views` no longer expects "and 0 of the constants", the case
`until_a_major` and Step 1's `api_prefix` become one refused case, `public_constants`, that must name both lines, and the closing
message names views and C interfaces. The comment above `test_read_only_text` in `tests/CMakeLists.txt` said "one of the two
constants of cryptocogs#87"; Step 1 left it so, which was wrong after Step 1, and this commit says what the check holds.
`tests/CMakeLists.txt` is in the key of CI's dependency cache, so the next run fetches again once.

*Checkpoint:* `debug-macos-arm64` 747 of 747 (742 and five new tests); `test_read_only_text` counts the 7 lines of a C interface
and nothing else; `build/bench-macos-arm64` built with no warning, and the 24 `clang_tidy_` tests of the Crypto.com units, with
the version, checks, units and canary tests, pass. In `ubuntu-dev` with GCC 13.3, `release-`, `asan-` and `tsan-linux-arm64`
recompiled 10 objects each with no warning and pass 747, 750 and 749. CI on `200997d`: both workflows green.

### Step 3 — The gate has no exception

Done in the commit of Step 2.

### Step 4 — Release v4.0.0

*Before the notes.*
- `git log v3.0.0..HEAD`: 13 commits: `a453ef4`, which recorded v3.0.0; the seven of plan read-only-text-string-view, which change
  no public header; and this plan's five.
- `git diff v3.0.0 -- include` changes `cryptocom/rest_api.hpp` and `cryptocom/types.hpp` alone: `API_PREFIX`,
  `EXEC_INST_POST_ONLY`, `ExecInst` and the converter at namespace scope, and `exec_inst`, a member of a struct; all public.
- #86 is closed; #87 is open until Step 5; #88 is open, and the notes list it with #72 and #76.
- The layout: a program printed `sizeof` and `alignof` of the 52 non-template Crypto.com types at `v3.0.0` (`git archive` into a
  scratch directory) and at HEAD, with Apple clang (libc++, arm64). None changes; `CryptoComCreateOrderRequest` is 216 bytes,
  aligned to 8, in both, and `ExecInst` is new (1 byte). The release is a major for the source break alone.

*The release.*
- `ea148ce` `fix: Crypto.com refuses PostOnly with SmartPostOnly in exec_inst`, before the bump (D2, above).
- `7986b43` `chore: bump version to 4.0.0`: the `project(...)` line; the README's `GIT_TAG`, its `find_package(cryptocogs 4)` line,
  the `SameMajorVersion` sentence and a sentence on moving from 3.x; the sentence of `CLAUDE.md`.
- The gate, on the tree that the two commits then recorded, no warning anywhere:
  - the Mac (Apple clang, LLVM 23's clang-tidy): `build/bench-macos-arm64` (Debug, the gate and the benchmarks) 867 of 867, all
    120 `clang_tidy_` tests among them; `debug-macos-arm64` and `release-macos-arm64` 747 of 747 each;
  - `ubuntu-dev` (GCC 13.3, clang-tidy 23.1.6): `bench-linux-arm64` (Debug, the gate and the benchmarks) 867 of 867;
    `release-`, `asan-` and `tsan-linux-arm64` 747, 750 and 749, with CI's sanitizer options;
  - GCC 15.2 (a throwaway `ubuntu:26.04`, CMake 4.2.3, a copy of the working tree, the dependencies of `debug-linux-arm64`, whose
    tags match the pins): `release-`, `asan-` and `tsan-linux-arm64` and a Debug tree with the benchmarks built in full, 157, 159,
    158 and 184 objects, no warning; the release and asan trees pass 747 and 750.

  The Mac and `ubuntu-dev` had passed the same gate once before, on the bump without the refusal; the refusal's commit is why it
  ran again, and GCC 15.2 ran once, after it.
- The annotated tag `v4.0.0` on `7986b43`, its message starting `v4.0.0 - Crypto.com: API_PREFIX is a std::string_view, and
  exec_inst is a list of ExecInst`; `gh api` shows the tag object pointing at the bump.
- The [GitHub Release](https://github.com/tomlin256/cryptocogs/releases/tag/v4.0.0), marked Latest, not a draft: the migration
  table, what is added and changed, the layout, what is not in it, and the gate. Its text and the tag's passed
  `check_public_leaks.py` (exit 0) first. Writing them caught two claims to correct: the digit tables of plan
  read-only-text-string-view are in three `auth.cpp` files, not Crypto.com's alone, and the two constants were the last
  `const char*` text outside a C interface, not the last of all.
- `test_package_version` passes at 4.0.0, in each ctest above.
- CI on `7986b43`, pushed together with `ea148ce` and read after the tag: `CMake on a single platform` and `clang-tidy` green. On
  `4ca9aa9` and `200997d`, both green too. This record was pushed after the bump's runs had finished.

### Step 5 — Outcome

This record; #87's closing comment, audited, and the issue closed by hand; plan read-only-text-string-view marked as released in
v4.0.0, which carries its commits.

*Left for later:* the `asan-` and `tsan-macos-arm64` full suites on `7986b43`.
