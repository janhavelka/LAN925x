# Prompt 55 — Add an optional multi-lane SPI transport

Status: PARTIAL
Revision: 26db6eb05741e8d24f93c3660417d7848d12d188
Output: lane-transport
Checks: PASS

## Evidence

### Phase b, compatibility SPI

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [55](../prompts/55_lane-transport.md) with 54
complete. Checked [buffer handoff](prompt_21.md) and [direct rates](prompt_54.md)
against the live system executor, FIFO planning, direct timing, controller
and reset code. Checks below cover the working changes for external
EEPROM and PDI `0x80` on all three models with synthetic revisions.
The multi-lane direct map is still open.

- Added default-off `LAN925X_ENABLE_MULTI_LANE`, the [port and phases](../../include/LAN925x/HostProbe.h),
  [mode commands](../../src/MultiLane.cpp), CMake registration and both
  exports. `SpiPort` is unchanged. The four-wire constructor, free probe
  and passive fixture reject a nonserial sizing profile.
- [System access](../../src/SystemAccess.cpp) retains fixed addresses,
  typed register rights, low data byte first, callback retirement,
  absolute deadlines and accounting for every phase. The largest
  compatibility read is 72 byte slots with 16 DWORDs. The executor
  conservatively reserves eight serial clocks per byte. Optional early
  status requires a serial address on 53/54.
