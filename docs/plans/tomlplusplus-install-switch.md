# toml++ needs no install switch

**Status:** Approved as written (2026-11-30), so D1 stands at its default. **Done (2026-11-30).** #89 is closed. Released in
[v5.0.0](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.0) (2026-12-03).

Closes [#89](https://github.com/tomlin256/cryptocogs/issues/89).

**Milestone:** Fetched dependencies: quiet, light, not installed (#89's own).

## Problem

The root `CMakeLists.txt` sets `TOMLPLUSPLUS_INSTALL` OFF, with `FORCE`, before it fetches toml++ v3.4.0, and the comment above
says that toml++'s install rules are suppressed, "same treatment as JSON_Install / IXWEBSOCKET_INSTALL / INSTALL_GTEST". toml++
v3.4.0 reads no such variable: no `CMakeLists.txt` or `.cmake` file of its source names it. Its `CMakeLists.txt` includes
`cmake/install-rules.cmake` only `if(PROJECT_IS_TOP_LEVEL)`, so fetched it installs nothing, whatever the variable says. Step 2 of
plan install-prefix-cryptocogs-only measured it: with the variable ON and every other dependency's switch undone, the install
wrote no file of toml++. The `set()` is dead and the comment is false.

No later tag reads it either. v3.5.0 and v3.5.1 (the latest release) gate their install rules on
`option(tomlplusplus_INSTALL … ${PROJECT_IS_TOP_LEVEL})`, a different variable (CMake's names are case-sensitive) that is OFF when
toml++ is fetched. So #89's second way out, keeping the `set()` for a later tag that might add the option, would keep a line that
no tag reads.

The other eight variables the root forces for a dependency (`JSON_Install`, `USE_TLS`, `USE_OPEN_SSL`, `IXWEBSOCKET_INSTALL`,
`INSTALL_GTEST`, `gtest_force_shared_crt`, `BENCHMARK_ENABLE_TESTING`, `BENCHMARK_ENABLE_INSTALL`) are each named in a CMake file
of that dependency's source at its pinned tag (measured on the sources fetched into `debug-macos-arm64` and `bench-macos-arm64`).

## The change

Remove the `set()`, and make the comment's last sentence say why toml++ has no switch: it adds its install rules only as the
top-level project, so fetched it installs nothing, and `test_install_prefix` holds the prefix to this project's files. toml++
is then treated as spdlog and CLI11 are: they too install only as the top-level project, and have no switch. `CLAUDE.md`'s rule (a
fetched dependency that installs as a subproject has its install rules kept out) is true of toml++ already and does not change.

**D1. No new check** (default). The removed line does nothing, so no test can see it go. What a switch is for (no dependency's
file in the prefix) is held by `test_install_prefix` whatever the switches say. The alternative is a check that every variable the
root forces is one its dependency reads, which would stop a dead switch coming back. It is a `cmake -P` script with fixtures,
about the size of `test_install_prefix`'s, plus a `CLAUDE.md` line, and that file has 658 of its 21000 bytes left.

## Steps

### Step 0: the plan

Commit this plan as approved. Comment on #89 with its path; the text is audited first.

**Done when:** the commit is pushed and #89 links the plan.

### Step 1: the fix

1. Before the edit, in `debug-macos-arm64`: run `test_install_prefix` and keep the number of files it says the install writes.
2. Edit the root `CMakeLists.txt` as above.
3. Reconfigure each checkpoint tree with `-UTOMLPLUSPLUS_INSTALL`. This drops the entry from the tree's cache, so the tree is as a
   fresh configure leaves it.
4. Build each tree and run its full suite:
   - `debug-macos-arm64`;
   - `bench-macos-arm64`, less the per-unit clang-tidy tests (`-E '^clang_tidy_(src|tests)_'`; no source or compile command
     changes);
   - `release-`, `asan-` and `tsan-linux-arm64` in `ubuntu-dev`, with CI's sanitizer options.

Tests: none written or changed (D1).

**Done when:**
- every suite passes;
- no tree's cache has a `TOMLPLUSPLUS_INSTALL` entry after its configure;
- each build compiles nothing;
- each configure prints the same two warnings as before (#26);
- `test_install_prefix` in `debug-macos-arm64` counts the same files as before the edit;
- the commit is pushed.

### Step 2: the record

1. Write the Outcome below.
2. Change the status line of plan install-prefix-cryptocogs-only to say that #89 is closed.
3. A push that changes only `docs/**` starts no CI run, so run `ctest --preset debug-macos-arm64` before pushing.
4. Post a closing comment on #89 (audited), then close #89 by hand.

**Done when:** the commit is pushed and #89 is closed.

## Self-review

- **A later tag installs as a subproject.** `test_install_prefix` then fails, names the files, and says what to do. No tag does
  today (above).
- **Nothing else reads `TOMLPLUSPLUS_INSTALL`.** `git grep` finds it only in the root `CMakeLists.txt` and in plan docs, and
  toml++'s source names it nowhere. A project that fetches cryptocogs sees no change either: whatever it sets the variable to,
  nothing reads it, and the root no longer forces it.
- **Old cache entries.** The trees outside the checkpoint keep `TOMLPLUSPLUS_INSTALL:BOOL=OFF` in their caches until they are
  configured with `-U`. Nothing reads it.
- **CI's `deps-` cache misses once.** The root `CMakeLists.txt` is in its key.
- **Nothing should rebuild.** The configure regenerates the build system, but no compile command changes. A build that compiles
  anything is a surprise to read before going on.

## Outcome

**Step 0** (`73105e0`). The plan is committed and #89 links it.

**Step 1** (`d254dd3`). Before the edit, `debug-macos-arm64` configured with the two warnings of #26 and compiled nothing, and
`test_install_prefix` said "the install writes 101 files into the prefix, all of them this project's". After the edit, each tree
was configured with `-UTOMLPLUSPLUS_INSTALL`, built and tested:

| Tree | Configure warnings | `TOMLPLUSPLUS_INSTALL` in the cache | Units compiled | Suite |
|---|---|---|---|---|
| `debug-macos-arm64` | 2 | none | 0 | 749/749 |
| `bench-macos-arm64` | 2 | none | 0 | 755/755 |
| `release-linux-arm64` | 2 | none | 0 | 749/749 |
| `asan-linux-arm64` | 2 | none | 0 | 752/752 |
| `tsan-linux-arm64` | 2 | none | 0 | 751/751 |

`bench-macos-arm64` ran without the per-unit clang-tidy tests, and the sanitizer trees with CI's options, as planned.
`test_install_prefix` in `debug-macos-arm64` again counts 101 files, and the tree's `install_manifest.txt` is unchanged (sha256
`28a0261f…`). Nothing deviated from the plan.

**Step 2.** This record. Plan install-prefix-cryptocogs-only's status line now says that #89 is closed, and #89 was closed by hand
after its closing comment.
