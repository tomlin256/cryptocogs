# Development recipes

Procedures, and how each gate works, that `CLAUDE.md` points to. Not loaded automatically: read one when you need it. The rules themselves are in `CLAUDE.md`.

The Linux half of the work runs in the `ubuntu-dev` container. `~/src` is bind-mounted at `/work`, so the checkout is `/work/cryptocogs`, and the container user is the Mac user, so nothing it writes is owned by root. To run a script in the container, pipe it to the shell there: `docker exec -i ubuntu-dev bash -s < script.sh`. Do not `docker cp` into it: the file lands owned by root in the sticky `/tmp`, and only `docker exec -u root` removes it.

## CI's compiler (GCC 15.2) locally, in a throwaway container

Apple clang and GCC 13 accept code that GCC 15 rejects, and the workflows that build do so with `-Werror` (the default). Build every configuration the workflows build, not Release alone: `release-`, `asan-` and `tsan-linux-…` (a Release tree missed a failure that only the tsan job showed, plan warnings-as-errors).

```bash
docker run -d -v ~/src:/work:ro ubuntu:26.04 sleep infinity      # a container of its own, with the sources read-only
# in it, from apt: g++ cmake make git libssl-dev libcurl4-openssl-dev zlib1g-dev
cmake -S /work/cryptocogs -B /tmp/x/<preset name> -DCMAKE_BUILD_TYPE=<as the preset> -DCRYPTOCOGS_SANITIZE=<as the preset> \
      -DFETCHCONTENT_SOURCE_DIR_<DEP>=/work/cryptocogs/build/debug-linux-arm64/_deps/<dep>-src       # each of the seven dependencies
cmake --build /tmp/x/<preset name> -j4 -- -k                                                         # -k lists every failure
```

