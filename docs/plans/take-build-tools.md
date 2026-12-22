# Take build-tools: the target options and their checks come from one checked copy

**Status:** Done; released in [v5.0.2](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.2) (2026-12-19).

Closes [cryptocogs#109](https://github.com/tomlin256/cryptocogs/issues/109).

Step 7 of build-tools' plan shared-build-tooling ([build-tools#1](https://github.com/tomlin256/build-tools/issues/1)),
approved there, with the choice of where the copy is included made there on 2026-12-08.

## What changes

- `cmake/shared/` is a copy of build-tools v0.1.1, written by its `tools/vendor.cmake`. `.gitignore` gains
  `!/cmake/shared/**`, because `build*` matches the copy's modules.
- The root gives the sanitizer options and the warning flags with `build_tools_add_target_options`.
  `cmake/cryptocogs_target_options.cmake` goes.
- `test_target_options`, `test_non_target_directives_fixtures` and `test_cmake_diagnostics` go: their cases run in
  build-tools. `test_non_target_directives` runs the copy's scan, `test_build_tools_copy` is new, and CI holds the copy to
  its tag.
- `CLAUDE.md` says that the copy is never edited, and `docs/dev-recipes.md` how to move its tag.

## Where the copy is included

At the top level, and below it only where `CRYPTOCOGS_SANITIZE` is set. A project that fetches cryptocogs and sets it has
cryptocogs' targets, and the dependencies cryptocogs fetches, instrumented (plan non-target-directives, D3), so the
subproject needs the function. CMake's function names are global, so such a parent, with a copy of build-tools of its own,
would define one function twice: build-tools v0.1.1 takes the second copy's module only where it is byte for byte the
first's, and otherwise stops the configure and names both. A parent that sets no mode never meets cryptocogs' copy.

Not taken: directory properties below the top level in place of target options, which would bring back the directory-wide
options that plan non-target-directives removed; the sanitizer at the top level only, which would drop a parent's
instrumentation of cryptocogs.

## Steps

One step, one commit.

1. Everything above. **Tests:** `test_sanitize_option` gains four configures of a parent project: with a mode, cryptocogs'
   units are instrumented and the parent's own is not, also when the parent includes the same module first; with another
   module in the parent, no mode configures and a mode is stopped.
   **Done:** the compile and link arguments of the debug, asan and tsan trees, of a debug tree with the benchmarks and of a
   sanitized parent are as before; the full build and ctest pass on the Mac and, in `ubuntu-dev`, in every configuration
   the workflows build.

## Risks and assumptions

- A parent that sets `CRYPTOCOGS_SANITIZE` and holds a copy of build-tools whose target-options module differs configured
  before this and is now stopped. The error names both copies. The next release's notes must say so.
- A fix to the function or the scan now waits for a release of build-tools.
- The behaviour of the copy's module and checks is held by build-tools' own tests; here only that they work over this
  checkout, and that the copy is the tag's.
- A copy of the checkout made with `rsync --exclude 'build*'` leaves the modules out, and its configure fails on the
  include. `CLAUDE.md` says `/build*`.

## Outcome

- **Step 1** (`f7cb1ea`). The copy is v0.1.1, build-tools `7f60aea`. Every compile and link argument of the three Mac
  trees, of a debug tree with the benchmarks and of a sanitized parent is as before, order included; the two scratch trees
  differ only in the version directory of an OpenSSL that Homebrew upgraded between their two configures. Four hand-made
  changes to scratch copies each fail the parent cases of `test_sanitize_option`: the include at the top level only, the
  include everywhere, no sanitizer call, and the guard of v0.1.0.
- The full build and ctest pass on the Mac (release, debug, asan, tsan) and in `ubuntu-dev` (release, asan, tsan), as does
  clang-tidy there as its workflow runs it. With CMake 4.5.1 on the Mac `test_strict_configure` runs its cases and passes.
- Beyond the step: the README's list of checks names the copy's.
