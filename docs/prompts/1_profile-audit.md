# 1 — Verify silicon profiles and host interfaces

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Pin the exact LAN9252, LAN9253 and LAN9254 revisions and intended SPI modes. Keep the existing size calculators usable offline.

## Source audit

Compare the [source index](../reference/README.md), [device table](../device-support.md) and [peer libraries](../ecosystem.md) against the original data sheets, errata and AN3621.

## Complete implementation work

Map identity, reset, register windows, timing and side effects to sections and test vectors. Separate board declarations from readable facts. Record which sibling conventions fit this driver.

## Verification and exit criteria

Trace each capability to a source. Flag ambiguous IDs and unsupported modes individually. Run the existing host example and tests.

## Documentation and delegation

Link a reviewed profile matrix with explicit gaps. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `profile-matrix`.
