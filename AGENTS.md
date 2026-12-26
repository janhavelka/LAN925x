# LAN925x engineering and agent guidance

## Scope and entry

This file is the single source of instructions for the repository.
CLAUDE.md imports it. Read [README.md](README.md), the [decisions](docs/decisions.md),
[ownership contract](docs/architecture.md) and relevant sections of the
[engineering guide](docs/README.md) before editing. Follow parent project
preferences when present. For numbered work use [START_HERE.md](START_HERE.md)
and the [execution contract](docs/prompts/COMMON.md). Inspect the actual code,
tests, package inputs and reports before continuing a prompt.

Keep one portable C++17 library for LAN9252, LAN9253 and LAN9254. The
first integration target is four-wire Microchip SPI with an external
configuration EEPROM. Keep consumers, product-specific bindings and
other chip libraries read-only unless the user requests changes there.

## Git workflow

In AgentCore sessions the runner owns synchronization, staging, commits and
pushes. Workers leave reviewed changes in place and report the base,
tested diff and remaining checks.
In manual sessions the lead performs the following steps.

- Routine commits and synchronization are authorized for completed work.
  Before editing inspect status including staged changes, branch, remote,
  HEAD and upstream. Fetch and compare histories. Fast-forward when safe.
- Use `main` for normal version-zero development. Respect an existing
  directed branch. Keep the whole implementation sequence on that branch.
  Create branches or worktrees only on request.
- Assume concurrent changes. Give parallel workers disjoint files or
  read-only reviews when delegation is authorized. The lead owns shared
  contracts, integration and Git mutations. Never discard, stash or commit
  unrelated work to obtain a clean tree.
- After each coherent unit passes its checks, review the diff, stage only
  that unit's files or hunks, inspect the staged diff and run
  `git diff --cached --check`. Commit with a descriptive message and push
  to the configured upstream. Include related tests and documentation.
  A read-only review needs no empty commit.
- Fetch again and verify matching local and upstream commit IDs with
  zero ahead and behind. Reconcile ordinary incoming changes within scope,
  rerun affected checks and preserve shared history. Never force-push.
  If integration risks unrelated work, preserve the local result and report
  the exact conflict, commit and remaining action.
- Tags, releases, visibility changes and package publication need separate
  instructions. Keep checkpoint IDs in reports or the handoff without
  creating a series of commits just to document their own hashes.

## CI and local verification

**Hosted CI is deferred for the entire promptset.** This owner decision
applies to every runner, including AgentCore, Codex and Claude Code, and
to manual prompt work. It covers software and physical prompts, reviews,
resumes and promptset maintenance. It takes precedence over general CI
instructions here and in the parent project.

Run `python3 scripts/check_promptset.py --next` and follow the
[execution contract](docs/prompts/COMMON.md#commits-ci-and-unattended-runs).
Do not dispatch, inspect, poll or wait for hosted CI as part of this work.
No prompt needs post-push CI evidence. Keep local checks, reviews, commits,
pushes, automatic workflow triggers, hooks and required merge and release
checks in place. The lead verifies the final published revision separately
after the whole plan or on explicit request.

Read [CONTRIBUTING.md](CONTRIBUTING.md) and the [workflow](.github/workflows/ci.yml).
Run affected checks, `python3 scripts/check_repository.py`,
`python3 tests/test_repository.py` and `git diff --check`. On Windows use
`python` when appropriate. For numbered work update the ledger, report
and index together. Verify the next eligible prompt. Never mark missing
hardware, traces or prerequisites complete.

- Exercise behavior with registered CTest suites and a fake clock and
  transport. Keep assertions effective in Release. Test actual package
  extractions and their consumers when public files or build inputs change.
- Use pinned toolchains and existing wrappers. On Windows prefer
  `scripts\pio.cmd` and the side-by-side `C:\esp\idf.cmd` with the CI
  version and a short build directory. Never modify global ESP-IDF or
  PlatformIO settings or auto-install toolchains. Builds stay offline by
  default. Reference downloads are opt-in.
- Outside the deferred work, follow hosted CI for substantial behavior,
  API, integration, toolchain or workflow changes. Verify the exact published
  revision to terminal results. Use existing runs first. Dispatch only when
  needed. Small isolated edits need focused local checks. Fix confirmed
  failures at their cause and verify the resulting revision.
- For an authorized release verify CI for each release commit and the
  exact revision to tag, then check the tag run before publication.
  Report failures, corrections and unverified evidence.

## Engineering requirements

- Keep public headers self-contained. No mandatory SDK, stack, application
  types, heap policy, global bus, task, CLI, logging or pin assignments.
  The caller owns serialization, buffers, monotonic time, scheduling and reset.
- Require explicit device, revision, PDI, EEPROM and board timing declarations.
  Reject unknown combinations before I/O. Use actual clock frequency and
  the selected instruction's timing. Never infer a mode from a package,
  family name, floating bus or a successful byte-order test.
- Centralize register semantics and framing. Extend a shared path with a
  tested difference before adding another. Check ranges by subtraction
  before forming end addresses. Use explicit byte order and exact widths.
  Keep host, ESC and PHY offsets distinct. Treat destructive reads as effects.
- Bound callbacks, CS sessions, complete operations and recovery. Preserve
  native errors, known progress, possible side effects, late completion and
  cleanup failures. Never replay a side effect blindly. Invalidate affected
  state after reset or uncertain transfer. An ISR signals the bus owner.
- Keep ESI, device identity, object dictionary, PDO layout, freshness and
  command permissions with the application and its selected stack. An
  optional adapter must leave standalone use and disabled products intact.

## Sources and public distribution

Use the [primary source index](docs/reference/README.md). Check the edition,
page, relevant figure and pin mux for register, timing or side-effect changes.
Document conflicts and conservative limits. Outside libraries and issue
histories suggest failure cases. Independently verify the mechanism and
write original code, API names, documentation and tests from the device
contract. Keep outside research links pinned and separate from shipped code.
Do not import third-party code, generated stacks, tables, assets or test
fixtures by stripping attribution. Review terms and preserve any required
notices before accepting an external dependency.

Keep private product code and identifiers, customer data, credentials, PDF
caches, restricted standards and raw bench traces out of public commits.
Bench work requires an identified authorized fixture and declared limits.
Distinguish simulation, host verification, firmware build, physical evidence,
interoperability and conformance. Report actual checks, gaps, commits,
upstream status and relevant CI results.

## Standards and technical references

The owner authorizes agents to find, read and download standards and
specifications from the owner's accessible Google Drive, local files and
online sources without further approval. For internal project work, agents
may unpack, convert, OCR, annotate and compare copies and extract text,
tables, figures and technical facts. Preserve originals and follow source
terms. Keep restricted material and private links out of Git and uploads.

Verify the edition and amendments. Cite relevant clauses or tables in
original notes. Do not purchase material, bypass access controls or
redistribute restricted content. Record unavailable inputs and continue
independent work.

## Commit and pull request attribution

Credit human contributors for their work. Omit AI co-author trailers, AI-generated
signatures or sign-offs, generated-by footers, session links, and other AI
attribution from commit messages and pull request titles and descriptions.
