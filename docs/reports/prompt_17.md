# Prompt 17 — Define the process RAM window and its partial spans

Status: PARTIAL
Revision: a97079489cff1a736feb171791df5adce5508a07
Output: image-window
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected 17 with 16 complete. Results cover the working
changes on that base. Checked [compatibility startup](prompt_11.md)
and [mapping lifetime](prompt_16.md) against the current controller,
startup, mapping and model tests. The declared profile uses four-wire
SPI `0x80`, an external configuration EEPROM and synthetic revisions.

- [Controller.h](../../include/LAN925x/Controller.h) and
  [ImageWindow.cpp](../../src/ImageWindow.cpp) add
  [offline planning](../architecture.md#process-ram-windows) after
  startup. Validate the entire declaration and the span by subtraction
  before forming an end. Use the existing mapping check on every span.
  Exactly one storage pointer determines the PDI direction. The caller
  declares capacity and retains the storage. The separate scratch
  declaration requires the caller to exclude manager reservations.
- A returned session projects the first and last byte effects of one
  image. A possible effect blocks continuation. Planning takes at most
  one time and generation observation, zero exchanges and no live FIFO
  credits. No device action, data validity or recovery flag follows
  from a projection. The model supplies startup, generation and CS
  accounting. FIFO behavior and manager handoff remain for prompts
  18–21. The stack owns activation checks, permissions and contents.
- [FifoPlan.h](../../include/LAN925x/FifoPlan.h) shares one burst
  calculation. The original interface stays in the lower 4 KiB.
  [UpperFifoWindow.cpp](../../src/UpperFifoWindow.cpp) requires
  `LAN925X_ENABLE_UPPER_FIFO_WINDOW`. Only LAN9253/54 can select
  `FifoWindow::ExtendedUnverified` in that build. The source list and
  both package manifests include both files.

### Source and rights review

Verified all 32 cached PDFs offline. Checked these [Microchip
editions](../reference/README.md) and the [buffer lifecycle](../reference/process-data.md#open-and-close-a-buffer-exactly-once).

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Pin mux and PDI selection | 12–16, 242 | 13–14, 311 | 13–15, 332 |
| FIFO procedure notes | 211–212 | 279–280 | 300–301 |
| Read and write address and length | 219, 221 | 289, 291 | 310, 312 |
| Manager start, length, control and status | 272–274 notes 35–37 | 343–345 notes 39–41 | 365–367 notes 39–41 |
| RAM size and EEPROM prerequisite | 228, 294 | 298, 365 | 319, 387 |

Manager direction 00 allows PDI writes and 01 allows PDI reads.
Length one can trigger a watchdog alone. Keep the two-byte minimum
for a mapped image and allow single bytes inside it. The network owns
manager configuration. Follow the [stack access order](../architecture.md#consumer-contract)
for mailbox restarts. No external code or fixtures were imported.

All three procedures stop at `0x1FFF`. On 53/54 the address registers
extend through `0x2FFF` and the RAM headings give 8 KiB despite the
4 KiB field text. The direct maps on pp. 281 and 302 describe a
different interface. Following [D12](../decisions.md), the upper
compatibility range remains bench-unverified pending independent
alias checks in [prompt 68](../prompts/68_ram-capture.md).

### Review and focused checks

Two fresh parallel read-only reviews covered source rights and
independent vectors. Both flagged a remap during scratch validation.
Reproduced on all three parts with the observation callback revoking
mappings. Checking the epoch across that observation fixed all three
failures. Added combined mailbox write and possible first-byte cases.

- Registered [image_window](../../tests/test_image_window.cpp) and
  updated both owned [inventory rows](../reference/chip-inventory.json).
  Verification passed 309 rows, 132 selectors and 11 rejected mutations.
  Every planning case observed zero exchanges and zero CS after startup.
  Two 4 KiB mailboxes fit the newer parts, yet the default window
  refuses the upper one. Checked four versus five bytes at `0x1FFC`,
  both directions across `0x1FFF` with one or two credits, `0x2FFC`,
  refusal on 52, storage, overflow, one-copy bounds, second controller,
  revocation and reset. The 128-byte mailbox uses offsets 0, 6 and
  127 with lengths 6, 23 and 1. A one-byte acknowledgement at 0
  permits another write starting at 0, including all 128 bytes.
- GCC 15.1 strict C++17 Debug with trapping UBSan, libstdc++ assertions,
  no exceptions or RTTI passed isolated headers and all 19 suites with
  all features off and on. With only the individual option on, strict
  Release passed `image_window` and `fifo_burst_sizes`. The architecture
  example passed a strict syntax check against the component extraction.
- Verified 44 inputs in each corrected package, comparing the component
  manifest as YAML. PlatformIO 6.2.0 and 6.1.19 passed native runs
  with separate cached SCons. The offline upgrade check was unavailable.
  Both CMake client modes passed. On each extraction, optimized NDEBUG
  UBSan builds with the macro set to 0 and 1 each passed the window
  suite, 491,760 address and length checks and 327,096 session steps.
  A temporary oracle used inclusive limits and every initial prefix of
  lengths 2 through 12 in both modes and directions on each part.
- ESP-IDF 6.1.1 with Xtensa GCC 15.2 built the ESP32-S3 consumer,
  offline and declared compile-only applications. Confirmed all 14
  component source paths, objects, application ELFs and binaries.
  Wrapper activation could not find esp-clangd. Used the pinned SDK
  environment helper, Python and process-local paths with caching off.

Phase b checks passed. Wrapper native and repository receipts, independent
phase c review and clean phase d acceptance remain pending. Hosted GCC,
Clang, sanitizer, package and target jobs remain deferred. No local
Clang or ASan run, hardware, timing, interoperability or conformance evidence.