- The [controller](../architecture.md#multi-lane-spi) selects a dual
  or quad instruction pair. A caller can use one explicit EQIO or
  RSTQIO after startup. A possible mode change with no timely result
  blocks all commands, including another RSTQIO. Follow the
  [recovery table](../architecture.md#recovery). The manuals describe
  different encodings for known modes. They give no common waveform
  for an unknown mode. Restore the bus and establish SPI reset defaults
  independently before advancing the generation. Chip and digital reset
  polls use the original SPI format. Reserve the extra dummy when
  returning from SQI to quad I/O.

### Source and wire review

Verified all 32 cached PDFs against the [reference index](../reference/README.md).
Compared the opcode and timing tables, notes and figures by part.
The [phase table](../spi.md#multi-lane-instructions) lists both directions
for every format. No outside code, fixtures or assets were imported.

| Check | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pins and PDI | 12-16, 242 | 13-14, 311 | 13-15, 332 |
| Register waits, tables 5-2/3 | 35-36 | 43-44 | 43-44 |
| Reset domains | 38-42 | 46-50 | 46-50 |
| Widths, opcodes and defaults, tables 10-1/2 or 9-1/2/3 | 102-104 | 141-147 | 162-168 |
| EQIO and RSTQIO, figures 10-1 to 10-3 or 9-3 to 9-5 | 104-106 | 148-149 | 169-170 |
| Read, write and turnaround | 107-118 | 152-166 | 173-187 |
| Pin timing, table 10-3 or 9-4 | 119 | 178 | 199 |

Rebuilt these transfers by hand and checked the [pin samples](../../tests/test_lane_transport.cpp).

- Figures 10-10 and 9-12. For BYTE_TEST send `11101011` on SIO0,
  then four quad groups `0 0 6 4`. LAN9253 and LAN9254 add `0 4`
  for four payload bytes. Drive eight zero groups for four dummy
  bytes. Release at the transition after rising edge 20 on LAN9252
  or 22 on the other two. The chip launches `2` on the following
  falling edge. Sample `2 1 4 3 6 5 8 7` for `0x87654321`.
  Totals are 28 and 30 clocks under one CS.
- Figures 10-16 and 9-18. For IRQ_CFG send `11100010` on SIO0,
  then `0 0 5 4` and `1 1 0 1 0 0 A 5` on SIO3 through SIO0.
  All 20 clocks are host-driven. No length, dummy or direction
  reversal. The model accepts `0xA5000111`.
- At 80 MHz the SQI header gives six clocks or 75 ns before the next
  register access. INT_STS to IRQ_CFG needs 180 ns. The existing
  [calculator](../../src/SystemTiming.h) rejects entry at 104 ns
  inactive and admits 105 ns. No credit for the length or dummy phase.
  This guarantee applies across operations and after failed replies.

### Review findings and checks

Two fresh parallel read-only reviews covered sources and rights and
independent pin and fault vectors. Both identified a reset race and
a hidden clock regression. Reproduced both on all three models.
An old SQI observation followed by a new generation during revocation
could select the wrong command width. A later valid time could hide
a backwards first sample. Discovery now uses the same observation
for both gates and checks time before continuing. Both regressions
passed after the fix.

The first focused build exposed a missing IRQ restart argument in
the test. The all-option build then caught excess storage in the
fixture. Retained the original size assertion. Copying callbacks and
precomputing SQI eligibility brought the fixture from 544 through
520 to 512 bytes on the 64-bit GCC host.

- [Model](../../tests/support/ChipModel.h) tests independently decode
  the opcode, widths, lengths and dummies. Injected missing dummy,
  wrong address width, reversed nibbles and unsupported SQI READ.
  Checked both command widths of RSTQIO and one attempt per mode
  change under pre-CS refusal, short transfer, lost reply, failed
  release, late retirement, reset and inconsistent counts. Checked
  native and cleanup errors, all open flags, a second controller,
  silent declaration failures and reset between commands.
- Replayed stepped and blocking [field reads](../../tests/test_field_access.cpp),
  early IRQ samples, FIFO reads and writes and the complete
  [buffer suite](../../tests/test_buffer_handoff.cpp) with five
  lane formats per part. Included 4096-byte scratch transfers through
  a 72-byte port at 80 MHz and 255 bytes from `1F01` through a
  12-byte port at 20 MHz. Linked all 13 owned
  [inventory rows](../reference/chip-inventory.json) to tests.
  Inventory self-tests passed 309 rows, 132 selectors and 21 rejections.
- Strict GCC 15.1 C++17 Release passed headers and nine focused suites
  with multi-lane alone. With multi-lane off and both direct options
  enabled, 11 focused suites passed. All 59 passed with all features
  and CLI maintenance in Release and Debug with trapping UBSan and
  libstdc++ assertions.
- Verified 87 files per PlatformIO and ESP-IDF extraction. Checked
  standalone headers, omitted client, default archives and both consumer
  settings. The default archives omit lane symbols. With multi-lane
  enabled, freshly linked and ran `lane_transport`, `field_access`,
  `host_irq`, `fifo_read`, `fifo_write` and `buffer_handoff` against
  each extracted library. Repacked and repeated standalone checks
  after the documentation update. Only README and CHANGELOG differed
  between the two extractions of each format.
- The 6.1.1 launcher lacked esp-clangd. Used the process-local environment
  helper, SDK Python and GNU 15.2.0 at the pinned SDK revision
  `051e4c4eb20346e043cdd47bc388fde75ff8af63`. Built the extracted
  ESP32-S3 offline consumer with the option on and off. Both map and
  binary checks passed. Verified `setSqi` in the enabled component
  archive and its absence with the option off.

### Remaining work

Continue phase b with LAN9253/54 `0x82`. It currently refuses lane
profiles before I/O. Extend the independent model and direct planner
for lane-dependent first fetch, padding, subsequent waits, posted
writes, SETCFG and long lengths. Check held-CS pacing and replay
register and buffer tests on both direct maps. Follow with phase c
review of the whole prompt and phase d acceptance.

No live case or console command until bidirectional routing, bus
turnaround and independent recovery are verified. The example port
belongs to [56](../prompts/56_lane-port.md) and electrical evidence
to [80](../prompts/80_lanes-capture.md). No hardware, interoperability,
conformance, Clang or AddressSanitizer result. Hosted CI deferred.
The wrapper owns default native and repository checks, commit and sync.
