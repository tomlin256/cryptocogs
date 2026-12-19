# Release v5.0.2

**Status:** Approved as written (2026-12-19), so D1 stands: v5.0.2. **Done (2026-12-19):** released in
[v5.0.2](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.2); cryptocogs#120 is closed. The Outcome has each step.

Closes [cryptocogs#120](https://github.com/tomlin256/cryptocogs/issues/120).

**Milestone:** none: no milestone's goal is a release.

## What it carries

`git log v5.0.1..HEAD` lists 23 commits, and none of them changes the library.

- **Public headers.** `git diff v5.0.1..HEAD -- include` is one file, `exchange/common/ix_ws_connection.hpp`, and only its
  comments change: its preprocessed text (`clang++ -E -P`, which drops comments) is the same at v5.0.1 and at `HEAD`. No
  type changes layout, and every other public header is byte for byte what it was.
- **The build.** `cmake/shared/` is a copy of build-tools, taken from v0.1.1 to v1.0.0 in six steps (plans
  take-build-tools, take-build-tools-repo-file-checks, take-build-tools-sanitizer-flags, take-build-tools-platform-guard,
  take-build-tools-warning-flags and take-build-tools-clang-tidy-gate). It replaces `cmake/cryptocogs_*.cmake` and the
  check scripts that now run from the copy. The options (`CRYPTOCOGS_SANITIZE`, `CRYPTOCOGS_WARNINGS_AS_ERRORS`,
  `CRYPTOCOGS_CLANG_TIDY` and its `_ARGS`) keep their names and flags; each step's Outcome compares every compile and link
  argument before and after.
- **IXWebSocket**, which only the tests and examples fetch, moves from v12.1.0 to v13.0.0 (pull request 119, which had
  no plan). ixwebsocket v13 reports the close of a failed write on its I/O thread, where v12 reported it inside the
  failing send: a test is renamed to say so, and comments of `ix_ws_connection.hpp` and `test_ws_client.cpp` follow. No
  code of `IxWsConnection` changes.
- **Public text.** Four plans and a workflow comment no longer name a repository that is not public (plan
  private-repo-names, cryptocogs#116).
- **Three changes a user of the build can meet**, which the notes lead with:
  - A project that fetches cryptocogs, sets `CRYPTOCOGS_SANITIZE` and holds a copy of build-tools of its own whose
    `build_tools_target_options.cmake` or `build_tools_sanitizers.cmake` differs from this one's (a copy older than
    v0.3.0 has no `build_tools_sanitizers.cmake`) configured under v5.0.1 and is stopped now, by build-tools' one-copy
    guard, which names both copies and their versions. The way out is the same release of build-tools in the parent. A
    parent that sets no mode never meets cryptocogs's copy. Plan take-build-tools says that the notes must say so;
    `test_sanitize_option` holds both cases.
  - In a tree of cryptocogs itself, `-DCRYPTOCOGS_CLANG_TIDY=OFF`, a true value and Ninja Multi-Config with the gate on
    are configure errors: only the empty value is off.
  - A compiler that CMake cannot identify stops a configure of cryptocogs itself, where it got no warning flags.

## Version

**D1. v5.0.2, a patch.** No public declaration, layout or install file changes and nothing is added, so not 5.1.0. Not
6.0.0 either: a major is a layout change (`find_package(cryptocogs 5)` is `SameMajorVersion`), and the sanitized parent
above is a setting of the build with a stated way out. Approving this plan settles the number; another is one line here
and one in Step 1.

## Steps

### Step 0: the plan

Committed as proposed; once approved, committed as approved and pushed. cryptocogs#120 exists and is In progress.

**Tests:** none written or changed. **Done when:** `test_plan_docs` passes and the commit is made.

### Step 1: the bump

`chore: bump version to 5.0.2` (`docs/dev-recipes.md` "Releasing"): the `project(CRYPTOCOGS VERSION …)` line of
`CMakeLists.txt` and the `GIT_TAG` example of `README.md`. Committed by path, and not pushed until the gate has passed.

**Tests:** none written or changed; `test_package_version` derives its table from the line. **Done when:** a reconfigure
of `debug-macos-arm64` after the bump gives the same `compile_commands.json` as before it (the version feeds the
package's version file and nothing else), and `test_package_version` passes.

### Step 2: the gate, on the bump commit

One host at a time: a Mac build and a container build share CPUs, and some tests are timing-sensitive.

1. Mac, each with no compiler warning and every test passing: `release-macos-arm64`; `bench-macos-arm64` (Debug, with
   the benchmarks and the clang-tidy gate on, as CI's clang-tidy leg builds it, and so every test of `debug-macos-arm64`
   and more); `asan-macos-arm64` and `tsan-macos-arm64`, with `symbolize=0` and CI's other sanitizer options.
2. `ubuntu-dev` at `-j4`: `release-linux-arm64`; `bench-linux-arm64` (the same); `asan-linux-arm64` with CI's
   `ASAN_OPTIONS`; `tsan-linux-arm64` built, and its coverage test, canaries and option tests run (its other tests die
   with `SIGILL` under Docker Desktop's kernel, and CI's nightly runs them).
3. v5.0.1 against the bump commit, library only (`CRYPTOCOGS_BUILD_TESTS=OFF`), both configured offline from the debug
   tree's fetched sources: the `compile_commands.json` files are the same once the two source roots are named alike, and
   `cmake --install` of each gives the same list of files, every file the same but `ix_ws_connection.hpp`.
4. Before the notes: `gh issue view` on each fix since v5.0.1, the commit list, the open issues against the "Known open"
   of v5.0.0's and v5.0.1's notes.

GCC 15.2 is not built here. CI's runs on `f826156` are green (push: the release leg and the clang-tidy leg; nightly:
asan and tsan), the bump moves no compile line (Step 1 and item 3), and the release commit's own run is read in Step 4.

**Tests:** none written or changed. **Done when:** every tree above builds with no warning and passes, both clang-tidy
gates pass, and item 3 holds. A failure is fixed first, or taken to a plan of its own.

### Step 3: the release

The notes, the tag message and the bump commit are audited for public text (`check_public_leaks.py --tree`). Then
`git fetch`, the push of the bump commit, the annotated tag `v5.0.2` on it (message `v5.0.2 - <summary>`, no line
starting with `#`), its push, and `gh release create v5.0.2 --verify-tag --title … --notes-file … --latest`.

**Done when:** `gh release list` shows v5.0.2 as Latest and not a draft, and `git ls-remote origin 'refs/tags/v5.0.2^{}'`
names the bump commit.

### Step 4: the record

Once the release commit's CI run has finished (a push cancels the earlier one): each leg read by name, status,
conclusion and annotations. Then one docs commit with this plan's Outcome and status and the seven plans that the release
carries marked as released, a closing comment on cryptocogs#120 (audited), and cryptocogs#120 closed by hand.

**Done when:** the docs commit is pushed and cryptocogs#120 is closed. A red leg is a patch release, v5.0.3: a pushed tag
is never moved.

## The notes

The shape of v5.0.1's: what the release is, in two sentences, and that no header changes in code (Step 2, item 3);
**Changed**, starting with the three changes above and the parent's way out, then the copy of build-tools, IXWebSocket
v13.0.0 and the test count that moved with the checks (the cases run in build-tools now); the plans; every commit since
v5.0.1; **Known open** (the issues that the earlier notes list, which are still open, and cryptocogs#106, cryptocogs#110,
cryptocogs#112 and cryptocogs#114, which are open now); **Checked before the release**; the compare link.

## Self-review

- **Public and permanent.** A tag is never moved and the release page is read by anyone: the gate and the audits come
  before the push, and a defect found after is a patch release.
- **The sanitized parent is stopped in a patch release.** It follows from CMake's global function names, and plan
  take-build-tools weighed the other designs and refused them (directory properties, the sanitizer at the top level
  only). The notes lead with it and give the way out. If the approval prefers 5.1.0 for it, only the number changes.
- **IXWebSocket v13 came by pull request, without a plan.** CI at `f826156` passed it on both push workflows and the
  nightly. The gate runs its tests again under ASan and TSan on the Mac and under ASan in the container. TSan cannot run
  them in the container (`SIGILL`); the nightly's x86_64 TSan job is the evidence there.
- **The Mac has CMake 4.5.2 now**, so `test_strict_configure` runs its 4.5 cases in the gate, where v5.0.1's gate skipped
  them.
- **No test is written or changed:** the release changes a version line and a README example, which `test_package_version`
  and the README checks read.
- **A checkout can hold another session's files.** `.DS_Store` is untracked and left alone; every commit is by path.

## Outcome

**Step 0** (`b6b5128` proposed, `1be8252` approved). Approved as written. cryptocogs#120 was filed before it, labelled
`enhancement` and `build`, with no milestone, and set to In progress.

**Step 1** (`42661ef`). One line each of `CMakeLists.txt` and `README.md`. `debug-macos-arm64` reconfigured before and
after: its `compile_commands.json` (158 entries) is the same byte for byte. `test_package_version`, the README checks,
`test_plan_docs`, `test_cmake_floor`, `test_ci_paths`, `test_claude_md_budget` and `test_build_tools_copy` pass.

**Step 2.** The gate, at `42661ef`, the Mac first and the container after it:

- **Mac** (Apple clang 21, CMake 4.5.2): `release-macos-arm64` 817 of 817; `bench-macos-arm64` (Debug, with the benchmarks
  and the clang-tidy gate on, LLVM 23.1.7) 817 of 817 and the gate 120 of 120; `asan-macos-arm64` 820 of 820 and
  `tsan-macos-arm64` 819 of 819, both with `symbolize=0`. Each tree rebuilt the same 72 objects, the ones that reach
  IXWebSocket v13.0.0 (its 38 sources, the 3 unit tests `test_ws_client`, `test_ix_ws_connection` and `test_http_client`,
  and 31 examples and README snippets), with no compiler warning, and the rest were up to date. Each configure prints
  cryptocogs#26's two deprecation warnings and nothing else. `test_strict_configure` ran its 7 configures on CMake 4.5.2.
- **`ubuntu-dev`** (GCC 13.3, CMake 4.4.5, `-j4`): `release-linux-arm64` 817 of 817; `bench-linux-arm64` 817 of 817 and
  the gate (clang-tidy 23.1.6) 120 of 120; `asan-linux-arm64` 820 of 820 with CI's options; `tsan-linux-arm64` built, and
  `test_sanitize_option`, `sanitizer_canary_tsan` and `test_sanitizer_coverage`, 3 of 3. The same 72 objects, no warning.
- **v5.0.1 against the bump**, library only (Release, Apple clang 21, CMake 4.5.2, configured offline): the 30 compile
  commands are the same once the source roots are named alike, and so are the 12 `link.txt` and `flags.make` files; each
  install prefix holds the same 101 files. The bytes differ in three places: `ix_ws_connection.hpp` (12 changed lines, all
  comments), the version in `cryptocogsConfigVersion.cmake`, and the six static libraries, in which every member is byte for
  byte the same and the 3 to 13 differing bytes of each archive are digits of the members' timestamps. The preprocessed text
  of `ix_ws_connection.hpp` is the same at both tags.
- **Probed on the way:** `-DCRYPTOCOGS_CLANG_TIDY=OFF`, `=ON` and Ninja Multi-Config with a tool each stop a configure of
  cryptocogs itself, as the notes say. A strict configure with the tests on (`-Werror=author -Werror=deprecated`, offline)
  has 2 errors, cryptocogs#26's, and none with `-Wno-error=deprecated`. A copy of build-tools older than v0.3.0 has no
  `build_tools_sanitizers.cmake` (`gh api` on its v0.2.0 and v0.3.0 tags).
- **The tests that moved:** 7 tests are gone and 2 are new since v5.0.1 (`git diff v5.0.1..42661ef -- tests/CMakeLists.txt`),
  which is the 5 fewer that the notes give.
- **Where it differs from the text above:** the recipe's `sizeof` measurement ("Before the release notes", item 2) was done
  after the release page was written, and the page edited once to give it. Ten public classes have the same size at v5.0.1
  with ixwebsocket v12.1.0 and at `42661ef` with v13.0.0 (Apple clang 21, libc++, arm64), and with either version's headers
  for the new tag: `CurlHttpClient` 56, `HttpTimeouts` 16, `ExchangeWsClient` 472, `WsReconnectSession` 200,
  `SubscriptionHandle` 80, `IWsConnection` 8, `IxWsConnection` 376, `CoinbaseStreamClient` 248,
  `CoinbaseSubscriptionHandle` 80 and `HeartbeatResponder` 24. `IxWsConnection` holds ixwebsocket only through
  `std::shared_ptr`, so its size does not depend on ixwebsocket's. The `tsan` tree in the container ran three tests, not
  "canaries and option tests" in the plural: those are the three that the sanitizer's wiring has.

**Step 3.** `42661ef` pushed; the annotated tag `v5.0.2` (tag object `ebfb1b5`) on it, pushed; the GitHub release, Latest and
not a draft. The notes, the tag message and the issue text passed the leak audit, with bare issue references counted: the
notes write each as a link of the form `cryptocogs#N`.

**Step 4.** CI on `42661ef`, read by leg, step and annotation: "CMake on a single platform" (run 50498409702, leg `build`)
and "clang-tidy" (run 50498409680, leg `clang-tidy (ubuntu-latest, debug-linux-x86_64)`) completed with success, every step
succeeded, and neither has an annotation. This record is the docs commit, and pushing it starts no run (`docs/**`).

**Left for later:** GCC 15.2 was not built locally; CI's runs on `f826156` and on `42661ef` stand for it. The sanitizers
workflow was not dispatched on the release commit: its nightly runs on `main` at 03:41 UTC, and its asan and tsan jobs passed
on `f826156`, with no compile line moved since.
