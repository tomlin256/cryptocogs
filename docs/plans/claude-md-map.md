# The root CLAUDE.md is a map: 14.7 KB to 5 KB, with notes beside each library

**Status:** Done (2026-12-27). Approved with D1 to D4 at their defaults.

Closes [#128](https://github.com/tomlin256/cryptocogs/issues/128).

**Milestone:** none fits.

**Follows:** [plan claude-md-split](claude-md-split.md), which moved the tests' and the workflows' rules to nested files and left the
root at 14,744 bytes.

## 1. Problem

Every session loads the root `CLAUDE.md`. Of its 14,744 bytes:

- **A gate already reports it.** The enum's underlying type (`performance-enum-size`), `std::ignore` for a discarded result
  (`bugprone-unused-return-value`), no allocating object at namespace scope (`bugprone-throwing-static-initialization`),
  `std::string_view` parameters (`test_read_only_text`), the C++23 guard (`test_standard_guard`, `test_standard_requirement`), a
  warning (`-Werror`). The rule costs context in every session and the gate would say it anyway.
- **The maintainer's global instructions already say it.** The banner's form, the build-tree names, the policy for warnings,
  sanitizers and clang-tidy findings, building with both compilers, no sleeps in tests, what a public repository may name.
- **It is about one library.** The scaffold's two libraries, each venue's shape, the `CurlHttpClient` rules, how a Kraken endpoint
  is added: 2.8 KB of *Layout* and the longest bullet of *Coding conventions*.

## 2. The change

**Root `CLAUDE.md`: 4,945 bytes in a draft** (measured, not estimated). It holds:

- one sentence on what the library is, and the banner's first line;
- **Map**: a table of path, what is there, and which file holds its notes; two sentences on how nested files load and on the
  header and `.inl` split;
- **Build and test**: the preset commands, the options in one line each, the sanitizer and clang-tidy commands, and four rules (fix
  and never silence; the `NOLINT` list and a TSan suppression need Rob's OK; a new directory is named in "Options for targets"; a
  push of `docs/**` or this file alone starts no CI run);
- **Rules that no gate reports**: `curl_global_init`, monetary fields as strings and `TickPrice`, the enum's `static_assert` and
  `{}` initialiser;
- **Releasing** and **Keeping this file short**, as they are, the second rewritten for the map.

**New nested files**, each a few hundred bytes, holding what *Layout* and *Coding conventions* say about that library today:

| File | Holds |
|---|---|
| `src/exchange/common/CLAUDE.md` | an adapter never edits the scaffold; what is in `exchange_common` and in `exchange_http`; why `ix_ws_connection.hpp` is header-only; the `CurlHttpClient::perform` rules |
| `src/kraken/CLAUDE.md` | the two frame classifiers; `exchange::kraken::*` is the only surface; how an endpoint, a WS method or a WS message is added |
| `src/binance/CLAUDE.md` | the two WS protocols; where the captures are |
| `src/coinbase/CLAUDE.md` | orders over REST only; `CoinbaseStreamClient` is not an `ExchangeWsClient`; FIX is deferred |
| `src/cryptocom/CLAUDE.md` | orders over REST; the `HeartbeatResponder`; what is not covered |
| `src/revolutx/CLAUDE.md` | Ed25519; the WS is market data only |

Each venue file also says what the library links (`exchange_common`, `exchange_http`, OpenSSL PUBLIC).

**`docs/dev-recipes.md`** gains what leaves the root and is not about one library:

- "Build trees": the paragraph on tree names, kinds and the guard, and the hand-made library-only tree;
- "Fixing a finding": the idiom for each rule that a gate reports (the first list of section 1), so that the fix is one read away;
- into the existing "Build notes", "Sanitizer trees", "The clang-tidy gate" and "Compiler warnings": the dependency floors and
  their tests, the install bullet's detail, UBSan's abort, the one list of checks and the one LLVM major, where the flags go.

**Pointers.** `README.md` (line 43) and `docs/agent-add-exchange.md` (line 49) say "`CLAUDE.md`'s "Build trees" says what the names
mean": both point at `docs/dev-recipes.md` "Build trees" instead. The other outside mentions stay true (the warning rule, the
sanitizer options and the libcurl rule all stay at the root).

**`tests/CMakeLists.txt`**: `ROOT_BYTES` goes from 15750 to 6000.

**Unchanged:** `tests/CLAUDE.md` and `.github/CLAUDE.md`.

## 3. Decisions for Rob (defaults stand unless changed)

- **D1. The library notes go under `src/`, not `include/`.** `install(DIRECTORY include/exchange/<venue>)` ships every file of a
  header directory, so a `CLAUDE.md` there would land in the prefix. The cost: a session that reads only a header does not load
  the note, so the root says to read it. Alternative: put them in `include/exchange/<venue>/` and exclude them in the six install
  rules, with `test_install_prefix` holding that.
- **D2. Root budget: 6000 bytes** (the draft plus 1000).
- **D3. A rule that a gate reports is moved to "Fixing a finding", not deleted.** Alternative: delete them; the finding's own text
  is then the only guide to the fix.
