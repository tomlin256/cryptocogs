# Reword the text that names a private repository

**Status: Approved (2026-12-15).** **Done:** released in [v5.0.2](https://github.com/tomlin256/cryptocogs/releases/tag/v5.0.2) (2026-12-19).

Closes [cryptocogs#116](https://github.com/tomlin256/cryptocogs/issues/116).

## Goal

No tracked file names one of the owner's private repositories. This repository is public: its text says what it relies
on, such as the container's image or the project's Claude memory, without naming where that is kept.

## Context — measured 2026-12-15

- [34aaf58](https://github.com/tomlin256/cryptocogs/commit/34aaf58) rewrote the clang-tidy workflow's comment, the first
  place that cryptocogs#116 names.
- Nine lines of four plans name a private repository. `docs/plans/clang-tidy-ci-job.md` (lines 89 and 289),
  `docs/plans/cmake4-cxx23.md` (70, 162, 412, 513 and 515, two of them linking an issue of that repository) and
  `docs/plans/platform-build-dirs.md` (508) name the repository of the `ubuntu-dev` container's image;
  `docs/plans/rename-to-cryptocogs.md` (46) names another, in the path of the project's Claude memory.
- No other tracked file, issue, pull request, comment or release note names one. One commit message does; history is
  left as it is, since changing a public branch's history is a force push.

## Steps

### Step 1 — the rewording

- Each of the nine lines says what it relies on without the name, and the two links to that repository's issue go, with
  the text that cites them kept as a description of the fix.
- **Tests:** `test_plan_docs`, and the full build and ctest in the debug tree, since only documents change.
- **Done:** a `git grep` for each of the owner's private repositories' names (`gh repo list --visibility private`), in
  every spelling of `-` and `_`, finds nothing in a tracked file.

## Self-review

- The four plans record finished work. Their words change and what they record does not: each sentence keeps its
  meaning.
- The names cannot appear here either, so the Done line names the command that gives them rather than the names.

## Outcome

As planned, in `9942306`. The nine lines say what they rely on without the name: the `ubuntu-dev` container's image,
the image's own repository and its issue, and the project's Claude memory directory. The two links to that issue went,
and the two bare references to its number, which here would read as this repository's issues, say "its issue". The full
build and ctest pass in the debug tree, 817 of 817, `test_plan_docs` among them, and a `git grep` for each private
repository's name, in every spelling of `-` and `_`, finds nothing in a tracked file. The commit message that names one
stays in history.
