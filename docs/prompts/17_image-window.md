# 17 — Define the process RAM window and its partial spans

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [11](11_verify-compatibility.md), [16](16_mappings.md)

## Source audit

[Buffer lifecycle](../reference/process-data.md#open-and-close-a-buffer-exactly-once),
[FIFO conflict](../reference/registers.md#process-ram-limits),
[burst planner](../../include/LAN925x/FifoPlan.h) and the
[stack mailbox pattern](../architecture.md#consumer-contract).

## Implementation and limits

Validate a transfer declaration against one mapping token, direction, base,
single-image length, caller storage and access mode. Check silicon limits
first by subtraction, then ownership and frame capacity. Keep the default
`0x80` window at `0x1000–0x1FFF` on all parts. On 53 and 54 a build option
together with an explicit declaration extends it to `0x2FFF`. Their data
sheets contradict each other on that range ([D12](../decisions.md)), so mark
it bench-unverified until [prompt 68](68_ram-capture.md).

Define a window session. A span that starts at the first byte opens it.
Further spans ascend. Touching the last byte closes it. Another span at the
first byte starts a new session, also when the previous one never reached the
last byte. Stacks need this rule: they acknowledge a sent mailbox by writing
only its first byte and later write the next mailbox from that byte. A
whole-image call wraps the session. Report opened, possibly opened and closed
state. Allow gaps inside the window, since the stack may skip unused bytes.
Provide a separate scratch declaration for RAM without a manager. No traffic
in this prompt and no inferred PDO layout.

The option for the extended window is `LAN925X_ENABLE_UPPER_FIFO_WINDOW`.

## Acceptance tests

Accept a four-byte scratch span at `0x1FFC` and reject five bytes. Reject zero
length, overflow, a span that starts behind the last one anywhere except at
the first byte, the other direction, a revoked token, a triple-buffer
allocation passed as one image and any cross-manager spill. Refuse a one-byte
buffered image and accept one byte as a span or scratch transfer. An 8 KiB
budget alone must never authorize the upper compatibility window. With the
option enabled test a span across `0x1FFF/0x2000`, the last DWORD at `0x2FFC`
and the refusal on 52.

## Review and checkpoint

Construct a legal RAM budget with an illegal transfer window and confirm zero
chip selects. Express header, payload, last byte, first-byte acknowledge and
the next full write as spans.

Record `image-window` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
