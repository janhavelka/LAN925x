# Prompt 56 — Drive four data lines from ESP32-S3

Status: PARTIAL
Revision: d8fdaff9a90563bba4a5f85766b883e95ce02737
Output: lane-port
Checks: PASS

## Evidence

### Phase b

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [56](../prompts/56_lane-port.md) with 55 complete.
Checked [7](prompt_7.md) and [55](prompt_55.md) against the polling
port, controller, phase producer and model. Results below cover the
working changes on that base.

- Added the [descriptor planner](../../examples/esp_idf_bringup/main/LanePlan.h),
  [board and polling adapter](../../examples/esp_idf_bringup/main/Port.h)
  and [ESP32-S3 binding](../../examples/esp_idf_bringup/main/main.cpp).
  The checkout-only [probe](../../examples/esp_idf_bringup/README.md#optional-multi-lane-probe)
  uses a declared SPI instruction pair and external EEPROM. It retains
  the 2 ms budget, three polls per phase and seven-frame maximum.
  The default is four-wire. No changes to the portable API or package lists.
- Mode 0 at 20 or 40 MHz for LAN9252/53/54 compatibility SPI, 10 MHz
  for optional LAN9253/54 direct SPI. Check the actual divider before CS.
  Require four distinct bidirectional lines and reject early SIO1 sampling,
  long frames, Pause and WAIT_ACK. At most 64 total slots, one acquisition,
  one manual CS and two polling starts per frame. Private aligned storage
  survives until retirement. Request 1 µs each for setup, hold and idle.
  The [unbounded SDK waits](../reference/esp-idf.md#polling-port-waits)
  still require a separate supervisor.

### Source and wire checks

Verified all 32 cached PDFs offline and checked the pin tables, instruction
widths, initial counts, read/write figures and timing notes.

| Manual | SIO pins | Instructions and defaults | Quad read / write | Timing |
| --- | --- | --- | --- | --- |
| DS00001909A | pp. 12–16 | Tables 10-1/2, pp. 103–104 | Figures 10-10/16, pp. 112, 118 | Figures 10-17/18, table 10-3 notes 3–5, p. 119 |
| DS00003421B | pp. 13–14 | Tables 9-1/2/3, pp. 142–147 | Figures 9-12/18, pp. 158, 165 | Figures 9-22/23, table 9-4 notes 11–12, pp. 177–178 |
| DS00003422B | pp. 13–15 | Tables 9-1/2/3, pp. 163–168 | Figures 9-12/18, pp. 179, 186 | Figures 9-22/23, table 9-4 notes 11–12, pp. 198–199 |

Verified ESP-IDF 6.1.1 at `051e4c4eb20346e043cdd47bc388fde75ff8af63`.
The [opcode table and SDK audit](../reference/esp-idf.md#half-duplex-lane-mapping)
cover all lane commands. None is missing at the admitted settings.
Serial 03, 0B and 02 stay on four-wire SPI. The S3 has a 32-bit
address register and normally releases outputs during hardware dummy
cycles. Suppress automatic compensation and drive zeros explicitly.

For EB BYTE_TEST the first transaction sends eight serial command
clocks, then quad 0064 and, on LAN9253/54, 04. The second drives eight
zero nibbles, then samples 21436587 over eight clocks. Total 28 or 30
clocks. Release after rising edge 20 or 22 before the next falling edge.
SQI 0B uses six dummy clocks and totals 20 or 22 clocks. E2 IRQ_CFG
at reset counts uses one launch, 20 clocks, no direction reversal.
Keep at least 5 ns before the first and after the last clock transition
under CS and 50 ns inactive. Output validity depends on voltage and load.

### Reviews and local checks

Two fresh parallel read-only reviews covered sources and rights and
independent vectors. Confirmed and corrected these findings.

- In the pinned driver, QUAD overlaps the OCTAL mask at the second mux
  selection. The synthetic board would select function 2 on GPIO12
  instead of function 4. Leave capability flags zero after validation
  and use the SDK's pin detection. Rebuilt all affected images.
- A wrapped total could precede inspection of the transfer length.
  Check every phase by subtraction first. Validate direct leading pads
  and aligned four-byte system reads. Added rejection regressions and
  a successful 64-slot unaligned direct read. No outside code imported.

The initial lanes-only build caught a test reference to direct-only
result fields. Guarded those checks and reran the configurations.

- Strict GCC C++17 Release passed all 60 CTest suites with all options
  and CLI maintenance. The [lane_port](../../tests/test_lane_port.cpp),
  idf_port and lane_transport suites passed with lanes alone, with
  lanes and static direct SPI, and with all options under trapping UBSan
  and libstdc++ assertions. The inventory self-test passed 309 rows,
  132 selectors and 21 rejection cases. No inventory row belongs to 56.
- The SDK fake reconstructs wire bytes and widths for the independent
  chip model. Exercised all five formats on the three compatibility
  maps and both direct maps, including configured direct startup.
  Checked silent pin, frequency and phase refusals, acquisition and
  launch errors, reset or late retirement between launches, short
  and lost EQIO, failed CS release and failed unlock. Checked all open
  flags for mode failures and no replay. Follow [recovery](../architecture.md#recovery)
  for uncertain mode or bus ownership. Restore CS, isolate the failed
  binding and establish SPI defaults independently before new startup.
- Verified 87 files in each PlatformIO and ESP-IDF extraction, standalone
  headers, omitted client, default archives and both consumer builds.
  Linked and ran all three focused suites against each extracted library
  with lanes and both direct options enabled.
- The standard launcher lacked esp-clangd. The process-local helper,
  SDK Python and Xtensa GCC 15.2.0 built all ten [ESP32-S3 configurations](../../scripts/build_idf_examples.py)
  against the extracted component. Maps and binaries passed. Only the
  declared lane build links the lane exchange. A temporary host stub
  checked seven inputs to the actual app, including six retired polling
  launches under three CS selections for a match and no GPIO setup on
  malformed requests.

### Remaining evidence

Phase c independent review and phase d acceptance are pending. The
wrapper owns default native and repository checks, commit and sync.
Hosted CI deferred. No Clang, AddressSanitizer, hardware, interoperability
or conformance result. No new fixture case or console command. The
four-wire fixture lacks verified lane routing, turnaround and independent
mode recovery. Measure those and the inter-launch pause under authorized
[prompt 80](../prompts/80_lanes-capture.md) conditions.
