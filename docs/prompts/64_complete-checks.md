# 64 — Verify the complete library with every optional function

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [41](41_arduino-console.md), [42](42_config-area.md), [43](43_eeprom-maintenance.md), [44](44_clock-controls.md), [46](46_phy-maintenance.md), [47](47_signal-quality.md), [49](49_wake-sources.md), [56](56_lane-port.md), [60](60_parallel-port.md), [62](62_eeprom-emulation.md), [63](63_emulation-modes.md)

## Source audit

The [chip inventory rules](COVERAGE.md#close-gaps-by-feature), the reports of
all optional prompts, the package lists and
[CI](../../.github/workflows/ci.yml).

## Implementation and limits

Repeat the acceptance check of [prompt 39](39_standalone-checks.md) for the
whole library. No inventory row that concerns host software may stay open.
Each row needs a tested operation, a tested refusal with its silicon reason,
or a measurement that only a bench prompt can deliver. Implement a small
missing operation here. Name a larger one with its exact source pages as a new
prompt.

Build with every option off, with every option on and with each option alone.
An option that needs another must fail to compile with a clear message.
Compare the default build with one that omits the optional source files and
show equal size and symbols for the core. Check both package extractions with
options enabled.

List every operation that is still bench-unverified, with the bench prompt
that decides and the question it answers. Update the README table of supported
functions. State host evidence and measurements separately.

## Acceptance tests

Run the complete host suite for each of these builds in Release, and once with
the sanitizers and every option on. Remove one optional operation together
with its case and show that the inventory check fails. Run the console script
against a host build with all options.

## Review and checkpoint

Act as a firmware author who enables one optional interface for the first
time. Report every step that needs knowledge from outside the public headers
and guides.

Record `complete-evidence` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
