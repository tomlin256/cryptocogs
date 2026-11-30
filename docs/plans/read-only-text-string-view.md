# Read-only text is `std::string_view`, not `const char*`

**Status:** Approved as written (2026-11-29), so D1 to D3 stand at their defaults. **Done (2026-11-29).** #86 is closed;
#87 holds the two public constants for the next major. Released in
[v4.0.0](https://github.com/tomlin256/cryptocogs/releases/tag/v4.0.0) (2026-11-30), the major that does #87.

Closes [#86](https://github.com/tomlin256/cryptocogs/issues/86).

**Milestone:** none. The four open milestones are about fetched dependencies, CI, the tests' determinism and the REST transport;
this serves none of them, so #86 stays without one.

## Problem

Measured at `a453ef4` (v3.0.0) with `grep -rn "const char\*" src include tests`: 167 lines.

| Kind | Where | Lines | Here |
|---|---|---|---|
| JSON key helpers, `method_str`, `endpoint` | `src/coinbase/{rest_api,ws_streams,auth}.cpp`, `src/cryptocom/{rest_api,ws}.cpp`, `src/kraken/rest_api.cpp` | 15 | Step 1 |
| Digit tables | `src/{coinbase,cryptocom,kraken}/auth.cpp` | 3 | Step 1 (D2) |
| Public constants `API_PREFIX`, `EXEC_INST_POST_ONLY` | `include/exchange/cryptocom/rest_api.hpp:54,296` | 2 | D1 |
| Test fixtures | the eleven `tests/unit/*_example_json.hpp` | 111 | Step 2 |
| Test helpers that take a fixture (`push_from`, `parse`, `wrap`) | three tests, two benchmarks | 5 | Step 2 |
| Test strings: keys and secrets, two tables, a loop, two frames, two demo lambdas | ten tests, two demos | 24 | Step 3 |
| C interfaces: `getenv`, `curl_slist_append` | `credentials_file.cpp`, `curl_header_list.hpp`, `test_client.cpp`, `test_credentials_file.cpp`, `test_curl_header_list.cpp` | 7 | stay |

Every function of the first row has internal linkage (an anonymous namespace, or a lambda), so no caller can see it change.

### What a `std::string_view` breaks (measured)

A scratch copy of `a453ef4` with the 160 in-scope lines turned into `std::string_view`, and every unit of the project compiled with
`-fsyntax-only` and the flags of its compile database (the 107 of `debug-macos-arm64`, and the 7 benchmarks of the bench tree):
17 of the 114 units fail, on 76 lines; the unchanged copy compiles all 114. Every failure is of one kind, a view where a
`std::string` is wanted: a `const std::string&` or `std::string` parameter, a `std::string` member of an aggregate, or
`std::string + std::string_view`, which C++23 does not have. nlohmann 3.12 takes the view in `parse`, `contains`, `at`, `value` and
`operator[]`, so the 135 `json::parse(<fixture>)` calls and the bodies of the helpers compile as they are.

| Kind | Lines that then fail | Where |
|---|---|---|
| Library | 2 | the caller of `method_str` (`coinbase_sign` takes `const std::string&`); the `+` in `endpoint` |
| Fixtures | 19 | 13 `inject_message` in `test_coinbase_ws_client.cpp`, 4 `return {status, fixture}` in `test_binance_client.cpp`, 2 benchmarks |
| Test strings | 54 | credentials aggregates, `hmac_sha256`, `coinbase_sign`, `kapi_sign` and `new_sign`, two converters, `make_request`, CLI11 |
| Public constants | 1 | `req.exec_inst = {EXEC_INST_POST_ONLY}` (`test_cryptocom_rest_requests.cpp:173`), the use the header documents |

**Found on the way.** `BM_OnRawMessage_TickerPush` in `bench_coinbase_ws.cpp:104` and in `bench_kraken_ws.cpp:135` hands a
`const char*` fixture to `MockWsConnection::inject_message(const std::string&)` inside the timed loop, so each iteration also times
a `strlen`, an allocation and a copy that a transport does not make. The Binance and Crypto.com benchmarks build their
`std::string` once, before the loop. With a view the line does not compile, so Step 2 has to choose: it builds the string before
the loop, as the other two do.

**Green at the start.** `debug-macos-arm64`: 736 of 736 (7.6 s with `-j8`). `build/bench-macos-arm64`: built, and 120 of 120
`clang_tidy_` tests (21.8 s).

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. The two public constants keep `const char*` in this plan.** As `std::string_view` they break callers' source: the
  documented `req.exec_inst = {EXEC_INST_POST_ONLY}` no longer compiles (a `std::string` is not copy-initialised from a view) and
  becomes `{std::string{EXEC_INST_POST_ONLY}}`, longer than the literal the constant saves; `std::string s = API_PREFIX;` breaks
  too. A source break is a major release. *Default:* Step 0 opens an issue for them with this measurement, for the next major
  ([#87](https://github.com/tomlin256/cryptocogs/issues/87)); until then the gate (D3) names them as its one exception, citing
  that issue. This plan then changes nothing a caller compiles against, and needs no release. *Alternative:* both become
  `std::string_view` here, and the plan ends with v4.0.0.
- **D2. The digit tables are in.** #86 puts the three `static const char*` tables of `auth.cpp` with the C interfaces, but no C
  function takes them: they are indexed. *Default:* `constexpr std::string_view` in Step 1 (three lines, held by the base64 and hex
  tests), so that the gate needs no exception for them.
- **D3. A gate holds the rule.** Once this plan is done nothing stops a `const char*` coming back: it compiles, clang-tidy 23 has no
  check for it (`modernize-use-string-view` reports only a function that returns a `std::string` built from literals), and the rule
  is written in no file of this public repository. *Default:* Step 4 adds `test_read_only_text` with its fixtures, and one line to
  `CLAUDE.md` (19918 bytes now, about 20150 after, of 21000). *Alternative:* the `CLAUDE.md` line alone.

## Rules for every step

- A parameter is `const std::string_view` in the definition. A return type is `std::string_view` only where it views static
  storage (`method_str` returns literals). No view is stored, and none is made from a temporary `std::string`.
- Where a `std::string` is wanted, the call converts: `std::string(x)`, as `test_kraken_ws_subscriptions.cpp` does with
  `kDocToken`; `std::string + std::string_view` becomes `.append()`. The callee keeps its `const std::string&` (*Not here*).
- A file that names `std::string_view` includes `<string_view>`.
- No step changes what the code does, so Steps 1 to 3 add no unit test: the suites each names read what the changed lines produce,
  and pass unchanged. The gate of Step 4 is new code, and comes with its accept and reject cases.
- The checkpoint: `debug-macos-arm64` built, and its whole ctest; `build/bench-macos-arm64` (Debug with benchmarks and clang-tidy,
  as `clang-tidy.yml` builds) built, and the `clang_tidy_` tests of the units the step changed; then, never alongside a Mac build,
  `release-`, `asan-` and `tsan-linux-arm64` built and tested with GCC in `ubuntu-dev`, with CI's sanitizer options. Commit by path,
  push.

## Steps

### Step 0 — The issues link the plan (docs)

- Commit this plan as approved; comment on #86 with its path.
- D1: open "Crypto.com: `API_PREFIX` and `EXEC_INST_POST_ONLY` are `const char*`, and a `std::string_view` breaks callers"
  (`enhancement`, no milestone), with the measurement above; this plan links it. It is
  [#87](https://github.com/tomlin256/cryptocogs/issues/87).
- **Done:** `test_plan_docs` passes; #86 names this plan; the new issue exists, and is linked from here.

### Step 1 — Library helpers

| File | Lines | Change |
|---|---|---|
| `src/coinbase/rest_api.cpp` | 25 | `num` |
| `src/coinbase/ws_streams.cpp` | 22, 26, 32 | `snum`, `opt_num`, `opt_str` |
| `src/coinbase/auth.cpp` | 29, 98, 142 | `chars` (D2); `method_str` returns `std::string_view`, and its caller hands `coinbase_sign` `std::string(method_str(req.method))`, the temporary the pointer made implicitly |
| `src/cryptocom/rest_api.cpp` | 20, 28, 33, 38, 43 | `sd`, `num_i64`, `num_int`, `str_field`; `endpoint`, whose body becomes `std::string(API_PREFIX).append(method)` |
| `src/cryptocom/ws.cpp` | 23, 31, 37, 43 | `sd`, `num_i64`, `num_int`, `str_field` |
| `src/cryptocom/auth.cpp` | 43 | `digits` (D2) |
| `src/kraken/rest_api.cpp` | 437 | the lambda `d` of `TradeBalance::from_json` |
| `src/kraken/auth.cpp` | 59 | `chars` (D2) |

- **Tests that hold it**, none added or changed: `CoinbaseRestResponses`, `CoinbaseWsClient`, `CoinbaseClient`, `CoinbaseAuth`,
  `CoinbaseCrypto`; `CryptoComRestResponses`, `CryptoComRestRequests`, `CryptoComWsEvents`, `CryptoComCrypto`, `CryptoComSign`;
  `KrakenRestAccountResults` (the `TradeBalance` cases), `KrakenAuth`, `SignatureEquivalence`.
- **Done:** `grep -rn "const char\*" src` prints `credentials_file.cpp:49` alone; the checkpoint is green.

### Step 2 — Test fixtures

- The 111 fixtures become `inline constexpr std::string_view`, and each of the eleven headers includes `<string_view>`.
- `push_from` (`test_cryptocom_ws_client.cpp:43`, `bench_cryptocom_ws.cpp:106`), `parse` (`test_cryptocom_rest_responses.cpp:29`)
  and `wrap` (`test_binance_ws_client.cpp:57`, `bench_binance_ws.cpp:101`) take a `const std::string_view`.
- `test_coinbase_ws_client.cpp`: 13 `inject_message(std::string(...))`. `test_binance_client.cpp`: 4 `return {status,
  std::string(...)}`.
- `bench_coinbase_ws.cpp` and `bench_kraken_ws.cpp` build `const std::string pushed` before the timed loop. `MockWsConnection` keeps
  its `const std::string&`: a view there would copy every frame inside the loops of the other benchmarks.
- **Tests that hold it**, unchanged: every suite that reads a fixture (the Binance, Coinbase, Crypto.com and Kraken response,
  WebSocket and client suites); the two benchmarks run once each.
- **Done:** `grep -rn "const char\*" tests/unit/*_example_json.hpp tests/benchmarks` prints nothing; the checkpoint is green.

### Step 3 — Test strings and demos

| File | `const char*` lines | Call sites that convert |
|---|---|---|
| `test_binance_auth.cpp` | 4 | 11 |
| `test_coinbase_auth.cpp` | 4 | 16 |
| `test_cryptocom_auth.cpp` | 2 | 11 |
| `test_signature.cpp` | 2 | 8 |
| `test_binance_client.cpp` | 2 | 2 |
| `test_kraken_auth.cpp` | 2 | 1 |
| `test_order_type.cpp`, `test_binance_types.cpp` | 3 (table members) | 2 |
| `test_ws_responses.cpp` | 2 | none |
| `test_http_client.cpp` | 1 (a loop) | none: the variable is a `const std::string`, which `make_request` takes |
| `coinbase_ws_client_example.cpp`, `cryptocom_ws_client_example.cpp` | 2 (the `add` lambda) | 2: `add_subcommand(std::string(name), std::string(desc))` |

- **Tests that hold it**, unchanged: the suites of those files; `test_kraken_example`; the `--help` of both demos prints what it
  printed before the step.
- **Done:** `grep -rn "const char\*" src include tests` prints the seven C-interface lines and the two constants of D1; the
  checkpoint is green.

### Step 4 — The gate (D3)

- `tests/cmake_checks/check_read_only_text.cmake` (`test_read_only_text`) reads every `.hpp`, `.inl` and `.cpp` under `include/`,
  `src/` and `tests/`, found by glob. A line that says `const char*` or `char const*`, in any spacing, fails it unless the line also
  names the C function whose type that is (`getenv`, `curl_slist`) or, until #87 is done, `API_PREFIX` or
  `EXEC_INST_POST_ONLY`. The message names each file and line and what to write instead. Finding no source file is an error, so a
  wrong path cannot pass by checking nothing. The checkout is a parameter.
- `check_read_only_text_fixtures.cmake` (`test_read_only_text_fixtures`) runs it over small checkouts. Accepted: a view parameter, a
  `getenv` line, a `curl_slist` line, a `const unsigned char*` (bytes), a `char*` (written to). Refused: a `const char*` parameter
  in `src/`, a `char const *` return type in `include/`, an `inline constexpr const char*` in `tests/`, and a checkout with no
  source.
- `tests/CMakeLists.txt` registers both, as it does the other checks. `CLAUDE.md`, *Coding conventions*: "Read-only text is
  `std::string_view`, never `const char*`, except where a C function has that type (`getenv`, `curl_slist_append`):
  `test_read_only_text`."
- **Done:** both tests pass on the checkout; a scratch copy with one helper put back to `const char*` fails `test_read_only_text`
  on that line; `test_claude_md_budget` passes; the checkpoint is green.

### Step 5 — Outcome (docs)

- The Outcome below: what each step measured, and, left for later after the push, the two benchmarks of Step 2 before and after.
- Close #86 by hand after a closing comment. No release (D1).

## Self-review

- **GCC.** Only Apple clang has compiled the measurement; GCC 13 and CI's 15.2 have not. The checkpoint builds the three Linux trees
  with GCC 13; CI shows 15.2, read in passing.
- **Lifetimes.** Every view refers to a string literal, or is a parameter read during its call. None is stored, and none is made
  from a temporary `std::string` (which `bugprone-dangling-handle` reports).
- **Cost.** The caller of `method_str` builds the `std::string` that the implicit conversion built; `endpoint` builds the same
  string as before. A key lookup with a view is spared a `strlen` per comparison (`std::less<>`), and nothing else changes.
- **The two benchmarks** report less after Step 2, because the copy leaves the timed loop; numbers that earlier plans recorded for
  them are not comparable after it.
- **The gate is a text match.** A `const char*` in a comment trips it (its message says so), and a type split across two lines
  escapes it; an alias (`using text = const char*;`) trips it on its own line.
- **D1's default leaves two `const char*` in a public header** until a major. The gate names them, with #87, so that the pattern
  cannot spread from them.
- **Another session's files** may be in the checkout: each commit is by path, after reading the diff of each file.

## Not here

- `const std::string&` parameters that read text: 98 in 23 public headers, 99 in `src/`. A public one is part of the signature that
  every caller links against, so changing it is a pattern and a decision of its own, not #86's.
- The C interfaces of the first table, `char*` buffers that are written (curl's callbacks, `argv`), and `const unsigned char*`
  bytes (`base64_encode`).

## Outcome

Each step adds its record here when it is done.

### Step 0

`462ef64` `docs(plan): read-only-text-string-view approved as written`, pushed (documentation only, so no CI run). D1's issue is
#87 (`enhancement`, no milestone, as none of the open ones fits), its body the measurement of D1 and the two designs a major
could choose. #86 has a comment with this plan's URL and what it does and leaves. Both texts passed `check_public_leaks.py --tree`
(exit 0) before they were posted; the label and milestone of #87 were read back with `gh issue view`. The repository has kind
labels only, so #87 has no area.

### Step 1 — Library helpers

`fbb353e`: the eight files of the table, fifteen helper lines and the three digit tables (D2). `grep -rn "const char\*" src`
prints `credentials_file.cpp:49` alone. *Checkpoint:* `debug-macos-arm64` 736 of 736; `build/bench-macos-arm64` built, and the
`clang_tidy_` tests of the eight units pass; `release-`, `asan-` and `tsan-linux-arm64` (GCC 13) recompiled the eight units with
no warning, and pass 736, 739 and 738. CI on `fbb353e`: both workflows green.

### Step 2 — Test fixtures

`ea75590`: the 111 fixtures, the five helpers, the 13 `inject_message` and 4 `return` calls, and the two benchmarks. *Checkpoint:*
the 10 unit tests and 4 benchmarks that include a fixture rebuilt; 736 of 736; 120 of 120 `clang_tidy_` tests; both benchmarks
run; the Linux trees pass 736, 739 and 738 with no warning. CI on `ea75590`: both workflows green.

*The two benchmarks, before and after* (left for later; measured after the push). `coinbase_benchmarks` and `kraken_benchmarks`
built `RelWithDebInfo` from `git archive` copies of `fbb353e` (the frame built in the timed loop) and `ea75590` (built before it),
`BM_OnRawMessage_TickerPush`, two rounds of ten repetitions:

| Benchmark | `fbb353e`, mean of each round | `ea75590`, mean of each round | Change |
|---|---|---|---|
| Kraken | 2263, 2252 ns | 2221, 2202 ns | −46 ns (−2.0%) |
| Coinbase | 2266, 2232 ns | 2273, 2277 ns | +26 ns, inside the 34 ns between its two rounds before |

The Self-review expected both to report less. Kraken does, by about what a 2 µs dispatch's copy of its frame costs; for Coinbase
the copy is below what two rounds resolve. The numbers that earlier plans recorded for these benchmarks (2.78 µs for Kraken's, in
plan kraken-performance-profiling) are from another machine state and are not compared here.

### Step 3 — Test strings and demos

`3a4171e`: the 24 lines; 53 calls convert, and the loop of `GetsKeepSharingOneConnection` takes a `const std::string`, the 54th
line that the measurement found. `performance-for-range-copy` does not report that loop variable. *Checkpoint:* 12 units rebuilt;
736 of 736; the `--help` and `ticker --help` of both demos are byte for byte what they printed before; 120 of 120 `clang_tidy_`
tests; the Linux trees pass 736, 739 and 738. `grep -rn "const char\*" src include tests` prints the seven C-interface lines and
the two constants of #87. CI on `3a4171e`: both workflows green.

### Step 4 — The gate

`a734d0d`: `check_read_only_text.cmake` and its fixtures, registered at the top level in a section of their own in
`tests/CMakeLists.txt`, and the rule in `CLAUDE.md`'s coding conventions (19918 → 20234 bytes). The rule says a little more than
the line quoted in Step 4: the `const std::string_view` parameter, and `std::string(view)` where a `std::string` is wanted.

- The checkout passes: 182 files read, 7 lines of a C interface, 2 of the constants; 0.09 s.
- A copy of `a453ef4` is refused on 158 lines: the same file-and-line list that `grep` gives there, less the exceptions.
- The fixtures have 14 checkouts, 5 accepted and 9 refused, five more than Step 4 lists (two kinds of file outside what it reads,
  a comment, the line numbers, and an exception on another line). Ten hand-made changes to a copy of the check each fail at least
  one case: no taking out of signed and unsigned char (`bytes_and_buffers`); no swap of the characters a list treats as its own
  (`line_numbers`, `spelled_apart`); no `char const` (`return_in_include`, `spelled_apart`); no `.inl` (`in_an_inl`, `views`); no
  failure on an empty tree (`no_source`); exceptions per file, not per line (`exception_on_another_line`); no `tests/`
  (`c_interfaces`, `constant_in_tests`, `views`); line numbers off by one (eight cases); one spacing only (`return_in_include`,
  `spelled_apart`); and no word boundary, which at first survived every case: `bytes_and_buffers` gained `uchar const*`, a type
  whose name ends in char, and now catches it.
- A scratch copy of the checkout with `num` of `src/coinbase/rest_api.cpp` put back to `const char*` is refused at
  `src/coinbase/rest_api.cpp:26`.

*Checkpoint:* `debug-macos-arm64` 738 of 738; the Linux trees pass 738, 741 and 740, the two new tests in each. No C++ changed, so
no `clang_tidy_` test was run again; the bench tree was configured again and its checks pass. CI on `a734d0d`: both workflows
green.

### Step 5 — Outcome

This record. #86 has a closing comment (what was done, what #87 holds, the benchmark numbers) and is closed; the comment passed
`check_public_leaks.py --tree` (exit 0) first. No release (D1): nothing a caller compiles against changed. The working tree's
untracked `.DS_Store` was there at the start and is left alone.