- Docker Desktop's VM has 7.75 GiB shared by every container. At `-j12`, next to another container's build, three `cc1plus` were killed (`c++: fatal error: Killed signal terminated program cc1plus` is not a finding), so build the three trees at `-j4`.
- On an Apple-silicon host the container compiles the tsan tree but its tests die with `SIGILL` at the first thread (aarch64 libtsan on Docker Desktop's kernel); only CI runs them.

## What the compilers have disagreed about

- Apple's libc++ marks `std::future::get` `[[nodiscard]]` and libstdc++ does not: a discarded `fut.get()` warns on the Mac only.
- GCC 13 (`-Wmissing-field-initializers`) and clang 23 (`-Wmissing-designated-field-initializers`) warn about a designated-initialiser list that leaves members out; Apple clang 21 does not.
- GCC 15 at `-O2` under ThreadSanitizer reports the destructor of a local whose `std::optional<std::string>` is never engaged as `-Wmaybe-uninitialized` (a false positive; Release, ASan and GCC 13 do not). Which copies it reports depends on what it inlines, so `test_ws_client.cpp` moves every named Kraken request into `subscribe_async`, and the two README blocks that subscribe one (`tests/readme_snippets/`) move it into `subscribe`.

## Proving a leak fix on Linux

macOS has no LeakSanitizer, so the proof that a test catches a leak is a Linux run of the old code. It needs the dependency sources of a configured `debug-linux-arm64` tree, so that the scratch tree configures offline.

1. Put a copy of `HEAD` in the container's `/tmp`, and the old file over its new one, through stdin:

   ```bash
   docker exec ubuntu-dev mkdir -p /tmp/leakproof
   git -C ~/src/cryptocogs archive HEAD | docker exec -i ubuntu-dev tar -x -C /tmp/leakproof
   git -C ~/src/cryptocogs show <old-rev>:<path/to/file> | docker exec -i ubuntu-dev tee /tmp/leakproof/<path/to/file> > /dev/null
   ```

2. Configure the `asan-linux-arm64` preset offline, build only the test's target and run it, as one script (`docker exec -i ubuntu-dev bash -s < leakproof.sh`):

   ```bash
   set -e
   cd /tmp/leakproof
   deps=/work/cryptocogs/build/debug-linux-arm64/_deps
   cmake --preset asan-linux-arm64 -DFETCHCONTENT_FULLY_DISCONNECTED=ON \
         -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=$deps/nlohmann_json-src \
         -DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=$deps/tomlplusplus-src \
         -DFETCHCONTENT_SOURCE_DIR_IXWEBSOCKET=$deps/ixwebsocket-src \
         -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$deps/googletest-src \
         -DFETCHCONTENT_SOURCE_DIR_BACKWARD=$deps/backward-src \
         -DFETCHCONTENT_SOURCE_DIR_SPDLOG=$deps/spdlog-src \
         -DFETCHCONTENT_SOURCE_DIR_CLI11=$deps/cli11-src
   cmake --build --preset asan-linux-arm64 --target <the test's target> -j4
   ASAN_OPTIONS=detect_leaks=1 build/asan-linux-arm64/bin/<the test's target>
   ```

3. The old code is reported with its allocation site and the test is red. Put the fixed file back the same way (`git show HEAD:<path> | docker exec -i ubuntu-dev tee …`) and run the script again: it is clean.
4. Remove the copy when done: `docker exec ubuntu-dev rm -rf /tmp/leakproof`.

## Moving the copy of build-tools

`cmake/shared/` is a copy of [build-tools](https://github.com/tomlin256/build-tools) at the tag that `cmake/shared/MANIFEST` names: the build-tree guard, the functions that map a sanitizer mode and a compiler to their options and give options to targets, and checks that `tests/CMakeLists.txt` and CI run. It is never edited here; a fix is made and released there. To take a release, from a checkout of build-tools:

```bash
cmake -DTAG=vX.Y.Z -DDEST=<cryptocogs>/cmake/shared -P <build-tools>/tools/vendor.cmake
```

Then the full build and tests, and one commit, `build: take build-tools vX.Y.Z`, with the release's notes in its body. `test_build_tools_copy` holds the copy to its `MANIFEST`, and CI holds it to the tag. The module names start with `build`: `.gitignore` re-includes the directory, and a copy of the checkout must exclude `/build*`, not `build*`.

## Releasing

A release is a `chore: bump version to X.Y.Z` commit (the `project(CRYPTOCOGS VERSION X.Y.Z …)` line of `CMakeLists.txt`, which `test_package_version` derives its table from, and the `GIT_TAG` example in `README.md`; a major also changes the `find_package(cryptocogs N)` lines there), an annotated tag `vX.Y.Z` whose message starts `vX.Y.Z - <summary>`, and a GitHub Release: `gh release create vX.Y.Z --verify-tag --title … --notes-file …`, Markdown notes with a `compare/vPREV...vX.Y.Z` link. A tag alone is not a release. A layout change to a public type is a major (`find_package(cryptocogs N)` is `SameMajorVersion`).

## Before the release notes

The section above says what a release is; this is what to check before the notes are written.

1. `git log vPREV..HEAD` lists every commit since the last tag, not only the planned fix, and `gh issue view <n>` on each fix since the tag: the previous notes can list one as still open.
2. Measure `sizeof` of the public classes at `vPREV` (`git archive vPREV include` into a scratch directory) and at `HEAD` with a ten-line program. A layout change is what makes a major release, and a class that grew in a minor release is said in the notes (`CurlHttpClient` went from 40 to 56 bytes in 2.1.0).
3. Tag the bump commit with `git tag -a vX.Y.Z <bump sha> -F file`. No line of the file starts with `#`, because git strips those. `gh api repos/<owner>/cryptocogs/git/ref/tags/vX.Y.Z` shows the tag points at the bump commit.
4. A later docs commit marks the plans the release carries as released.

## Build notes

- `CMakePresets.json` stays at `cmakeMinimumRequired` 3.21: it names which CMake can read the file, and 4.0 would turn CMake 3's "CMake 4.0 or higher is required" into "major version 4 must be less than 3". The project's own floor is a plain `cmake_minimum_required`; `test_cmake_floor` holds one minimum in the checkout and "CMake 4.0 or later" in the README.
- Ubuntu's libcurl package only suggests zlib, which ixwebsocket needs, so `zlib1g-dev` is installed by name. `test_curl_floor` holds the libcurl version in the root's `find_package`, the package config and the README to one.
- `find_package(cryptocogs 5)` accepts any 5.y.z: `SameMajorVersion`, from `project(CRYPTOCOGS VERSION …)`. `JSON_Install` OFF keeps nlohmann_json's own install rules out of the prefix.
- A configure that the tree guard refuses may rewrite the tree's `CMakeCache.txt` as it stood; the next valid configure restores it and rebuilds nothing. A hand-made `<kind>-<os>-<arch>` tree is checked for its platform only.
- `test_presets` is the copy's `check_presets`.
- Requirements: CMake 4.0+, a C++23 compiler, system OpenSSL, libcurl 7.80.0+ and zlib (`libssl-dev libcurl4-openssl-dev zlib1g-dev`). Everything else is fetched at configure time (pins in `CMakeLists.txt`, `tests/CMakeLists.txt`); `test_readme_dependencies` holds the README's Dependencies table to them.
- The venue options are independent; `exchange_common` and `exchange_http` are always built, and all venues OFF warns "nothing will be built". The test-only dependencies are fetched only with `CRYPTOCOGS_BUILD_TESTS`; `CRYPTOCOGS_BUILD_BENCHMARKS` is independent of it. `CRYPTOCOGS_CLANG_TIDY_ARGS` passes arguments to the tool.
- `CRYPTOCOGS_INSTALL` is OFF as a subproject. A fetched dependency that installs as a subproject has its install rules kept out, by its option for them set OFF or, for one with none, by `EXCLUDE_FROM_ALL` in its `FetchContent_Declare`. nlohmann_json's headers are the one thing vendored, by our own install block. `test_package_version` holds what `find_package` accepts.
- A test preset adds `--output-on-failure`, a 120 s timeout and "no tests" as an error.
- A hand-made tree, library only: `cmake -S . -B build/release-macos-arm64 -DCMAKE_BUILD_TYPE=Release -DCRYPTOCOGS_BUILD_TESTS=OFF`.

## Build trees

One tree per kind and platform, `build/<kind>-<os>-<arch>`: `<kind>` is one lower-case word, `<os>` is `macos` or `linux`, `<arch>` is `arm64` or `x86_64` (`aarch64` is spelled `arm64`, `amd64` is `x86_64`). Kinds: `release`, `debug`, `asan`, `tsan` (RelWithDebInfo plus `CRYPTOCOGS_SANITIZE`), each on `macos-arm64`, `linux-arm64` and `linux-x86_64`, with a build and a test preset of the same name. A kind preset sets `CMAKE_BUILD_TYPE` (and the mode) and nothing else, because CI adds its own flags (`test_presets`). The Linux half is built in the `ubuntu-dev` container.

A guard (the copy's `build_tools_platform.cmake`, whose header has the rules; `test_tree_name`) refuses a tree named for another platform than the host's, an `asan-…` / `tsan-…` tree not configured for that mode, and any tree first configured on another platform. A free-form name (`build`, `scratch`) is not examined.

## Fixing a finding

What clang-tidy, the compiler or a check script reports, and the fix this project uses:

- `performance-enum-size`: a public enum is `enum class E : std::uint8_t`, with `<cstdint>`.
- `bugprone-unused-return-value` (`AllowCastToVoid` is off): discard a result with `std::ignore = f();` (`<tuple>`), not `static_cast<void>(f())`.
- `bugprone-throwing-static-initialization`: no allocating object at namespace scope; use a `constexpr` / `std::string_view` or a function-local static.
- `test_read_only_text`: text that code reads is a `std::string_view` (a `const std::string_view` parameter in the definition), never a `const char*`, except on a line that names the C function with that type (`getenv`, `curl_slist_append`); where a `std::string` is wanted, the call converts: `std::string(view)`.
- `test_standard_guard`: a new public header includes `exchange/common/cxx_standard.hpp`, directly or through another `exchange/` header. `test_standard_requirement`: a library added to `src/` carries `target_compile_features(<name> PUBLIC cxx_std_23)`.
- `test_kraken_ws_api_defaults`: an enum member of a request struct has a `{}` initialiser, so a bare request is defined and serialises to a definite frame.
- The findings that tests and examples meet (`ASSERT_HAS_VALUE`, an example's `main()`): `tests/CLAUDE.md`.

## Sanitizer trees

The copy's `build_tools_sanitizers.cmake` makes the options; the root gives them to the targets once the last one is made.

A sanitizer tree adds `sanitizer_canary_*` and `test_sanitizer_coverage` (every compile unit and link line carries the options): the copy's `check_sanitizer_canary` and `check_sanitizer_coverage`. `test_sanitize_option` runs in every tree. A red canary means the options no longer reach the compiler or the optimiser deleted the violation (`canary_ubsan.cpp` says how GCC does it). A target made below the root's `build_tools_add_target_options` calls is uninstrumented: the canaries stay green, the compile half of `test_sanitizer_coverage` goes red.

`-DCRYPTOCOGS_SANITIZE=asan` is AddressSanitizer + UBSan; it or `tsan` instruments the whole tree, fetched dependencies included, one mode per tree. UBSan aborts (`-fno-sanitize-recover=undefined`): the first report fails the test. Hand-made `-fsanitize=…` trees are unguarded. The container's trees are `asan-linux-arm64` and `tsan-linux-arm64`, run with CI's options (macOS has no LeakSanitizer).

## The clang-tidy gate

- Tests: `clang_tidy_<path>` (one per unit: a `.cpp` that a target of this project compiles, so a new adapter needs nothing), `clang_tidy_version`, `clang_tidy_checks`, `clang_tidy_units` and three `clang_tidy_canary_*`, which prove the gate bites (the copy's `build_tools_clang_tidy.cmake` says how). The registration is the last thing in the root `CMakeLists.txt`. `test_clang_tidy_{wiring,config}` need no clang-tidy and run in every tree.
- `.clang-tidy` has no `WarningsAsErrors` because clangd would show every hint as an error: the tests pass `--warnings-as-errors=*` and `-Wno-error=deprecated-declarations`. `-Werror` is in the compile commands, so the gate also reports a compiler warning in our code as `clang-diagnostic-*`. The gate reports more than clangd; clangd's three hints in `ix_ws_connection.hpp` are not findings (no ixwebsocket on its include path).
- LLVM 23 is Homebrew's keg-only `llvm` on the Mac (link `clang-tidy` and `clangd` into `/opt/homebrew/bin`; the SDK comes from `xcrun --show-sdk-path`) and `clang-tidy-23` from apt.llvm.org in the container. Moving the major is one commit: `CRYPTOCOGS_CLANG_TIDY_MAJOR`, `LLVM_MAJOR` in `clang-tidy.yml`, and whatever the new major reports.
- `-DCRYPTOCOGS_CLANG_TIDY=<tool>` registers clang-tidy as ctest tests over the project's own sources; empty (the default) registers nothing. Nothing is built: clang-tidy reads the tree's `compile_commands.json`. The variable stays in the tree's cache. A unit peaks near 0.5 GB.
- `.clang-tidy` is the only list of checks (clangd reads it too, so `.clangd` carries none). Every header the checkout owns must match its `HeaderFilterRegex`. One LLVM major, 23: `clang_tidy_version` fails on any other.
- `NOLINT(<check>)` is for a tool that is wrong or cannot see an invariant: by check name, with a comment that says which.

## Compiler warnings

- `CRYPTOCOGS_WARNINGS_AS_ERRORS` is declared at the top level only, so a project that fetches cryptocogs keeps its own flags. `-DCRYPTOCOGS_WARNINGS_AS_ERRORS=OFF` is the way out when a newer compiler's new warning cannot wait (the deprecation error stays); a tree keeps the value it was configured with, so `cmake --preset <tree> -UCRYPTOCOGS_WARNINGS_AS_ERRORS` adopts the default.
- `test_warning_flags` and `test_warning_option` fail for a directory of ours that misses the flags, and `test_non_target_directives` refuses the seven directives that CMake 4.5 reports (`add_compile_options` and six like it).
- Only the root includes FetchContent: its demotion of googletest's, IXWebSocket's and google benchmark's directives to warnings holds for the later fetches only while no other file includes it (`test_strict_configure`, CMake 4.5+).
- Our own targets compile with `-Wall -Wextra -Wpedantic -Werror=deprecated-declarations` and, by default, `-Werror` (the copy's `build_tools_warnings.cmake`). Options go to targets, never to a directory: the root's "Options for targets" block gives the flags `IN src tests tests/benchmarks` (`build_tools_add_target_options`), so a new directory of ours is named there and no target is made below it.
- The one exception to "fix, never silence" is a confirmed compiler false positive: silence it at that one site, for that one compiler, with a comment naming the bug. A warning from a dependency's header in our unit is cured by marking the dependency `SYSTEM` in its `FetchContent_Declare`.
- The compilers disagree (Apple clang, GCC 13, CI's GCC 15.2): build the whole tree on Apple clang and on GCC before pushing code, in every configuration the workflows build (`release-`, `asan-`, `tsan-linux-…`).
