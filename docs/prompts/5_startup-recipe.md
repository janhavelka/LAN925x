# 5 — Define the closed startup validation recipe

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [1](1_profile-audit.md), [3](3_operation-result.md)

## Source audit

[Identity and resources](../reference/registers.md#address-spaces-and-readiness), [EEPROM masks](../reference/registers.md#external-eeprom-status) and [straps](../hardware.md#eeprom-and-initial-configuration).

## Implementation and limits

Build an offline per-part recipe with fixed offsets, order, access widths,
mandatory masks and finite wait decisions. Extend the declaration separately from
`SpiProfile` with expected board values only. Include PDI Control, DL Status,
FMMU and SM counts, RAM size, external EEPROM status and addressing, plus the
53/54 event and WAIT_ACK settings. Compare ESC Type, Revision, Build and the
documented Product ID part, revision and sampled strap fields against the
[identity table](../reference/registers.md#identify-the-silicon-and-the-loaded-image)
and declaration. A core match cannot identify a complete EEPROM image.
Exclude host processing policy and image generation tools.

## Acceptance tests

Feed a valid transcript for each model and PDI, then change each required bit in
isolation. Reject an absent expectation, conflicting declarations, a
caller-supplied mask or offset, wrong resources and a 52 request for the 53/54
configuration byte. Exercise busy, loading, checksum, missing acknowledgement,
address-size and emulation faults. Missing checks never pass. No port is needed.

## Review and checkpoint

Compare the fixed read list with each PDI column and test a valid EEPROM image
intended for the wrong controller.

Record `startup-recipe` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
