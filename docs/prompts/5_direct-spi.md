# 5 — Verify direct SPI access on LAN9253 and LAN9254

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Offer a separate direct access path for explicitly configured LAN9253 and LAN9254 boards.

## Source audit

Trace the data sheet §§9.2–9.3 and tables 9-1, 9-3 and 9-4 through the
[SPI guide](../spi.md) to instruction-specific clocks, dummy cycles and
minimum access intervals. AN3621 is a migration guide. Use its tables 3
and 7 only for the moved system offsets and PDI codes.
Check the [preliminary timing limits](../spi.md#direct-timing) against
first-byte readiness and posted writes. Compare [LAN9253 examples](../reference/implementations.md#lan9253-spi-modes)
without inferring LAN9254 support from the parallel bus.

## Complete implementation work

After host identification, run the stage 3 validation recipe, gate and result contract through approved direct reads, including DL Status and PDI Configuration `0x0150`, before general access. Implement the supported opcodes with timing checks and the shared result contract. Keep LAN9252 and unsupported mode combinations blocked before traffic.

Define the supported opcode, clock, dummy-count and wait-strategy matrix.
`SpiPort` exchanges one opaque CS session. A continuous direct READ at
reset dummy counts cannot meet the first-byte bound even at 20 MHz.
Either restrict to static framing whose clocks cover every interval or
extend the port with an explicit timing capability, such as WAIT_ACK
observation or in-command gaps, and record that API change. Choose safe
first validation reads before relying on a loaded WAIT_ACK setting.
Changing dummy counts needs SETCFG. Figure 9-2 labels fewer
configuration bytes than tables 9-1 and 9-3. Resolve that before
changing counts. Static framing at reset counts does not depend on it. Track pending
posted writes across commands and reject unsupported timing before CS.

## Verification and exit criteria

Use three acceptance groups. Compare logical data and effects with
compatibility mode only within the common authorized region below
`0x2000`. Test direct-only behavior from the specification, including
the `0x1FFF`/`0x2000` and `0x2FFF`/`0x3000` transitions. Keep features
that need captures disabled. Test the 127/128 length encoder offline
without enabling long reads. Test timing boundaries, back-to-back operations, invalid windows and reset. Keep physical timing claims open.
State the enabled subset in the report. If no core access path can be
enabled, record `BLOCKED` with the missing evidence.

## Documentation and delegation

Publish timing vectors, supported modes and scope exclusions. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `direct-access`.
