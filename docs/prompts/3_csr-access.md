# 3 — Implement indirect EtherCAT register access

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Add bounded core register reads and writes in the LAN9252-compatible SPI mode.

## Source audit

Check [SPI rules](../spi.md) and each part’s EtherCAT CSR command and data registers, permitted lengths and alignments.
Compare the [CSR vectors](../reference/registers.md#indirect-core-registers)
and [acknowledgement rules](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Complete implementation work

Keep host and EtherCAT core address spaces distinct. After the host probe, allow only the indirect read commands needed for [configuration validation](../spi.md#cold-start-and-register-spaces). Confirm PDI Control, resources and EEPROM status before general access. Validate requests before I/O, serialize data and command transfers, bound busy polls and retain uncertainty after a write fault. Handle side-effect registers explicitly.

## Verification and exit criteria

Compare command bytes for each supported width. Reject a three-byte CSR width and invalid crossings without traffic. Inject a wrong loaded PDI, resource mismatch, busy, transfer failures, resets and lost write completion. Verify no blind retries or image access after failed validation.
Simulate [AN1995's interrupted register read](../reference/implementations.md#stack-boundaries)
and verify that a second caller cannot replace an outstanding result.

## Documentation and delegation

Record register coverage and access exclusions. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `indirect-csr`.
