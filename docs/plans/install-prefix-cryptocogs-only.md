# The install prefix holds only cryptocogs

**Status:** Approved as written (2026-11-30), so D1 stands at its default.

Closes [#21](https://github.com/tomlin256/cryptocogs/issues/21).

**Milestone:** Fetched dependencies: quiet, light, not installed (#21's own).

## Problem

`cmake --install` of a tree with the tests on (the default) puts two files of backward-cpp into the prefix. Measured at
`256a6f4` by installing `bench-macos-arm64` (Debug, tests and benchmarks on, so every fetched dependency is in it) into a scratch
prefix:

| Installed | Whose |
|---|---|
| `include/exchange/**` (45 files), `lib/lib{exchange_common,exchange_http,kraken,binance,coinbase,cryptocom}.a`, `lib/cmake/cryptocogs/` (4 files) | cryptocogs |
| `include/nlohmann/**` (46 files) | nlohmann_json, vendored on purpose by the root's install block |
| `include/backward.hpp`, `lib/backward/BackwardConfig.cmake` | backward-cpp v1.6 |

Nothing of ixwebsocket, GoogleTest, toml++ or google-benchmark is there (the root sets `IXWEBSOCKET_INSTALL`, `INSTALL_GTEST`,
`TOMLPLUSPLUS_INSTALL` and `BENCHMARK_ENABLE_INSTALL` OFF), nor of spdlog or CLI11 (each installs only as the top-level project).
The `install_manifest.txt` that an install on 2026-11-23 left in `debug-macos-arm64` lists the same two files.

**Why.** `tests/CMakeLists.txt` fetches backward-cpp with `FetchContent_MakeAvailable`, which adds its directory, and its
`CMakeLists.txt` ends with two `install()` calls that no option guards. (#21 guessed `lib/cmake/backward`; it is `lib/backward`.)

**Why nothing caught it.** Plan cmake-install-nits checked the prefix once, by hand, for the files it was looking for; no test
installs the tree. A dependency added later, or a new tag that renames an option or changes a default, would bring files back
the same way.

### The fix, measured

A scratch project that fetches backward-cpp v1.6 offline (`FETCHCONTENT_SOURCE_DIR_BACKWARD` = the tree's `_deps/backward-src`),
calls `add_backward()` on one object library as `tests/CMakeLists.txt` does, and is installed with `DESTDIR` (CMake 4.4.5, which
the Mac and `ubuntu-dev` both have):

| `FetchContent_Declare(backward …)` | Installed from backward-cpp | backward-cpp units compiled | Configure warnings |
|---|---|---|---|
| as now | `include/backward.hpp`, `lib/backward/BackwardConfig.cmake` | 2 (`backward.cpp`, for `backward` and `backward_object`) | 1 |
| with `EXCLUDE_FROM_ALL` | none | 0 | 1 |

A directory added `EXCLUDE_FROM_ALL` contributes no install rules, and its targets are built only when something links them.
`add_backward()` gives a target backward-cpp's include directory, definitions and link libraries, never one of its two libraries,
so nothing does. `compile_commands.json` still lists `backward.cpp` twice, so the checks that read it (`test_warning_option`,
`test_sanitizer_coverage`, the clang-tidy units) see the same entries as before. The one configure warning is backward-cpp's
`cmake_minimum_required(VERSION 3.0)`, which #26 tracks.

**A test that installs has a side effect.** `cmake --install` writes `install_manifest.txt` into the tree it installs, and that
file is how a person who installed the tree uninstalls it (`xargs rm < install_manifest.txt`). It lists the files without
`DESTDIR`, so a test's install would replace the list with `/usr/local/...` paths that the person never installed. Measured: the
only file an install writes into the tree is that one.

**Green at the start.** `debug-macos-arm64` at `256a6f4`: built with no warning, 747 of 747 (7.7 s with `-j8`).

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. backward-cpp is added `EXCLUDE_FROM_ALL`.** *Default:* the keyword in its `FetchContent_Declare`, with a comment saying why
  it is there. *Cost:* none measured; the build compiles two units fewer. *Alternative:* #26's route for backward-cpp:
  `SOURCE_SUBDIR` naming a directory that does not exist, so that its `CMakeLists.txt` is never read, and an `include()` of its
  `BackwardConfig.cmake` for `add_backward()`. That also ends backward-cpp's configure warning, but runs a file of backward-cpp's
  under this project's policies and in `tests/`'s scope, which is for #26 to measure. If #26 takes it, the keyword goes and the
  test below keeps holding the prefix.

## The check

`test_install_prefix` (`tests/cmake_checks/check_install_prefix.cmake`), registered beside `test_package_version` (top level,
`CRYPTOCOGS_INSTALL` on):

- **What it does.** Installs the tree with `cmake --install <tree>` (`--config $<CONFIG>` when there is one) and `DESTDIR` set to a
  directory of its own under `<tree>/tests/cmake_checks/`, so that every file lands there whatever a destination says, an absolute
  one included, and lists the files and directories that landed. `DESTDIR` and `CMAKE_INSTALL_MODE` from the caller's environment
  are not passed on.
- **What is the project's.** Under the tree's `CMAKE_INSTALL_FULL_INCLUDEDIR`: `exchange/` and `nlohmann/`. Under its
  `CMAKE_INSTALL_FULL_LIBDIR`: `cmake/cryptocogs/`, and the file of each library of `src/`, by its whole name
  (`$<TARGET_FILE_NAME:…>` of the directory's `BUILDSYSTEM_TARGETS`, as `test_standard_requirement` reads them, so that a library
  added there later is held too). A root matches at a `/`. A directory on the way to one of these is the project's too.
- **It fails** when the install fails (with its output); when any other file landed, or a symbolic link (named itself: what it
  points to is not in the prefix), or an empty directory that is not on the way to the project's files (each one named, relative
  to `DESTDIR`, with the two ways to keep a dependency's rules out: its own option set OFF, or `EXCLUDE_FROM_ALL`); and when the
  package config or a library is missing, so that an install that wrote nothing, or wrote it somewhere else, does not pass.
- **What it leaves.** The tree's `install_manifest.txt` is moved aside for the install and moved back, or the install's list is
  removed if the tree had none, whatever the verdict. A run that ends between the two leaves the tree's list (or a note that it had
  none) in the check's scratch directory, and the next run moves it back before anything else. The installed files are removed
  when the check passes and kept, and their directory named, when it fails.
- **Cost.** A copy of the six libraries (48 MB in `debug-macos-arm64`), 91 headers and the 4 package files; under a second.

`test_install_prefix_fixtures` (`check_install_prefix_fixtures.cmake`) runs the check over small projects that it writes at run
time: `project(… NONE)` and `install(DIRECTORY …)` rules, so no compiler is needed (a configure takes 0.07 s), configured with the
tree's generator. A dependency is a directory of the project's, made available by FetchContent from that directory (`SOURCE_DIR`),
so it is the mechanism the fix uses and nothing is downloaded. Each project has its install prefix under the scratch directory but
outside `DESTDIR`, so a check that lost `DESTDIR` would find nothing installed and refuse the cases it must accept. The fixtures run
with `DESTDIR` and `CMAKE_INSTALL_MODE` (`SYMLINK`) set in their environment, which the check must not use. Every case also holds
the tree's `install_manifest.txt`: unchanged, byte for byte, if the case wrote one, and absent if not.

| Case | Installs | Verdict |
|---|---|---|
| `only_the_project` | a header under each of `include/exchange/common/` and `include/exchange/kraken/`, one under `include/nlohmann/`, `lib/cmake/cryptocogs/cryptocogsConfig.cmake`, the two libraries it names | accepted; the `install_manifest.txt` written into its tree beforehand is unchanged |
| `dependency_excluded_from_all` | the same, and a dependency declared `EXCLUDE_FROM_ALL` whose rules install backward-cpp's two files | accepted: the CMake behaviour the fix relies on, on the CMake that runs the suite |
| `an_empty_directory_on_the_way` | the package config, the two libraries and an empty `include/` | accepted |
| `other_install_dirs` | the first case's files, under `inc/` and `lib64/`, the dirs it is given | accepted |
| `configuration_given` | the first case's files, one library by a rule for the configuration `Packaged` only, which no install picks by default; `CONFIG` is `Packaged` | accepted |
| `earlier_run_ended_with_the_list_aside` | the first case's files; the scratch holds a person's list, the tree a list the check's install wrote | accepted; the person's list is back in the tree |
| `earlier_run_ended_when_there_was_no_list` | the same, with a note in the scratch that the tree had no list | accepted; no list in the tree |
| `dependency_installs_files` | the first case's files, and the same dependency without the keyword | refused, naming both files, which are copies; no `install_manifest.txt` is left in its tree, which had none |
| `configuration_not_given` | as `configuration_given`, with no `CONFIG` | refused, naming that library as missing |
| `foreign_library` | the first case's files and `lib/libixwebsocket.a` | refused, naming it |
| `foreign_package` | the first case's files and `lib/cmake/ixwebsocket/ixwebsocket-config.cmake`, `lib/pkgconfig/ixwebsocket.pc`, `share/doc/x/README` | refused, naming each |
| `near_misses` | the first case's files and `include/exchange.hpp`, `include/exchangeX/a.hpp`, `lib/cmake/cryptocogs2/x.cmake`, `lib/libexchange_common.a.orig`, `lib/x/libkraken.a` | refused, naming each |
| `an_empty_directory` | the first case's files and an empty `share/x/` | refused, naming it |
| `a_link_to_a_directory` | the first case's files and `share/headers`, a symbolic link to a directory | refused, naming the link |
| `a_library_is_missing` | the first case's files, and it names a third library | refused, naming that library |
| `installs_nothing` | no rule | refused, naming the package config and both libraries as missing |
| `install_fails` | the first case's files and `install(FILES)` of a file that does not exist | refused: the install failed, with its message; the tree's list is unchanged |

## Rules for every step

- No comment records history (global rule): the comments say what the code is and why, and cite neither #21 nor this plan.
- The checkpoint: `debug-macos-arm64` reconfigured, built and its whole ctest; `bench-macos-arm64` (Debug, benchmarks on, so
  google-benchmark's rules are in its install, and the clang-tidy gate configured as `clang-tidy.yml` has it) reconfigured, built
  and its ctest less the 114 per-unit `clang_tidy_src_*` and `clang_tidy_tests_*` tests (no unit changes; the gate's own tests
  run); then, never alongside a Mac build, `release-`, `asan-` and `tsan-linux-arm64` in `ubuntu-dev` (GCC 13) reconfigured, built
  and their whole ctest, with CI's sanitizer options. Commit by path after reading the diff of each file, `git fetch`, push.

## Steps

### Step 0 — Approval (docs)

- Commit this plan as approved; comment on #21 with its URL. The comment passes `check_public_leaks.py --tree` (exit 0) first.
- **Done:** `test_plan_docs` passes; #21 names this plan.

### Step 1 — `test_install_prefix`, and backward-cpp added `EXCLUDE_FROM_ALL` (D1)

1. `tests/cmake_checks/check_install_prefix.cmake`, `check_install_prefix_fixtures.cmake`, and their registration in
   `tests/CMakeLists.txt`, as *The check* says. Before the fix, measured and recorded in the Outcome (the suite is red here, so this
   is not a commit): `test_install_prefix_fixtures` passes; `test_install_prefix` fails on `debug-macos-arm64` and names exactly
   `usr/local/include/backward.hpp` and `usr/local/lib/backward/BackwardConfig.cmake`; the tree's `install_manifest.txt` is
   byte-identical before and after the run.
2. `tests/CMakeLists.txt`: `EXCLUDE_FROM_ALL` in backward-cpp's `FetchContent_Declare`; the comment above it says that its install
   rules are unconditional and that `add_backward()` needs neither of its libraries.
3. `CLAUDE.md`, the `CRYPTOCOGS_INSTALL` line: the list of options becomes the rule (a dependency's own option, or
   `EXCLUDE_FROM_ALL` for one that has none, as backward-cpp) and `test_install_prefix`, which holds it.

- **Tests:** new, `test_install_prefix` and `test_install_prefix_fixtures` (`cmake -P`). No gtest changes. Unchanged and still
  passing: `test_readme_dependencies` (it reads the `GIT_TAG`, which keeps its value), `test_claude_md_budget`.
- **Done:** the checkpoint is green, `test_install_prefix` passing in all five trees; `debug-macos-arm64`'s build log compiles no
  `backward.cpp`; committed and pushed.

### Step 2 — The check catches every suppression undone; Outcome; #21 closed

- A scratch copy (`git archive HEAD`), configured offline as `docs/dev-recipes.md` does, with benchmarks on and every suppression
  undone at once: `EXCLUDE_FROM_ALL` removed; `IXWEBSOCKET_INSTALL`, `INSTALL_GTEST`, `JSON_Install`, `TOMLPLUSPLUS_INSTALL` and
  `BENCHMARK_ENABLE_INSTALL` set ON in the source (each is set with `FORCE`, so `-D` would not win); `-DSPDLOG_INSTALL=ON`. The
  libraries and the dependencies' installed targets built; the check run over it. CLI11's switch is a `cmake_dependent_option`
  that is OFF whenever CLI11 is not the top-level project, so there is nothing to undo.
- The Outcome: what each step measured; left for later, the `asan-` and `tsan-macos-arm64` suites.
- #21: a closing comment (what was done, the check), audited, then closed by hand.
- **Done:** the mutant fails and names files of each of the seven dependencies whose suppression it undid (Step 1's
  `bench-macos-arm64` run, at the same commit, is the control); the copy is removed; #21 is closed.

## Self-review

- **`EXCLUDE_FROM_ALL`'s effect on install rules is CMake's behaviour,** measured on 4.4.5. The case
  `dependency_excluded_from_all` re-proves it on whatever CMake runs the suite, CI's included.
- **The check writes into the tree:** its scratch directory, removed on a pass, and `install_manifest.txt`, moved aside and back. A
  run killed between the two (ctest's 120 s timeout; the install takes under a second) leaves the person's list in the scratch
  directory, and the next run moves it back first. What no run can tell is a person's own install made between the killed run and
  the next: the next run puts the older list back over that install's.
- **It needs the libraries built.** On a tree that is configured but not built it fails, with the install's message naming the
  missing archive, as the other tests of an unbuilt tree fail.
- **It reads paths, not contents.** A dependency that installed into `include/exchange/` or `include/nlohmann/` would pass. None
  does; nlohmann_json's own rules, which are off, would install the same headers that the root vendors.
- **Where it runs.** Every top-level tree with the tests and `CRYPTOCOGS_INSTALL` on: CI's `release-linux-x86_64` and the nightly
  sanitizer trees. `clang-tidy.yml` runs only the `clang_tidy_` tests, so google-benchmark's rules are held by the `bench-` trees of
  a checkpoint.
- **Disk.** Each run copies the libraries (48 MB in Debug, more in the sanitizer trees) and removes them on a pass.
- **`CLAUDE.md`** is at 20234 of 21000 bytes; the line stays about the same length.
- **This plan names no plan path that does not exist,** because `test_plan_docs` reads every file for `docs/plans/<x>`.
- **Another session's files** may be in the checkout: each commit is by path, after reading the diff of each file. The untracked
  `.DS_Store` is not this plan's.

## Not here

- backward-cpp's and CLI11's configure warnings (#26) and the full-history clones (#54): the milestone's other issues.
- The README's install recipe keeps `-DCRYPTOCOGS_BUILD_TESTS=OFF` (fewer fetches); what it says the install holds is now true
  with the tests on as well.

## Outcome

_Filled in as the steps are done._
