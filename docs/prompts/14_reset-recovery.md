# 14 — Provide chip resets and one recovery table

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [11](11_verify-compatibility.md), [13](13_csr-write.md)

## Source audit

[Reset scopes](../reference/registers.md#reset-scopes),
[reset circuit](../hardware.md#oscillator-and-reset) and chapter 6 of each
data sheet (52 pp. 38–42, 53/54 pp. 46–50).

## Implementation and limits

Implement each documented reset as start and check calls. `0x0041` takes `52`,
`45`, `53` as three separate byte writes and resets the whole chip, relatches
straps except the clock straps on 53/54, reloads the EEPROM and drives RST#
low for at least 80 ms. A shared reset net can restart the MCU. Expect no CSR
completion after the last byte. Refuse `0x0040`, which belongs to the network.
For DIGITAL_RST and ETHERCAT_RST poll BYTE_TEST and then READY. For a PHY
reset poll its self-clearing bit. RESET_CTL also resets the PHY's NASR bits.
Report that straps are not sampled again. The soft reset in Basic Control
needs PHY management and belongs to [stage 45](45_phy-maintenance.md).

Close the controller before the first byte of a chip, core or digital reset.
Its own check call stays valid until it ends. The caller then advances the
generation and starts again. A PHY reset affects no other module and leaves
the controller open. Accept an owner notification for power loss, external
reset and bus loss. External reset pins, delays and power cycling stay with
the caller.

Write one recovery table in
[architecture.md](../architecture.md#driver-contract-for-later-stages). For
each open flag that can occur by now give the only calls still allowed, the
bounded action that clears it and when an external reset is mandatory.
[Stage 18](18_pram-engine.md) and [stage 21](21_buffer-handoff.md) add the
FIFO and buffer rows. Cover an MCU reboot while the ESC keeps running.

## Acceptance tests

Script every supported scope and refuse unsupported targets before CS. Inject
interruption at each sequence byte, an ignored wake transaction, recovery
timeout and a lost reset response. Prove one attempt, separate cleanup status
and no resumed operation after a reset. Walk each row of the recovery table
through public calls. Restart the host with a CSR command still busy. Test a
second controller that stays ready.

## Review and checkpoint

Check self-clearing behavior and strap sampling against table 6-1 of each
part.

Record `reset-recovery` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