- **D4. `tests/CLAUDE.md` keeps its rules that clang-tidy also reports** (`ASSERT_HAS_VALUE`, an example's `main()`): each names a
  helper or a shape of this project that the finding's text does not. Alternative: cut them too.

## 4. Steps

Each step ends with a build and a full `ctest --preset debug-macos-arm64`, both green, and a checkpoint commit. No C++ changes, so
no GCC build.

1. **The six nested files.** Write them from the root's text; the root loses those sentences.
   Done: reading `src/kraken/auth.cpp` in a session loads `src/kraken/CLAUDE.md`; no `CLAUDE.md` is in an install prefix
   (`test_install_prefix`).
   Tests: `test_claude_md_budget` measures each new file; `test_install_prefix`; `test_clang_tidy_units` and
   `test_warning_flags` pass with a `.md` beside the sources.
2. **`docs/dev-recipes.md`.** Add "Build trees" and "Fixing a finding", and extend the four sections; repoint the README and
   `docs/agent-add-exchange.md`.
   Done: every sentence that leaves the root in step 3 is in a nested file, in the recipes, or listed in the Outcome as cut with
   the gate or the comment that states it.
   Tests: `test_plan_docs`, `test_readme_snippets`, `test_cmake_floor` (they read the README).
3. **The root.** Replace it with the map.
   Done: `wc -c CLAUDE.md` is at most 6000.
   Tests: `test_claude_md_budget`.
4. **Budget.** `ROOT_BYTES` 6000 and the comment in `tests/CMakeLists.txt`.
   Done: a scratch copy of the checkout whose root file is padded to 6001 bytes fails `check_claude_md_budget.cmake`.
   Tests: `test_claude_md_budget` at the new limit.
5. **Pointers.** `grep -rn CLAUDE` over the checkout; every hit outside the files themselves is read and is true.
   Done: the hits are listed in the Outcome.
   Tests: the full suite.

## 5. Self-review

- **A rule cut from the root is met later.** clang-tidy is opt-in locally and runs in CI on a push, so a finding that the root
  used to prevent now costs a red run and a second commit. That is the trade Rob asked for; the rules that no gate reports stay.
- **A header read does not load a note under `src/`** (D1). The root's map names the note beside each library, and each header's
  own top comment still holds the wire formats and quirks.
- **A reader without the maintainer's global instructions** (a contributor, a session on another machine) no longer gets the
  build-tree names or the gate policy from `CLAUDE.md`. `docs/dev-recipes.md` and the README hold the names; the gates hold the
  policy by failing.
- **Six small files are six places to keep true.** Each holds only what is about its library, and `test_claude_md_budget` bounds
  each; nothing is written twice.
- **A `CLAUDE.md` beside the sources** could be picked up by a glob (`clang_tidy_units`, the warning checks). Step 1 runs the full
  suite with the files in place; a check that reads them is fixed in that step, in the check if it is ours and by an issue on
  build-tools if it is the copy's.
- **`tests/CMakeLists.txt` may hold another session's changes.** Step 4 commits this plan's two hunks alone.

## 6. Outcome

| File | Before | After |
|---|---|---|
| `CLAUDE.md` (every session) | 14,744 bytes | 4,945 bytes, held to 6000 |
| `src/exchange/common/CLAUDE.md` | | 1,350 bytes |
| `src/kraken/CLAUDE.md` | | 876 bytes |
| `src/coinbase/CLAUDE.md` | | 630 bytes |
| `src/cryptocom/CLAUDE.md` | | 606 bytes |
| `src/binance/CLAUDE.md` | | 566 bytes |
| `src/revolutx/CLAUDE.md` | | 479 bytes |

- **Step 1.** Reading `src/kraken/auth.cpp` loaded `src/kraken/CLAUDE.md` in the session that made it. `test_install_prefix`,
  `test_clang_tidy_units` and `test_warning_flags` pass with the files beside the sources.
- **Step 2.** `docs/dev-recipes.md` has "Build trees" and "Fixing a finding", and its four gate sections hold the rest. Cut and not
  moved, with where each is stated:
  - the banner block: every existing source file begins with it, and the root keeps its first line;
  - "never name an application that uses the library", "no `sleep_for`", "commit subjects": the maintainer's global instructions;
  - "plans are linked both ways with an issue; the issue is the index": the same;
  - the clang-tidy line "`-j6` in the container" stays at the root; "a unit peaks near 0.5 GB" moved.
- **Step 3.** The root is the draft of section 2, 4,945 bytes.
- **Step 4.** `ROOT_BYTES` is 6000. A scratch copy with the root file padded to 6,001 bytes fails `check_claude_md_budget.cmake`
  ("CLAUDE.md is 6001 bytes, over the 6000 that ROOT_BYTES allows"); the unpadded copy passes and lists all nine files.
  `tests/CLAUDE.md` had two phrases that named the root's coding conventions: they name the root's rules and "Fixing a finding".
- **Step 5.** Outside mentions read: the README's two lists of what the checks hold (true); the root `CMakeLists.txt`'s "CLAUDE.md
  has the rule" for a warning (the root keeps "fix, never silence"; the false-positive exception is in the recipes);
  `sanitizers.yml`'s "repeated in CLAUDE.md for local runs" (the options are in the root's commands); the libcurl rule that
  `test_http_client.cpp` and `silent_listener.hpp` cite (at the root). Corrected: `docs/agent-add-exchange.md` said that the
  banner block is in `CLAUDE.md`, and now says that every existing file begins with it; the first line of
  `docs/dev-recipes.md`.

**Builds and tests.** Steps 1 to 3 ended with 1103 of 1103 tests passing. During steps 1 to 4 the build of the checkout was red
from another session's uncommitted changes to the WS headers, which this plan did not touch; the unit tests then ran from the last
good binaries, and the `cmake -P` checks, which are what read these files, ran against the live checkout. After that session's
build went green, a full run passed all but `test_warning_option` and `test_strict_configure`, which failed with CMake's "This
should not have happened" in a child configure while the other session ran the same tests in the same scratch directory; the four
child-configure tests pass when run alone.
The last checkpoint, with the other session quiet: the build is green and 1114 of 1114 tests pass.
