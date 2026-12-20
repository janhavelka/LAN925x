# 3 — Implement indirect EtherCAT register access

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Add bounded core register reads and writes in the LAN9252-compatible SPI mode.

## Source audit

Check [SPI rules](../spi.md) and each part’s EtherCAT CSR command and data registers, permitted lengths and alignments.

## Complete implementation work

Keep host and EtherCAT core address spaces distinct. Validate requests before I/O, serialize data and command transfers, bound busy polls and retain uncertainty after a write fault. Handle side-effect registers explicitly.

## Verification and exit criteria

Compare command bytes for each supported width. Reject invalid crossings without traffic. Inject busy, transfer failures, resets and lost write completion. Verify no blind retries.

## Documentation and delegation

Record register coverage and access exclusions. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `indirect-csr`.
