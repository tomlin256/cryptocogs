# A configure with no deprecation warning from backward-cpp and CLI11

**Status:** done (2026-12-27): steps 1 to 5. See section 5.

Closes [#26](https://github.com/tomlin256/cryptocogs/issues/26).

**Milestone:** Fetched dependencies: quiet, light, not installed.

## 1. Goal

A configure with the tests on prints no CMake deprecation warning, and a test holds that on every CMake the project
supports.

Today it prints two, both "Compatibility with CMake < 3.10 will be removed from a future version of CMake":

| Dependency | Pin | Its `cmake_minimum_required` |
|---|---|---|
| backward-cpp | `v1.6` | `3.0` (`CMakeLists.txt:23`) |
| CLI11 | `v2.4.2` | `3.5` (`CMakeLists.txt:1`) |

The third warning of #26, `-Wunused-parameter` in ixwebsocket, went with the move to `v13.0.0` (measured in the
issue's comment of 2026-12-27).

## 2. Design

**CLI11: take `v2.7.2`**, the latest release. Upstream's minimum by release:

| Release | `cmake_minimum_required` |
|---|---|
| `v2.4.2` | `3.5` |
| `v2.5.0` | `3.10...3.31` |
| `v2.6.0` and later | `3.14...4.0` |

**backward-cpp: stay on `v1.6` and do not add its project.** `v1.6` (2021) is its latest tag. The declaration gets a
`SOURCE_SUBDIR` that names a directory the repository does not have, so `FetchContent_MakeAvailable` fetches the
source and adds nothing, and `tests/CMakeLists.txt` includes the fetched `BackwardConfig.cmake` itself. That file is
what backward-cpp's own `CMakeLists.txt` includes: it finds the optional libraries, sets `BACKWARD_INCLUDE_DIRS`,
`BACKWARD_DEFINITIONS` and `BACKWARD_LIBRARIES`, and defines `add_backward()`, which `example_backward` already uses.
It has no `cmake_minimum_required` of its own.

What goes with the project that is no longer added:

- its `install()` rules, so `EXCLUDE_FROM_ALL` leaves the declaration (nothing is left to exclude);
- its two libraries, `backward` and `backward_object`, which nothing links.

Rejected: pinning backward-cpp to a commit of `master`, whose minimum is `3.14`. It is not a release, and its project
would still bring the install rules and the two unused libraries.

**The test.** `test_strict_configure` configures the real project with `-Werror=author -Werror=deprecated`, and today
adds `-Wno-error=deprecated` for these two dependencies. That flag goes. The check is skipped before CMake 4.5
(the non-target-directive category does not exist there), and CI's runners have an older CMake, so one more case runs
on every CMake before that skip: a configure of the real project with `-Werror=deprecated` alone must exit 0.

### Measured (2026-12-27, a scratch copy of `785f4f0`, CMake 4.5.2, Apple clang 21, arm64)

The copy had both changes to `tests/CMakeLists.txt` and `-Wno-error=deprecated` taken out of the check; the
dependencies came from the sources `build/debug-macos-arm64` already holds, and CLI11 from a clone of `v2.7.2`.

| What | Result |
|---|---|
| Configure with `-Werror=deprecated`, tests and benchmarks on | exit 0, no warning, 5.2 s |
| The 19 compile units of `tests/examples/`, the tree's own commands with `-fsyntax-only` | no warning, no error |
| `backward_init.cpp`'s backward-cpp flags (one include path, seven `BACKWARD_HAS_*` definitions) | the same as today's tree |
| Targets named `backward*` | `example_backward` only (today: `backward`, `backward_object` too) |
| `test_strict_configure` without `-Wno-error=deprecated` | passes, 22.5 s |
| The same check given CLI11 `v2.4.2`'s source | fails, exit 1 |
| `test_warning_option`, `test_clang_tidy_wiring`, `test_ci_cache_key`, `test_non_target_directives` | pass |
| `test_readme_dependencies` | fails until the README's row says `v2.7.2`, as it should |

Not measured yet: a full build and test run, GCC, Linux, the new `-Werror=deprecated` case, and
`test_install_prefix` (it needs a built tree). The steps below do them.

## 3. Steps

Each step ends with a full build and `ctest --preset debug-macos-arm64`, both passing, and a checkpoint commit.

1. **CLI11 `v2.7.2`.** `GIT_TAG` in `tests/CMakeLists.txt`, and the row of the README's Dependencies table.
   - Tests: `test_readme_dependencies` (unchanged) holds the row to the pin; the examples build under `-Werror`.
   - Done when: the tree builds, ctest passes, and a configure prints one deprecation warning (backward-cpp's).
2. **backward-cpp without its project.** `SOURCE_SUBDIR` in place of `EXCLUDE_FROM_ALL`, and the `include()` of
   `BackwardConfig.cmake`. The comments that describe the old arrangement are rewritten to what is true:
   the section header in `tests/CMakeLists.txt`, the reason beside `CMAKE_POLICY_VERSION_MINIMUM` in the root
   (ixwebsocket alone needs it), two comments in `check_install_prefix_fixtures.cmake`, and the `EXCLUDE_FROM_ALL`
   clause in `CLAUDE.md` (the rule stays, its example goes; the file must not grow, it is 7 bytes below its budget).
   - Tests: `test_install_prefix` (unchanged) holds the prefix to this project's files.
   - Done when: a configure prints no deprecation warning.
3. **The test.** In `check_strict_configure.cmake`: take out `-Wno-error=deprecated`, add the `-Werror=deprecated`
   case before the CMake 4.5 skip, and rewrite the header comment.
   - Tests: `test_strict_configure` itself. A hand-made change proves each half: the check given CLI11 `v2.4.2`'s
     source must fail, on CMake 4.5 through the strict case and with the 4.5 skip forced through the new case.
   - Done when: both hand-made changes fail and the unchanged tree passes.
4. **GCC and Linux**, in the `ubuntu-dev` container: `release-linux-arm64` built and tested, `asan-linux-arm64` and
   `tsan-linux-arm64` built. CLI11's newer headers are compiled into the examples under GCC's `-Werror` there for the
   first time.
   - Done when: the three trees build and `release-linux-arm64`'s ctest passes.
5. **Outcome.** This doc's status and outcome, a closing comment on #26, and the issue closed by hand.

## 4. Self-review

- **CLI11 `v2.4.2` to `v2.7.2` is three minor releases.** The examples compile unchanged on Apple clang (measured).
  A change in parsing behaviour would show only where a test runs a demo: `test_kraken_example` and the `--help`
  runs. GCC may warn where Apple clang does not; step 4 finds that, and a warning from CLI11's headers is cured by
  marking the dependency `SYSTEM`, not by turning a warning off.
- **`SOURCE_SUBDIR` naming a missing directory** is documented FetchContent behaviour (no `CMakeLists.txt` there
  means nothing is added), and the prototype shows it holds with `FETCHCONTENT_SOURCE_DIR_BACKWARD` set, which is
  how the check scripts and `docs/dev-recipes.md` give the source.
- **`BackwardConfig.cmake` is included in `tests/`'s scope** instead of backward-cpp's own. Its results are cache
  variables and a macro, and the flags it gives `example_backward` are unchanged on macOS (measured). Linux is
  step 4.
- **The new `-Werror=deprecated` case costs one configure** per run of `test_strict_configure`, about 5 s here. On a
  CMake older than 4.5 another dependency may report a deprecation that 4.5 does not; step 4 runs the container's
  CMake and finds out. If one does, it is fixed in this plan when it is the same kind of pin move, and raised as an
  issue otherwise.
- **CI's `deps-` cache misses once**, because `tests/CMakeLists.txt` is in its key.
- **Assumption:** nothing outside this repository links `backward` or `backward_object` through cryptocogs. They are
  test-tree targets, built only with `CRYPTOCOGS_BUILD_TESTS`, and are not installed or exported.

## 5. Outcome (2026-12-27)

A configure with the tests on prints no CMake deprecation warning, on macOS (CMake 4.5.2) and in the Linux container
(CMake 4.4.5), and `test_strict_configure` holds it on both.

| Step | Commit | Result |
|---|---|---|
| 1. CLI11 `v2.7.2` | `8f73d19` | The examples build unchanged; one deprecation warning left (backward-cpp's) |
| 2. backward-cpp without its project | `e574670` | No deprecation warning; `example_backward` is the only `backward*` target; `test_install_prefix` passes; `CLAUDE.md` is 20978 bytes |
| 3. The test | `f0a7800` | Passes unchanged (8 configures on CMake 4.5.2). Given CLI11 `v2.4.2`'s source it fails, exit 1, and so does a copy with the 4.5 skip forced |
| 4. GCC and Linux | none (no change was needed) | GCC 13.3, CMake 4.4.5: `release-`, `asan-` and `tsan-linux-arm64` configure and build with no warning; ctest passes in the release tree and in the asan tree |

Each of steps 1 to 3 ended with a full build of `debug-macos-arm64` and its ctest passing.

**Deviations.**

- With CLI11 `v2.4.2`'s source on CMake 4.5, the check fails at the new `-Werror=deprecated` case, which runs first,
  and not only at the strict cases as step 3 expected. The outcome is the one wanted: the old pin fails the check.
- The container's CMake is 4.4.5, older than 4.5, so step 4 ran the new case as CI's runners will, without the skip
  being forced. No other dependency reports a deprecation there.
- Step 4 also ran the asan tree's tests, which the plan did not ask for.

**Left for later.** CI's GCC 15.2 has not built CLI11 `v2.7.2`'s headers locally; the push's own runs do that.
