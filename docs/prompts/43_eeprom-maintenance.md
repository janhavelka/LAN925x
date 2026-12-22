# 43 — Write one EEPROM word and request a reload

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [14](14_reset-recovery.md), [28](28_eeprom-read.md), [39](39_standalone-checks.md)

## Source audit

[EEPROM access checks](../hardware.md#eeprom-and-initial-configuration),
[reload regression](../reference/issue-review.md#changes-verified-in-upstream-history)
and EEPROM controller tables on 52 pp. 260–263, 53 pp. 331–334 and 54 pp.
353–356.

## Implementation and limits

Add separately compiled operations for one word write (`010`) and reload
(`100`). The write enable `0x0502[0]` is read-only to the PDI and the tables
describe a PDI write right for emulation only. Implement the documented
command sequence, keep it off by default and mark it bench-unverified until
[prompt 76](76_eeprom-capture.md). A refusal by the chip is a valid result.

Require ownership, the caller's exact word address and expected old value.
Read before writing and verify after. Treat reload as a configuration change:
close the controller and require a new startup. A reload does not take over
station alias, enhanced link detection or MI link settings. The register notes
load them only once after a power-on reset, while the MI link chapter also
names other resets. No image, identity, page or restore logic.

Build option `LAN925X_ENABLE_EEPROM_WRITE`, off by default.

## Acceptance tests

Use the simulated EEPROM only. Reject the reserved command `011`. Test the two
valid data bytes against the wider read window, missing enable, wrong old
value, busy, lost acknowledgement, a write that took effect after a timeout
and a failed verification. Confirm that a default build contains neither
operation.

## Review and checkpoint

Review the supported commands per part and whether an ambiguous write can ever
be sent twice.

Record `eeprom-maintenance` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
