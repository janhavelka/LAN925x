# 5 — Verify direct SPI access on LAN9253 and LAN9254

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Offer a separate direct access path for explicitly configured LAN9253 and LAN9254 boards.

## Source audit

Trace AN3621 and the [SPI guide](../spi.md) to instruction-specific clocks, dummy cycles, register offsets and minimum access intervals.

## Complete implementation work

Gate direct access on confirmed configuration. Implement the supported opcodes with timing checks and the shared result contract. Keep LAN9252 and unsupported mode combinations blocked before traffic.

## Verification and exit criteria

Compare legal CSR and process data operations with the corresponding compatibility-mode results. Test timing boundaries, back-to-back operations, invalid windows and reset. Keep physical timing claims open.

## Documentation and delegation

Publish timing vectors, supported modes and scope exclusions. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `direct-access`.
