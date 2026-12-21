# 58 — Admit one isolated board and its measurement limits

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [48](48_fixture-runner.md)

## Source audit

[Fixture selection](../reference/boards.md#selecting-a-fixture), [circuit checklist](../hardware.md#circuit-checklist), [errata](../hardware.md#documentation-conflicts-and-errata) and actual schematic and assembly.

## Fixture and procedure

Before connecting, establish authorization, exact case limits, inhibited loads,
supply isolation, probe loading, reference ground and independent recovery.
Identify device and silicon revision by markings, order codes and errata.
Establish the memory image independently. Check power sources, jumper positions,
competing hosts, strap loading, mux conflicts, signal direction and drive.
Require an identified adapter and matching software evidence before driving its
bus.

## Acceptance tests

Dry-run the admission record with one unknown field and one conflicting pin.
Both must block. With permission measure rails, clock startup, reset width,
sampled straps and bus idle state. Compare actual levels and timing to declared
limits. No discovery transactions. Record the instrument uncertainty.

## Review and checkpoint

Review the proposed pin map against the assembled board and repeat the check
with the debugger attached if it will be used.

Record `fixture-record` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
