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

Bind validation to the probe's instance and reset generation. Keep
exclusive ownership from discovery through validation, under one absolute
startup deadline and the generation observed by the probe. Recheck time
and generation after every exchange and before reporting readiness. Reset,
invalidation, a bus fault or late completion closes access until fresh
discovery and validation pass. `ProbeResult` carries no generation or
instance, so it alone never proves readiness.

The driver owns a closed per-part validation recipe: offsets, widths,
mandatory masks and read order. Cover PDI Control, DL Status, resource
bytes, EEPROM status including address size and emulation, and PDI
Configuration `0x0150` on 53/54 ([per-part checks](../reference/registers.md#address-spaces-and-readiness)).
`SpiProfile` cannot express the board configuration. Add a separate
declaration of the board's expected values only, such as the PDI, EEPROM
address size and the 53/54 event output and WAIT_ACK bits. Reject
incomplete or contradictory declarations before traffic. Catalog metadata
does not authorize access. After validation permit only reviewed register
operations with a direction, field mask and owner. Keep acknowledging and
destructive reads, such as AL Control, with their owner.

Before the first write, define the shared operation result in a
self-contained public header reached through the umbrella header. Keep a
stable primary code that a consumer can map to its own status type. Add
the operation, phase, address space and address, known progress, native
and cleanup errors and independent invalidation, late return and possible
effect observations. Record them as each exchange returns. `ProbeResult`
reports one status, so a reset that coincides with a late return loses the
lateness. Extend the probe additively to fill the same observations, then
update its tests and the [host guide](../host-probe.md).

Own the shared system-register framing and minimum interval accounting,
including 45 ns from a system write to a dependent read, 50 ns from FIFO
data to its command register and 170 or 180 ns after an INT_STS write
([register timing](../spi.md#pin-and-register-timing)). Count time the bus
already provides. Never replace required dummy clocks with idle time.
Stages 4 and 6 extend this path.
Limit CSR commands to core registers below `0x1000`. Images use the FIFOs
and [L925-D12](../decisions.md) governs process RAM.

## Verification and exit criteria

Compare command bytes for each supported width. Without traffic, reject
size fields other than 1, 2 and 4, a pair at an odd offset, an
unaligned DWORD and process RAM offsets. Inject a wrong loaded PDI, resource mismatch, busy, transfer failures, resets and lost write completion. Verify no blind retries or image access after failed validation.
Reject a zero mask, a missing check, DL Status not operational, EEPROM
busy, loading, checksum, error, address size and emulation faults and
wrong 53/54 configuration bits.
Reset between the probe and the first command, between command and DATA
and during the final DATA transfer. Expire the deadline between phases.
Reject a match from another instance or an earlier generation even when
the generation numbers are equal. Verify the closed gate issues no PRAM
command or general write. Inject a reset that coincides with a late return
and verify both observations survive. Check the interval vectors.
Simulate [AN1995's interrupted register read](../reference/implementations.md#stack-boundaries)
and verify that a second caller cannot replace an outstanding result.

## Documentation and delegation

Record register coverage and access exclusions. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `indirect-csr`.
