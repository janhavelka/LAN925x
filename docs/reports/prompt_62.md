# Prompt 62 — Serve emulated EEPROM requests through the PDI

Status: COMPLETE
Revision: 06fcc8881a2cf70011195a14124baee7bc3ca810
Output: eeprom-emulation
Checks: PASS

## Evidence

Reviewed implementation commit `e0c1dcb54e78a33d0e5a2a4831c2acb4170281bb`,
the checkpoint vectors at the revision above, and the full diff from
`4c93d1379e251cd6a627ff562c08eda59c1a35fb`. The producer reports for
[reset recovery](prompt_14.md), [AL events](prompt_23.md) and
[standalone verification](prompt_39.md) are complete. The default-off
module reuses the controller's CSR session, framing and deadlines.

### Source and rights review

| LAN9253 DS00003421B | LAN9254 DS00003422B | Checked behavior |
| --- | --- | --- |
| pp. 57–59 | pp. 57–59 | READY includes successful configuration loading. General host writes before READY are forbidden. |
| p. 324 and pp. 331–334 | p. 346 and pp. 353–356 | AL bit 5, busy, command bits 10:8, errors 13 and 11, emulation bit 5, the 32-bit word address, and the 64-bit data register. |
| pp. 363, 367 | pp. 385, 389 | Product ID strap fields. Initial and runtime command service while busy, and two eight-byte responses for the 16-byte reload. |
| Tables 13-3/13-4, pp. 369–371 | Tables 13-3/13-4, pp. 391–393 | Selector `000` starts compatibility SPI with default subconfiguration and WAIT_ACK off. Keep at least 1.5 µs after the last data write before accessing the part. |

The source and rights review used the cached editions listed in the
[manufacturer index](../reference/README.md#manufacturer-pdfs).
AN4311 DS00004311A p. 1 corroborates the service order, and Figure 1 and
Table 1 on p. 2 identify the strap selection. The implementation and
synthetic test words use the register contract.
The emulation-specific procedure requires writes before READY and eight
reply bytes while busy. The general READY rule, the busy write restriction
and the PDI read-only marking on `0508h[63:16]` conflict with that procedure.
The module takes the emulation-specific path for these writes only. The
normal external EEPROM ownership and write-width rules apply to the
external EEPROM module.
[Case 83](../prompts/94_case-83-emulation-capture.md) must determine pre-READY CSR
access, busy-time DATA acceptance, upper-byte delivery and the actual
transition timing on an isolated fixture.

### Review and host vectors

The checkpoint suite reproduced three failures on each part. A busy
status without AL bit 5 retained the previous startup admission, the
second data write could proceed after busy cleared, and a reset left
permission to abort the old FIFO. The service now supersedes the idle
sample on each poll, rechecks busy and command before each data unit,
and discards stale FIFO recovery on a generation change. Explicit
invalidation also clears the startup sample. While awaiting the caller,
`check` now enforces the deadline and observes reset without SPI traffic.
Expiry leaves the ESC request outstanding and identifies that the deadline
was reached after the last timely transfer.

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
- A data write uses a bounded hold before the first CSR completion poll
  and another hold measured from confirmed completion.
  The fake checks that early calls do not assert CS. Missing data, an
  unsupported command, a busy-clear race and a simulated generation
  change suppress acknowledgement. A second controller serves independently.
- Short, late, lost and failed-release acknowledgement transfers preserve
  native status, CSR and EEPROM obligations, and possible write effects.
  The lost-reply model commits once. A failed operation does not replay.
  An uncertain owner requires a fresh generation and the applicable
  [recovery steps](../architecture.md#recovery). The service acquires no
  external EEPROM or MI claim, starts no MI command or FIFO engine, opens no
  process buffer, and retains no asynchronous transfer storage. The parallel
  reset obligation is outside this serial binding.

### Local verification

- The audited diff passed strict GCC C++17 Release with 65/65 default,
  65/65 emulation-only and 66/66 all-feature suites. All-feature Debug
  passed 66/66 with trapping UBSan and libstdc++ assertions. The same build
  passed a focused `eeprom-emulation` replay after the deadline reporting change.
  All 867 inventory part variants reconciled in each matrix result.
  The feature-on fixture workspace allowance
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
  separate PlatformIO native runner has retained evidence from prompt 61.
  The current PlatformIO extraction was exercised by both CMake consumers.
- With the pinned ESP-IDF v6.1.1 inputs from [prompt 61](prompt_61.md),
  Xtensa GCC 15.2.0 compiled all 56 extracted component units and linked the
  feature-off bring-up image and a feature-on client using an empty port.
  The images and link maps confirm the selections and the absence of the
  polling SPI driver from the emulation client. The pinned wrapper was
  retried and stops during activation because `esp-clangd` is missing.
  The builds used the retained SDK configuration and link inputs.
- Repository metadata, 21 repository tests, inventory rejection tests,
  prompt validation, whitespace and 32 cached reference hashes passed.
  The reproduced failures are in `C:/esp/build/p62/audit-reproduced.log`.
  Logs, JUnit XML, extractions and target images are under
  `C:/esp/build/p62/audit` and `C:/esp/build/p62/audit-final`.
  The source and vector reviews were performed independently in this session.
  AgentCore owns Git writes and publication.

### Scope

The offline case is `ctest --output-on-failure --no-tests=error -R ^eeprom-emulation$`
in an enabled host build. A live console case requires the admitted
selector-000 board, independent image and defined timing limits of case 83.
Other selectors and configuration-area validation belong to prompt 63.
The application owns the EEPROM image, CRC and persistence, including any
write the ESC acknowledged. Hosted CI and its compiler, sanitizer, package
and target jobs are deferred and unverified. No physical access,
interoperability or conformance evidence is recorded here.
