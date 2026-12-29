# Prompt 7 — Provide an ESP32-S3 SPI port and minimal bring-up app

Status: COMPLETE
Revision: f2eea999e412cd70af071b49b3dad8905f678493
Output: idf-port
Checks: PASS

## Evidence

Phase d accepted the clean revision above on main, equal to origin/main
at dispatch. Review covered the full change from the phase b base
`4f3eaa0a5f0293811feaabefdcc5d59e6aa42e65` through the implementation at
`94dd2f456dea151169d06e2a37ac310de7dd239b` and the phase c corrections.
At the phase b base only the ledger, index and
[prompt 6 report](prompt_6.md) changed since host-frames acceptance at
`611aee13`. The library sources, public API and package inventories are
unchanged. No chip inventory row belongs to prompt 7.

### Binding and limits

- The [checkout-only app](../../examples/esp_idf_bringup/README.md)
  stays offline without an explicit board. It validates four GPIO numbers,
  part, exact revision, PDI, EEPROM defaults and board limit before I/O.
  An exact first line of `probe` requests one read-only identification.
  The chosen budget is 2 ms after initialization, with at most seven frames.
  No reset detector is installed. The fixture owner must ensure stable reset,
  unoccupied pins and a qualified sampling point.
- [Port.h](../../examples/esp_idf_bringup/main/Port.h) uses one
  [S3 backend](../../examples/esp_idf_bringup/main/main.cpp) on dedicated
  SPI2, mode 0, four wires, no DMA, full duplex, 1–64 bytes, manual CS and
  1 µs requests for setup, hold and idle. The SDK must report exactly
  20,000 or 40,000 kHz to match the selected profile before the first CS.
  It only sees private aligned buffers and a persistent descriptor. A
  successful start always requires polling end before release or return.
  An unexpected end error takes the fatal path. No queued submission,
  retries or public write path.
