# 60 — Verify the fitted image and compatible core on a live board

Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [59](59_wire-capture.md)

## Source audit

[Readback map](../hardware.md#eeprom-and-initial-configuration) and [identity fields](../reference/registers.md#identify-the-silicon-and-the-loaded-image).

## Fixture and procedure

Compare a complete independently read external EEPROM with the declared image
and check protection. Use the bounded compatibility recipe to confirm configured
PDI, EEPROM status, DL operational indication, ESC identity and resources.
Verify known passive host and ESC values. Inspect the access commands and busy
polling separately from the returned bytes. Never provision during this test.

## Acceptance tests

Repeat across cold and warm starts. Deliberately supply an incorrect expected
identity to the verifier, keeping the approved bus configuration fixed. Check
refusal before image access. Only exercise the optional EEPROM read with stage
28 evidence and explicit ownership. Otherwise mark that path unavailable.
Confirm no writes to the memory.

## Review and checkpoint

Cross-check word and byte offsets independently. State exactly what was
confirmed by the chip and by the external reader.

Record `startup-capture` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
