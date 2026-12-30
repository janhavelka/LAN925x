# Case 66 — Capture the read-only probe on the wire

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [65](94_case-65-fixture-admission.md)

## Source audit

[LAN9252 example](../reference/boards.md#lan9252-spi-board),
[cold start](../spi.md#cold-start-and-register-spaces) and
[pin timing](../spi.md#pin-and-register-timing).

## Fixture and procedure

Use the bring-up app from [prompt 7](../reports/prompt_7.md). Start with LAN9252 and
`0x80`. Repeat on each other part as its own profile. Observe cold power,
reset exit, first CS, BYTE_TEST, READY and ID_REV. Compare READ at 20 MHz with
FASTREAD at 40 MHz inside board and instruction limits. Judge a rate by its
measured sampling margin. A successful probe is not enough. Run one capture
with injected task and interrupt load.

## Acceptance tests

Measure SCK, duty, CS setup, hold and high time, dummy count, MISO margin and
total latency. Match each transfer to a host test vector. Include a repeat
after reset and a rejected configuration with no edges. A rate without margin
stays unqualified. No core writes.

## Review and checkpoint

Recalculate the pin margins with uncertainty and separate requested from
measured frequency.

Record `wire-timing` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
