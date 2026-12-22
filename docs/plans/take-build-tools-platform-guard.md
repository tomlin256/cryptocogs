# Take build-tools v0.4.0: the build-tree guard and the presets and tree-name checks come from the copy

**Status:** Done; released in [v5.0.2](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.2) (2026-12-19).

Closes [cryptocogs#115](https://github.com/tomlin256/cryptocogs/issues/115).

Step 7 of build-tools' plan platform-guard
([build-tools#2](https://github.com/tomlin256/build-tools/issues/2),
[the plan](https://github.com/tomlin256/build-tools/blob/v0.4.0/docs/plans/platform-guard.md)), approved there on
2026-12-09.

## What changes

- `cmake/shared/` moves from build-tools v0.3.0 to v0.4.0, written by its `tools/vendor.cmake`.
- The root's guard block includes the copy's `modules/build_tools_platform.cmake` and calls
  `build_tools_guard_tree(RECORD CRYPTOCOGS_TREE_PLATFORM SANITIZE "${CRYPTOCOGS_SANITIZE}" SANITIZE_OPTION
  CRYPTOCOGS_SANITIZE)`, in place of `cmake/cryptocogs_platform.cmake`. It stays before `project()` and at the top
  level only. The record keeps its name, so every tree on disk keeps its record.
- `CMakePresets.json` takes the shape that the copy's presets check holds. Its configure presets have it already. Its
  build and test presets gain a hidden preset for each host, which carries the condition, and the test presets a hidden
  `base`, which carries the test settings (`outputOnFailure`, `noTestsAction` error, `timeout` 120). Each visible build
  and test preset inherits them and keeps only its name and its configure preset. Every name, condition and test
  setting stays.
- `test_presets` runs the copy's `checks/check_presets.cmake` with
  `KINDS=release:Release;debug:Debug;asan:RelWithDebInfo:asan;tsan:RelWithDebInfo:tsan` and
  `SANITIZE_OPTION=CRYPTOCOGS_SANITIZE`, no `DOCS`, registered at the top level as today.
- `test_tree_name` runs the copy's `checks/check_tree_name.cmake` with `RECORD=CRYPTOCOGS_TREE_PLATFORM`, `KIND=debug`,
  `SANITIZE_OPTION=CRYPTOCOGS_SANITIZE`, and as `CONFIGURE_ARGS` the options and the offline sources of nlohmann_json and
  tomlplusplus that this project's check passes today.
- Deleted, since build-tools holds them and their cases: `cmake/cryptocogs_platform.cmake` and
  `tests/tree_checks/check_platform.cmake`, `check_presets.cmake` and `check_tree_name.cmake`, with
  `test_platform_name`. The comments that name them name the copy's.
- `CLAUDE.md` names the copy's module and checks where it names the files that go, by replacing text, within its 21000
  bytes. Its rule that a kind preset sets the build type and the mode and nothing else is held now, by the copy's
  presets check.

## Steps

1. Everything above, in one commit.
   - **Tests:** `test_presets` and `test_tree_name` are registered against the copy. `test_platform_name` goes; its
     cases are held by build-tools' `test_platform`.
   - **Done:**
     - `cmake --list-presets=all`, `cmake --build --list-presets` and `ctest --list-presets` list the same before and
       after, on the Mac and in `ubuntu-dev`. Each visible preset resolves to the same directory, build type, mode,
       condition and test settings, compared for every host.
     - Every tree on disk, on the Mac and in `ubuntu-dev`, passes the copy's `build_tools_check_tree_name` with its
       name, its record and its mode, read from its cache, and configures again with its record.
     - The full build and ctest pass on the Mac and, in `ubuntu-dev`, in every configuration the workflows build.

## Self-review

- **The presets rewrite could change what a preset does.** The listings and every visible preset's resolved values are
  compared before and after, for each host.
- **A tree could lose its record.** The record keeps its name and its `INTERNAL` type, and the done line reads every
  tree on disk.
- **The copy's checks hold more than this project's.** Run read-only before v0.4.0 was tagged, the presets check
  refused this project's file with 55 problems, all of the shape of its build and test presets, which this step
  rewrites; a copy of the file with them rewritten passed. The tree-name check's 15 cases held for a scratch copy of
  this root with the copy's guard, with Unix Makefiles and with Ninja.
- **The refusals' texts change.** They are flywheel-dag's, without a project's name, with the mode quoted. This
  project's tests that match them go with its checks; the copy's checks match the copy's texts.
- **`CLAUDE.md` is 20991 of its 21000 bytes.** Its edits replace text; `test_claude_md_budget` is the judge.

## Outcome

As planned, in `78ff5bb`. The copy is build-tools v0.4.0, commit `af835db`.

- **Presets:** `cmake --list-presets=all`, `cmake --build --list-presets` and `ctest --list-presets` list the same
  before and after, on the Mac and in `ubuntu-dev`. Every visible preset resolves to the same directory, build type,
  mode, condition and test settings on each of the three hosts: 210 lines, no difference.
- **Mac** (CMake 4.5.1): release 817 of 817, debug 817 of 817, asan 820 of 820, tsan 819 of 819. Each tree lost
  `test_platform_name` and gained none, and kept `CRYPTOCOGS_TREE_PLATFORM` as `macos-arm64`. `test_tree_name`'s 15
  cases hold, and `test_presets` holds the four kinds on three hosts.
- **`ubuntu-dev`** (CMake 4.4.5, GCC 13.3): release 817 of 817, asan 820 of 820, tsan 819 of 819, and the clang-tidy
  tests 120 of 120, with the debug tree's options put back after.
- **Every tree on disk** passes the copy's guard with its name, record and mode on its own host: the five
  `macos-arm64` trees on the Mac, the five `linux-arm64` trees in `ubuntu-dev`, the bench trees among them. The guard
  refuses each tree of the other host, `release-linux-x86_64` on both, with its text. The records are the same after the
  step's configures as before.
- **Hand-made changes:** the guard after `project()` (7 of 15 cases), without its mode (3), with another `RECORD` (9)
  and below the top level (1) fail `test_tree_name`. A test preset with its own `execution`, a build preset with its
  own condition and a kind preset with a third cache variable fail `test_presets`.
- **The presets check over the file before the step** found 79 problems, not the Self-review's 55, which counted
  before build-tools' review made each preset hold only the members of its place. All were of the shape of the build
  and test presets that the step rewrites.
- **Also changed, since their text was no longer true:** `README.md`'s list of the checks (eleven from build-tools),
  `docs/dev-recipes.md` on what the copy holds, and the header of `tests/sanitize_checks/check_sanitize_option.cmake`.
  `CLAUDE.md` is 20990 bytes.
- `build/debug-macos-arm64` was configured again with `--fresh` before the step: its cache named a Homebrew OpenSSL
  that is no longer installed. Its project entries came back the same.
