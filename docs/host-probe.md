# Read-only SPI host identification

Start with LAN9252, **external configuration EEPROM**, Microchip SPI
`0x80` and a dedicated four-wire port. Compare a 20 MHz reference with
40 MHz FASTREAD on a board whose routing permits those clocks. This is
the first three steps of the [startup sequence](spi.md#cold-start-and-register-spaces).
Success means one part and revision responded in one reset generation.
The loaded PDI, EEPROM contents, core resources and process data remain
unverified.

## Profile matrix

| Declared part | PDI | BYTE_TEST → HW_CFG → ID_REV | Expected ID high half | Core route after separate validation |
| --- | --- | --- | --- | --- |
| LAN9252 | `0x80` | `0064 → 0074 → 0050` | `9252` | Indirect only |
| LAN9253 | `0x80` | `0064 → 0074 → 0050` | `9253` | Indirect |
| LAN9254 | `0x80` | `0064 → 0074 → 0050` | `9254` | Indirect |
| LAN9253 | `0x82` | `3064 → 3074 → 3050` | `9253` | Direct timing still open |
| LAN9254 | `0x82` | `3064 → 3074 → 3050` | `9254` | Direct timing still open |

**Revision policy for every row.** The product explicitly selects a single
expected 16-bit `ID_REV` low half for its identified hardware. An omitted
value, `FFFF`, unknown model, unsupported PDI or limit violation prevents
traffic. Any mismatch fails the probe. Never derive the expected revision
from the reply itself. There is no built-in production revision list and
no board-qualified revision. Tests use synthetic revision `1234`. Check
the actual part marking, [errata and pin mux](hardware.md#documentation-conflicts-and-errata)
and [identity fields](reference/registers.md#identify-the-silicon-and-the-loaded-image)
when adding a board. A profile matching the host can still describe the
wrong EEPROM or circuitry.

Require SPI mode 0 or 3, MSB first, separate MOSI and MISO, active-low
manual or continuous hardware CS, a known actual SCK frequency and a
board-specific ceiling. The caller must establish external EEPROM startup,
reset dummy counts and no outstanding write before declaring
`externalEepromDefaults`. Keep SQI, `0x05`, emulation, changed dummy counts,
LAN9252 direct mode and fallback scans outside this operation. Recheck
[reset and strap conditions](hardware.md) after every invalidation.

## Calling the library

```cpp
#include <LAN925x/HostProbe.h>

lan925x::ProbeResult identify(lan925x::SpiPort port, std::uint16_t revision,
                              std::uint32_t actualHz, std::uint32_t boardHz,
                              bool externalDefaults, std::int64_t deadlineUs) {
    using namespace lan925x;
    const SpiProfile profile{Device::Lan9252, SpiPdi::Compatibility,
                             revision, 0, actualHz, boardHz, externalDefaults};
    return probeHost(profile, port, deadlineUs, 3);
}
```

- `hostReadBytes(profile)` returns zero for an unsupported declaration.
  The port must accept that many bytes in each direction in one call.
- `observe(context)` samples nonnegative monotonic microseconds and the
  reset generation coherently. Change the generation on any reset or
  invalidation. Do not wrap it during an operation. The caller protects
  the whole operation from competing access and discards stale results.
- `exchange(context, tx, rx, bytes, deadlineUs)` owns one complete CS session.
  Include acquisition, setup, full-duplex transfer, hold, release and idle
  time. Use only the requested byte range. Copy to adapter-owned storage
  when a controller reads past the final byte or needs aligned buffers.
  Never retain pointers or return with a pending hardware borrow. No hidden
  retries. Neither callback may throw.
- Report known TX and RX counts, native failure and separate cleanup failure.
  Return only after retiring the transfer. Failed release leaves the bus
  suspect. The caller must reconcile it before another request. A synchronous
  call cannot interrupt an unresponsive backend. Bound it separately.
- All callbacks use the same exclusive absolute deadline. The probe checks
  the minimum clocks for outstanding reads and prior attempts. The owner
  must reserve all non-wire costs. With a poll cap of three, at most seven
  exchanges run even if time stops. A cap of one can miss an ignored first
  transaction after wake.
- Check `matched()` before using the final word as an identity. On failure
  inspect `status`, `phase`, `address`, `attempts` and `lastTransfer`.
  Only a complete, timely word from the current attempt can appear in
  `value`. A timeout or reset can coincide with a native or cleanup error.
  Interrupted reads on 53/54 can change PDI error diagnostics even though
  the probe sends only read opcodes (DS00003421B p. 176, DS00003422B p. 197).
  The first BYTE_TEST cycle is also the documented manual wake from a
  low-power mode (§6.3.4.2, 52 p. 46, 53 p. 55). Host interfaces stay
  disabled until the EEPROM configuration loads (52 p. 41, 53 p. 369), so
  `ByteOrder` can also mean a blank or invalid image.

## Exact transcripts

For LAN9252 at 40 MHz with the synthetic revision, the [host tests](../tests/test_host_probe.cpp)
accept this exchange. Each row has its own CS assertion. Dashes denote
ignored MISO bytes. Payload words arrive low byte first.

| Phase | MOSI in hex | MISO in hex |
| --- | --- | --- |
| BYTE_TEST | `0B 00 64 00 00 00 00 00` | `-- -- -- -- 21 43 65 87` |
| HW_CFG | `0B 00 74 00 00 00 00 00` | `-- -- -- -- 04 00 00 08` |
| ID_REV | `0B 00 50 00 00 00 00 00` | `-- -- -- -- 34 12 52 92` |

For each row in the profile matrix substitute the low address byte for
`aa` and the high byte for `hh` below. Ignore all received bytes except
the final four. All counts use the [reset dummy configuration](spi.md#instructions).

| Part | Through 30 MHz, 7 bytes | Above 30 through 80 MHz |
| --- | --- | --- |
| 52 | `03 00 aa 00 00 00 00` | `0B 00 aa 00 00 00 00 00` |
| 53/54 | `03 hh aa 00 00 00 FF` | `0B hh aa 04 00 00 00 00 00` |

Wait for `87654321`, then bit 27 of HW_CFG. Reject an all-ones READY
or ID word. Poll only the current pre-ready register. Read ID once.
The [CSR read prompt](prompts/10_csr-read.md) must guard indirect read
commands separately. Keep the [direct core timing](spi.md#direct-timing)
and [register side effects](reference/register-catalog.md) distinct
from these upper-window system reads.
