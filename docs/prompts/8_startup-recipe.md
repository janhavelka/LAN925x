# 8 — Define the closed startup validation recipe

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [1](1_profile-audit.md), [4](4_operation-result.md)

## Source audit

[Identity and resources](../reference/registers.md#address-spaces-and-readiness),
[EEPROM masks](../reference/registers.md#external-eeprom-status),
[Product ID straps](../reference/registers.md#product-id-strap-fields) and
[board straps](../hardware.md#eeprom-and-initial-configuration).

## Implementation and limits

Build an offline per-part recipe with fixed offsets, order, access widths,
mandatory masks and finite wait decisions. Extend the declaration separately
from `SpiProfile` with expected board values only. Include PDI Control, DL
Status, FMMU and SM counts, RAM size, external EEPROM status and addressing,
plus the 53/54 event and WAIT_ACK settings. Read ESC Configuration `0x0141`
and report device emulation in bit 0. This differs from EEPROM emulation.

Compare ESC Type, Revision and Build. From the Product ID require only chip
mode, EEPROM size and, on 53/54, the emulation straps. Report the other strap
bits. Declare the Product ID silicon revision and the `ID_REV` design revision
separately, because no source equates them.

For EEPROM status bound the wait while `0x8000` is set, then fail on a
remaining `0x1000`, `0x0800` or `0x0020`. Bits `0x6000` describe the last
command and can be left over from a master or an earlier host session. Report
them without failing startup. Exclude host processing policy and image tools.

Decode every documented value of PDI Control per part into a name, including
digital I/O `0x04`, the parallel bus modes, Beckhoff SPI `0x05` on 53/54 and
the unloaded default `0x00`. Accept only `0x80` here and report the name on a
mismatch. [Prompt 51](51_direct-reads.md), [prompt 58](58_parallel-legacy.md),
[prompt 59](59_parallel-direct.md) and [prompt 61](61_beckhoff-transport.md)
extend the recipe to their own values.

## Acceptance tests

Feed a valid `0x80` transcript for each model, then change each required bit
in isolation. Reject an absent expectation, conflicting declarations, wrong
resources and a 52 request for the 53/54 configuration byte. Exercise busy,
loading, checksum, address size and emulation faults. Accept a stale `0x2000`
and show it in the result. Missing checks never pass. Name `0x95` on 53 and 54
and `0x97` on 54 only. Reject `0x05`, `0x82` and `0x90–0x97` as undocumented
on 52. No port is needed.

## Review and checkpoint

Compare the fixed read list with each PDI column and test a valid EEPROM image
intended for the wrong controller.

Record `startup-recipe` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
