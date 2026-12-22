# 48 — Enter and leave low-power states

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [21](21_buffer-handoff.md), [22](22_host-irq.md), [30](30_phy-status.md), [39](39_standalone-checks.md)

## Source audit

[Clock and reset guidance](../hardware.md#oscillator-and-reset),
[cold wake behavior](../spi.md#cold-start-and-register-spaces) and chapter 6
of the [data sheets](../reference/README.md).

## Implementation and limits

Implement explicit requests for each documented mode and for EtherCAT core
disable. Write PM_MODE and PM_WAKE first and set PM_SLEEP_EN with a separate
write. ECAT_DIS takes effect after two consecutive writes of 1. Provide
general power-down per PHY through Basic Control. Leaving it resets that PHY.
D3 needs both PHYs in general power-down and has only a manual exit. On 53/54
it also stops the CLK_25 output, which another device may use.

The host interface does not work in a low-power state. Permit only a BYTE_TEST
read, which wakes the chip and is itself ignored (52 p. 46, 53 p. 55). Until
READY allow only HW_CFG, PMT_CTRL, BYTE_TEST and RESET_CTL. Record the
conflict between wake by SPI access and the statement that external pin
activity has no effect. After wake, close the controller and require a new
startup, polled within the documented 2 ms. Power rails and policy stay with
the caller.

Build option `LAN925X_ENABLE_POWER`, off by default.

## Acceptance tests

Check an unsupported mode, a busy FIFO, PHYs still up before D3, a lost sleep
reply, a single ECAT_DIS write, an ignored first CS after wake and a device
that never returns READY. Verify no speculative access while asleep and no
automatic sleep.

## Review and checkpoint

Check which registers survive each mode and compare the entry order with each
edition.

Record `power-states` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
