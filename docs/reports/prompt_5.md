# Prompt 5 — Build a scripted chip model for all host tests

Status: PARTIAL
Revision: 6a8497842e2537e56a283fb4b7d316d698151bdd
Output: chip-model
Checks: PASS

## Evidence

Phase b started on clean main at the revision above, aligned with origin/main
at dispatch. [Prompt 4](prompt_4.md) closed in `44819ab`. Only its evidence
and the changelog changed since its accepted source `0b10fc3`. The probe,
port and operation result still match that source. The prompt checker
selected 5. The inventory self-test passed with 309 rows, 122 selectors and
11 rejected mutations. No inventory row belongs to prompt 5.

### Working changes on this base

- [ChipModel.h](../../tests/support/ChipModel.h) supplies the test port,
  controllable bus time, per-chip reset generation, READY and wake states,
  independent maps, command engine and a limited core register bank. Its
  only driver include is `HostProbe.h` for the callback contract. The model
  calls no driver codec, address lookup or capability helper.
- [test_host_probe.cpp](../../tests/test_host_probe.cpp) replaces the
  call-number reply array with this decoder. The eight original wire cases
  retain literal MOSI and identity expectations. The admission, polling,
  reset, nested probe, transport and simultaneous fault cases run on all
  five maps at 40 MHz. The original positional caller remains unchanged.
  The tests cover four-wire SPI, external EEPROM defaults, LAN9252/53/54
  in 0x80 and LAN9253/54 in 0x82, with synthetic revision 0x1234.
- [test_chip_model.cpp](../../tests/test_chip_model.cpp) sends hand-written
  frames through the port. [CMakeLists.txt](../../CMakeLists.txt) registers
  `chip_model` alongside `spi_host_probe` with a 15-second timeout. Both
  suites use explicit failure checks in Release. No driver or public API
  changes.

### Sources and limits

All 32 cached PDFs verified offline. The following page numbers use the
[primary editions](../reference/README.md) in LAN9252, LAN9253, LAN9254 order.

| Behavior | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| SPI pin mux, system map, manual wake and rising CS | 12–16, 34, 46, 104 | 13–14, 42, 55, 145 | 13–15, 42, 55, 166 |
| READ, FASTREAD and WRITE | 103, 106–108, 113, figures 10-4, 10-5, 10-11 | 142–146, 150–153, 160–161, figures 9-6, 9-7, 9-13 | 163–167, 171–174, 181–182, figures 9-6, 9-7, 9-13 |
| Direct fetch, padding, buffering and access errors | No direct map | 166–172, 176 | 187–193, 197 |
| CSR sequence, DATA selection, size and alignment note 4 | 209–210, 217–218 | 277–278, 287–288 | 298–299, 308–309 |
| Core resources, DL, AL Control note 8, status code and PDI | 227–228, 238–242 | 297–298, 307–311 | 318–319, 328–332 |
| AL events, watchdog, external EEPROM, user RAM and host identity | 252–253, 259, 261–262, 293, 302–304 | 323–324, 330, 332, 364, 376–377 | 345–346, 352, 354, 386, 398–399 |

The fixture scripts a loaded external EEPROM with one address byte.
Device emulation is off for AL Control. The fixture models single system
DWORDs, selected direct spans and aligned 1/2/4-byte CSR commands below
0x1000. Timing and engine progress are scripted. Model errors diagnose
unsupported frames or rights violations in a test. They do not predict a
physical SPI error return. The system, core and reset hooks are extension
points for FIFO engines, SyncManager buffers, AL events, clocks, EEPROM,
MII and PHYs. Later tests should extend this model. Full peripheral behavior,
multiword frames, electrical timing and actual reset defaults for undefined
RAM remain outside this simulation.

### Focused checks and review

- GCC 15.1.0 strict C++17 Debug with workflow warnings, exceptions and RTTI
  disabled, UBSan traps and libstdc++ assertions passed all seven registered
  suites. An isolated copy of `src/HostProbe.cpp` with all four payload
  bytes reversed failed all eight original identity cases, exit 1. The
  unmodified decoder passed. The mutation stayed outside the checkout.
- The probe suite cut every original frame before each byte in all three
  phases, 186 cases. It checked the exact transmitted prefix length, CS
  count, partial BYTE_TEST data, no published word and no replay. Raw tests
  reject incorrect SI, length, dummy, opcode, alignment and direction.
  They distinguish physical clocks and accepted effects from reported
  counts, including lost replies, reset, stuck busy and failed release.
  Separate buses permit nested probes. A shared bus excludes a second CS
  until its owner releases the bus.
- Independent source and vector reviews both found that early CS could hide
  an accepted direct FASTREAD. Six cases failed before correction. On each
  direct map the AL Control fetch now starts after the length byte, even
  before the first dummy. The tests preserve the first shifted byte and
  clear only event bit 0. READ fetch starts at address completion. Additional
  review corrections track a pending rising CS across failed release,
  distinguish an initialization pulse from manual wake and classify CSR
  process RAM as unsupported by this fixture. The cited procedures permit
  indirect RAM access starting at 0x1000.
- Real package checks verified 27 files per archive with no test files.
  The extracted native consumer passed with PlatformIO Core 6.2.0 and
  isolated 6.1.19, native 1.2.1. Both CMake consumer modes passed.
  The extracted ESP-IDF component and separate example built for ESP32-S3
  with Xtensa GCC 15.2.0. SDK activation via `idf.cmd` could not find
  `esp-clangd`. The same 6.1.1 SDK at pin `051e4c4` built via its
  environment helper and `idf.py` with process-local tool paths.

The checks above cover the phase b working diff. The wrapper's checkpoint
receipt, full phase c review and clean phase d acceptance are pending.
Hosted GCC, Clang, sanitizer, package and ESP32-S3 jobs remain deferred.
No local Clang or ASan run, hardware access, bench measurements,
interoperability or conformance evidence.
