# Take build-tools v0.5.0: the warning flags, the warning scan and the workflow rule come from the copy

**Status:** Done; released in [v5.0.2](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.2) (2026-12-19).

Closes [cryptocogs#117](https://github.com/tomlin256/cryptocogs/issues/117).

Step 6 of build-tools' plan warning-flags
([build-tools#4](https://github.com/tomlin256/build-tools/issues/4),
[the plan](https://github.com/tomlin256/build-tools/blob/v0.5.0/docs/plans/warning-flags.md)), approved there on
2026-12-09.

## What changes

- `cmake/shared/` moves from build-tools v0.4.0 to v0.5.0, written by its `tools/vendor.cmake`.
- The root includes the copy's `modules/build_tools_warnings.cmake` in its top-level branch only (the plan's D5), and
  there calls `build_tools_get_warning_flags(_cryptocogs_warning_options "${CMAKE_CXX_COMPILER_ID}"
  "${CRYPTOCOGS_WARNINGS_AS_ERRORS}")`; below the top level the list is empty. The option and its default stay. The flags
  go to the targets of `src`, `tests` and `tests/benchmarks` as they do now, after the sanitizer's options.
- A new case of `test_sanitize_option` holds the include's place: a parent whose copy of build-tools holds another
  `build_tools_warnings.cmake` configures, with a mode set, which it would not if the module were included below the top
  level.
- `test_warning_flags` runs the copy's `checks/check_warning_flags.cmake` over the running tree, in place of the table
  over `cryptocogs_warning_flags` (build-tools' `test_warnings` holds the table): `BINARY_DIR`, `SOURCE_DIR`,
  `COMPILER_ID`, `WARNINGS_AS_ERRORS` the option's value, `DIRECTORIES=src;tests`, with `tests/benchmarks` where the
  benchmarks are on, and `MIN_UNITS=50` (the smallest tree holds 107 of the project's units). It is registered for exactly
  `GNU`, `Clang` and `AppleClang`, at the top level, where the generator writes `compile_commands.json`.
- `check_warning_option` keeps its cases and runs the copy's scan over each tree that it makes: the project's trees in the
  scan's first mode, the parent's tree in its second, with `PARENT_UNIT` and `SOURCE_DIR`. A dependency's own `-Wall`,
  `-Wextra` or `-Werror` (IXWebSocket's, google benchmark's) is its own there.
- `test_workflow_options` is new: the copy's `checks/check_workflow_options.cmake` with
  `OPTIONS=CRYPTOCOGS_WARNINGS_AS_ERRORS` and `BINARY_DIR` the running tree, at the top level. No workflow names the
  option outside a YAML comment, and in a run of GitHub Actions the tree has it on, which makes `CLAUDE.md`'s rule true.
- Deleted, since build-tools holds them and their cases: `cmake/cryptocogs_warnings.cmake` and
  `tests/warning_checks/check_warning_flags.cmake`. The comments and documents that name them name the copy's.
- `CLAUDE.md` follows by replacing text, within its 21000 bytes.

## Steps

One step, one commit.

1. Everything above.
   - **Tests:** `test_warning_flags` runs the copy's scan; `test_warning_option` keeps its cases with the copy's scan;
     `test_workflow_options` and `test_sanitize_option`'s new case are added. No test is lost.
   - **Done:** the `compile_commands.json` of every tree on the Mac, the benchmark trees among them, has the same
     arguments for every entry as before the step. The full build and ctest pass on the Mac and, in `ubuntu-dev`, in
     every configuration the workflows build. Hand-made changes fail what they must: the include moved below the top
     level (`test_sanitize_option`); `tests/benchmarks` dropped from the flags' directories, in a tree with the benchmarks
     (`test_warning_flags`); `-DCRYPTOCOGS_WARNINGS_AS_ERRORS=OFF` on a workflow's configure line, and a tree with the
     option off run with `GITHUB_ACTIONS=true` (`test_workflow_options`).

## Self-review

- **A compile argument could change.** The list keeps its order, and the call stays after the sanitizer's; the done line
  compares every tree's database before and after.
- **`test_warning_flags` reads a tree for the first time.** It was a table over a function; now it scans the running
  tree's units. Before v0.5.0 was tagged, build-tools ran the scan read-only over every tree on disk, the bench tree
  among them, and over the trees that `check_warning_option` makes, with these parameters: all passed.
- **`test_workflow_options` reads the tree's cache in CI.** The option is on in every run, since no workflow sets it; a
  run that turned it off by any route fails there.
- **`CLAUDE.md` is 20990 of its 21000 bytes.** Its edits replace text and must not grow it; `test_claude_md_budget` is
  the judge.

## Outcome

As planned, in `40889a3`, with two parameters other than the plan's. The copy is build-tools v0.5.0, commit `68a8a2f`.

- **Mac** (CMake 4.5.1, Apple clang 21): release 818 of 818, debug 818 of 818, asan 821 of 821, tsan 820 of 820, and
  the benchmark tree (`build/bench-macos-arm64`: Debug, with the benchmarks and the clang-tidy gate on) 938 of 938. Each
  tree gained `test_workflow_options` and lost none; `test_sanitize_option`'s new case runs inside that test. Every
  tree's `compile_commands.json` is byte for byte the one before the step: 157, 157, 159, 158 and 184 entries. The
  builds have no warning.
- **`ubuntu-dev`** (CMake 4.4.5, GCC 13.3): release 818 of 818, asan 821 of 821, tsan 820 of 820, with no warning; the
  clang-tidy tests 120 of 120 with the benchmarks on, and the debug tree's options put back after.
- **The copy's scan** reads 107 of the project's units in release and debug (30 under `src`, 77 under `tests`), 109 in
  asan, 108 in tsan and 114 in the benchmark tree (7 of them under `tests/benchmarks`), each with the five flags, and 50
  of the dependencies' (70 with google benchmark), with neither `-Wpedantic` nor `-Werror=deprecated-declarations`.
- **Hand-made changes:** the include moved below the top level fails `test_sanitize_option`'s new case, naming the two
  copies' `build_tools_warnings.cmake`; `tests/benchmarks` dropped from the flags' directories fails
  `test_warning_flags` in the benchmark tree, naming its 7 units, and `test_warning_option`;
  `-DCRYPTOCOGS_WARNINGS_AS_ERRORS=OFF` on `cmake-single-platform.yml`'s configure line fails `test_workflow_options`,
  naming the line, and so does a tree with the option off run with `GITHUB_ACTIONS=true`, which passes without it.
  `src` dropped from the directories, no directories at all, the list made at every level and the default `OFF` each
  fail `test_warning_option`, and the first two `test_warning_flags` too.
- **`MIN_UNITS` is 10, not 50.** The plan's smallest tree, 107 units, is the smallest on disk, and each of those builds
  every venue: a tree with one venue holds 31 to 56 of the project's units and one with none 15, and 50 fails four of
  those five. `check_warning_option`'s project trees build every venue and keep 50; its parent's tree holds 31 and
  takes 20.
- **`WARNINGS_AS_ERRORS` is `ON` or `OFF`,** the option's value as `if()` reads it: the copy's scan refuses an empty
  value as not set, where the root and the copy's module read it as false
  ([build-tools#11](https://github.com/tomlin256/build-tools/issues/11)). With the raw value, a tree configured with
  `-DCRYPTOCOGS_WARNINGS_AS_ERRORS=` failed `test_warning_flags`; with `ON` or `OFF` it passes.
- `tests/benchmarks` is among the directories where the root adds it, with the benchmarks on and a venue on.
  `test_warning_option` is registered for every compiler and skips itself, by the copy's module, for one that gets no
  flags. A compiler that CMake cannot identify stops the configure, where before it got no flags.
- **Also changed, since their text was no longer true:** `README.md`'s list of the checks (thirteen from build-tools),
  `docs/dev-recipes.md` on what the copy holds, and the comments that cited a closed issue. `CLAUDE.md` is 20978 bytes;
  its warnings paragraph names the copy's module in place of the plan. The plans of earlier work still name the deleted
  files, as their records.
