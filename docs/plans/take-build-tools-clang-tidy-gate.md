# Take build-tools v1.0.0: the clang-tidy gate comes from the copy

**Status: Approved (2026-12-14)** with build-tools'
[plan clang-tidy-gate](https://github.com/tomlin256/build-tools/blob/v1.0.0/docs/plans/clang-tidy-gate.md), whose step
8 this is.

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
