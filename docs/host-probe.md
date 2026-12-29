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
| LAN9253 | `0x82` | `3064 → 3074 → 3050` | `9253` | [Optional direct FASTREAD](architecture.md#direct-startup) |
| LAN9254 | `0x82` | `3064 → 3074 → 3050` | `9254` | [Optional direct FASTREAD](architecture.md#direct-startup) |
| LAN9253 | `0x05` | `0140 → 3064 → 3074 → 3050` | `9253` | [Optional Beckhoff SPI](architecture.md#beckhoff-spi) |
| LAN9254 | `0x05` | `0140 → 3064 → 3074 → 3050` | `9254` | [Optional Beckhoff SPI](architecture.md#beckhoff-spi) |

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

Microchip SPI requires mode 0 or 3, MSB first, separate MOSI and MISO, active-low
manual or continuous hardware CS, a known actual SCK frequency and a
board-specific ceiling. The caller must establish external EEPROM startup,
reset dummy counts and no outstanding write before declaring
`externalEepromDefaults`. Keep SQI, emulation, LAN9252 direct mode
and fallback scans outside the free probe. It assumes four-wire SPI
and reset counts. For [dual, quad or SQI](architecture.md#multi-lane-spi)
use the lane controller's member probe. After [SETCFG startup](architecture.md#direct-rate-options), use
only the controller's member probe. It tracks confirmed framing and
refuses a generation with uncertain counts. Recheck
[reset and strap conditions](hardware.md) after every invalidation.

For `0x05`, enable `LAN925X_ENABLE_BECKHOFF_SPI` and supply
`SpiPort::beckhoff`. Declare mode 0–3, the data sample setting, CS polarity
and at least 240 ns of inactive CS. Observe the board limit and the assumed
20 MHz ceiling. The probe reads PDI Control once before BYTE_TEST. A reply
other than `05` stops discovery with `ConfigurationMismatch` and legacy
status `InvalidProfile`. Use startup to check the loaded `0150` settings.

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
  suspect. Restore CS and bus ownership before another request. A synchronous
  call cannot interrupt an unresponsive backend. Bound it separately.
- All callbacks use the same exclusive absolute deadline. The probe checks
  the minimum clocks for outstanding reads and prior attempts. The owner
  must reserve all non-wire costs. With a poll cap of three, at most seven
  exchanges run on Microchip SPI, or eight on Beckhoff SPI, even if time
  stops. A cap of one can miss an ignored first
  transaction after wake.
- Check `matched()` before using the final word as an identity. On failure
  inspect `status`, `phase`, `address`, `attempts` and `lastTransfer`.
  Only a complete, timely word from the current attempt can appear in
  `value`. A timeout or reset can coincide with a native or cleanup error.
  Interrupted reads on 53/54 can change PDI error diagnostics even though
  the probe sends only read opcodes (DS00003421B p. 176, DS00003422B p. 197).
  The first BYTE_TEST cycle is also the documented manual wake from a
  low-power mode (§6.3.4.2, DS00001909A p. 46, DS00003421B and DS00003422B
  p. 55). Host interfaces stay
  disabled until the EEPROM configuration loads (52 p. 41, 53 p. 369), so
  `ByteOrder` can also mean a blank or invalid image.

## Concurrent faults and progress

`ProbeResult::detail` is the shared [operation result](../include/LAN925x/OperationResult.h).
Its phase starts at `Preflight` with an invalid address space. Once a register
is selected, `space` is `RegisterPath::System` and `offset` includes any
direct-map relocation. The preliminary Beckhoff PDI read instead reports
`EscDirect` at `0140` and phase `DirectRead`. Each new attempt replaces `detail.attempt`. A failure
ends the probe immediately. A valid poll that has yet to reach the expected
pattern can advance to another attempt within the original limits.

Return `SpiTransfer{0, 0, error, 0, ClockActivity::NotStarted}` only when the
adapter can guarantee refusal before CS and clocks. The default `Unknown`
and an explicit `Possible` both leave device effects possible, even at zero
known bytes. CS alone at a high SCK level can wake the part. Positive counts
with `NotStarted` set `clockConflict`. Both counts stay visible in the failed
attempt and neither is added to known progress. The probe never
infers a successful write or replays a failed exchange.

The two outcomes below use the first applicable row in their own column.
The operation code preserves the first failed stage reported by the port,
then considers the observation after release. The legacy status preserves
the original order. Neither order establishes when a reset physically occurred.

| Priority | `detail.code` | `status` |
| --- | --- | --- |
| 1 | `TransferError` on native error or clock conflict | `Invalidated` on generation change |
| 2 | `LengthMismatch` on either count | `ClockError` on invalid time |
| 3 | `CleanupError` on failed release | `Deadline` at or past the deadline |
| 4 | `Invalidated` on generation change | `TransferError` on native error or clock conflict |
| 5 | `ClockError` on invalid time | `CleanupError` on failed release |
| 6 | `Deadline` at or past the deadline | `LengthMismatch` on either count |

Only a clean exchange publishes a word for interpretation. A match maps to
`Success`, an invalid profile or zero poll cap to `InvalidRequest`. Other
admission and response codes share the legacy names. The bounded probe
never returns `Pending`. A split operation uses that code to request a later
check by the caller.

The [controller member probe](architecture.md#controller-lifetime) adds
`Busy` on reentry and checks the clock and generation again before
publishing the result. If the exchange returned in time but that check
reaches the deadline, `deadlineReached` and `deadlineAfterReturn` are true
and `lateReturn()` is false. The word is discarded in either timeout case.
The first failed stage and cleanup diagnostics survive the final check.

Inspect `attempt.generationChanged`, `invalidTime`, `deadlineReached`,
`lengthMismatch`, `deviceEffectPossible` and both error numbers independently.
If the entry sample reaches the deadline and the next sample moves backward,
both `deadlineReached` and `invalidTime` remain set. `lateReturn()` requires
an exchange callback. If the driver stops before calling the adapter,
requested bytes are zero even after a successful poll. Insufficient wire
time can yield `Deadline` before the clock reaches the deadline. The cumulative
`sent` and `received` totals include framing and known failed prefixes. A
count larger than requested remains visible in the attempt and contributes
nothing in that direction. Earlier progress and possible effects survive.

The probe can leave only `open.busNotReleased` set. Its synchronous contract
requires retirement even on failure. The [other flags](architecture.md#driver-contract)
apply to operations that own those resources. Discard failed reads, including
any from a changed generation, regardless of which primary code won.

## Exact transcripts

For LAN9252 at 40 MHz with the synthetic revision, the [host tests](../tests/test_host_probe.cpp)
accept this exchange. Each row has its own CS assertion. Dashes denote
ignored MISO bytes. Payload words arrive low byte first.

| Phase | MOSI in hex | MISO in hex |
| --- | --- | --- |
| BYTE_TEST | `0B 00 64 00 00 00 00 00` | `-- -- -- -- 21 43 65 87` |
| HW_CFG | `0B 00 74 00 00 00 00 00` | `-- -- -- -- 04 00 00 08` |
| ID_REV | `0B 00 50 00 00 00 00 00` | `-- -- -- -- 34 12 52 92` |

For each Microchip SPI row in the profile matrix substitute the low address byte for
`aa` and the high byte for `hh` below. Ignore all received bytes except
the final four. These examples use the [reset dummy configuration](spi.md#instructions).
With SETCFG, [configured gaps](spi.md#direct-timing) can also separate the data bytes.

| Part | Through 30 MHz, 7 bytes | Above 30 through 80 MHz |
| --- | --- | --- |
| 52 | `03 00 aa 00 00 00 00` | `0B 00 aa 00 00 00 00 00` |
| 53/54 | `03 hh aa 00 00 00 FF` | `0B hh aa 04 00 00 00 00 00` |

On both Beckhoff SPI rows the first frame is `0A 03 FF FF` and BYTE_TEST
is `83 26 2C FF 00 00 00 FF`. The two or three bytes received during the
address phase are earlier AL event observations. See the [framing evidence
and open source comparison](reports/prompt_61.md).

Wait for `87654321`, then bit 27 of HW_CFG. Reject an all-ones READY
or ID word. Poll only the current pre-ready register. Read ID once.
The [CSR reader](architecture.md#private-core-reads) checks command
identity and completion separately. Keep the [direct core timing](spi.md#direct-timing)
and [register side effects](reference/register-catalog.md) distinct
from these upper-window system reads.
