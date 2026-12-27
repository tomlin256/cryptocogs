# CLAUDE.md — cryptocogs

Type-safe C++23 client library for the Kraken, Binance, Coinbase (Exchange API), Crypto.com (Exchange v1) and Revolut X Spot REST and WebSocket APIs; each request type is bound to its response type at compile time. Public, MIT.

The banner's first line, in every `.hpp`, `.inl` and `.cpp`: `// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs`.

## Map

| Path | What is there | Its notes |
|---|---|---|
| `include/exchange/common/`, `src/exchange/common/` | the scaffold: `exchange_common` (curl-free) and `exchange_http` (libcurl) | `src/exchange/common/CLAUDE.md` |
| `include/exchange/<venue>/`, `src/<venue>/` | `kraken`, `binance`, `coinbase`, `cryptocom`, `revolutx`: peer libraries behind `CRYPTOCOGS_BUILD_<VENUE>`, none links another | `src/<venue>/CLAUDE.md` |
| `tests/` | unit tests, examples, benchmarks, `cmake -P` checks | `tests/CLAUDE.md` |
| `.github/` | the workflows | `.github/CLAUDE.md` |
| `cmake/shared/` | a copy of build-tools at a tag: never edit it | `docs/dev-recipes.md` |
| `docs/` | `plans/<name>.md` (cited as `plan <name>`; in a commit subject `(plan <name>, step N)`), `dev-recipes.md` (procedures, how each gate works, the fix for each common finding), `agent-add-exchange.md` (a new venue; adapter type conventions in §2 and §4) | |

A nested `CLAUDE.md` loads when a file below its directory is read. The ones under `src/` are also the notes of the matching headers (a file in `include/` would be installed): read `src/<venue>/CLAUDE.md` before editing a header of that venue, and the comment at the top of the header itself.

A header's namespace is its directory. Headers are declarative: non-template bodies in `src/`, template bodies in a sibling `.inl`.

## Build and test

```bash
cmake --preset debug-macos-arm64 && cmake --build --preset debug-macos-arm64 && ctest --preset debug-macos-arm64
cmake --list-presets      # kinds: release, debug, asan, tsan
```

Executables land in `<tree>/bin/`, libraries in `<tree>/src/`. `.clangd` reads `build/debug-macos-arm64`. Options (`CMakeLists.txt`):

- `CRYPTOCOGS_BUILD_{KRAKEN,BINANCE,COINBASE,CRYPTOCOM,REVOLUTX}` (ON): each drops its library, tests and examples.
- `CRYPTOCOGS_BUILD_TESTS` (ON): unit tests and examples. `CRYPTOCOGS_BUILD_BENCHMARKS` (OFF).
- `CRYPTOCOGS_WARNINGS_AS_ERRORS` (ON at top level), `CRYPTOCOGS_SANITIZE` (OFF: `asan`, `tsan`), `CRYPTOCOGS_CLANG_TIDY` (empty).
- `CRYPTOCOGS_INSTALL` (ON at top level): the prefix is cryptocogs-only (`test_install_prefix`), so a new fetched dependency has its install rules kept out.

The README repeats the floors (CMake, libcurl) and the dependency pins, and tests hold the two to one: change them together.

```bash
ASAN_OPTIONS=detect_stack_use_after_return=1:strict_string_checks=1 UBSAN_OPTIONS=print_stacktrace=1 ctest --preset asan-macos-arm64
TSAN_OPTIONS=second_deadlock_stack=1 ctest --preset tsan-macos-arm64
# in the container add detect_leaks=1 to ASAN_OPTIONS, halt_on_error=1 to TSAN_OPTIONS

cmake --preset debug-macos-arm64 -DCRYPTOCOGS_CLANG_TIDY=clang-tidy    # registers the clang_tidy_ tests; builds nothing
ctest --preset debug-macos-arm64 -R '^clang_tidy_' -j8                 # '^clang_tidy_src_binance_' = one adapter; -j6 in the container
cmake --preset debug-macos-arm64 -DCRYPTOCOGS_CLANG_TIDY=              # off again
```

Fix a warning or a finding, never silence it. The `NOLINT`s that exist are the closed list (`grep -rn NOLINT include src tests`) and there is no TSan suppression file: a new one of either needs Rob's OK. A new directory of ours is named in the root's "Options for targets" block.

A push that changes only `docs/**` or this file starts no CI run: run ctest before pushing it.

## Rules that no gate reports

- A caller of any REST client calls `curl_global_init(CURL_GLOBAL_ALL)` before the first client and `curl_global_cleanup()` after the last.
- REST monetary and size fields arrive as JSON strings: `std::stod(j.value("field", "0"))`, not `.get<double>()`. A price or size sent to a venue as text is an exact decimal from `TickPrice`.
- A public enum has a `static_assert` on its underlying type in the nearest test, and an enum member of a request struct has a `{}` initialiser.

## Releasing

A release is a version-bump commit, an annotated tag `vX.Y.Z` and a GitHub Release; a tag alone is not a release. A layout change to a public type is a major. The steps: `docs/dev-recipes.md` "Releasing" and "Before the release notes".

## Keeping this file short

This file is the map, the commands and the rules that bind every session and that no gate reports. What binds one directory goes in its nested `CLAUDE.md`; how a gate works and how to fix what it reports go in `docs/dev-recipes.md`; counts, timings and outcomes go in the plan and the issue. `test_claude_md_budget` fails above 6000 bytes for this file and 38000 characters for any CLAUDE.md.
