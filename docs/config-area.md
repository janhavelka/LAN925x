# Check an ESC configuration offline

Set `LAN925X_ENABLE_CONFIG_AREA=ON` in CMake or compile the library and
client with `LAN925X_ENABLE_CONFIG_AREA=1`. The default build omits the
[API](../include/LAN925x/ConfigArea.h). It works on 16 bytes from the
start of an external EEPROM image. No clock, bus, EEPROM access or stack
is involved. Keep identity, mailbox settings, categories, PDOs, ESI and
file formats with the application.

Start with an independently declared part and PDI. For example, the
following checks a synthetic four-wire compatibility configuration.

```cpp
#include <LAN925x/LAN925x.h>

bool checkImage(const lan925x::ConfigImage& readback) {
    using namespace lan925x;
    ConfigArea expected;
    expected.enhancedLinkAll = true;
    expected.pdiConfig = MicrochipSpiConfig{};
    return compareConfigArea(Device::Lan9252, 0x80, expected, readback).ok();
}
```

- `encodeConfigArea(device, pdi, fields, image)` checks the field ranges and
  layout and computes the checksum. `decodeConfigArea(device, pdi, image, fields)`
  also checks byte 0 against the declaration. Both leave the destination
  unchanged on failure. Never infer the board profile from an image.
- `compareConfigArea` encodes the expectation first. For a valid expectation
  `differences[i]` gives every changed bit in byte i, including the checksum
  and bits ignored by the device. A valid but unequal image gives `Different`.
  Check `status` before using `hasHost`. With a matching selection,
  inspect `reserved` by byte and compare `expectedCrc` to byte 14 even when
  a reserved field takes precedence over `BadChecksum`.
