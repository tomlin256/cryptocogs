# Take build-tools v0.3.0: the sanitizer flags, canary runner and coverage scan come from the copy

**Status:** Done; released in [v5.0.2](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.2) (2026-12-19).

Closes [cryptocogs#113](https://github.com/tomlin256/cryptocogs/issues/113).

Step 6 of build-tools' plan sanitizer-flags
([build-tools#3](https://github.com/tomlin256/build-tools/issues/3),
[the plan](https://github.com/tomlin256/build-tools/blob/v0.3.0/docs/plans/sanitizer-flags.md)), approved there on
2026-12-09.

## What changes

- `cmake/shared/` moves from build-tools v0.2.0 to v0.3.0, written by its `tools/vendor.cmake`.
- The root includes the copy's `modules/build_tools_sanitizers.cmake` at the top level, and below it only where
  `CRYPTOCOGS_SANITIZE` is neither `""` nor `OFF`, compared as text. A value such as `off` or `adress` therefore still
  reaches the module and is refused there. The root calls `build_tools_get_sanitizer_flags` with
  `OPTION_NAME CRYPTOCOGS_SANITIZE`, in place of `cmake/cryptocogs_sanitize.cmake`. `check_presets` includes the copy's
  module.
- `test_sanitize_option` runs the copy's coverage scan on each mode's tree. Its parent cases change: the parent's other
  copy of build-tools lacks `build_tools_sanitizers.cmake`. With no mode the parent configures; with one it is
  refused, and the refusal names that module.
- The canaries run the copy's `check_sanitizer_canary.cmake`, and `test_sanitizer_coverage` runs the copy's scan with
  the floors this project's scan holds today, `MIN_UNITS=20` and `MIN_EXECUTABLES=5`. Their names, sources and regexes
  stay.
- Deleted, since build-tools holds them and their cases: `cmake/cryptocogs_sanitize.cmake`,
  `tests/sanitize_checks/check_sanitize_flags.cmake`, `tests/sanitize_checks/check_sanitizer_coverage.cmake` and
  `tests/sanitize_checks/run_canary.cmake`, with `test_sanitize_flags`. The comments that name them name the copy's.
- `CLAUDE.md` names the copy's checks where it names the scripts that go, by replacing text, within its 21000 bytes.

## Steps

1. Everything above, in one commit.
   - **Tests:** `test_sanitize_option`, its parent cases rewritten as above, the canaries and `test_sanitizer_coverage`
     are registered against the copy. `test_sanitize_flags` goes, its cases held by build-tools' `test_sanitizer_flags`.
   - **Done:** the compile and link arguments of the debug, asan and tsan trees, and of a sanitized parent, are as
     before the step, compared unit by unit and line by line. The full build and ctest pass on the Mac and, in
     `ubuntu-dev`, in every configuration the workflows build.

## Self-review

- **A compile or link argument could change.** The copy's lists are the same options in the same order, and the call
  sites do not move. The done line compares every argument, a sanitized parent's included.
- **A parent with an older copy that sets a mode is stopped.** Such a parent has a copy of build-tools without
  `build_tools_sanitizers.cmake`, every release before v0.3.0, or with another version of it. If it sets
  `CRYPTOCOGS_SANITIZE`, the one-copy guard stops it and names the module; today it configures. A parent that sets no
  mode never meets this project's copy. The rewritten parent cases hold both.
- **The copy's scan is stricter.** It refuses an argument after one of the mode's options that undoes it. It reads each
  line of a `link.txt` as its own command, and reads a tree only where its `CMakeCache.txt` says it was configured.
  - Before v0.3.0 was tagged, it was run read-only over this project's Mac trees. It passed with this project's scan's
    counts: asan 159 units and 50 link lines, tsan 158 and 49.
  - It was also run over the Linux trees, through copies of their lists with the container's paths rewritten. They
    passed with the same counts.
  - A refusal here is a defect of this project, fixed in the take with an issue, or a rule build-tools got wrong, fixed
    there first.
- **`CLAUDE.md` is 20940 of its 21000 bytes.** Its edits replace text; `test_claude_md_budget` is the judge.

## Outcome

- **Step 1** (`ee449b2`). The copy is v0.3.0, build-tools `1fdac0c`. The full build and ctest pass on the Mac (release
  818 of 818, debug 818 of 818, asan 821 of 821, tsan 820 of 820) and in `ubuntu-dev` (release 818 of 818, asan 821 of
  821, tsan 820 of 820), as does clang-tidy there as its workflow runs it, 120 of 120. Each tree lost
  `test_sanitize_flags` and gained nothing.
- **The arguments are the same as before.** Each `compile_commands.json` was compared unit by unit, and every
  `link.txt` line by line:
  - debug: 157 units and 62 `link.txt` files, 48 of them link lines;
  - asan: 159 units and 64 files, 50 of them link lines;
  - tsan: 158 units and 63 files, 49 of them link lines;
  - a sanitized parent as `test_sanitize_option` configures it: 31 units;
  - a sanitized parent with the tests on: 158 units and 63 files.

  Each database is also byte for byte what it was.
- **`test_sanitize_option`.** Its mode trees hold 30 units, the project's libraries, and link nothing, so the copy's scan
  reads their compile side with a floor of 20. A parent that sets `off` is refused, naming
  `CRYPTOCOGS_SANITIZE='off'`. A parent with an older copy of build-tools, one that has no
  `build_tools_sanitizers.cmake`:
  - with no mode, or an empty one, configures with no `-fsanitize` option;
  - with asan, is refused, the guard naming that module.
- **Each rule of the include is held.** On scratch copies, the test fails when the root includes the module below the
  top level whatever the mode, when it compares the mode without regard to case, and when it leaves out only `OFF` and
  not `""`.
- `CLAUDE.md` is 20991 of its 21000 bytes; the README names the nine checks that come from build-tools.
- Opened on the way: cryptocogs#114, `test_sanitizer_coverage` in a Ninja sanitizer tree.
