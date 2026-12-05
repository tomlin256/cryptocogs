# Options go to targets: no directory-wide directive for CMake 4.5 to report

**Status:** Approved as written (2026-12-05), so D1 to D4 stand at their defaults. **Done (2026-12-05):** released in
[v5.0.1](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.1); #107 is closed. The Outcome has each step.

Closes [#107](https://github.com/tomlin256/cryptocogs/issues/107).

**Milestone:** Fetched dependencies: quiet, light, not installed (#107's).

## Problem

CMake 4.5 adds the diagnostic category `non-target-directive`. It is off by default; its parent is the new `strict`, whose
parent is `author`. Seven commands report it, the ones that set something for every target of a directory where a target
command could name the target: `add_compile_definitions`, `add_compile_options`, `add_definitions`, `add_link_options`,
`include_directories`, `link_directories` and `link_libraries`. `-Werror=author`, and its deprecated synonym `-Werror=dev`,
raise `author` and every child of it to an error ([cmake-diagnostics(7)](https://cmake.org/cmake/help/v4.5/manual/cmake-diagnostics.7.html)),
so a strict configure turns advice that is off by default into a failure. CMake 4.4 has no such category and cannot show it.

cryptocogs calls two of the seven, at five places:

| Where | Command | Reached by |
|---|---|---|
| `src/CMakeLists.txt:7` | `add_compile_options(${_cryptocogs_warning_options})` | every configure, a project's that fetches cryptocogs too (the list is empty there) |
| `tests/CMakeLists.txt:52` | the same | a configure with the tests on |
| `tests/benchmarks/CMakeLists.txt:4` | the same | a configure with the benchmarks on |
| `CMakeLists.txt:104`, `:105` | `add_compile_options`, `add_link_options` (the sanitizer options) | a configure with `CRYPTOCOGS_SANITIZE` set, at the top level or in a project that fetches cryptocogs |

Measured at `e19b272` with Kitware's CMake 4.5.1 on macOS, offline, with `-Werror=author -Werror=deprecated`:

- **A project that fetches cryptocogs** (a parent with one executable that links `cryptocogs::common`, the tests off) stops at
  `src/CMakeLists.txt:7`; with `CRYPTOCOGS_SANITIZE=asan` it stops at `CMakeLists.txt:104` and `:105` too. cryptocogs's own CI
  passes neither flag, and is green.
- **The top level**, with the tests and the benchmarks on, prints 16 errors. Three are cryptocogs's own (`src/`, `tests/` and
  `tests/benchmarks/`); eleven are the fetched dependencies' own calls: IXWebSocket v12.1.0's `add_definitions`
  (`CMakeLists.txt:240`), googletest v1.18.0's two `include_directories` (`googletest/CMakeLists.txt:113`,
  `googlemock/CMakeLists.txt:75`; google/googletest#5176) and google benchmark v1.9.5's eight (`add_definitions` and
  `include_directories` in its `CMakeLists.txt`, `add_compile_definitions` in `cmake/CXXFeatureCheck.cmake`,
  `include_directories` in `src/CMakeLists.txt`); the other two are backward-cpp v1.6's and CLI11 v2.4.2's
  `cmake_minimum_required`, a deprecation that `-Werror=author` makes an error on CMake 4.5 as `-Werror=deprecated` does
  (#26). With `CRYPTOCOGS_SANITIZE=asan` and the benchmarks off there are nine: the root's two lines join, google benchmark's
  eight and `tests/benchmarks/` leave.

## The change

flywheel-dag met the same failure on CMake 4.5.0 and fixed it under a plan of its own
([flywheel-dag#84](https://github.com/tomlin256/flywheel-dag/issues/84)). This plan copies that design, renamed to this repo, so
that the two stay one design: what a copy needs beyond it goes to flywheel-dag as an issue.

**1. Options go to targets.** `cmake/cryptocogs_target_options.cmake` (new) is flywheel-dag's
`cmake/flywheel_dag_target_options.cmake`, renamed:

```cmake
cryptocogs_add_target_options([IN <directory>...] [COMPILE <option>...] [LINK <option>...])
```

It visits every target that the current directory and its subdirectories made, or with `IN` those of the named directories
and of the directories they added, and skips aliases, imported targets, INTERFACE libraries and custom targets. `COMPILE` goes
to executables and to static, shared, module and object libraries as `PRIVATE` compile options, `LINK` to executables, shared
libraries and modules as `PRIVATE` link options. A named directory that the tree never added contributes nothing, and a misuse
is a `FATAL_ERROR` that names it. It calls none of the seven.

One difference. `tests/CMakeLists.txt` fetches backward-cpp, spdlog and CLI11 itself, so their directories are subdirectories of
`tests/`, and flywheel-dag's `IN tests` would give them the warning flags. Here `IN` does not descend into a directory that
FetchContent added: FetchContent builds each dependency it adds in `FETCHCONTENT_BASE_DIR/<name>-build`, and a project's own
directory is built below the one that adds it, so the build directory tells them apart wherever the sources are (they can be in
the build tree, in a `FETCHCONTENT_SOURCE_DIR_<NAME>` override, or inside the directory that fetches them). The same change goes to
flywheel-dag as an issue.

**2. The root calls it twice, after the last target is made**, where the five directives were:

- the sanitizer options, with no `IN`, whenever a mode is set: every target of this project's tree, the fetched dependencies'
  included. That is today's reach in both places the option can be set: the whole build at the top level, and in a project that
  fetches cryptocogs and sets `CRYPTOCOGS_SANITIZE`, cryptocogs's targets and the dependencies it fetches, never the parent's own;
- the warning flags, `IN src tests tests/benchmarks`: the targets that the three directives reached. Below the top level the list
  is empty and nothing is called, so a project that fetches cryptocogs meets no call of the function at all.

The comments that said the sanitizer block sits before the first `FetchContent_MakeAvailable` and that each directory applies the
warning flags as its first act go: neither order matters to a function that runs on a finished tree. The mode is still read and
checked before anything is fetched, so a mistyped mode stops the configure at once. Nothing goes on an INTERFACE, in
`CMAKE_CXX_FLAGS` or in the cache, as now.

**3. The dependencies' calls stay visible and stop failing.** On CMake 4.5 or later the top level demotes the category to a
warning (`cmake_diagnostic(DEMOTE CMD_NON_TARGET_DIRECTIVE WARN)`, never `IGNORE`) inside `block(SCOPE_FOR DIAGNOSTICS)` around
the root's `include(FetchContent)`. A macro runs with the diagnostics in force where it was defined, and `FetchContent_MakeAvailable`
adds a subdirectory through macros that the include defines, so what is fetched after it reports a warning and this repo's own
files stay errors. Only the top level demotes: the module has no include guard, so an include in a subproject would carry the
demotion to its parent's later fetches. Before 4.5 the category does not exist, hence one `CMAKE_VERSION` test, as in
flywheel-dag.

`tests/CMakeLists.txt` includes FetchContent again, and a second include defines the macros again with the diagnostics in force
there, which are not demoted. google benchmark is fetched after `tests/` is added, and its eight calls stay errors (measured).
That include goes: the root's include comes first in every configure, and the module's commands are global, so nothing else
changes.

**4. Tests**, copies of flywheel-dag's, laid out as this repo's checks are (`tests/cmake_checks/`, `SCRATCH_ROOT`):

| Test | Holds |
|---|---|
| `test_target_options` (new) | the function, over a stub project it writes and configures: with `IN`, own targets at every depth get the options and a sibling dependency's and a FetchContent dependency's (its sources inside the named directory) get none; with no `IN`, every real target does; a FetchContent dependency named in `IN` itself gets them; `LINK` reaches only what links; an INTERFACE library, an imported target, an alias and a custom target are left alone; an unadded directory contributes nothing; a target made after the call has none; two calls add up; five misuses stop, naming themselves; on CMake 4.5 the stub configures under the strict flags |
| `test_non_target_directives` (new) | no CMakeLists.txt, `*.cmake` or `*.cmake.in` of the checkout calls one of the seven, in any letter case, outside a comment; a hit names file:line and the command. It skips the build trees, `.git`, and, unlike flywheel-dag's, `.claude`, `.cache` and `node_modules`, and the four scripts that hold the names as text |
| `test_non_target_directives_fixtures` (new) | the scan's behaviour over trees written at run time: the seven in the spellings a call has, nothing for a comment, a string or a target command, the skips, the floor, the usage |
| `test_cmake_diagnostics` (new) | the strict flags make an author warning and a deprecation fatal (CMake 4.4+), and a directive an error that a target command is not (4.5+). flywheel-dag's half that holds its workflows' spelling of the flags has no counterpart: no workflow here passes them |
| `test_strict_configure` (new; CMake 4.5+, skipped with a status line before) | the real root, offline, with the strict flags, in the default, asan and tsan configurations with the tests on (and the benchmarks where the tree has them): exit 0, googletest's reports are warnings, and none is for a file of this repo; no flags: nothing about the category; a copy of the root with a directive at its end: that one error and no other; a parent that adds cryptocogs, the tests off, then fetches a dependency that makes a directive: that one error and no other. The three top-level cases add `-Wno-error=deprecated` while #26 is open |
| `test_warning_option`, `test_warning_flags`, `test_sanitize_option`, `test_sanitize_flags`, `test_sanitizer_coverage` and the canaries (existing) | unchanged, and pass |

**5. Comments and `CLAUDE.md`.** Every comment that states where the options are placed says what is true now: the root's
sanitizer and warning blocks, `cmake/cryptocogs_warnings.cmake`, `cmake/cryptocogs_sanitize.cmake`, the header of
`check_sanitizer_coverage.cmake`, and three lines of `CLAUDE.md` (within `test_claude_md_budget`).

Nothing in a workflow, a preset, a header or the install changes.

## Decisions

Approved at their defaults.

- **D1. Copy flywheel-dag's design.** One module and one set of tests in both repos, as the platform guard is. A walker of this
  repo's own would work as well, and the two would drift.
- **D2. How `IN` leaves out what `tests/` fetches.** Default: by the build directory that FetchContent makes, as above. The
  alternatives: move the three fetches to the root (they would also move out of `tests/`'s `CRYPTOCOGS_BUILD_TESTS` scope, and
  change which file `test_ci_cache_key` and `test_readme_dependencies` read them from); name the three in an exclusion list (one
  more list to keep in step); or a rule on where the sources are, which a build tree inside the checkout defeats at the top level.
- **D3. The sanitizer keeps today's reach**, including a project that fetches cryptocogs and sets `CRYPTOCOGS_SANITIZE`. The
  alternative, the top level only, would drop that project's instrumentation of cryptocogs without a word.
- **D4. A release.** No public declaration or layout changes, so a patch: v5.0.1, which a project that fetches cryptocogs and
  configures strictly on CMake 4.5 needs.

## Steps

### Step 0: the plan

Commit this plan as approved. #107 exists and is linked from here.

**Done when:** `test_plan_docs` passes and the commit is made.

### Step 1: the change and its tests

1. Before the change, configure `debug-macos-arm64` (with the benchmarks on) and `asan-macos-arm64` offline, and keep each
   tree's `compile_commands.json` and every `link.txt`.
2. The module, the root's two calls in place of the five directives, the demotion, `tests/CMakeLists.txt`'s include removed, the
   five tests, the comments.
3. Reconfigure both trees and compare: no argument lost or gained in any unit or `link.txt` (a moved one is reported as such).
4. Build both trees and run their full suites, the sanitizer tree with `ASAN_OPTIONS=symbolize=0 UBSAN_OPTIONS=symbolize=0`.
5. Under CMake 4.5.1: the top level with the strict flags, at the default and asan settings, reports nothing for a file of this
   repo; the parent of the Problem section configures; a 4.5.1 tree runs the five tests' 4.5 cases.
6. Each new test is shown to fail on a hand-made change to a scratch copy, for the case it pins.

Commit by path: `build: options go to targets, and the fetched dependencies' non-target directives are warnings on CMake 4.5
(plan non-target-directives, step 1)`, the body `See #107.`

**Done when:** the compare holds, both suites pass with five tests more than before, and the 4.5.1 configures report no file of
this repo.

### Step 2: the release

`chore: bump version to 5.0.1` (`docs/dev-recipes.md` "Releasing"). The gate before the tag: the full build and suite on the
Mac and in `ubuntu-dev` (`release-`, `asan-` and `tsan-linux-arm64` at `-j4`), and the clang-tidy gate. Then the push, the
annotated tag `v5.0.1` on the bump commit, and the GitHub release (Latest) with notes that list every commit since v5.0.0.

**Done when:** v5.0.1 is the Latest release and CI on `main` is green.

### Step 3: the record

The Outcome below and the status line; a closing comment on #107 (audited), then #107 closed by hand; the plan marked as
released.

**Done when:** the commit is pushed and #107 is closed.

## Self-review

- **Where an option sits on a line can move.** A target's own options now come before the module's, where the directory's came
  first. No target of this repo sets options of its own; the compare of Step 1 shows the effect, if any, unit by unit.
- **A target made after the calls has none of the options.** The root says so at the calls; `test_warning_option` fails on a unit
  of ours without the warning flags, and `test_sanitizer_coverage` on any unit or executable without the sanitizer's.
- **`IN` relies on FetchContent's layout.** A dependency whose declaration names a `BINARY_DIR` of its own would count as the
  named directory's: `test_warning_option` then fails on the leak, as it fails today on a dependency fetched below the directive.
- **The demotion reaches every dependency fetched after the root's include**, nlohmann/json to google benchmark. Their reports stay
  visible as warnings, and this repo's files, and a parent's, stay errors (`test_strict_configure`).
- **#26.** On CMake 4.5 `-Werror=author` also fails on backward-cpp's and CLI11's deprecated minimum, so a strict configure of the
  top level with the tests on needs `-Wno-error=deprecated` until #26 is fixed. A project that fetches cryptocogs has the tests
  off and fetches neither.
- **CMake 4.5 here.** The Mac and `ubuntu-dev` have CMake 4.4.5, where the strict cases skip with a status line and the scan is
  the check; CI's runners have 4.5.1 and run them all.
- **The strict group can grow.** A later CMake that adds a child of `strict` or `author` can fail a strict configure again; the
  scan knows the seven of 4.5, and `test_strict_configure` is what finds an eighth.
- **The clang-tidy module has a walk of its own** (`_cryptocogs_clang_tidy_walk`), over the targets' sources. It reads no option
  and calls none of the seven, so it is left as it is.
- **This plan names no plan path that does not exist**, because `test_plan_docs` reads every file for one.

## Not here

- The fetched dependencies' own calls (googletest's, IXWebSocket's, google benchmark's): only a top-level configure of cryptocogs
  reaches them, where they are warnings now. googletest's is google/googletest#5176.
- #26: backward-cpp's and CLI11's deprecated `cmake_minimum_required`.
- flywheel-dag's copy: the `IN` change and the scan's extra skips go there as an issue.

## Outcome

**Step 0** (`1cd5482`). The plan is committed as approved; #107 was filed before it.

**Step 1** (`4265ab5`). On the Mac (Apple clang 21, CMake 4.4.5), offline:

- **The compare.** Before the change, `debug-macos-arm64` (with the benchmarks on) and `asan-macos-arm64` had 184 and 159 compile
  commands and 68 and 64 `link.txt` files. After it, every one of them is the same, byte for byte, in both trees: not even an
  option's place on a line moved, since no target of this repo, and no dependency's target that the sanitizer reaches here, sets
  options of its own. Each configure prints #26's two deprecation warnings and nothing else, as before.
- **The suites.** Full builds of both trees with no warning; `ctest` passes 822 of 822 in `debug-macos-arm64` and 825 of 825 in
  `asan-macos-arm64` (`ASAN_OPTIONS=symbolize=0 UBSAN_OPTIONS=symbolize=0`), five more than at `e19b272` in each (the same two
  configurations of `e19b272` and of the change, configured and not built, list 65 and 70, and 68 and 73). On CMake 4.4.5
  `test_strict_configure` skips with its status line, `test_cmake_diagnostics` runs 5 cases and `test_target_options` 150.
- **A project that sets `CRYPTOCOGS_SANITIZE=asan` and fetches cryptocogs** (the parent of the Problem section, CMake 4.4.5): its
  31 compile commands and 7 `link.txt` files are the same before and after; 30 of the commands, cryptocogs's, carry the options,
  and the parent's own does not.

On Kitware's CMake 4.5.1, with `-Werror=author -Werror=deprecated`:

| Configure | At `e19b272` | After |
|---|---|---|
| The parent of the Problem section | 1 error, `src/CMakeLists.txt:7` | exit 0, no report |
| The same with `CRYPTOCOGS_SANITIZE=asan` | 3 errors, `CMakeLists.txt:104`, `:105` too | exit 0, no report |
| The top level, the tests and the benchmarks on | 16 errors | 2 errors, #26's deprecations; IXWebSocket's, googletest's and google benchmark's 11 calls are warnings, and no report names a file of this repo |
| The same with `-Wno-error=deprecated` | | exit 0 |
| The top level, asan, the benchmarks off | 9 errors | 2 errors, #26's; 3 warnings; with `-Wno-error=deprecated`, exit 0 |

With `tests/CMakeLists.txt`'s include of FetchContent kept, google benchmark's eight calls stayed errors at the top level, which is
why it goes. A 4.5.1 tree of the top level, configured with `-Wno-error=deprecated` and the benchmarks on, runs the 35 tests that
need no build, 35 of 35: `test_target_options` 151 cases, `test_non_target_directives` 47 files, its fixtures 8 cases,
`test_cmake_diagnostics` 8 cases and `test_strict_configure` 7 configures among them.

Hand-made changes to scratch copies of the checkout, each failing the test that pins it, and the unchanged copy passing them all:

| Change | Fails |
|---|---|
| `include_directories(.)` in `tests/unit/CMakeLists.txt`; `add_compile_options(-Wall)` at the top of `src/CMakeLists.txt`; `ADD_DEFINITIONS(-DX)` in `cmake/cryptocogs_warnings.cmake`; `link_libraries(m)` in `cmake/cryptocogsConfig.cmake.in`; the scan reading itself | `test_non_target_directives`, naming each file and line |
| the scan case-blind; `.claude`, then `node_modules`, read; trailing comments read | `test_non_target_directives_fixtures`: the rejects case, then the accepts case |
| `IN` ignored; `IN` descending into what FetchContent added; a FetchContent directory named in `IN` dropped; a rule on where the sources are in place of the build directory; `LINK` given to static libraries; the function calling `add_compile_options` | `test_target_options`, at the targets each pins (the last also in its strict case on 4.5.1) |
| the gate's flags spelt `-Werror=autor` | `test_cmake_diagnostics` (4.5.1): CMake rejects the category |
| no demotion; the demotion after the include; `tests/CMakeLists.txt` including FetchContent again; the version test inverted | `test_strict_configure` (4.5.1), its three strict cases |
| no top-level condition on the demotion | `test_strict_configure` (4.5.1), its parent case alone |
| `add_compile_options(-Wall)` back at the end of the root | `test_non_target_directives`, and every strict case of `test_strict_configure` (4.5.1) |
| the warning flags without `tests/benchmarks`; with no `IN`; `IN` descending into what FetchContent added | `test_warning_option`: the benchmarks' units lack the flags; 50 of 50 dependency units have them; 9 do (backward-cpp's, spdlog's) |
| the sanitizer's call left out | `test_sanitize_option`: every unit lacks the options |

Nothing deviated from the plan.

**Step 2** (`93d3ed2`, tag `v5.0.1`). The gate before the tag:

- On the Mac: the clang-tidy gate (LLVM 23) on `debug-macos-arm64`, 120 of 120.
- In `ubuntu-dev` (GCC 13.3, CMake 4.4.5, aarch64), at `-j4`: `debug-linux-arm64` built with no compiler warning, 822 of 822;
  `asan-linux-arm64` 825 of 825 with CI's `ASAN_OPTIONS` and `UBSAN_OPTIONS`, with nothing to recompile, since no compile line
  moved; `tsan-linux-arm64` built, and its coverage test, canaries and option tests 9 of 9; the clang-tidy gate
  (`clang-tidy-23`) 113 of 113.
- Where it differs from Step 2's text: the Linux gate built `debug-linux-arm64`, the everyday tree, in place of
  `release-linux-arm64`, and ran only the named tests of the tsan tree; CI's nightly runs the rest.

Then the push, the annotated tag on the bump commit, and the release, Latest, with notes that list every commit since v5.0.0.
CI on `main` at `93d3ed2`: "CMake on a single platform" (run 47513693231) and "clang-tidy" (run 47513693246) are green.

**Step 3.** This record, a closing comment on #107 and #107 closed.
