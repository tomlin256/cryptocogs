# `common/rest.hpp` declares no request templates

**Status:** Approved as written (2026-11-30), so D1 to D3 stand at their defaults. **Done (2026-11-30).** #76 is closed; #90, which
the work opened, is open. Not released yet: `main` carries the break under version 4.0.0, and the next release from it is v5.0.0
(D1).

Closes [#76](https://github.com/tomlin256/cryptocogs/issues/76).

**Milestone:** Public API: settled includes and templates, no enum sent as a number (#76's own).

## Problem

`include/exchange/common/rest.hpp` declares `exchange::rest::TypedPublicRequest<R>` and `exchange::rest::TypedPrivateRequest<R>`,
and no type derives from either. At `d78318c`, `git grep 'rest::Typed' -- include src tests` finds nothing, and the unqualified
uses in an adapter's `rest_api.hpp` name that adapter's own templates. `git log -S'rest::TypedPublicRequest' -- include src tests`
lists no commit, and neither does the same search for the private one: nothing has derived from them since `b20dc35` declared them.
They are public API that no code uses and no test names.

They are not the shape of a request either. Every adapter has two levels: a `PublicRequest` and a `PrivateRequest` that are not
templates, which its client's two `execute` overloads select on (`std::is_base_of_v<PublicRequest, Req>`), and
`TypedPublicRequest<R>` and `TypedPrivateRequest<R>` over them. The common templates have one level, so a request that derived
from them would be a request that no client takes. The playbook (`docs/agent-add-exchange.md`, §2) already shows Binance's
declarations, which are compiled and tested.

#76 gives three ways out. Measured, with Apple clang 21 on arm64:

- **Derive each adapter's typed bases from them as well.** A scratch program declares a request both ways: with the adapter's
  base alone it is 8 bytes, with the common template as a second base it is 16. That changes the layout of all 78 request types
  (35 Kraken, 14 Binance, 16 Coinbase, 13 Crypto.com), for a base that no code takes.
- **Keep them, and say that nothing derives from them.** The comment has said so since plan readme-snippets-and-venue-sections.
  They would still be untested, and still not the shape that an adapter has.
- **Remove them.** This plan.

A fourth, one base for all four adapters, is not offered by #76, and the measurement says why not. The four `PublicRequest`
declarations are the same four lines, but each is its venue's own type, and that is what keeps a venue's request out of another
venue's client. A scratch harness compiles, for each of the four clients and each of the four venues, one unit that passes the
venue's public request to `execute(req)` and one that passes its private request to `execute(req, <the client's second
argument>)`. The 8 units of a client's own venue compile. Each of the other 24 is refused with one error, `no matching member
function for call to 'execute'`. A base shared between venues would take that refusal away.

## The change

**`include/exchange/common/rest.hpp`.** The two templates go, with the comment block above them. The comment at the top of the
header lists what is left and says where a request type is declared:

```cpp
// exchange/common/rest.hpp
// Exchange-agnostic REST layer types.
//
// RestResponse<T> — the response envelope (ok, result, errors) of the Binance,
//                   Coinbase and Crypto.com clients; Kraken's is
//                   exchange::kraken::RestResponse<T>, with the same members.
// HttpRequest     — prepared HTTP request passed to the transport layer.
// IRestAuth       — authentication strategy interface; implementations
//                   inject credentials/signatures into HttpRequest.
//
// No request type is declared here. Each adapter declares its own in its
// rest_api.hpp: PublicRequest and PrivateRequest, with the build() that its
// signing needs as a pure virtual, and TypedPublicRequest<R> and
// TypedPrivateRequest<R> over them, which give a request type
// `using response_type = R;`. Its client's two execute() overloads select on
// those bases, so a client takes its own venue's requests and no other's.
```

The removed block also said which `build` a private request defines. That stays written in two places: the comment of
`IRestAuth::sign` in the same header (who signs, for each venue) and the playbook's two bullets.

**`docs/agent-add-exchange.md`, §2.** Three edits:

- The opening sentence says that every contract lives in `include/exchange/common/`. It will say that all but the REST request
  bases do, and that those are each adapter's own.
- *REST: typed request → response binding* calls the removed templates "the common base templates" that an adapter mirrors. It
  will say that the common layer declares no request type, and that each adapter declares its own bases, which its client's
  `execute` overloads select on. Its code block gains Binance's `PublicRequest` and `PrivateRequest` above the two `Typed*`
  templates that it already shows.
- The bullet on private requests starts "the common `TypedPrivateRequest<R>` mandates no `build` signature". It will say that a
  private request has no one `build` signature. The rest of the bullet stands.

Nothing else names them: not the README, not `CLAUDE.md`, not a test, not an example. The earlier plan docs and their two
appendices name them as they were, and are records.

**What a caller sees.** A type that derives from `exchange::rest::TypedPublicRequest<R>` or `exchange::rest::TypedPrivateRequest<R>`
no longer compiles. No client took such a type, so deriving from them bound nothing; a request derives from its adapter's own
templates. No layout changes, because nothing derives from what goes.

## Decisions to confirm

Defaults stand if you approve the plan as written.

- **D1. The release.** The removal breaks the source of a caller that names either template, so the release that carries it is a
  major, v5.0.0. *Default:* none in this plan. `main` then carries a break under version 4.0.0, and the next release from `main` is
  v5.0.0 whatever else it carries. Today that is the fixes of plans install-prefix-cryptocogs-only and tomlplusplus-install-switch,
  which are on `main` and not released. A caller pinned to `v4.0.0`, as the README's `GIT_TAG` is, sees nothing until it moves.
  #88 and #72, of this milestone, each have a way out that changes what a caller compiles, so one v5.0.0 can carry all three.
  *Alternative:* v5.0.0 as the last step of this plan, by Step 4 of plan cryptocom-api-prefix-and-exec-inst: the checks before the
  notes, the bump, the gate on the bump (GCC 15.2 too), the tag, and the GitHub Release with a one-row migration table. A break that
  #88 or #72 chooses is then v6.0.0.
- **D2. No new check.** *Default:* none. Nothing derives from the templates, so no test can see them go, and the tests of each
  adapter's requests and client do not change. *Alternative:* a `cmake -P` check that `include/exchange/common/` declares no request
  type, with accepted and refused fixtures. `test_curl_floor` is that shape: a script of 94 lines and 136 of fixtures. It would also
  want a line of `CLAUDE.md`, which has 658 of its 21000 bytes left. It holds a rule that nothing is likely to break.
- **D3. An issue for the refusal that no test holds.** The 24 refusals above were measured by a scratch harness. No test of the tree
  holds them, so a change that gave the four adapters one `PublicRequest` would compile, pass every test, and let every client take
  every venue's public requests. *Default:* Step 0 opens an issue, "No test holds that a REST client refuses another venue's
  request", with the measurement and the size of a check: `test_standard_guard` compiles each public header from a `cmake -P` script
  of 72 lines, and this one compiles the pairs of the venues that are built. Labels `enhancement`, `tests`, `kraken`, `binance`,
  `coinbase` and `cryptocom`; no milestone, because none of the seven is about what the tests hold of the public API. It is
  [#90](https://github.com/tomlin256/cryptocogs/issues/90). *Alternative:* no issue.

## Steps

### Step 0: the plan and the issue

1. Commit this plan as approved, with the status line saying so. A push that changes only `docs/**` starts no CI run, so run
   `ctest --preset debug-macos-arm64` first.
2. Comment on #76 with this plan's path.
3. Open the issue of D3, and link it from D3.
4. Each text is audited before it is posted.

**Done when:** `test_plan_docs` passes, the commit is pushed, #76 links the plan, and the new issue exists and is linked from here.

### Step 1: the removal

1. Before the edit, read each checkpoint tree's number of tests with `ctest -N` (`debug-macos-arm64` has 749 today).
2. Edit `include/exchange/common/rest.hpp` and `docs/agent-add-exchange.md` as *The change* says.
3. Build each tree and run its full suite. The header is included by every unit that includes an adapter's REST header, so each
   tree compiles most of its units again:
   - `debug-macos-arm64`;
   - `bench-macos-arm64` (Debug, with the benchmarks and the clang-tidy gate, as `clang-tidy.yml` builds), with every `clang_tidy_`
     test, because no subset of the units is the set that sees the header;
   - then, never alongside a Mac build, `release-`, `asan-` and `tsan-linux-arm64` in `ubuntu-dev` with GCC 13, with CI's sanitizer
     options.
4. Run the scratch harness of the *Problem* again on the edited checkout.
5. Read the diff of both files, commit them by path, `git fetch`, push. The commit is `refactor!:` with a `BREAKING CHANGE:` footer
   that names both templates and what a request derives from instead, and `See #76.` (no closing keyword: the issue is closed by
   hand in Step 2).

Tests: none written or changed (D2).

**Done when:**
- `git grep -E 'struct Typed(Public|Private)Request' -- include/exchange/common` finds nothing (the header's comment still names
  the adapters' templates), and `git grep 'rest::Typed'` finds nothing outside `docs/plans/`;
- every suite passes, each with the number of tests it had before the edit;
- the gate reports nothing in `bench-macos-arm64`;
- the harness again compiles 8 units and is refused 24 times with the one error;
- the commit is pushed.

### Step 2: the record

1. Write the Outcome below, and the status line.
2. Change the status line of plan readme-snippets-and-venue-sections, which says that #76 is open, to say that it is closed.
3. Run `ctest --preset debug-macos-arm64` before pushing, as in Step 0.
4. Post a closing comment on #76 (audited): what was removed, what a caller sees, the release (D1), and the issue of D3. Then close
   #76 by hand.

**Done when:** the commit is pushed and #76 is closed.

## Self-review

- **A caller that derives from them breaks,** by design, and is told by no deprecation release first. Nothing in the library takes
  a type that derives from them, so such a caller gets nothing from them today. The footer of Step 1's commit and the notes of the
  release say what to derive from instead.
- **`main` carries a break under version 4.0.0** until the next release (D1's default). A release cut from `main` after Step 1 is
  v5.0.0, even for a one-line fix.
- **The comment's last sentence** (a client takes its own venue's requests and no other's) is measured for the 32 combinations
  above, with Apple clang only, and Step 1 measures it again. No test holds it: D3's issue.
- **An include that only the templates used.** They used `HttpRequest` and nothing else, and what is left uses each of the five
  headers that `rest.hpp` includes (`<cstdint>` for `HttpRequest::Method`, `<map>` and `<string>` for `HttpRequest`, `<optional>`
  and `<vector>` for `RestResponse<T>`). The clang-tidy gate of Step 1 reads the header through every unit.
- **Plan generic-rest-client** (deferred) selects on "the existing `PublicRequest`/`PrivateRequest`", which are the adapters', and
  names neither template. It loses nothing.
- **GCC.** Only Apple clang compiled the measurements. Step 1 builds the three Linux trees with GCC 13; the release that carries
  this builds with GCC 15.2, as the recipe says.
- **Five trees compile most of their units again.** That is the time of the step, and a Linux build never runs alongside a Mac one.
- **`CLAUDE.md` does not change.** It names neither template, and the rule that an adapter never edits `common/` stands.
- **This plan names no plan path that does not exist,** because `test_plan_docs` reads every file for one.
- **Another session's files** may be in the checkout: each commit is by path, after reading the diff of each file. The untracked
  `.DS_Store` is not this plan's.

## Not here

- The check of D3: #90.
- `std::enable_if_t` in the clients' `execute` overloads, which a `requires` clause would say in C++23: a pattern of its own, in
  four adapters.
- #88 and #72, the other two issues of the milestone.

## Outcome

**Step 0** (`9a939db`). The plan is committed and pushed. The push changes documentation only and starts no CI run, so
`debug-macos-arm64` was built first (it compiled nothing) and its suite run: 749 of 749. #76 has a comment with this plan's path,
what it changes and why the other two ways out were not taken. The issue of D3 is
[#90](https://github.com/tomlin256/cryptocogs/issues/90), with the labels D3 names and no milestone, both read back with
`gh issue view`. Each text was audited before it was posted.

**Step 1** (`18fe511`). Before the edit the five checkpoint trees had 749, 869, 749, 752 and 751 tests, in the order of the table.
After it each was built and its whole suite run:

| Tree | Units compiled | Warnings | Suite |
|---|---|---|---|
| `debug-macos-arm64` | 67 | 0 | 749/749 |
| `bench-macos-arm64` | 69 | 0 | 869/869 |
| `release-linux-arm64` | 67 | 0 | 749/749 |
| `asan-linux-arm64` | 67 | 0 | 752/752 |
| `tsan-linux-arm64` | 67 | 0 | 751/751 |

`bench-macos-arm64`'s 869 are the 749 that the debug tree has and the 120 of the clang-tidy gate, run as two `ctest` calls, the
gate at `-j8`. The gate reports nothing, and its three canary tests pass. The Linux trees were built with GCC 13.3 at `-j4`, after
the Mac ones and never alongside them, and the sanitizer trees ran with CI's options.

The harness of the *Problem*, run again on the edited checkout, compiles the 8 units of a client's own venue and is refused the
other 24 with the one error. `git grep -E 'struct Typed(Public|Private)Request' -- include/exchange/common` finds nothing, and
`git grep 'rest::Typed'` finds nothing outside `docs/plans/`.

One addition to *The change*: the playbook's paragraph also says what the header's comment says, that a client takes its own
venue's requests and no other's. Nothing else deviated from the plan.

CI on `18fe511`: both workflows green, with no annotation and no failed step. `CMake on a single platform` (run `46509187490`,
GCC 15.2 on x86_64) passes 749 of 749 with no warning in its log; the one step it skipped runs only when the dependency cache
misses. `clang-tidy` (run `46509187588`, LLVM 23.1.7) passes the 120 tests of its gate. The second finished after Step 2's record
was pushed, and a later commit put its result here.

**Step 2.** This record. Plan readme-snippets-and-venue-sections's status line now says that #76 is closed, and #76 was closed by
hand after its closing comment.
