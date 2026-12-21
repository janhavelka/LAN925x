# 53 — Model dual, quad and SQI transfers on a test fixture

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [4](4_host-framing.md), [45](45_fixture-cases.md)

## Source audit

[Instructions](../spi.md#instructions) and [data sheets](../reference/README.md), LAN9252 §10 and LAN9253/54 §9. Check each opcode and lane combination by part.

## Implementation and limits

Add test-only lane vectors and a bounded fixture case. Describe command,
address, dummy, turnaround and payload phases for documented 1-1-2, 1-2-2,
1-1-4, 1-4-4 and 4-4-4 paths. Check the address phase in SDIOR, SDADW, SQIOR and
SQADW. Include length and initial dummy widths on 53/54. Include mode entry,
exit, reset, auto address behavior, timing configuration and line ownership.
Gate disputed SETCFG behavior per revision. Keep these out of the four-wire API.

## Acceptance tests

Compare independent pin samples against each phase. Inject contention, a lost
mode change, extra dummy clocks, a swapped address width, wrong nibble order and
a reset between commands. Invalidate mode and require known recovery. Reject
illegal lane, PDI and frequency combinations with no edges.

## Review and checkpoint

Reconstruct one read and one write manually from the timing figures. Check
direction changes at half-clock boundaries.

Record `lane-vectors` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
