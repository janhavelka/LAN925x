# 51 — Validate and read direct-mapped registers

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [11](11_verify-compatibility.md), [12](12_field-access.md), [50](50_direct-timing.md)

## Source audit

[Direct access rules](../spi.md#direct-access-on-0x82) and
[loaded configuration](../reference/registers.md#address-spaces-and-readiness).

## Implementation and limits

Implement the read half of the core-access seam for the static FASTREAD
profile. Extend the startup recipe to accept `0x82` and run it through this
path, including DL Status and `0x0150`, with system registers in the upper
window. Reuse the controller state, generation, deadline and field rules.
Preserve optional early status independently. A profile that asks for WAIT_ACK
or a higher clock is refused with a precise reason until
[prompt 54](54_direct-rates.md).

Build option `LAN925X_ENABLE_DIRECT_SPI`, off by default.

## Acceptance tests

Compare the complete frames, length bytes, dummy bytes and alignment with
vectors made by hand. Inject a wrong PDI, wrong resources, late first data and
a reset between validation reads. Check `0x0064` against `0x3064`. A failure
never triggers an indirect command, a scan or a write.

## Review and checkpoint

Audit the first core access: it must not rely on any loaded control bit.

Record `direct-reads` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
