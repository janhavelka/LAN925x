# 54 — Raise the direct SPI rate with SETCFG, WAIT_ACK and longer frames

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [53](53_direct-parity.md)

## Source audit

[Direct timing](../spi.md#direct-timing), instruction tables 9-1 to 9-3 and
SETCFG on 53 pp. 142–148 and 54 pp. 163–169, and wait states and timing on 53
pp. 172–178 and 54 pp. 193–199.

## Implementation and limits

Add each improvement as its own option on top of the static profile, so that a
caller can use one without the others.

- **SETCFG.** Encode the instruction with its 39 data bytes and let the
  planner choose dummy counts for a declared clock. No instruction reads the
  settings back. After the write confirm them indirectly by reading BYTE_TEST
  and a known core register with the new framing. The defaults are expected
  after a chip reset, so forget the setting on every new generation and start
  with the default framing.
- **Longer payloads.** Use the two-byte length from 128 to 16,383 bytes. A
  port that cannot send the whole command must refuse it.
- **WAIT_ACK.** Add an optional port function that sends one command in
  segments while CS stays active and waits for WAIT_ACK between them. Bound
  that wait. Check the pin, polarity and drive against `0x0150`. A level seen
  between commands proves nothing, because CS release removes the drive.
- **Higher clocks.** Accept a clock only if the planner covers every internal
  wait through dummy bytes, WAIT_ACK or a pause.

Add segmented transfers with CS held, the WAIT_ACK input and commands above 64
bytes to the ESP32-S3 example port as an option. Keep the four-wire `SpiPort`
and the static profile unchanged.

Build option `LAN925X_ENABLE_DIRECT_RATES`, off by default.

## Acceptance tests

Test lengths 127, 128 and 16,383 and both sides of each timing limit at 14.75,
20, 40 and 80 MHz. Test the documented restriction on READ dummy counts.
Inject a lost SETCFG reply, a reset after it, WAIT_ACK stuck in either state
and a segment that ends late. After an uncertain SETCFG refuse further traffic
until the framing is confirmed again. Run the direct parity suite with each
option and with all of them. Build the example port with the pinned SDK, with
and without the option.

## Review and checkpoint

Rebuild one frame per option by hand from the figures. Check that no option
starts by default.

Record `direct-rates` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
