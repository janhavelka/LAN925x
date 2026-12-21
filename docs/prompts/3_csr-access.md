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

Bind validation to the probe's instance and reset generation. Either run
discovery and validation under one owner and deadline or carry the
generation and recheck it before each command. A reset between them
closes access. `SpiProfile` cannot express the board configuration. Add a
separate validation declaration with an exact allowlist of offset, width,
mask and expected value. Cover PDI Control, DL Status, resource bytes,
EEPROM status including address size and emulation, and PDI Configuration
`0x0150` on 53/54 ([per-part checks](../reference/registers.md#address-spaces-and-readiness)).

Before the first write, define the shared operation result. Keep the
primary status and add independent invalidation, late return, possible
effect and cleanup observations. `ProbeResult` reports one status, so a
reset that coincides with a late return loses the lateness. Extend or wrap
it, then update its tests and the [host guide](../host-probe.md).
Limit CSR commands to core registers below `0x1000`. Images use the FIFOs
and [L925-D12](../decisions.md) governs process RAM.

## Verification and exit criteria

Compare command bytes for each supported width. Without traffic, reject
size fields other than 1, 2 and 4, a pair at an odd offset, an
unaligned DWORD and process RAM offsets. Inject a wrong loaded PDI, resource mismatch, busy, transfer failures, resets and lost write completion. Verify no blind retries or image access after failed validation.
Reset between the probe and the first command and between command and
DATA. Verify the closed gate issues no PRAM command or general write.
Simulate [AN1995's interrupted register read](../reference/implementations.md#stack-boundaries)
and verify that a second caller cannot replace an outstanding result.

## Documentation and delegation

Record register coverage and access exclusions. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `indirect-csr`.
