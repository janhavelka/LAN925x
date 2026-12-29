# Prompt 62 — Serve emulated EEPROM requests through the PDI

Status: COMPLETE
Revision: 4c93d1379e251cd6a627ff562c08eda59c1a35fb
Output: eeprom-emulation
Checks: PASS

## Evidence

Reviewed the changes from `b31e67e9d7307885c3cf0e21adb2e319432b7afa` to
the clean base, including prompt 61's stepped discovery, IRQ samples and
board admission repairs. The producer reports for [reset recovery](prompt_14.md),
[AL events](prompt_23.md) and [standalone verification](prompt_39.md)
are complete. The working-tree diff adds one default-off module and
reuses the controller's existing CSR session, framing and deadlines.

### Source and rights review

| LAN9253 DS00003421B | LAN9254 DS00003422B | Checked behavior |
| --- | --- | --- |
| pp. 57–59 | pp. 57–59 | READY includes successful configuration loading. General host writes before READY are forbidden. |
| p. 324 and pp. 331–334 | p. 346 and pp. 353–356 | AL bit 5, busy, command bits 10:8, errors 13 and 11, emulation bit 5, the 32-bit word address, and the 64-bit data register. |
| pp. 363, 367 | pp. 385, 389 | Product ID strap fields. Initial and runtime command service while busy, and two eight-byte responses for the 16-byte reload. |
| Tables 13-3/13-4, pp. 369–371 | Tables 13-3/13-4, pp. 391–393 | Selector `000` starts compatibility SPI with default subconfiguration and WAIT_ACK off. Keep at least 1.5 µs after the last data write before accessing the part. |

AN4311 DS00004311A pp. 1–2 corroborates the service order and selector table.
The emulation-specific procedure requires writes before READY and eight
reply bytes while busy. The general READY rule, the busy write restriction
and the PDI read-only marking on `0508h[63:16]` conflict with that procedure.
The module takes the emulation-specific path for these writes only. The
normal external EEPROM ownership and write-width rules stay in force.
[Case 83](../prompts/83_emulation-capture.md) must determine pre-READY CSR
access, busy-time DATA acceptance, upper-byte delivery and the actual
transition timing on an isolated fixture.

### Review and host vectors

- The explicit emulation selector admits LAN9253/54 with static serial
  `0x80` only. Both forms of the external host probe remain external-only.
  Selector, part and mixed external declarations fail before observations
  or SPI exchanges. A separate service polls AL bit 5 by reading `0220h`.
  It reads status and the address while busy and exposes the write word to
  the caller. An idle status sample after service gates ordinary startup in
  the observed reset generation. Startup checks `0141h` independently.
- The wire model scripts two initial reload fragments, address `0` and
  `4`, a later 32-bit-address READ, a WRITE with `BEEFh` and a runtime
  two-fragment RELOAD. It checks literal BYTE_TEST and indirect command
  frames, accepted acknowledgements and read/write effects. The session
  borrows a data buffer only while supplying it. It keeps command progress
  and confirmed byte counts and owns no EEPROM image or persistent content.
- A write uses a bounded hold before the first CSR completion poll and
  another hold measured from confirmed completion. This covers the gap
  even if the CSR write completes later than the SPI command launch.
  The fake checks that early calls do not assert CS. Missing data, an
  unsupported command, a busy-clear race and a simulated generation
  change suppress acknowledgement. A second controller serves independently.
- Short, late, lost and failed-release acknowledgement transfers preserve
  native status, CSR and EEPROM obligations, and possible write effects.
  The lost-reply model commits once. A failed operation does not replay.
  An uncertain owner requires a fresh generation and the applicable
  [recovery steps](../architecture.md#recovery). The service acquires no
  external EEPROM or MI claim, starts no MI command or FIFO engine, opens no
  process buffer, and retains no asynchronous transfer storage.

### Local verification

- Strict GCC C++17 Release passed 65/65 default, 65/65 emulation-only and
  66/66 all-feature suites. All-feature Debug passed 66/66 with trapping
  UBSan and libstdc++ assertions. The feature-on fixture workspace allowance
  includes the selector and generation state. The original default
  allowance is exercised separately. The offline console used the retained
  anonymous-pipe adapter with console Python. Windows named pipes remain
  unverified. Archive inspection found no new imports or writable storage
  from emulation and no emulation executor in the default archive.
- PlatformIO Core and the pinned IDF Component Manager each packed and
  extracted 93 verified files. MinGW exported-target and source-list
  consumers passed against both real extractions. Compiler dependencies
  resolved to their respective extraction. The isolated public headers,
  standalone client, omitted client and emulation vectors passed. The
  additional PlatformIO native runner was left at the prior prompt's
  revision. Its package was rebuilt and tested here by the two CMake consumers.
- With the pinned ESP-IDF v6.1.1 inputs from [prompt 61](prompt_61.md),
  Xtensa GCC 15.2.0 compiled all 56 extracted component units and linked the
  feature-off bring-up image and a feature-on client using an empty port.
  The images and link maps confirm the selections and the absence of the
  polling SPI driver from the emulation client. Fresh SDK activation remains
  unverified due to the missing `esp-clangd` tool recorded in prompt 61.
- Repository metadata, 21 repository tests, inventory rejection tests,
  prompt validation, whitespace and 32 cached reference hashes passed.
  Logs, JUnit XML, extractions and target images are under `C:/esp/build/p62`.
  The source and vector reviews were performed in this session. AgentCore
  owns Git writes and publication.

### Scope

The offline case is `ctest --output-on-failure --no-tests=error -R ^eeprom-emulation$`
in an enabled host build. A live console case requires the admitted
selector-000 board, independent image and defined timing limits of case 83.
Other selectors and configuration-area validation belong to prompt 63.
The application owns the EEPROM image, CRC and persistence, including any
write the ESC acknowledged. Hosted CI and its compiler, sanitizer, package
and target jobs are deferred and unverified. No physical access,
interoperability or conformance evidence is recorded here.
