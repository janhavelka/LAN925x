# 1 — Verify silicon profiles and host interfaces

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Pin the exact LAN9252, LAN9253 and LAN9254 revisions and intended SPI modes. Keep the existing size calculators usable offline.

## Source audit

Compare the [source index](../reference/README.md), [device table](../device-support.md) and [peer libraries](../ecosystem.md) against the original data sheets, errata and AN3621.
Review the [open findings](../README.md#findings-to-resolve). Distinguish a
data sheet edition from an identified silicon revision. Treat register
counts, pin routing and supported address ranges as separate checks.

## Complete implementation work

Map identity, reset, register windows, timing and side effects to sections and test vectors. Separate board declarations from readable facts. Start with the [foundation comparison](../library-comparison.md) and verify the proposed boundaries against the selected profiles.

## Verification and exit criteria

Trace each capability to a source. Flag ambiguous IDs and unsupported modes individually. Run the existing host example and tests.

## Documentation and delegation

Link a reviewed profile matrix with explicit gaps. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `profile-matrix`.
