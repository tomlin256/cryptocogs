# Take build-tools v0.5.0: the warning flags, the warning scan and the workflow rule come from the copy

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

(filled in when the step lands)
