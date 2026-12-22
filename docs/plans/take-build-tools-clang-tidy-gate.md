# Take build-tools v1.0.0: the clang-tidy gate comes from the copy

**Status: Approved (2026-12-14)** with build-tools'
[plan clang-tidy-gate](https://github.com/tomlin256/build-tools/blob/v1.0.0/docs/plans/clang-tidy-gate.md), whose step
8 this is. **Done:** released in [v5.0.2](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.2) (2026-12-19).

Closes [cryptocogs#118](https://github.com/tomlin256/cryptocogs/issues/118).

## What changes

- `cmake/shared/` moves from build-tools v0.5.0 to v1.0.0, written by its `tools/vendor.cmake`; it is never edited in
  place.
- The root keeps `CRYPTOCOGS_CLANG_TIDY` and `CRYPTOCOGS_CLANG_TIDY_ARGS`, their defaults, and its refusal where the
  tool is set and the tests are off. Where it resolves the tool, at the top level and before the first fetch, it
  includes the copy's `modules/build_tools_clang_tidy.cmake` and calls `build_tools_get_clang_tidy(<out> REQUESTED
  "${CRYPTOCOGS_CLANG_TIDY}" GENERATOR "${CMAKE_GENERATOR}" OPTION_NAME CRYPTOCOGS_CLANG_TIDY)`. It sets the LLVM major,
  23, in one variable before `add_subdirectory(tests)`.
- After the last target is made, the root calls `build_tools_add_clang_tidy_tests(TOOL <tool> MAJOR <major>
  OWN_HEADER_DIR exchange ARGS ${CRYPTOCOGS_CLANG_TIDY_ARGS} EXCLUDE tests/sanitize_checks/canaries)`. The units, their
  tests' names (`clang_tidy_<path>`) and the fixed tests' names stay; every run reads the root's `.clang-tidy` by
  `--config-file`.
- `.github/workflows/clang-tidy.yml` takes the copy's layout: one job, a matrix of one leg (`ubuntu-latest`,
  `debug-linux-x86_64`), the install step writing `CLANG_TIDY`, and each configure line passing
  `-DCRYPTOCOGS_CLANG_TIDY="$CLANG_TIDY"` and `-DCRYPTOCOGS_BUILD_BENCHMARKS=ON`. Its runner, preset, tool and options
  stay; the job's name gains the leg's.
- `test_clang_tidy_config` runs the copy's `checks/check_clang_tidy_config.cmake` with `HEADER_DIRS=include;src;tests`
  and `OWN_HEADER_DIR=exchange`. `test_ci_clang_tidy` runs the copy's `checks/check_clang_tidy_workflow.cmake` with
  `LEGS=ubuntu-latest:debug-linux-x86_64`, `CONFIGURE_WITH=-DCRYPTOCOGS_BUILD_BENCHMARKS=ON` and the major's variable as
  `MAJOR`.
- `tests/clang_tidy_checks/check_clang_tidy_wiring.cmake` keeps its cases of the real root.
- Deleted, since build-tools holds their rules and cases: `cmake/cryptocogs_clang_tidy.cmake`,
  `tests/clang_tidy_checks/check_clang_tidy_units.cmake`, `tests/clang_tidy_checks/check_clang_tidy_module.cmake`
  (`test_clang_tidy_module`), `tests/clang_tidy_checks/check_clang_tidy_config.cmake`,
  `tests/ci_checks/check_clang_tidy_workflow.cmake`, `tests/clang_tidy_checks/canaries/` and the stub part of the wiring
  test. The comments and documents that name a deleted file name the copy's.
- `CLAUDE.md` follows where it names a deleted file or the major's place, by replacing text, within its 21000 bytes.

## Steps

One step, one commit, made after v1.0.0 is tagged. Before the tag, the step runs over the release's commit, copied
untagged, as build-tools' step 6 rehearses it; only `test_copy` refuses that copy.

1. Everything above.
   - **Tests:** `test_clang_tidy_config` and `test_ci_clang_tidy` run the copy's checks; `test_clang_tidy_wiring` keeps
     its real-root cases; `test_clang_tidy_module` goes.
   - **Done:** the full build and ctest pass on the Mac and, in `ubuntu-dev`, in every configuration the workflows
     build. `ctest -R '^clang_tidy_'` with the gate on, in `ubuntu-dev` with clang-tidy 23 and on the Mac with
     Homebrew's, registers the same units under the same names as before and passes.

## Self-review

- **The workflow is rewritten:** its runner, preset, tool and options stay, and `test_ci_clang_tidy` holds the copy's
  layout.
- **The units' runs change:** `--config-file`, and the SDK by `--extra-arg-before`. The same root `.clang-tidy` is read
  and no unit is below another; the run in `ubuntu-dev` is compared before and after.
- **`OFF`, a true value and Ninja Multi-Config become configure errors:** no preset, workflow or test passes any of
  them.
- **A tree below a directory that the filter names** (`tests`) fails `clang_tidy_canary_own_header`: the trees are
  `build/<preset>` in the checkout.
- **`CLAUDE.md` is 20978 of its 21000 bytes.** Its edits replace text; `test_claude_md_budget` is the judge.

## Outcome

As planned, in `cd63c5a`, with the call made where the tests are on and two cases added to the wiring test. The copy is
build-tools v1.0.0, commit `d36663f`.

- **Mac** (CMake 4.5.1, Apple clang 21): release 817 of 817, debug 817 of 817, asan 820 of 820, tsan 819 of 819, and
  the benchmark tree (`build/bench-macos-arm64`: Debug, with the benchmarks and the clang-tidy gate on) 937 of 937.
  Each tree lost `test_clang_tidy_module` and nothing else.
- **`ubuntu-dev`** (CMake 4.4.5, GCC 13.3): release 816 of 816, asan 819 of 819, tsan 818 of 818; the clang-tidy tests
  120 of 120 with the benchmarks on (LLVM 23.1.6), and the debug tree's options put back after. Those runs held the
  release's commit untagged, so they left out `test_build_tools_copy`, which refuses an untagged copy; with the tag's
  copy it passes in every tree on both hosts.
- **The gate** registers the same units under the same names before and after, on both hosts: 113 tests in the debug
  tree (107 units: 30 under `src`, 17 under `tests/examples`, 23 under `tests/readme_snippets` and 37 under
  `tests/unit`, and six fixed tests) and 120 with the benchmarks on (7 more units, under `tests/benchmarks`), all
  passing on the Mac with clang-tidy 23.1.7. The six fixed tests are the copy's: its units check, given
  `tests/sanitize_checks/canaries` to leave out, and its canaries, laid in `<tree>/clang_tidy_canary/`.
- **Hand-made changes:** `.clang-tidy` without `ExcludeHeaderFilterRegex` fails `test_clang_tidy_config` and, with the
  tool, `clang_tidy_canary_dependency_header`; `tests` or `include/exchange` left out of the header filter fails
  `test_clang_tidy_config`, naming the headers; `|| true` after the workflow's ctest run, the benchmarks' option left
  off its configure line and an `LLVM_MAJOR` of 22 each fail `test_ci_clang_tidy`; the root's major moved to 22 fails
  it too and, with the tool, `clang_tidy_version`; `EXCLUDE` dropped and the module's include moved out of the
  top-level guard each fail `test_clang_tidy_wiring`; the call made with the tests off fails `test_strict_configure`.
- **The call is made where the tests are on** (top level and `CRYPTOCOGS_BUILD_TESTS`): the copy refuses an `EXCLUDE`
  directory that does not exist, whatever the tool, and `test_strict_configure` configures a copy of the root with the
  tests off and no `tests/sanitize_checks/canaries`.
- **`test_clang_tidy_wiring` gains two cases**, since nothing else held what `test_clang_tidy_module` held of the root:
  the gate on in an asan tree registers no test for the sanitizer canaries, which its compile database holds, and
  `clang_tidy_units` passes; and a parent whose copy of build-tools has no `build_tools_clang_tidy.cmake` still
  configures. Its `fail()` reports all its arguments, where it reported the first. It takes 5.3 to 5.6 s, from 3.7 to
  3.9.
- **Also changed, since their text was no longer true:** `README.md`'s list of the checks (fifteen from build-tools),
  the workflow's comments, and the comments that cited a closed issue. The workflow's job takes the matrix layout that
  the copy's check holds, one leg, with `fail-fast: false`; its paragraph no longer names the repository of the
  container's image ([cryptocogs#116](https://github.com/tomlin256/cryptocogs/issues/116)). `CLAUDE.md` is 20967
  bytes. The plans of earlier work still name the deleted files, as their records.
