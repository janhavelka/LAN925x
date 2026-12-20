# LAN925x engineering instructions

This is the project guidance for the entire tree. CLAUDE.md imports it.
Read [README.md](README.md), [decisions](docs/decisions.md) and the
[ownership contract](docs/architecture.md) first. Use
[START_HERE.md](START_HERE.md) for numbered implementation work.

## Scope and evidence

- Keep the C++17 core portable. Expose no mandatory SDK, stack, application
  types, heap policy, global bus, task, CLI, logging or pin assignments.
  The caller owns bus serialization, time, buffers, scheduling and reset.
- Preserve explicit model, revision, PDI and board configuration. Treat
  unknown combinations as unsupported. Never infer the access mode from
  package shape, a family name or an all-ones register.
- Keep source notes with register, timing and side-effect changes. Verify
  primary tables in the [index](docs/reference/README.md), including edition,
  page and pin mux. Use manufacturer specifications to verify external examples.
- Check every range before forming an end address. Use explicit byte order,
  monotonic deadlines, finite polling and partial-operation status. Preserve
  possible hardware effects after timeouts. Do not retry side effects blindly.
- Centralize wire framing and register semantics. Extend an existing path
  with a tested difference before adding another path. A common PDI does
  not guarantee identical wire commands.
- Leave device profiles, ESI, object dictionary, PDO semantics and permissions
  with the application and its chosen stack. Any stack adapter stays optional.
- Separate simulation, host verification, firmware build, physical evidence,
  interoperability and conformance. Claim only what the recorded test proves.
  Bench work needs an identified, authorized fixture and declared limits.

## Workflow

1. Inspect status, branch, remote, HEAD and upstream when available. Preserve
   concurrent edits. Follow the active work branch. Use main for normal
   version-zero development unless directed otherwise. Keep one implementation
   sequence on that branch. Sibling repositories are read-only references.
2. In AgentCore the runner handles synchronization, staging, commits and pushes.
   In manual work the lead integrates changes within the task's authorization.
   Assign disjoint writes to parallel workers. Check for remote changes and
   fast-forward safely. Never discard work or rewrite shared history.
3. Review [CONTRIBUTING.md](CONTRIBUTING.md) and actual CI commands. Run
   affected checks plus `python3 scripts/check_repository.py` and
   `git diff --check`. Test changes to behavior, examples and packaging.
   Inspect any staged changes with `git diff --cached --check` as well.
4. For substantial changes verify CI against the published revision. Preserve
   required checks. Record any unavailable tests. Do not report a previous
   green revision as evidence for the current one. Avoid redundant dispatch.
5. Keep coherent changes, tests and docs together. Check the upstream commit
   after publishing. Creating tags, releases or external package publications
   needs separate scope. Keep commit and pull request messages focused on the
   work and human contributors. Omit AI trailers, signatures and session URLs.

## Public material

Keep private product code, customer data, credentials, local caches, proprietary
stack generators, raw bench traces and restricted standards out of this project.
Pin outside examples and audit terms before using dependencies. Keep builds
offline by default. The separate PDF cache is opt-in. Avoid auto-installing
system toolchains or changing global ESP-IDF/PlatformIO environments.
