# Take build-tools v0.2.0: the checks of the project's own files come from the copy

Closes [cryptocogs#111](https://github.com/tomlin256/cryptocogs/issues/111).

Step 8 of build-tools' plan repo-file-checks
([build-tools#6](https://github.com/tomlin256/build-tools/issues/6),
[the plan](https://github.com/tomlin256/build-tools/blob/v0.2.0/docs/plans/repo-file-checks.md)), approved there on
2026-12-09.

## What changes

- `cmake/shared/` moves from build-tools v0.1.1 to v0.2.0, written by its `tools/vendor.cmake`.
- Five tests keep their names and run the copy's checks with this project's values:
  - `test_cmake_floor`: `check_cmake_floor.cmake` over the checkout.
  - `test_claude_md_budget`: `ROOT_BYTES=21000` and `FILE_CHARS=38000`.
  - `test_ci_paths`: `CHECK_DIRS=tests;cmake/shared/checks` and `SAME_LISTS=ON`.
  - `test_standard_guard`: `HEADERS=exchange/*/*.hpp`, `STANDARD=23`, and the headers' dependencies' include directories
    (nlohmann/json, IXWebSocket, curl) in `INCLUDE_DIRS` as a CMake list, in place of one value with `|` between them.
  - `test_package_version`: `REFUSED=0.5.6;0.6;0.6.0;0.9`, the requests of consumers of the 0.x series.
- Deleted, since build-tools holds them and their cases: `tests/cmake_checks/check_cmake_floor.cmake`,
  `tests/cmake_checks/check_standard_guard.cmake`, `tests/cmake_checks/check_package_version.cmake`,
  `tests/ci_checks/check_paths.cmake`, `tests/doc_checks/check_claude_md_budget.cmake` and
  `tests/doc_checks/check_claude_md_budget_fixtures.cmake`, with `test_claude_md_budget_fixtures`.
- `CLAUDE.md` names the copy's checks where it names the scripts that go, within its 21000 bytes, by replacing text.

## Steps

One step, one commit.

1. Everything above. **Tests:** the five above, registered against the copy; `test_claude_md_budget_fixtures` goes, its
   cases held by build-tools' `test_claude_md_budget_fixtures`.
   **Done:** the full build and ctest pass on the Mac and, in `ubuntu-dev`, in every configuration the workflows build;
   a scratch copy whose workflow ignores `CMakePresets.json` fails `test_ci_paths`.

## Risks and assumptions

- The copy's checks are stricter in places: names of CMake files and `CLAUDE.md` read in any case, header globs and CI
  paths matched in exact case, a workflow layout it cannot read refused, and an `INCLUDE_DIRS` entry that is not a
  directory refused. Each was run over this checkout, read-only, before v0.2.0 was tagged, and passed. A refusal here is
  a defect of this project, fixed in the take with an issue, or a rule build-tools got wrong, fixed there first.
- An entry of `CURL_INCLUDE_DIRS` that does not exist on a runner now fails `test_standard_guard` where the old script
  passed it to the compiler unread.
- `CLAUDE.md` is 20920 of its 21000 bytes: its edit replaces text, and `test_claude_md_budget` is the judge.
- No compile or link argument changes: the checks read files and configure nothing of the project.

## Outcome