- The [pinned wait audit](../reference/esp-idf.md#polling-port-waits)
  traces the zero-tick drain, finite delay requests, indefinite lock and
  background waits, hardware update and completion spins and unbounded
  timer sampling. A separate watchdog or reset must cover the whole task.
  A timeout never certifies retirement. Unlock returns void. GPIO release
  failure and simulated unlock failure leave `busNotReleased` open.
  Restore CS and ownership before reuse. No transfer, possible write,
  CSR, FIFO or buffer obligations remain on these returned probe failures.
  The recovery table belongs to prompt 14.
- Checked the local manufacturer PDFs, DS00001909A p. 119 figures
  10-17/18 and table 10-3 notes 3–5, DS00003421B pp. 177–178 and
  DS00003422B pp. 198–199 figures 9-22/23 and table 9-4 notes 11–12.
  CS minima are 5/5/50 ns. READ stops at 30 MHz. Output validity depends
  on load and voltage, so the divider check cannot establish timing margin.

### Phase b checks

- [idf_port](../../tests/test_idf_port.cpp) passed against the chip model
  on LAN9252/53/54 with external EEPROM and PDI 0x80, plus 53/54 on 0x82,
  at both clocks. It checks exact 7/8/9-byte reads, CS order, totals,
  private staging, no late RX, two owners, lengths 0–65, deadline equality,
  acquisition, clock mismatch, reset, late start, completion and idle,
  all seven short READ prefixes, all seven lost RX prefixes after wake
  and concurrent faults.
  A temporary host stub compiled the actual app in both modes. Twelve
  console trials passed, including repeated lines, CR, malformed requests
  and no-board runs.
- Two parallel read-only reviews checked SDK sources and independent
  vectors. The timer snapshot spin and GPIO conflict warnings are documented.
  Reproduced a dropped model cleanup error with failed release after byte
  seven. The adapter now keeps the first cleanup error and the regression
  passes. Reproduced a parent variable hidden from cache-only feature
  discovery. [CMake](../../CMakeLists.txt) now collects both ordinary and
  cached options. A temporary parent project with two synthetic features
  verified OFF → ON → OFF, including a parent override. There are no
  individual optional library features yet.
- Strict GCC 15.1 C++17 Debug with trapping UBSan and libstdc++ assertions
  passed all nine suites with `LAN925X_ENABLE_ALL` off and on. Strict
  Release with all features enabled passed nine suites and the budget
  example reported 592 B and 640 B. The [workflow](../../.github/workflows/ci.yml)
  runs both settings and uses [one ESP-IDF build list](../../scripts/build_idf_examples.py).
  Parsed the YAML locally. Trigger events and existing check names remain.
- Repacked 30 files per archive. Managed PlatformIO Core 6.2.0 and isolated
  6.1.19 ran the native 1.2.1 consumer. Both extracted CMake client modes
  passed. The first SDK build missed the sibling measurement header. The
  build list now preserves the examples tree. All three builds passed
  against the final extracted component with ESP-IDF 6.1.1 and Xtensa GCC
  15.2.0 for ESP32-S3, including the packaged consumer, offline app and
  [synthetic declaration](../../tests/boards/compile_only.h). The app maps
  link probe, acquisition, polling start/end and release only in the
  declared build. Neither links queued transmit. FreeRTOS uses 100 Hz,
  SYSTIMER supplies time and power management is off.
- Windows SDK activation via `idf.cmd` could not find esp-clangd. The
  side-by-side helper and process-local tool paths ran the pinned SDK
  Python and `idf.py`. The SDK HEAD file matched `051e4c4e` despite Git
  ownership warnings. No tool installation or global configuration change.

The phase b wrapper receipt on the working changes passed both inventory
checks, whitespace, native configure and build, nine CTest suites,
eligibility, reports and both repository checks.

### Phase c independent review and fixes

Two fresh parallel reviews covered sources and rights, and independent
test vectors and build integration. The source review found no blocking
issue. All 32 cached PDFs verified offline. Rechecked the timing pages
and notes above, the S3 GPIO masks, 64-byte limit and SDK waits at
`051e4c4e`. The wait audit now covers the minimal console and two additional
unbounded configuration updates during first device registration. After
polling end the SDK can retain internal addresses, but has no live transfer
or caller buffer to update. The descriptor and staging storage stay alive.

- The vector review found that the adapter could turn contradictory
  progress into a match. Injecting `NotStarted` on HW_CFG with 7/7, 7/0
  or 0/7 reported bytes reproduced four failing assertions before correction.
  The port now preserves the conflict through cleanup and stays closed.
  The probe reports `TransferError`, keeps the raw counts and credits only
  the preceding BYTE_TEST. A zero-count refusal after manual CS still
  leaves a possible wake. The S3 backend never generates this conflict.
- A temporary `main/BoardConfig.h` masked the explicit board selection.
  The app now searches the generated include directory first. With a
  deliberate compile error in the local copy, Xtensa include traces
  confirmed the selected header under SDK defaults and C++17. A host
  stub with the same conflict passed 11 console inputs per build, including
  repeated requests, CR, CRLF, embedded NUL and malformed lines.
- Strict GCC C++17 Debug with trapping UBSan and libstdc++ assertions
  passed all nine suites with all features off and on. Rechecked the
  synthetic parent project through off, on and off again.
- Both fresh extractions verified 30 files. The managed PlatformIO archive
  contents matched phase b. Core 6.1.19 ran the native consumer and both
  extracted CMake client modes passed. With the same `idf.cmd` activation
  limitation, the process-local 6.1.1 environment built all three ESP32-S3
  images against the extracted component. ELF symbols confirmed that only
  the declared image links the probe, frequency check, acquisition, polling
  and release. No image links queued transmit or result retrieval.

### Phase d acceptance

- The phase c wrapper receipt passed both inventory checks, whitespace,
  native configure and build, nine suites, eligibility, reports and both
  repository checks. The clean acceptance receipt on `f2eea999` passed
  whitespace, strict C++17 Release configure and build, all nine suites,
  the budget example, eligibility, reports and both repository checks.
  A separate Release run with `LAN925X_ENABLE_ALL=ON` also passed all nine
  suites. Both budget runs reported 592 B and 640 B used on LAN9253.
- Two fresh parallel reviews confirmed the pinned SDK waits, retirement,
  source rights, failure vectors, board selection and build coverage.
  All 32 cached PDFs verified offline. Both phase c package extractions
  matched all 30 accepted files, comparing the component manifest by YAML
  content. The three saved ESP32-S3 builds matched the example inputs.
  Rechecked the selected header and the polling and queue symbols in the
  linked images.
- A temporary optimized GCC UBSan harness passed 11,868 cases on the five
  maps at 20 and 40 MHz. At each probe phase it combined `NotStarted` with
  TX and RX counts from zero through one past the frame length, with and
  without native and cleanup errors. Each failure preserved the prior
  totals, published no word, retired before release and prevented reuse.
- Closure changes only this report, the index and the ledger. The checker
  selected [prompt 8](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/8_startup-recipe.md) after closure.

Hosted GCC, Clang,
sanitizer, package and ESP32-S3 jobs remain deferred. No local Clang or
ASan run, hardware access, timing measurements, interoperability or
conformance claim. Fixture admission and wire evidence await prompts 65–66.