- Check straps, actual routing and electrical constraints separately.
  Three-port mode requires SPI. Only SPI with GPIO routes GPIO pairs.
  These words cannot establish a silicon revision, qualify a pin or
  authorize traffic. Follow the [board checks](hardware.md#eeprom-and-initial-configuration)
  and perform startup independently.

## Byte and bit audit

Page triples refer to [Microchip](reference/README.md) DS00001909A,
DS00003421B and DS00003422B in that order. Compare table 12-3 pp. 201–202
and table 11-4 pp. 268–269 and 289–290 with the individual registers below.
Each word starts with its low byte. Unassigned fields must be zero.

| Word | Interpretation | Register pages |
| --- | --- | --- |
| 0 | Low byte selects PDI at 0140. In 0141 bit 0 mirrors AL control into status, bit 1 enables enhanced link on all ports, bits 6–4 select ports 2–0 and bit 7 is reserved. Set bit 0 for digital I/O and normally clear it with a host. | 242–243 / 311–312 / 332–333 |
| 1 | Low byte selects mode-specific controls at 0150. In 0151 the low nibble controls channel 0, the high controls channel 1. Within each, bit 3 maps SYNC to AL events, bit 2 selects SYNC output over LATCH input. Drive codes 0–3 select push-pull low, open drain low, push-pull high and open source high. | 245–247 / 314–317 / 335–338 |
| 2 | All 16 bits at 0982 give 10 ns ticks. Zero holds SYNC for status acknowledgement. | 284 / 355 / 377 |
| 3 | Both bytes at 0152 depend on the selected interface. | 248–250 / 318–320 / 339–342 |
| 4 | All 16 bits of station alias at 0012. | 231 / 301 / 322 |
| 5 | ASIC 0142 bit 15 also feeds 0510 bit 2 for MI link detection. Bit 7 enables MI writes to PHY register 9. On 53/54 bit 14 enables ERRLED and bit 6 selects STATE_RUNLED. | 244, 264–265 / 313, 335–336 / 334, 357–358 |
| 6 | Reserved 0144. | 244 / 313 / 334 |
| 7 | CRC-8 in byte 14. The codec requires zero in byte 15 as a conservative image rule. | [Checksum evidence](reports/prompt_42.md) |

Keep `unloadedClockBits` zero in new images. It preserves 0141 bits 3 and
2 in place for exact comparisons. EEPROM cannot program the LATCH and
SYNC units through those bits. The checksum still covers them. On 52
p. 244 the printed reserved range overlaps bit 7. Its individual field
and table 12-3 agree on enabling MI register 9 writes.

Use a cold start to check the alias, enhanced link and MI link settings.
The MI chapters (204 / 272 / 293) also mention reset, but the register
notes specify first load after power-on. A manual reload cannot establish
that these settings changed.

`configCrc` starts at FFh, processes bytes 0–13 most significant bit
first with polynomial 07h and returns the remainder without inversion.
The data sheets flag an error without specifying the algorithm.
The [pinned image review](reports/prompt_42.md) supplies the rule.
A correct checksum can coexist with invalid settings. The CDh vector
sets bit 7 of the Microchip SPI configuration byte.

### PDI layouts

Use the [startup names](../src/StartupRecipe.cpp) and the PDI tables on
pp. 296 / 368 / 390–391. Zero is unloaded. All parts accept 04h, 80h
and 88h–8Dh. LAN9253/54 add 05h, 82h and 90h–95h. LAN9254 alone adds
8Eh–8Fh and 96h–97h.

| PDI | 0150, from high bit to low | 0152, from high bit to low |
| --- | --- | --- |
| 04h | Output selector 7–6, input selector 5–4, defer reset 3, bidirectional 2, watchdog on OUTVALID 1, active low 0 | Pair directions, upper byte reserved on 52/53 |
| 80h and 82h | No SPI fields on 52. On 53/54 bit 2 enables event/status output, bits 1 and 0 select active high and open drain for WAIT_ACK. | Upper byte selects open drain, lower selects outputs, one bit per GPIO pair |
| 05h | Late data sample 5, active-high select 4, SPI mode 1–0 | Same GPIO layout, see 53 p. 267 and 54 p. 288 |
| HBI | Qualify ALE with CS 7, direction/enable 6, active-high CS 5, invert RD or direction 4, active-high WR or enable 3, active-high ALE 2. Only 53/54 define WAIT_ACK polarity and driver at 1–0. | No fields on 52. On 53/54 active-high byte enables 2, non-posted write 1 and delayed read acknowledgement 0. Bit 2 excluded for indexed addressing. |

HBI codes in each bank alternate 8 and 16 bits, starting with one-phase
multiplexed, then two-phase multiplexed, indexed and finally demultiplexed.
The 90h bank is direct. Preserve defined fields even where a signal is
inactive. ALE qualification needs multiplexing. With direction/enable
selected, bit 4 set means high selects write. The extended HBI timing
fields apply to direct accesses. Use the write-cycle description on
53/54 p. 78 for non-posted writes. The register entry mentions a read
cycle in that row. Byte enables apply to direct 16-bit cycles with
external BE pins. WAIT_ACK stays inactive in compatibility mode. For
open drain use active low. Check pp. 69, 78–79, 266 / 287 and SPI
pp. 145 / 166.

For delayed read acknowledgement (0152 bit 0), section 8.4.3.2 mentions
a 15 ns delay. The timing tables specify 15 ns of data setup before
acknowledgement and add **20 ns** to the listed RD or ENB to WAIT_ACK
limits. Use the table allowance pending [parallel capture](prompts/94_case-81-parallel-capture.md).
See notes 13 and 37 on 53 pp. 122 and 134 and 54 pp. 133 and 144,
plus note 49 on 54 p. 155.

## Digital I/O and pin map

PDI 04h has **no host interface**. Each set bit n of `outputPairs`
drives both signals 2n and 2n+1. Clear the entire mask for bidirectional
operation. On 52 the direction setting is ignored (p. 245) but the
individual direction bits are reserved in this mode (p. 248).
External drivers must release DIGIO before the ESC drives output data.
The external circuit latches the output, then the ESC releases the pins
for input. Keep input events outside the output interval, including the
`tbidirdelay` margins on both sides of OUTVALID. See 52 section 12.4,
figures 12-2 through 12-4 (pp. 198–200) and 53/54 section 11.4,
figures 11-2 through 11-4 (pp. 263–266 / 284–287).

Output codes 0, 2 and 3 select frame end, SYNC0 and SYNC1. Code 1 is
reserved even with the watchdog override. OUTVALID normally signals
the selected update. In watchdog mode it signals WD_TRIG and the data
updates on that trigger. Watchdog expiry resets outputs immediately or
at the next output event. Input codes 0–3 select frame sampling,
LATCH_IN rising, SYNC0 and SYNC1. On 53/54 frame means start. On 52
p. 245 says end while p. 198 and figure 12-2 indicate start. Preserve
code 0 as `Frame` and measure the edge in [case 84](prompts/94_case-84-digital-capture.md).

`digitalPin(device, signal)` returns a package number or no value for
an invalid selection. Values below follow increasing DIGIO index within
each row. See table 3-1 on pp. 12–13 / 13–14 / 13–15 and 52 table 3-2
pp. 15–16. Verify against the fitted board.

| Signals | LAN9252 QFN or TQFP-EP and LAN9253 | LAN9254 |
| --- | --- | --- |
| DIGIO 0–7 | 36 39 40 49 23 22 21 16 | 49 52 53 62 30 29 28 20 |
| DIGIO 8–15 | 15 33 29 26 27 28 30 31 | 19 41 36 33 34 35 37 38 |
| DIGIO 16–23 | unavailable | 12 13 17 18 23 24 25 40 |
| DIGIO 24–31 | unavailable | 42 44 45 46 47 64 65 66 |
| SOF, EOF, LATCH_IN, OUTVALID | 12 13 19 50 | 14 15 26 63 |
| WD_STATE, WD_TRIG, OE_EXT | 17 35 25 | 21 48 32 |
| Shared SYNC0/LATCH0, SYNC1/LATCH1 | 34 18 | 43 22 |
| Alternate LATCH0, LATCH1 with SYNC output in digital mode | unavailable on 52, 10 44 on 53 | 10 57 |

The alternate pads follow table 11-1 on pp. 262 / 283 and the digital
column of table 3-1. In this mode LAN9254 pins 65 and 66 carry DIGIO30
and DIGIO31. LATCH_IN is separate from the timestamp inputs.
