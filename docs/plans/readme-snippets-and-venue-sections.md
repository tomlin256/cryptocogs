# Docs and headers are accurate, part 2: README code the build compiles, the Coinbase and Crypto.com sections, two comments

**Status:** Approved as written (2026-11-29), so D1 to D6 stand at their defaults. **Done (2026-11-29).** #71, #73, #74 and #75 are
closed, and so is the milestone; so is #76, which the work opened (plan common-rest-no-request-templates). D4 stood at no
release; Rob then asked for one, and this work, with the two plans before it, is
[v2.2.1](https://github.com/tomlin256/cryptocogs/releases/tag/v2.2.1) (Step 6).

Closes [#71](https://github.com/tomlin256/cryptocogs/issues/71), [#73](https://github.com/tomlin256/cryptocogs/issues/73),
[#74](https://github.com/tomlin256/cryptocogs/issues/74) and [#75](https://github.com/tomlin256/cryptocogs/issues/75), which Step 0
opened for the README code that does not compile (D1).

**Milestone:** [Docs and headers are accurate](https://github.com/tomlin256/cryptocogs/milestone/1): "README, the add-an-exchange
playbook, example comments, plan-doc links and public headers say what the code and the build do today." These are its last three
issues, and Step 4 closes it.

**Follows:** [plan docs-and-headers-accurate](docs-and-headers-accurate.md), which opened all three.
**Not here:** the unused includes of public headers ([#72](https://github.com/tomlin256/cryptocogs/issues/72), no milestone); the
code blocks of the playbook (audited claim by claim by the plan above; they quote declarations, they do not make calls); Quick
start lines for the two venues; what becomes of the two common request templates that nothing derives from
([#76](https://github.com/tomlin256/cryptocogs/issues/76), D5); a release (D4).

## Problem

Measured at `d145e6c`.

| Issue | It says | Today |
|---|---|---|
| #74 | The description of `CRYPTOCOGS_BUILD_BENCHMARKS` says Kraken only, and names a plan | Holds: `tests/benchmarks/CMakeLists.txt` makes one executable per enabled adapter, four in all |
| #73 | The comment above `TypedPublicRequest` in `common/rest.hpp` gives every private request `build(const Auth&)` | Holds, and the comment is false in one more way: no request derives from either template (below) |
| #71 | The README has no section for Coinbase or Crypto.com | Holds: one sentence, under *REST — timeouts*, names their two REST clients |

The README is also false in places that no issue names: six of its C++ blocks do not compile, and one command line exits with an
error (below). That is the milestone's goal too, so this plan takes it (D1), and holds the README's code to code that the build
compiles, so that the next rename turns something red (D2).

### What I checked (2026-11-29, `d145e6c`)

**#74.** `CMakeLists.txt:60` declares `option(CRYPTOCOGS_BUILD_BENCHMARKS "Build Kraken performance benchmarks (plan
kraken-performance-profiling)" OFF)`. `tests/benchmarks/CMakeLists.txt` makes `kraken_benchmarks`, `binance_benchmarks`,
`coinbase_benchmarks` and `cryptocom_benchmarks`, each behind its adapter's flag, and the comment above the root's benchmark block
says so. No check reads an option's description.

**#73.** `git grep 'rest::Typed'` over `include`, `src` and `tests` finds nothing: no adapter derives from
`exchange::rest::TypedPublicRequest` or `exchange::rest::TypedPrivateRequest`. Each adapter declares its own `PublicRequest` and
`PrivateRequest`, with the `build` its signing needs as a pure virtual, and its own `TypedPublicRequest<R>` and
`TypedPrivateRequest<R>` over them; its client's two `execute` overloads select on those bases
(`std::is_base_of_v<PublicRequest, Req>`). A private request's `build` is `build(const KrakenCredentials&)` and
`build(const CryptoComCredentials&)`, which put the nonce or the signature in the body (Kraken's calls `KrakenAuth::sign` itself), and
`build()` for Binance and Coinbase, whose clients sign the result (`BinanceAuth::sign`, `CoinbaseAuth::sign`). The playbook (§2)
already says that the adapters mirror the templates.

In the same header the comment on `IRestAuth::sign` names Kraken and "Binance (Step 4)", a step of a plan it does not name; Coinbase
implements `IRestAuth` too, and Crypto.com does not (its `sig` is in the body). Four more comments cite a step of a plan they do not
name, which is plan multi-exchange-abstraction: `binance/auth.hpp:68` ("see Step 3 notes in the plan"), `kraken/auth.hpp:76`
("Option 2, Step 3"), and `src/CMakeLists.txt:13` and `:96` (`(Step 9)`, `(Step 4+)`). The first of the two in `src/CMakeLists.txt`
also says that "both exchange libraries link it PUBLIC, so a Binance-only build never references the Kraken library": four link it.

**#71.** Both adapters are built by default and installed as `cryptocogs::coinbase` and `cryptocogs::cryptocom`.

| | Coinbase (`exchange::coinbase::rest`, `::ws`) | Crypto.com (`exchange::cryptocom::rest`, `::ws`) |
|---|---|---|
| REST, public | 8 requests: time, products, product, book, ticker, trades, candles, stats | 5: instruments, tickers, book, candlestick, trades |
| REST, private | 8: accounts, account, place, get and list orders, cancel one and all, fills | 8: user balance, create, cancel one and all, order detail, open orders, order history, trades |
| WebSocket | `CoinbaseStreamClient`, pub/sub, not an `ExchangeWsClient`: ticker, level2 (and batch), matches, heartbeat, full, user (signed), raw | `ExchangeWsClient` behind a `HeartbeatResponder`: ticker, trade, book, candlestick on the market endpoint; user order and balance on the user endpoint, after `CryptoComAuthRequest` |
| Credentials | `CoinbaseCredentials{api_key, api_secret (base64), passphrase}`; `from_file(name)` reads TOML from `~/.coinbase/<name>` | `CryptoComCredentials{api_key, api_secret}`; `from_file(name)` reads TOML from `~/.cryptocom/<name>` |
| Examples (`--help`) | `coinbase_rest_client_example` (8 subcommands), `coinbase_ws_client_example` (5) | `cryptocom_rest_client_example` (5), `cryptocom_ws_client_example` (5) |

Orders go over REST on both. Public endpoints answer from this host (`GET https://api.exchange.coinbase.com/time` and
`https://api.crypto.com/exchange/v1/public/get-instruments`: 200), so the examples can be run.

**The README's code, compiled.** Each of the 16 ```` ```cpp ```` blocks was put in a function and compiled with `-fsyntax-only`
against `include/` and the fetched dependencies of `debug-macos-arm64` (Apple clang 21), with a declaration for each name that a
fragment takes from the text around it (`client`, `creds`, `webSocket`, `msg`, `j`, `sub`, `callback`). 10 compile. 6 do not:

| Line | Block | Error |
|---|---|---|
| 147 | `private_rest` | `exchange::kraken::rest::Credentials` does not exist (`KrakenCredentials`) |
| 240 | `private_ws` | a `case` label outside a `switch`; it also reads `resp.result->token` without a check |
| 435 | *Credentials* | `Credentials`, twice |
| 445 | *REST — public endpoint* | `GetTickerRequest` has no `pair` (it has `pairs`, an optional vector) |
| 479 | *REST — placing an order* | `limit_price` is a `std::optional<TickPrice>` and takes no `double`; `OrderParams` has no `qty` (`order_qty`) |
| 575 | *WebSocket — async variants* | `subscribe_async` returns one future of an (ack, handle) pair, not a future and a handle |

Compiled with only the includes they show, 5 of the 8 blocks that show includes fail, because they use `spdlog` and do not include
it (lines 67, 117, 147, 174, 208). And four statements next to the code do not hold:
- line 436, "line 1: api key, line 2: base64 secret": the file is TOML, `api_key = "..."` and `api_secret = "..."`;
- lines 289 and 300: Binance has the "same `execute(req)` / `execute(req, creds)` pattern as Kraken", with the call
  `client.execute(BinanceAccountRequest{}, BinanceCredentials{key, secret})`. The private `execute` takes a `BinanceAuth`, whose
  constructor is `explicit`, so that call does not compile;
- line 592: the `Level3` row of the channel table names `Level3SubscribeRequest` and `Level3Message`, which do not exist
  (`SubscribeChannel::Level3` and `MessageKind::Level3` do);
- lines 320 to 324: "the full Binance type/endpoint/channel reference … is in the comment block at the top of each header". Those
  four blocks are 5 to 10 lines and say what each header holds; the signing of `order.place` is described above its declaration in
  `ws_api.hpp`, and `BinanceAuth`'s above its own.

One command line does not hold either: line 202, `./build/bin/public_ws BTC/EUR`, exits 106 with "A subcommand is required". The
program takes a channel first (`public_ws ticker BTC/EUR`).

What holds: every name in backticks (140 distinct) is found in the tree, but for the two of the `Level3` row; each of the 31 rows of
the *REST endpoint reference* names a request whose declared response type is the row's; each of the 27 command lines names a
program that the build makes and flags that its `--help` lists, and the other 26 a subcommand it has. The 25 public lines were run
once against the live venues (2026-11-29, `debug-macos-arm64`, each under a 25 s watchdog): the other 24 exit 0, with market data
in their output (the REST ones in 1 to 14 lines, the WebSocket ones in 6 to 2023).

The code came from at least six changes, each of which left the README behind: the rename of `Credentials`, the TOML credentials
file, `TickPrice` prices, the field of `GetTickerRequest`, the result of `subscribe_async`, and `BinanceAuth`. Nothing compiles the
README, so nothing turned red. The command line came from one change, `public_ws` gaining its subcommands.

**Counts that D2 would make false.** `.github/workflows/clang-tidy.yml:11` (a comment) and
`tests/ci_checks/check_clang_tidy_workflow.cmake` (a comment and a message) say that the gate is 88 tests, 95 with the benchmarks,
and the message says "the seven benchmark files". True today; a new unit makes them false.

**The header comments the README points to.** The README sends a reader to the comment block at the top of Binance's `auth.hpp`,
`rest_api.hpp`, `ws_streams.hpp` and `ws_api.hpp`, and the new sections will send one to Coinbase's five headers and Crypto.com's six:
245 comment lines in those 15 and `common/rest.hpp`. None was audited claim by claim; the plan above audited the playbook only.

**Environment.** Docker Desktop is not running (`open -a Docker`, then `docker start ubuntu-dev`). `CLAUDE.md` is 19717 bytes of
21000. 41 GB of disk are free.

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. The README's code outside the three issues.** *Default:* fixed here (Step 2): the six blocks, the five missing includes,
  the four statements and the command line. Step 0 opens an issue for them in this milestone (`documentation`), with the table
  above, and Step 2 closes it. *Alternative:* the issue only, and the milestone stays open for it.
- **D2. Hold the README's code to code that the build compiles.** *Default:* yes. Each C++ block of the README is a copy of a file
  of a new directory, `tests/readme_snippets/`, which the build compiles and never runs; `test_readme_snippets`, a `cmake -P` check,
  holds the copies equal. The rules:
  1. Every fenced C++ block of `README.md` (info string `cpp`, `c++` or `cxx`; fence ```` ``` ```` or `~~~`) starts at column 0 and
     is directly preceded by a line `<!-- snippet: tests/readme_snippets/<file>.cpp -->`, which GitHub does not show.
  2. The block is the file's shown text: the lines between each `// README: begin` and the next `// README: end`, each run dedented by
     its own common indentation, the runs joined by one blank line. What is not shown is the function around a block, whose
     parameters are the names a fragment takes from the text around it (`client`, `creds`), and a fragment's includes.
  3. A block that shows an include shows every include of its file, so a block either shows all that it needs or nothing (a
     fragment).
  4. Every file of the directory is named by exactly one marker, is called `<venue>_<what>.cpp` for one of the four venues, and has
     at least one well-formed region.
  5. A checkout with no C++ block, or with an empty directory, is refused (a check must not pass by checking nothing). Every
     problem is listed in one run.

  `tests/CMakeLists.txt` makes `readme_snippets_<venue>` OBJECT libraries of the `<venue>_*.cpp` files behind each venue's flag, so
  the files compile with the project's flags (`-Werror`) on every compiler CI uses, and the clang-tidy gate takes each one as a unit
  as it takes every other source. *Cost*, sized on `test_readme_dependencies` (203 lines and 220 of fixtures): about 180 lines and
  220 of fixtures; 22 snippet files of about 30 lines with the banner (16 blocks today, 6 new in Step 3); 2 registrations and 4
  targets; one marker line per block in the README; a clause of about 170 bytes in `CLAUDE.md` (19717 of 21000); 22 more units
  in the build and in the gate (time measured in Step 2); the three gate counts above, which state no count after. *Alternative:*
  fix the blocks and compile them once in a scratch directory, with no check.
- **D3. Audit the header comments that the README points to.** *Default:* the comment block at the top of the 15 headers and the
  comments of `common/rest.hpp`, claim by claim as the playbook was (each claim a symbol, path or behaviour checked against the
  tree, and recorded); a false claim is corrected in the step, and a claim that the code fails gets an issue. *Alternative:* the 11
  of Coinbase and Crypto.com only.
- **D4. No release.** Nothing that a build of a downstream project sees changes: comments, an option's description, the README and
  targets that are built only with the tests. *Default:* it ships with the next release. *Alternative:* v2.2.1.
- **D5. The two common templates that nothing derives from.** *Default:* Step 0 opens an issue (`enhancement`, no milestone: none
  is about the API's shape): removing them changes a public header (a major), and deriving the adapters from them changes four
  adapters. The comment of #73 says what they are until then. *Alternative:* no issue.
- **D6. A check for the README's command lines.** *Default:* no. One line of 27 is wrong, from one change, and Steps 2 and 3 run
  every public line once. *Alternative:* `test_readme_command_lines`: for each `./build/bin/` line of a venue that the tree builds
  (the venue read from the program's prefix), the first argument is a subcommand that the program's `--help` lists, if it has any,
  and every `--flag` is in the subcommand's `--help`; no network, since only `--help` runs. About 90 lines and 120 of fixtures, which
  need small stand-in programs that print a help text.

## Steps

Commits go straight to `main` and are pushed after each checkpoint (they start CI runs, which are read in passing and not waited
for). No commit message carries a closing keyword: each issue is closed by hand after its closing comment, and every text posted
is audited with `check_public_leaks.py --tree` first. A checkout can hold another session's files (`.DS_Store` is untracked now):
commits are made by explicit path.

### Step 0 — Approval

You approve or edit. Then: commit this plan (`docs(plan): readme-snippets-and-venue-sections approved as written`, status line
changed), push (documentation only: no CI run), comment on #71, #73 and #74 with the plan's URL, and open the issues of D1 and D5
(their bodies name this plan). *Done when:* the five issues and the plan link each other.

### Step 1 — #74 and #73: an option's description, and the comments that name a venue or a step

*Start from green:* `debug-macos-arm64`, full build and ctest; the count is recorded, and anything red stops the plan there.

*Change.*
- `CMakeLists.txt`: the description says what the option builds, the benchmarks of each exchange adapter that is enabled, and names
  no plan.
- `common/rest.hpp`: the comment above the templates says that no adapter derives from them, that each declares bases of the same
  shape whose `build` its signing needs, and the two shapes of a private `build` with the venues of each; the comment on
  `IRestAuth::sign` names the three venues that implement it, what each injects, and that Crypto.com signs in `build`.
- The four other bare step references name plan multi-exchange-abstraction (the two headers) or go (`src/CMakeLists.txt`, where the
  sentence about two libraries says four adapters).

*Tests.* None is new: a description and comments change no behaviour. `cmake -LH` of a fresh scratch configure prints the new
description; each old text is grepped for and gone.

*Checkpoint.* `debug-macos-arm64` full build (every unit that includes `rest.hpp` is rebuilt) and ctest, no warning. Commit, fetch,
push, close #73 and #74 with their comments. *Done when:* the description and the comments are as above, and the build and the
ctest are as green as at the start.

### Step 2 — The README's code, compiled (D1, D2)

*Start from green* as in Step 1, with the clang-tidy gate on (`-DCRYPTOCOGS_CLANG_TIDY=clang-tidy`, off again after the step).

*The gap, shown,* in two halves, neither committed:
- The check and its fixtures are written first and run over the unedited README: red, 16 blocks with no marker.
- The 16 blocks go into snippet files as they stand (a function per block, whose parameters are the names the block takes from the
  text around it; the includes the block shows and no others) and the markers into the README: the check is green, and the build of
  the four `readme_snippets_*` targets is red with the six failures of the table and the five missing `spdlog` includes.

*Change.*
- `tests/doc_checks/check_readme_snippets.cmake` and `check_readme_snippets_fixtures.cmake`, registered in `tests/CMakeLists.txt`
  as `test_readme_snippets` and `test_readme_snippets_fixtures` (top level only, as `test_readme_dependencies` is).
- `tests/readme_snippets/`: 16 files whose code compiles, and the four targets.
- The README: the 16 blocks are the files' shown text; the five blocks show `#include <spdlog/spdlog.h>`; the TOML file is
  described as `KrakenCredentials::from_file` reads it; the Binance paragraph says `execute(req, auth)` and constructs the
  `BinanceAuth`; the `Level3` row goes, and a sentence says what the adapter does with that channel (read in this step); the Binance
  pointer says that the reference is in the comments of each header; line 202 names a channel, and is run once against Kraken.
- The three gate counts state no count: what they say is that the benchmark units are held, which is true at any count.
- `CLAUDE.md`: one clause under *Tests*: a C++ block of the README is a copy of a file of `tests/readme_snippets/`, which the build
  compiles: edit the file, then the block.

*Tests.*
- `test_readme_snippets` over the tree, and `test_readme_snippets_fixtures` over small checkouts made at run time. Accepted: blocks
  that agree with their files (one with includes, one fragment, regions with blank lines and mixed indentation, a `~~~` fence).
  Refused, each by a message that names the line or the file at fault: a block with no marker; a marker that names no file, or a
  file outside the directory; a marker before a block that is not C++; a block that differs by one line; a file named twice; a file
  that no marker names; a file with no venue prefix; a region with no end, an end with no begin, nested regions, a file with no
  region; a block that shows an include whose file has another outside its regions; an indented C++ fence; a README with no C++
  block; an empty directory; one run that names four problems.
- Hand-made changes, each in a scratch copy of the repository (`rsync -a --exclude 'build*' --exclude .git`; each old text asserted
  to occur once; the copy diffed against the tree), each of which must turn something red: a line of a README block edited; a line
  of a shown region edited; a marker deleted; a snippet file added that no marker names; a file renamed without its venue prefix;
  and `GetTickerRequest::pairs` renamed in `kraken/rest_api.hpp`, which must turn the build of `readme_snippets_kraken` red (the
  compile half bites). And a change to a scratch copy of the check script for each rule, each of which must turn a fixture red.
- The gate: the 16 new units pass clang-tidy, findings fixed in the snippets (a README block that reads an optional unchecked is
  bad advice), and its run time is recorded.

*Checkpoint.* New compiled code, so every compiler CI uses: `debug-macos-arm64` with the gate on, full build and ctest; in
`ubuntu-dev` (GCC 13.3, `clang-tidy-23`) `debug-linux-arm64` with the gate on, full build and ctest, and `release-`, `asan-` and
`tsan-linux-arm64` built; GCC 15.2 in the throwaway container of `docs/dev-recipes.md`, `release-`, `asan-` and `tsan-linux-arm64`
built. Commit, fetch, push, close the D1 issue with its comment. *Done when:* both halves of the gap were red as measured, the six
hand-made changes red, every build above without a warning, every run green, and every C++ block of the README held.

### Step 3 — #71: the Coinbase and Crypto.com sections (D3)

*Start from green* as in Step 1.

*Measured first.* The command line of each subcommand of the four new examples is run once against the live venue, before it is
written into the README: its exit status and first line of output are recorded (the 25 public lines of today were run for *What I
checked*). A line that fails is read before anything is written: a README that is wrong is put right, and a venue that refuses this
host is recorded as such. Nothing private is run (no credentials here).

*Change.*
- `## Coinbase` and `## Crypto.com`, after `## Binance` and shaped like it, as #71 lists: the namespace and the library; what the
  adapter covers and what it does not (orders over REST only; Coinbase's pub/sub client and why it is not an `ExchangeWsClient`; the
  Crypto.com WebSocket behind its heartbeat responder, and the `Host` header it needs); a command line for each subcommand group; a
  public REST block, a private REST block and a WebSocket block, each a snippet file; a pointer to the header comments.
- *Usage patterns, Credentials*: a table of the four venues, each with its credentials type, file and keys, as `from_file` reads them.
- D3: the audit, and each correction in the header it is in.
- The playbook: item 12 of §3, *README section*, with its snippet files, and a line in §5's done criteria. A venue added by the
  playbook today gets no README section, which is how #71 came about.

*Tests.* The 6 new snippet files are compiled and held by `test_readme_snippets`. Once, not as a test (tests have no network): a
scratch consumer project, configured with `find_package(cryptocogs 2)` against a scratch install of `release-macos-arm64`, compiles
all 22 snippet files against the installed headers (#71's bar) and runs every public snippet once against the live venue (each
snippet is a function with external linkage; a scratch `main` calls them). The private blocks are compiled and not run.

*Checkpoint.* As in Step 2: new compiled code. Commit, fetch, push, close #71 with its comment. *Done when:* every new command line
and every public snippet ran against its venue or is recorded as refused; the new blocks compile against the installed headers;
every claim of D3 is recorded with what it was found to be; every build and run green.

### Step 4 — Record, and the milestone

This plan's *Outcome*: commits, the figures measured above and again at each checkpoint, the audit's claims, and what differed from
the plan. Status line to Done. Full ctest (`test_plan_docs` reads the plans). Commit, fetch, push. Then the milestone is closed
(`gh api -X PATCH repos/tomlin256/cryptocogs/milestones/1 -f state=closed`) if no issue of it is open, and read back. *Done when:*
pushed, the *Outcome* holds measured figures only, and the milestone is closed or the issue that keeps it open is named.

### Step 5 — After the push

Not blocking. `asan-macos-arm64` and `tsan-macos-arm64`, full suites, with the options of `CLAUDE.md`. The push's CI runs are read
once they have finished, and not waited for. A finding gets its own issue. *Done when* the results are in the *Outcome*.

## Designs I rejected

- **Compile the README itself.** A generator turns each block into a translation unit in the build tree, with `#line` pointing at
  the README. One copy instead of two, but a fragment's context would need a language of its own in the markdown, an editor gives no
  completion inside a fence, and the clang-tidy gate selects every C++ source under the root that is not in `_deps`, so the
  generated units in `build/` would become units whose names carry the tree's.
- **One snippet file per venue, a named region per block.** 4 units instead of 22, but the file's includes are shared by its blocks,
  so rule 3 cannot hold: a block could show two includes and need four.
- **Compile the blocks in a test.** A `cmake -P` script cannot compile; it would need the compiler, the flags and the include path
  of each venue passed in through generator expressions, which is the build's work done twice.
- **Hold the playbook's code blocks too.** They quote declarations at namespace scope from headers that the playbook names; rule 2
  wraps a block in a function. The plan above audited them.

## Self-review — risks and assumptions

- **A README edit starts CI**, two runs per push; they are read, not waited for.
- **The markers are invisible on GitHub** (an HTML comment), so a reader sees no change; a renderer that shows HTML comments would
  show one line per block.
- **The wiring is not held by the check.** The check sees files, not targets: a `tests/CMakeLists.txt` that stopped making the four
  targets would leave the copies equal and nothing compiled. The venue prefix (rule 4) and the glob make a new file compiled
  without a CMake edit; removing the targets is a change to the build that a reader sees, as removing an example is. A check that
  read the targets would need a tree's `compile_commands.json`, which an Xcode or Visual Studio tree does not write.
- **22 more units** lengthen every build with the tests on, and the gate. The time is measured in Step 2; if it is large, one file per
  section (rejected above) is the way back, at the cost of rule 3.
- **Snippets are compiled, not run, by the tests.** Step 3 runs the public ones once against the live venues; a venue's later change
  to its wire format is what the examples, not the README, would show first.
- **A live venue can refuse this host** (a region rule, a rate limit). It is recorded, not worked around.
- **Docker Desktop is not running.** Steps 2 and 3 need it; if it will not start, the Linux and GCC 15.2 builds are skipped, the
  *Outcome* says so, and CI's two push workflows are the GCC 15.2 evidence.
- **The gate's count texts** are rewritten to state no count; `test_ci_clang_tidy` reads the workflow's code and not its comments, so
  the comment's rewrite cannot break it, and its message is text only.
- **This plan names no plan path that does not exist**, because `test_plan_docs` reads every file for `docs/plans/<x>`.
- **Hash and date assumptions:** every figure is at `d145e6c`, 2026-11-29, Apple clang 21 and LLVM 23; each is measured again in its
  step, and the *Outcome* records the new figure.

## Outcome

Each step adds its record here when it is done.

### Step 0

`f97ca37` `docs(plan): readme-snippets-and-venue-sections approved as written`: pushed, no CI run (documentation only). Issues
opened: [#75](https://github.com/tomlin256/cryptocogs/issues/75) *README: six C++ blocks do not compile, and four statements and a
command line do not hold* (`documentation`, milestone *Docs and headers are accurate*), and
[#76](https://github.com/tomlin256/cryptocogs/issues/76) *common/rest.hpp: no adapter derives from TypedPublicRequest or
TypedPrivateRequest* (`enhancement`, no milestone). Comments with the plan's URL on #71, #73 and #74. The repository has kind labels
only, so neither new issue has an area. Every text passed `check_public_leaks.py --tree` (exit 0) before it was posted.

What differed from the plan: the draft of #76 said that the common `TypedPublicRequest`'s `build() const` could not be overridden by
a private request; a private request derives from the private template, which has no `build`. The posted text gives the real cost of
deriving instead: every request would have two polymorphic bases, a layout change.

### Step 1 — #74 and #73

*Start from green.* `debug-macos-arm64` (Apple clang 21.0.0, gate off) at `3c75379`: up to date (0 objects built), no warning;
**600 of 600** (7.4 s with `-j8`).

*The change.*
- `CMakeLists.txt`: `CRYPTOCOGS_BUILD_BENCHMARKS` is "Build the performance benchmarks of each exchange adapter that is enabled". A
  fresh scratch configure (offline, tests off) prints it under `cmake -LH`, and so does the reconfigured `debug-macos-arm64`: CMake
  rewrites the help text of an entry that is already in a cache.
- `common/rest.hpp`: the comment above the templates (now *Typed request templates*) says that no adapter derives from them and
  cites #76; that each adapter declares a `PublicRequest` and a `PrivateRequest` with the `build()` its signing needs and `Typed*`
  templates over them, on which its client's two `execute()` overloads select; and the two shapes of a private `build`, `build()`
  (Binance, Coinbase: the client signs the result) and `build(const <Venue>Credentials&)` (Kraken, Crypto.com: the nonce or the
  signature is in the body). The comment on `IRestAuth::sign` says who calls it and what it adds for Kraken, Binance and Coinbase,
  each read from its `sign` and its client, and that Crypto.com implements no `IRestAuth`. The summary at the top calls the two
  templates the shape of a request, not a base.
- `binance/auth.hpp` and `kraken/auth.hpp` cite plan multi-exchange-abstraction (Steps 3 and 4; Step 3, Option 2) where they cited
  "Step 3 notes in the plan" and "Option 2, Step 3". `src/CMakeLists.txt`: the comment at `exchange_common` says what it holds (the
  generic WebSocket client and its reconnect machinery, `TickPrice`, the canonical enums, the credentials-file loader) and that
  every adapter links it and none links another; `(Step 9)` and `(Step 4+)` are gone.

*The greps.* Each old text (14 of them, from "Build Kraken performance benchmarks" to "Typed request bases") occurs nowhere in
`include`, `src`, `tests`, `cmake` or the root `CMakeLists.txt`, and no `(Step N` or `Step N)` is left in `include` or `src`. One
hit was not ours to change: `ws.hpp` calls `WsResponse<T>` a "uniform response envelope", a different envelope and not in this
plan's audit.

*Checkpoint.* `debug-macos-arm64`: 50 objects rebuilt (every unit that includes `rest.hpp` or the two auth headers), no warning;
**600 of 600** (7.1 s with `-j8`). Committed as `17a2168` and pushed; the two CI runs it started (`cmake-single-platform.yml`,
46254339396, and `clang-tidy.yml`, 46254339427) finished `success`. #73 and #74 are closed with their comments.

*What differed from the plan.*
- Two more comments of `common/rest.hpp`, which D3 would have read in Step 3, were false and are corrected here, with the rest of
  the file: the summary called `RestResponse<T>` the "uniform response envelope", and Kraken's client returns
  `exchange::kraken::RestResponse<T>` (the other three return the common one); and `HttpRequest` put the parameters of a DELETE in the
  body, where Binance's and Coinbase's DELETEs (the only ones) put them in the query, which the transport joins with a `?`.
- The comment at `exchange_http` in `src/CMakeLists.txt` said "Both REST adapters link this" and what the per-adapter clients "used
  to duplicate": it now says that every adapter links it for its REST client.

### Step 2 — The README's code, compiled (D1, D2)

*Start from green.* `debug-macos-arm64` with the gate on (LLVM 23.1.4) at `17a2168`: up to date, no warning; **688 of 688** (23.0 s
with `-j8`).

*The gap, shown.*
- The check, written first with its fixtures, over the unedited README: exit 1, the 16 blocks with no marker above them, and no
  `tests/readme_snippets/` directory.
- The 16 blocks put into snippet files as they stood (a scratch script copied each block's text, put its leading includes in a region
  of their own and gave each function the names that the block takes from the text around it) and their markers into the README:
  the check green, 16 blocks and 16 files; the build of `readme_snippets_kraken` and `readme_snippets_binance` red with 21 errors in 13
  of the 16 files. They are the six of the table (`Credentials` in two files, a `case` and a `break` outside a `switch`, `pair`, the
  `double` given to `limit_price` and `qty`, two names for one future); `spdlog` undeclared in the five blocks that show includes and
  not its own (one of them also `ix`, the type of its two parameters); and two that the `-fsyntax-only` measurement of *What I
  checked* could not see, because it had no `-Werror`: an unused lambda parameter in the Binance stream block and in the
  `KrakenWsClient` block. The Binance private call was a comment in its block, so it compiled as it stood.

*The change.*
- `tests/doc_checks/check_readme_snippets.cmake` (403 lines) and `check_readme_snippets_fixtures.cmake` (352), registered as
  `test_readme_snippets` and `test_readme_snippets_fixtures` (top level only); the four `readme_snippets_<venue>` OBJECT libraries in
  `tests/CMakeLists.txt`, one per venue flag, of the `<venue>_*.cpp` files (a glob with `CONFIGURE_DEPENDS`; a venue with no file makes
  no target).
- `tests/readme_snippets/`: 17 files (550 lines with their banners), one per C++ block of the README, whose code compiles. The README's
  17 blocks are their shown text, copied by a scratch script that applies the check's rules; the check is the proof that they agree.
- The six blocks of the table: `KrakenCredentials` (twice), `GetTickerRequest::pairs`, `exchange::TickPrice::from(26500.0, 1)` and
  `order_qty`, the `case` inside a `switch` with the token read after a check of `resp`, and `subscribe_async`'s one future read with
  `get()`. The five blocks show `#include <spdlog/spdlog.h>`, `public_ws` shows `<ixwebsocket/IXWebSocket.h>` too, and
  `ws_client_example` shows `<chrono>` and `<thread>`, which it uses. The two lambdas log their event, so their blocks show `spdlog`
  as well, and the Binance stream block then waits and cancels as the Kraken one does. The four statements: the credentials file is described as TOML; the Binance paragraph says `execute(req)` and
  `execute(req, auth)`, and the private call is a block of its own that constructs the `BinanceAuth`; the `Level3` row is gone, and a
  sentence below the table says that a `SubscribeRequest` with `SubscribeChannel::Level3` subscribes to the channel and that
  `identify_message()` returns `MessageKind::Level3` for its frames (both read in `src/kraken/ws_api.cpp`); the Binance pointer says
  that the reference is in the comments of the headers. The command line is `public_ws ticker BTC/EUR`: run once against Kraken, it
  printed the ticker snapshot and two updates and exited 0.
- The gate counts: `clang-tidy.yml` and `check_clang_tidy_workflow.cmake` (its comment and its message) say that without the benchmark
  flag the benchmark files are not units of the tree, and state no count.
- `CLAUDE.md`: one bullet under *Tests* (19717 to 19918 bytes of 21000).

*Tests.*
- The fixtures: 33 checkouts made at run time, 4 accepted and 29 refused, each refusal by a message that names the line or the file
  at fault. Accepted: blocks that agree with their files (one that shows includes, one fragment, a `~~~` fence with the `c++` info
  string, a `.DS_Store`), trailing whitespace, blank lines at the ends of a block and of a region, and lines that a CMake list would
  misread (one that ends in `\`, one with a `[` that does not close). Refused: a block with no marker; a `cxx` block with none; a marker
  that names no file, a file outside the directory, or that is misspelt; a marker above another block, above a blank line, or on the
  last line; a block that differs by one line, in its special characters, at the blank line that joins two regions, or after the lines
  that a list misreads; a block with a line more and with a line less; a file named twice, named by no block, with no venue prefix; a
  directory in the directory; a region with no end, an end with no begin, nested regions, a file with no region; an include beside
  shown ones; an indented fence; a fence that does not close; a README with no C++ block; an empty and a missing directory; one run
  that names five problems.
- 36 changes to a scratch copy of the check script, one for each rule, each run against the fixtures: all 36 turned them red, and the
  unchanged copy passed. One rule was found by this step and not by the plan: the first draft of the check left `]` unescaped,
  reasoning that it closes nothing once no `[` is left. CMake's list splitting counts an unmatched `]` down as well, so a `;` after
  one no longer separates lines; `agrees` went red, the escape is back, and its comment says why.
- Six hand-made changes, each in a scratch copy of the repository (`rsync` without `build*` and `.git`; each old text asserted to
  occur once), each red with the message that names it: a line of a README block edited (README.md:487 against
  `kraken_rest_public.cpp:23`); a line of a shown region edited (`kraken_rest_add_order.cpp:26`); a marker deleted (the block at
  README.md:619 has none, and `kraken_ws_async.cpp` is named by no block); a file added that no marker names; a file renamed without
  its venue prefix; and `GetTickerRequest::pairs` renamed in a copy of `include/`, against which `kraken_rest_public.cpp`, compiled with
  its command from `compile_commands.json`, fails with "no member named 'pairs'" (the unchanged copy compiles). The copies are
  deleted.
- The gate: the 17 new units pass clang-tidy. `kraken_ws_async.cpp` first failed it (`bugprone-unused-local-non-trivial-variable` on
  the ping's future, which the block now reads); clangd's unused-include hint on `<chrono>` in `kraken_rest_timeouts.cpp` was
  answered by leaving the include out (the fragment's `HttpTimeouts` brings it). The 17 units take 21.6 s of the gate's 137.7 s of
  CPU (105 units); the 17 objects compile in 14 s serially and 4 s with `-j8`.

*Checkpoint.*
- `debug-macos-arm64`, gate on: no warning; **707 of 707** (25.1 s with `-j8`): the 688, the 17 units, and the two new tests (0.10 s
  and 0.28 s).
- `ubuntu-dev` (GCC 13.3, `clang-tidy-23`): `debug-linux-arm64` with the gate on, 67 objects, no warning, **707 of 707** (43.5 s with
  `-j6`), the gate off again (602 tests); `release-`, `asan-` and `tsan-linux-arm64` built, 67 objects each, no warning.
- GCC 15.2 (a throwaway `ubuntu:26.04` container, CMake 4.2.3, a copy of the working tree, the dependencies of `debug-linux-arm64`,
  `-j4`): the first run built `release-` and `asan-linux-arm64` in full (149 and 151 objects, no warning) and stopped `tsan-linux-arm64`
  with 4 `-Wmaybe-uninitialized` errors, in `kraken_ws_client_example.cpp` and `kraken_ws_client.cpp`: the false positive that
  `docs/dev-recipes.md` records, the destructor of a subscribe request whose `std::optional<std::string>` token is never engaged. The
  two blocks now move the request into `subscribe` (and show `<utility>`), as the four tests of the recipe move theirs into
  `subscribe_async`, and the recipe names them. The second run, over a fresh copy: the three trees built in full, 149, 151 and 150
  objects, no warning, no error, no compiler killed. The container is removed.
- After the move: `debug-macos-arm64`, 2 objects, no warning, **707 of 707** (26.4 s); `ubuntu-dev`, the four trees 2 objects each, no
  warning, `debug-linux-arm64` with the gate on **707 of 707** (47.1 s).
- The workflow edit is a comment; the two actions the workflows use, `actions/checkout@v6` and `actions/cache@v6`, run on `node24`
  (their `action.yml` at the tag).

*What differed from the plan.*
- The plan said 18 blocks, 12 of which compiled: there are 16, and 10 compiled. The measurement counted the harness's files, two per
  block that shows includes. The plan's figures are corrected in place, and so is the body of #75 (read back equal to the text sent,
  which differs from the first in the count only).
- 17 blocks and files, not 16: the Binance private call is a block of its own, below the public one, so that a block either is run
  against the venue or needs credentials.
- The build found two errors that the plan's measurement could not (the unused lambda parameters), and the check's own fixtures found
  the `]` rule.
- Three blocks (`rest_client_example`, `public_rest` and *REST — public endpoint*) called `curl_global_cleanup()` while their client
  was alive, whose destructor then calls libcurl: `CLAUDE.md` asks for the cleanup after the last client. The first two leave it out,
  and the third, the usage pattern, puts the client in a scope with the cleanup after it. Found while reading the blocks; not in the
  table, and the same kind of fault.
- The check and its fixtures are 403 and 352 lines, not about 180 and 220: the escapes, the numbering by line and the messages.
- GCC 15.2's tsan build refused two blocks for a false positive that Apple clang and GCC 13 do not report; they move their request
  now, and `docs/dev-recipes.md` says so beside the four tests that do the same.

Committed as `025036a` and pushed; #75 is closed with its comment.

### Step 3 — #71: the Coinbase and Crypto.com sections (D3)

*Start from green.* Not measured again: `025036a` is the Step 2 checkpoint (707 of 707 on the Mac and in `ubuntu-dev`, the GCC 15.2
trees built), and the working tree held only this step's files.

*Measured first.* The command line of each of the 23 subcommands of the four new examples was run once against its venue
(2026-11-29, `debug-macos-arm64`, a 25 s watchdog): all 23 exit 0, the REST ones with market data in their first line (847 Coinbase
products, 967 Crypto.com instruments, a level 2 book of 11475 bids). Two needed reading:
- `coinbase_ws_client_example level2 BTC-USD` exited 0 with `[error] Failed to subscribe` from Coinbase and no book: the venue
  refuses an unsigned subscription to `level2`, as the comment above `subscribe_level2_batch` says, and the example called
  `subscribe_level2`. It calls `subscribe_level2_batch` now (one identifier, and a comment that says why); run again, it printed the
  snapshot (11457 bids, 25897 asks) and 15-change updates, with no error.
- `cryptocom_ws_client_example candlestick BTC_USD --timeframe 1m` subscribed and printed no candle in its 12 s: run for 75 s it
  printed 25, each when a trade moved the candle. The 12 s had no trade.

The README's line `cryptocom_ws_client_example book BTC_USD --depth 10 --seconds 35` was run as written: 69 book updates, the last
34.6 s after the subscription, past the venue's 30 s heartbeat.

*The change.*
- `## Coinbase` and `## Crypto.com`, after `## Binance`: the namespace and the library; what each covers and does not (orders over
  REST only; no FIX for Coinbase; Crypto.com's advanced orders, bots, staking, fiat and margin); why `CoinbaseStreamClient` is not an
  `ExchangeWsClient`; the heartbeat responder; two command lines for each example, with the subcommands named; the `level2_batch`
  note; a public REST, a private REST and a WebSocket block for each venue (6 new files of `tests/readme_snippets/`, held like the
  17); the signed `user` channel and the user endpoint, in a sentence each; a pointer to the comments of each venue's headers.
- *Usage patterns, Credentials*: a table of the four credentials types, their files and keys, each read from its `from_file`, and
  what `from_file(name, location)` and a bad file do.
- D3: the claims below, and four corrections.
- The playbook: item 12 of §3, *README section*, and criterion 5 of §5.

*D3, claim by claim.* The comment block at the top of each header the README points to, each claim checked against the source:
- `binance/auth.hpp` (the three types, the HMAC and hex helpers), `rest_api.hpp` (bodies in `rest_api.cpp` and the `.inl` it includes
  last), `ws_streams.hpp` and `ws_api.hpp` (their descriptor and factory, no include of `ix_ws_connection.hpp`, whose URL overload is the
  real transport; `ws_api.hpp` has no body but a constant, and `test_binance_ws_client.cpp` includes both): every claim holds.
- `coinbase/auth.hpp`: the four `CB-ACCESS-*` headers, the signature `base64(HMAC-SHA256(base64_decode(secret), prehash))`
  (`coinbase_sign`), the timestamp in seconds (the default clock), the prehash with the query in the path: hold. `rest_api.hpp`:
  monetary strings through `std::stod` (`num()`), candle rows as numbers, the envelope helper in `types.hpp`: hold.
  `rest_client.hpp`: the shared transport, the `User-Agent` set unless the request has one (both overloads): hold. `types.hpp`: the
  four re-exported enums and the conversion policy hold; "wire formats are lowercase ("buy", "limit", "GTC")" was false for time in
  force, which is upper case, and "a converter pair per enum" for `OrderStatus`, which has `from_string` alone: corrected.
  `ws_streams.hpp`: routing by `type`, the `error` and `subscriptions` callbacks, the shared transport, no include of
  `ix_ws_connection.hpp`: hold; the reconnect session holds as a claim of use (`WsReconnectSession` takes a connect and a disconnect,
  which the client has); "the `subscribe_async` contract that Binance/Kraken use" left out Crypto.com: corrected.
- `cryptocom/auth.hpp`: the digest, the hex HMAC-SHA256 with the secret as it is, `params_to_str` and `MAX_LEVEL = 3`, signing in
  `build(creds)`: hold; "every value as a JSON string" left out `exec_inst`, an array of strings: corrected, pointing at `rest_api.hpp`.
  `heartbeat_connection.hpp`: the answer `public/respond-heartbeat` with the heartbeat's id, swallowed, everything else forwarded:
  holds (and the 35 s run above). `rest_api.hpp`: `result` unwrapped, rows under `result.data`, `std::stod`, positional book rows, the
  eleven ticker keys (read in `from_json`), the `exec_inst` exception: hold. `rest_client.hpp`: a copy of the request with the next
  id, then `build(creds)`; the parse reads `code` and the HTTP status; a plain counter, so not thread-safe: hold. `types.hpp`: the
  upper-case words, the six order types and the ones that throw, `STOP_LIMIT`, the long time-in-force names and GTD's throw,
  `REJECTED` to `Unknown`: hold; "a converter pair per enum": corrected as for Coinbase. `ws.hpp`: the frame shapes, `id == -1` routed
  by `result.subscription`, any other id a method response, the canonical channel strings (the 75 s candlestick run routed by
  `candlestick.1m.BTC_USD`), no include of `ix_ws_connection.hpp`: hold.
- `common/rest.hpp` was read in Step 1, and its four false comments corrected there.

*Tests.* The 6 new files are compiled (`readme_snippets_coinbase`, `readme_snippets_cryptocom`) and held: 23 blocks, 23 files. Once,
not as a test: the library built and installed in a scratch prefix (a Release tree with the tests off, 30 objects, the six
libraries and the headers of the four venues and `common`), and a scratch consumer, configured with `find_package(cryptocogs 2)`
against it and given spdlog and ixwebsocket from the debug tree's sources, compiled all 23 snippet files against the installed
headers (no warning) and linked them. Its `main` called each of the 14 public blocks once: all returned; 8 printed live data, 5 print
nothing by design (two empty `if`s, a client only made, a subscription cancelled at once, a ping and a subscription that return
at the ack), and the error block printed the error it was given. The 7 private blocks and the two fragments that need a socket's
callback were compiled and not called. The scratch trees are deleted.

*Checkpoint.*
- `debug-macos-arm64`, gate on: 30 objects rebuilt (the header comments), no warning; **713 of 713** (24.5 s with `-j8`), the 6 new
  units among them.
- `ubuntu-dev`: `debug-linux-arm64` with the gate on, 30 objects, no warning, **713 of 713** (47.0 s with `-j6`), the gate off again;
  `release-`, `asan-` and `tsan-linux-arm64` built, 30 objects each, no warning.
- GCC 15.2 (the throwaway container of Step 2, a fresh copy of the working tree): `release-`, `asan-` and `tsan-linux-arm64` built
  in full, 155, 157 and 156 objects, no warning, no error, no compiler killed.

*What differed from the plan.*
- The example's `level2` subcommand changed (`subscribe_level2_batch`), which the plan did not foresee: the line had to run, and its
  file says that every channel it uses is public, which was false for `level2`. One identifier, run against Coinbase before and after.
- The install was of a library-only Release tree, not of `release-macos-arm64`: the same library, configured offline from the debug
  tree's fetched sources. Its OpenSSL is Homebrew's 4.1.0, which `/opt/homebrew/opt/openssl` points to now; the checkout's trees were
  configured against 3.6.2 before that and keep it. Both build with no warning.
- The Crypto.com WebSocket block moves its request into `subscribe`, as Step 2's two Kraken blocks had to for GCC 15.2.

Committed as `392ce4c` and pushed; #71 is closed with its comment. The Mac tree's gate is off again (602 tests listed).

### Step 5 — the Mac sanitizers (run before the record is pushed)

`asan-macos-arm64` and `tsan-macos-arm64` at `392ce4c`, configured and built (78 objects each, no warning) and run in full with the options
of `CLAUDE.md`, `-j4`: asan **605 of 605** (8.9 s) and tsan **604 of 604** (24.4 s), with no sanitizer report in either log. The plan puts
this step after the push; the record of Step 4 was not yet written, and the code is the code that is pushed.

### Step 4 — Record, and the milestone

*Commits.*

| Step | Commit |
|---|---|
| 0 | `f97ca37` `docs(plan): readme-snippets-and-venue-sections approved as written` and `3c75379`, which links #75 and #76: documentation only, no CI run |
| 1 | `17a2168` `docs: the benchmark option and the REST comments say what the four adapters do (plan readme-snippets-and-venue-sections, step 1)`: CI `success` (46254339396, 46254339427); #73 and #74 closed |
| 2 | `025036a` `docs: the README's C++ is a copy of code that the build compiles (plan readme-snippets-and-venue-sections, step 2)`: CI `success` (46258549312, 46258549313); #75 closed |
| 3 | `392ce4c` `docs: the README has sections for Coinbase and Crypto.com (plan readme-snippets-and-venue-sections, step 3)`: CI: `cmake-single-platform.yml` `success` (46260451900); `clang-tidy.yml` (46260451855) still running when this record was written; #71 closed |
| 4, 5 | the commit that holds this record: documentation only, so no CI run starts |

*The issues.* #71, #73, #74 and #75 are closed, each with a comment that says what changed and how it was measured. #76 (the two
common templates that nothing derives from) is open, with no milestone: it asks for a decision about a public header, which is not
this milestone's. The repository has kind labels only, so neither new issue has an area.

*Final figures.* `debug-macos-arm64`, gate off: **602 of 602** listed (600 at the start of the plan, and the two README snippet
tests); with the gate on, 713 (111 `clang_tidy_` tests, 23 of them the units of the README's files). The README holds 23 C++ blocks, each a copy of a file
that the build compiles. D4: no release; the changes ship with the next one, and none of them changes what a downstream build
compiles (comments, an option's description, the README, an example, and targets that are built only with the tests).

*The milestone.* With its ten issues closed, [Docs and headers are accurate](https://github.com/tomlin256/cryptocogs/milestone/1)
is closed after this record is pushed.

*Left for later.* The nightly `sanitizers.yml` run will be the first to build the README's snippet files in the x86_64 asan and tsan
trees (they are compiled there, never run).

### Step 6 — Release v2.2.1

Rob asked for a release after Step 4 (2026-11-29), so D4 went to its alternative.

*The version.* A patch, v2.2.1: the release adds no API and changes no public type. Since v2.2.0 (`git log v2.2.0..v2.2.1`, 19 commits)
it carries [plan curl-prereq-refusal-test](curl-prereq-refusal-test.md) (#70), [plan docs-and-headers-accurate](docs-and-headers-accurate.md)
(#31, #35, #38, #53, #62, #65) and this plan (#71, #73, #74, #75); each of those issues was read with `gh issue view` and is closed, and
#57 and #69, open at v2.2.0, are open still. Its public headers differ from v2.2.0's, comments aside, by three internal declarations
(`detail::SendOnce`, `SetoptFn`, `hold_to_one_write`), by the two includes that `ws.hpp` no longer makes (`<type_traits>` moved to
`ws_client.inl`), and in nothing else: a sweep of `git diff v2.2.0..HEAD -- include` for lines that are not comments lists exactly those.
`sizeof` and `alignof` of 27 public types, printed by a scratch program compiled against `git archive v2.2.0 include` and against `HEAD`'s,
are identical (Apple clang 21).

*The gate.* After the bump, `debug-macos-arm64` with the clang-tidy gate on: up to date, no warning, **713 of 713**, `test_package_version`
among them; `ubuntu-dev`, `debug-linux-arm64` with the gate on, **713 of 713**, and the release, asan and tsan trees up to date. The
code is the code of Step 3's checkpoint, which GCC 15.2 built in all three configurations.

*The release.*
- `4ce070b` `chore: bump version to 2.2.1`: the `project()` line of `CMakeLists.txt` and the `GIT_TAG` example in the README.
- The annotated tag `v2.2.1` on `4ce070b`, its message beginning `v2.2.1 - the README's C++ compiles, and it covers all four
  exchanges`; `gh api …/git/ref/tags/v2.2.1` names a tag object whose object is `4ce070b`.
- The GitHub Release *The README's C++ compiles, and it covers all four exchanges*, made with `--verify-tag --latest`: `gh release list`
  shows it Latest, not a draft, and its notes read back equal to the text sent. The tag message and the notes passed
  `check_public_leaks.py --tree` (exit 0) before they were pushed and posted.
- CI of the release commit: `cmake-single-platform.yml` `success` (46261598800); `clang-tidy.yml` `success` (46261598739). This
  record was pushed after that run finished.
