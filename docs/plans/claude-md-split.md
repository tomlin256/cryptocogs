# The root CLAUDE.md keeps rules, commands and traps; tests and CI move to nested files

**Status:** Done (2026-12-27). Approved with D1 to D3 at their defaults; D1 ended at 15750 bytes, not 12000 (see the Outcome).

Closes [#125](https://github.com/tomlin256/cryptocogs/issues/125).

**Milestone:** none fits.

**Follows:** [plan claude-md-trim](claude-md-trim.md), which cut the file from 162 KB to 20 KB and added `test_claude_md_budget`.

## 1. Problem

The root `CLAUDE.md` is 20,978 bytes, 22 under its budget of 21,000, and Claude Code loads all of it into every session. Measured by
section:

| Section | Bytes | Needed |
|---|---|---|
| Intro and banner | 990 | always |
| Layout | 2,871 | always |
| Build and test (deps, commands, options) | 2,636 | always, less the detail of the install bullet |
| Build trees | 1,202 | the naming always; the guard's cases when a configure is refused |
| Sanitizers | 1,644 | commands and two rules always; the canaries when one is red |
| clang-tidy | 2,279 | commands and the `NOLINT` rule always; the rest when the gate is changed |
| Compiler warnings | 1,893 | three rules always; the rest when a flag or a directory is changed |
| CI | 1,475 | when a workflow is edited |
| Tests | 2,985 | when a file under `tests/` is read or written |
| Coding conventions | 2,208 | always |
| Releasing, Keeping this file short | 798 | always |

Claude Code loads a `CLAUDE.md` in a subdirectory when it first reads a file below that directory. So a section whose subject is one
directory can live there and cost nothing in a session that never opens it.

## 2. The change

**Root `CLAUDE.md`: about 11 KB.** It keeps every rule that needs Rob's OK, every command, and every trap that no test reports.

| Section | Stays at the root | Leaves, and where to |
|---|---|---|
| Intro, banner | all | |
| Layout | all | the sentence on old `plan 046` subjects: cut, plan unnumbered-plan-docs holds the table |
| Build and test | deps, commands, the options | the mechanism of the install bullet (which dependency is kept out how): the comment at the install block of the root `CMakeLists.txt` |
| Build trees | the naming paragraph (the README and `docs/agent-add-exchange.md` point at it), one sentence on the guard | the guard's cases: the header of the copy's `build_tools_platform.cmake` |
| Sanitizers | the commands, the container's options, "UBSan aborts", "no TSan suppression file without Rob's OK" | the canary and coverage bullet: `docs/dev-recipes.md` |
| clang-tidy | the commands, the one LLVM major, "fix a finding; a new `NOLINT` needs Rob's OK" | the list of tests, what `.clang-tidy` may hold, where each host gets LLVM 23: `docs/dev-recipes.md` |
| Compiler warnings | "fix, never silence", "options go to targets", "build on both compilers before pushing" | the way out (`WARNINGS_AS_ERRORS=OFF`), the tests that hold the flags, the FetchContent demotion: `docs/dev-recipes.md` |
| CI | one line: a push that changes only `CLAUDE.md` or `docs/**` starts no run, so run ctest first | the section: `.github/CLAUDE.md` |
| Tests | `ctest --preset <tree>`, "no network, no sleeps", a pointer | the section: `tests/CLAUDE.md` |
| Coding conventions | all; the namespace-scope rule joins it from *Tests* (it binds `src/` too) | the `CurlHttpClient` bullet shrinks to its three rules; the reasons are in `http_client.cpp` and `http_client.hpp` |
| Releasing | all | |
| Keeping this file short | rewritten: what belongs at the root, in a nested file, in `docs/dev-recipes.md`; the new budget | |

**`tests/CLAUDE.md`** (new, about 3.1 KB): the *Tests* section as it stands.

**`.github/CLAUDE.md`** (new, about 1.6 KB): the *CI* section as it stands. In `.github/` and not `.github/workflows/`, so that no check
that reads the workflows' directory meets a file that is not a workflow.

**`docs/dev-recipes.md`**: three sections, "Sanitizer trees", "The clang-tidy gate", "Compiler warnings", holding the text in the third
column above. Its first line says what the root points at.

**`tests/CMakeLists.txt`**: `ROOT_BYTES` of `test_claude_md_budget` goes from 21000 to 12000, and the comment above it says so.

**Not made:** a `CLAUDE.md` in `include/` or `src/`. The layout and the coding conventions bind `include/`, `src/` and `tests/` alike,
and a nested file loads for its own tree only, so they would be written twice or missed once.

## 3. Decisions for Rob (defaults stand unless changed)

- **D1. Root budget: 12000 bytes** (the new file plus room for a few rules). Alternative: leave 21000 and let it grow back.
- **D2. The nested files are not added to the workflows' `paths-ignore`.** A push that changes only `tests/CLAUDE.md` starts a CI run,
  which runs `test_claude_md_budget`. Alternative: ignore them and widen the root's trap to them.
- **D3. The gates' mechanism goes to `docs/dev-recipes.md`**, read on demand through a pointer. Alternative: a `cmake/CLAUDE.md`, which
  loads when a file of `cmake/shared/` is read, and not when the root `CMakeLists.txt` or `.clang-tidy` is, where the changes are made.

## 4. Steps

Each step ends with a build and a full `ctest --preset debug-macos-arm64`, both green, and a checkpoint commit. No C++ changes, so no
GCC build.

1. **`tests/CLAUDE.md`.** Move the *Tests* section; the root keeps the three items of the table.
   Done: `git diff` shows every moved sentence removed from one file and added to the other, none changed.
   Tests: `test_claude_md_budget` measures the new file against 38000 characters (it finds every `CLAUDE.md`).
2. **`.github/CLAUDE.md`.** Move the *CI* section; the root keeps the one line.
   Done: as step 1; `test_ci_paths`, `test_workflow_options` and `test_ci_clang_tidy` pass with the new file beside the workflows.
   Tests: `test_claude_md_budget`.
3. **Mechanism to `docs/dev-recipes.md`.** Move the third column of *Sanitizers*, *clang-tidy* and *Compiler warnings*. For each
   sentence that is cut and not moved (the install bullet, the guard's cases, the `CurlHttpClient` reasons, the old subjects), name
   the comment or plan that states it; where none does, write it in the comment at the declaration in the same commit.
   Done: the Outcome lists each cut sentence with its source.
   Tests: `test_plan_docs` (the paths the recipes name), `test_claude_md_budget`.
4. **Budget.** Rewrite *Keeping this file short*; `ROOT_BYTES` 12000 and its comment in `tests/CMakeLists.txt`.
   Done: `wc -c CLAUDE.md` is at most 12000; a scratch copy of the checkout whose root file is padded to 12001 bytes fails
   `test_claude_md_budget` naming the file, its size and the limit.
   Tests: `test_claude_md_budget` at the new limit.
5. **Pointers.** Every mention of `CLAUDE.md` outside it is still true or is corrected: `README.md` (lines 43, 1084, 1089),
   `docs/agent-add-exchange.md` (49, 344), the root `CMakeLists.txt` (180), `sanitizers.yml` (106), `test_http_client.cpp` (260),
   `silent_listener.hpp` (86), `docs/dev-recipes.md` (3).
   Done: `grep -rn CLAUDE` over the checkout, each hit read and listed in the Outcome.
   Tests: the full suite; `test_readme_snippets` and `test_cmake_floor` read the README.

## 5. Self-review

- **A nested file loads only after a read below its directory.** A test written without opening any file under `tests/` would miss
  `tests/CLAUDE.md`. In practice a new test reads `tests/CMakeLists.txt` or a sibling first, and the rules of that file that matter
  most (`ASSERT_HAS_VALUE`, namespace-scope objects, an example's `main()`) are also clang-tidy findings, so the gate reports them.
- **Assumed:** a `CLAUDE.md` in `.github/` loads when a file in `.github/workflows/` is read. Step 2 checks it in a fresh session
  before the commit; if it does not, the file goes into `.github/workflows/` and the three workflow checks are run against it.
- **`docs/dev-recipes.md` is never loaded by itself.** A rule that moved there could be broken unread. So no rule moves there: only
  what a failing test or a refused configure already reports, with the root's pointer beside the rule it explains.
- **A `docs/**`-only or root-`CLAUDE.md`-only push starts no CI run**, so the checkpoints of steps 1 to 3 are held by the local ctest
  alone. Steps 1, 2 and 4 also change a file that CI does not ignore, and start a run.
- **Another session is editing `tests/CMakeLists.txt` in this checkout.** Step 4 changes two places in it. If its changes are still
  uncommitted then, the commit takes this plan's hunks alone (`git apply --cached` of a patch of them), never the whole file.
- **The estimate of 11 KB is a count of the sections in the table**, not a draft. If the root cannot be brought under 12000 bytes
  without cutting a rule, the budget in D1 is raised to what it measures plus 1000, and the Outcome says so.

## 6. Outcome

| File | Before | After |
|---|---|---|
| `CLAUDE.md` (every session) | 20,978 bytes | 14,744 bytes |
| `tests/CLAUDE.md` (on a read below `tests/`) | | 3,095 bytes |
| `.github/CLAUDE.md` (on a read below `.github/`) | | 1,648 bytes |
| `docs/dev-recipes.md` (on demand) | 7,149 bytes | four new sections |

**Deviation: the root is 14,744 bytes and its budget 15750, not "about 11 KB" and 12000.** The estimate in section 1 undercounted
what stays: the commands, the options and the rules of the three gates are 6.8 KB by themselves, and *Layout* and *Coding
conventions* (5.2 KB) stay whole. The self-review's rule was applied: the budget is what the file measures plus 1000, rounded.
Reaching 12000 means cutting rules from *Layout* or *Coding conventions*, which is Rob's call.

- **Step 1.** The *Tests* section moved as it stood, except the namespace-scope bullet, which was split: the rule is in the root's
  *Coding conventions*, the benchmarks' `NOLINTBEGIN` half in `tests/CLAUDE.md`.
- **Step 2.** The assumption held: reading `.github/workflows/clang-tidy.yml` loaded `.github/CLAUDE.md` in the session that made
  it. Its second bullet says that the ignored path is the root file only.
- **Step 3.** Moved to `docs/dev-recipes.md`: "Build notes", "Sanitizer trees", "The clang-tidy gate", "Compiler warnings". Cut and
  not moved, with where each is stated:
  - the old `plan 046` subjects: the table in plan unnumbered-plan-docs;
  - the guard's rules for a hand-made name: the header of the copy's `build_tools_platform.cmake`.
  Two things the plan meant to cut were kept or moved, because no comment states them: the `CurlHttpClient` bullet stays whole at
  the root (no comment says "never go back to `CURLOPT_FRESH_CONNECT`"), and "a refused configure may rewrite `CMakeCache.txt`"
  moved to "Build notes". The install bullet keeps both ways a dependency is kept out; only `SameMajorVersion` and `JSON_Install`
  moved.
- **Step 4.** `ROOT_BYTES` is 15750. A scratch copy of the checkout with the root file padded to 15,751 bytes fails
  `check_claude_md_budget.cmake` (exit 1, "over their budget"); the unpadded copy passes.
- **Step 5.** Every outside mention is still true and none was edited: the README's and `docs/agent-add-exchange.md`'s pointers to
  "Build trees" (the section stays), the banner, the warning rule that the root `CMakeLists.txt` cites, the sanitizer options that
  `sanitizers.yml` says are repeated here, and the libcurl-initialisation rule that `test_http_client.cpp` and
  `silent_listener.hpp` cite. `docs/dev-recipes.md` line 3 was rewritten in step 3.

Each checkpoint: `cmake --build --preset debug-macos-arm64` and `ctest --preset debug-macos-arm64`, 1103 of 1103 passed.
