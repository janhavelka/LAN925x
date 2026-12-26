# Prompt 37 — Add one bounded test console shared by all examples

Status: PARTIAL
Revision: 8355ecea9f45f048f3dec4a5c38f911b058b8c4f
Output: console
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Checked the [prompt 36 report](prompt_36.md), closure receipt, case
registry, model and tests. Eligibility selected [37](../prompts/37_console.md)
with 36 complete. The following local results cover the working changes
on that base.

The [line processor](../../examples/common/Lan925xCli.h) takes bytes,
a synchronous sink, boot and firmware identifiers, the owner's generation
and one [case runner](../../examples/common/FixtureCases.h). The
[host program](../../examples/01_bringup_cli/main.cpp) connects standard
streams and a scripted SPI model. [Protocol](../../examples/01_bringup_cli/README.md)
and [owner notes](../../examples/common/README.md#console-bindings) document
all commands, declarations, effects, refusal conditions and bounds.
[CMake](../../CMakeLists.txt) registers both console suites and keeps
maintenance separate from library feature selection. No driver, public
header, package list, stack or product policy changes.

One LF ends a request. Up to 96 bytes and four 16-byte tokens fit before
LF or CRLF. Positive 32-bit request numbers increase within one boot.
Reject duplicates and older IDs before dispatch. Include both IDs on
every line and one terminal result with generation and exchange count.
The host uses a timestamp for its simulated boot and firmware ID 1.
An actual target must supply its own fresh boot and firmware identity.
The local self-test checks declarations, capacity and registry consistency.
It skips all 16 live cases. Construction and local commands are bus-silent.

### Source and rights review

Checked the [ownership boundary](../architecture.md#what-belongs-in-this-repository),
[peer conventions](../library-comparison.md#which-conventions-carry-over)
and [register effects](../reference/register-catalog.md#side-effects-to-account-for).
Verified 32 cached PDFs offline and checked these printed pages of the
[pinned Microchip editions](../reference/README.md).

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI read and write instructions, host identity and READY | 103, 107–108, 113, 302, 304 | 142, 151–152, 161, 376–377 | 163, 172–173, 182, 398–399 |
| CSR alignment note 4, AL Control note 8, PDI and Product ID | 218, 239, 242, 292 | 288, 308, 311, 363 | 309, 329, 332, 385 |
| AL mask and request, SM Status, System Time latch | 250, 252–253, 274, 278 | 321, 323–324, 345, 349 | 343, 345–346, 367, 371 |
| EEPROM ownership, command and data window | 260–263 | 331–334 | 353–356 |
| Integrated PHY ID MSB and MI assignment | 148, 264–267 | 210, 335–338 | 231, 357–360 |

SM Status excludes Activate. System Time latches on the low byte.
Only `consume-al` reads AL Control and can release a mailbox with
Device Emulation off. The generic case command refuses this operation.
PHY register 2 avoids the link and interrupt latches. Require an isolated
peer, stable management assignment and verified wiring for the MI claim
(notes 25 and 33 on 52, 29 and 37 on 53/54). EEPROM reads also require
stable assignment, fitted capacity and readback of release. Retained
the [prompt 28](prompt_28.md) limits on disputed command rights
(52 notes 19–22 and 53/54 notes 22–25). Verify with an independent reader
under bench 72. No EEPROM data write or general register write.

### Simulation and reviews

The [wire suite](../../tests/test_console.cpp) compares direct public
calls against console dispatch on separate models of LAN9252, LAN9253
and LAN9254. Synthetic design 1234h, silicon 5678h, CHIP_MODE 00, four-wire
SPI 80h mode 3, 20 MHz READ or 40 MHz FASTREAD, ceiling 40 MHz, external
EEPROM with one address byte, SPI configuration zero on 53/54. Compared
MOSI, MISO, RX length, CS count, release and model state. The [fixture
suite](../../tests/test_fixture_cases.cpp) also exercises the six new
registrations under refusal, short, late, lost, reset and failed-release
injections.

| Operation | Model evidence |
| --- | --- |
| Probe and validation | Four cold probe exchanges followed by 51 on 52 or 55 on 53/54 for validation. |
| Reads | SM Status took 4, AL events and 64-bit time each took 8, diagnostics took 114 or 118, and AL consumption took 4. |
| Managed reads | PHY B took 164 exchanges with restoration. Word 60 took 92 or 96 exchanges and returned all 4 or 8 bytes. |
| Batch | Eight counter samples took 8 exchanges and eight SM0 reads took 32. Each batch shared a 2 ms deadline. No partial samples on failure. |
| Recovery | Lost AL DATA retained completed consumption. A late EEPROM claim on exchange 19 retained outstanding CSR, possible write and unresolved claim. CS failure during stress stopped at 6. No replay. |

[Executable transcripts](../../tests/test_console.py) check fragmented
and binary input, lengths, overflow, excess arguments, invalid indices,
recovery at LF, one terminal line, version identity, busy and unwired
owners, repeated IDs and maintenance gates. Corrected the late injection
to target cold CSR launch at exchange six. Both CSR outstanding and
possible host write remain open. Initialized the full scratch DWORD in
the model. With maintenance enabled and literal `CONFIRM`, scratch took
20 exchanges and digital reset took six, advancing generation to 6.
The disabled build refused both with zero port callbacks.

Two fresh parallel read-only reviews covered sources and rights, and
independent vectors. Reproduced and fixed a truncated request prefix
that reserved the maximum ID. Suppressed spurious operation details on
a closed controller. Reject inconsistent EEPROM capacities before callbacks
and allow later validation. Enforce and report the full exchange bound
for batches separately from the per-sample case limit.

Compared all 309 [inventory rows](../reference/chip-inventory.json)
with the base. Updated 20 rows, preserving earlier test links and
selectors. Of 171 operation rows, 29 link to selected cases and 142 have
exclusions. Across all rows 69 link to cases and 240 give reasons.
Links cover the selected direction only. For example, observing PHY ID
does not test replacing it. The checker passed 132 selectors and all
15 rejection tests. A separate optimized replay checked every one of
the 17 names and stale repeats on each model with maintenance off and on.

### Local checks and next work

- GCC 15.1 strict C++17 Debug with trapping UBSan, libstdc++ assertions,
  exceptions and RTTI disabled passed 42/42 suites with both switches
  off and both on. Reran the three focused suites in both configurations
  after adding the transcript inventory check. Optimized NDEBUG wire
  and executable replays against extracted headers also passed with
  library features and maintenance set oppositely in both directions.
- Verified 62 packaged files each with PlatformIO 6.1.19, managed 6.2.0
  and ESP-IDF component extraction. Both native PlatformIO clients and
  both extracted CMake client modes passed. Used isolated matching tools
  for 6.1.19. Cases, console and tests stayed outside the packages.
- ESP-IDF 6.1.1 wrapper activation failed on the inaccessible esp-clangd
  directory. Used process-local paths to installed tools. The extracted
  component built for ESP32-S3 in packaged, offline and compile-only
  declared apps with 31 component objects, ELF and binary each. Separately
  compiled the console against extracted headers with Xtensa GCC 15.2
  in both settings. Record, runner and parser fit 256, 512 and 192 bytes
  respectively. No target execution or console integration into those apps.

Await the wrapper's native Release and repository receipt, phase c
independent review and phase d clean acceptance. Hosted CI deferred.
Clang and ASan unrun. No hardware access, physical measurements,
interoperability or conformance evidence.
