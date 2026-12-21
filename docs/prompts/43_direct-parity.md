# 43 — Verify the enabled direct subset across consumers

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [22](22_al-events.md), [23](23_watchdogs.md), [25](25_sync-pulses.md), [26](26_edge-capture.md), [38](38_diagnostics.md), [42](42_direct-images.md)

## Source audit

[Direct-mode limits](../spi.md#direct-timing) and [event ownership](../reference/events-and-clocks.md#who-acknowledges-each-al-event).

## Implementation and limits

Replay the same public field, image, mailbox, interrupt and time operations on
`0x80` and `0x82`. Use the shared approved core and image region below `0x2000`
and the correct system register window for each PDI. Compare logical results and
effects, including failures. Cover direct-only ranges independently and maintain
an explicit disabled-feature list. Keep the compatibility test path runnable on
its own.

## Acceptance tests

Run both larger models with differing status bytes, partial final writes,
pending interrupts and a failed timestamp half. Confirm rejection on 52 and no
call to an indirect port on 53/54 direct maps. Record enabled instruction, wait
strategy, rate, exclusions and assumptions. Host parity cannot establish
electrical timing. No enabled core path means `BLOCKED`.

## Review and checkpoint

Audit the equivalence domain and look for a common implementation bug that both
paths would share.

Record `direct-evidence` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
