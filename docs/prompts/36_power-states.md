# 36 — Control explicit power transitions and revalidate after wake

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [11](11_reset-recovery.md), [21](21_host-irq.md), [31](31_phy-status.md)

## Source audit

[Clock and reset guidance](../hardware.md#oscillator-and-reset), [cold wake behavior](../spi.md#cold-start-and-register-spaces) and chapter 6 in the [data sheets](../reference/README.md).

## Implementation and limits

Map supported power levels, prerequisites, wake sources and allowed accesses per
part. Implement explicit transition requests and status observations. Keep board
power rails, sequencing of other peripherals and choice of power policy outside.
Require a quiescent device and known wake mechanism. Invalidate access when
power becomes uncertain. Use fresh discovery after wake under a new bounded
operation.

## Acceptance tests

Check an unsupported transition, a scripted busy FIFO, missing wake route, a
lost sleep reply, ignored first CS after wake and a device that never returns
READY. Distinguish current state from a latched reason and isolate mixed clear
bits. Verify no speculative read while access is prohibited and no automatic
sleep.

## Review and checkpoint

Review the allowed-access table in each low-power state. Check which
configuration survives each transition.

Record `power-state` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
