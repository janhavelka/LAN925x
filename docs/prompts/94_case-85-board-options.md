# Case 85 — Check port routing, media and test pins

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [65](94_case-65-fixture-admission.md)

## Source audit

[Straps and port assignments](../hardware.md#port-and-strap-review),
[medium constraints](../hardware.md#rails-and-ethernet), package checklists
and the boundary scan sections on 52 p. 305, 53 p. 379 and 54 p. 401.

## Fixture and procedure

Choose one topology per run: two-port copper, three-port with external MII,
LAN9252 fiber or a documented 53/54 transformerless link. Disable MI link
detection where the fiber mode requires it. With separate permission identify
the part by JTAG in its test mode. The listed IDs are `00101445h`, `002D1445h`
and `002E1445h`. Never convert a live product or bypass isolation.

## Acceptance tests

Correlate straps, link direction, reference clock, signal detect and
forwarding. Remove one link at a time and keep the other under observation
during reset and power loss. Check normal boot and EEPROM selection after the
scan equipment is disconnected. Topologies without a board stay open rows.

## Review and checkpoint

Confirm signal direction and connector labels from the traces. List pins that
must never be driven.

Record `board-options` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
