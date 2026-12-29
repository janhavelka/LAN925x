# Prompt 5 — Build a scripted chip model for all host tests

Status: COMPLETE
Revision: e7ff1cef485f04f36310724de65476cfd9b45462
Output: chip-model
Checks: PASS

## Evidence

Phase d accepted the clean revision above on main, equal to origin/main
at dispatch. The review covered the full diff from the phase b base
`6a8497842e2537e56a283fb4b7d316d698151bdd` through the implementation at
`af78f133dbc1e18dd933c2946b7e110315199575` and the phase c corrections.
The wrapper's first native receipt covered the phase b working diff. Inventory,
whitespace, Release configure and build, all seven CTest suites, eligibility,
reports, repository integrity and all 13 repository tests passed.

[Prompt 4](prompt_4.md) closed in `44819ab`. Only its evidence and
the changelog changed between its accepted source `0b10fc3` and the
phase b base. The probe, port and operation result still match that source.
The prompt checker selected 5 through phase c. The inventory self-test
passed with 309 rows, 122 selectors and 11 rejected mutations. No inventory
row belongs to prompt 5.

### Phase b implementation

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

### Phase b focused checks and review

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

### Phase c independent review and fixes

Two independent reviewers worked in parallel on sources and PDI rights
and on vectors and coverage. The lead checked the original PDF figures and
notes above, the original probe cases, driver, model, tests and package lists.
All 32 cached documents verified offline. Expected wire bytes and identities
are independent of the production decoder. Zero dummy data is a fixture
convention. The SPI diagrams leave that input unspecified.

- Both reviews found lost effects in direct BYTE-buffered writes.
  On both direct maps the old model discarded the accepted AL Status Code
  bytes at `0x0134–0x0135` when the next address was unmapped. It also
  discarded repeated writes to the same user RAM byte. Both regressions
  failed before the fix. `ChipModel.h` now applies and counts each byte in
  order. The compatibility command address `0x0304` on these maps names
  a PDI read-only RX counter (DS00003421B p. 325 and DS00003422B p. 347).
- A partial system DWORD can corrupt its target on a rising CS in direct
  mode (DS00003421B pp. 160, 166 and DS00003422B pp. 181, 187).
  `systemWriteUncertain` records this risk even across a failed release.
  No value is fabricated. Compatibility ignores an incomplete write
  (also DS00001909A p. 113). `test_chip_model.cpp` checks each payload
  boundary on all five maps and delayed release on both direct maps.
- The lead reproduced 24 failures where a stuck-busy injection after
  output began undid the scripted completion of a CSR poll. The fixture
  steps the engine at DWORD output start. Later faults now preserve both
  the sampled command and the AL Control acknowledgement. All 53 READ
  and FASTREAD poll boundaries passed on the three compatibility maps.
  The raw frame helper now checks exact physical and returned lengths.
- The vector review identified missing frequency combinations.
  `test_host_probe.cpp` now runs the original 20, 30, 30.000001, 40 and
  80 MHz cases on each of the five profiles, including all eight original
  vectors. All 25 identities and 606 early CS cuts passed. The isolated
  reversed payload decoder failed all 25 identity checks, exit 1.

### Phase c checks on the working changes

GCC 15.1.0 strict C++17 Debug with the phase b warnings, UBSan traps and
libstdc++ assertions passed all seven registered suites. A separate
temporary harness passed 4,608 direct write cases combining constant and
incrementing addresses, short clocks, lost replies, late return, release
failure and reset. It checked the accepted byte count, RAM, generation,
RX prefix, clock and bus ownership. The inventory self-test passed.
All 27 exported files matched both phase b PlatformIO extractions and
the ESP-IDF extraction, comparing YAML content for the manifest. None
contained tests. Phase c changes only test code and evidence.

### Phase d acceptance

- The wrapper passed the phase c checkpoint checks on the working changes
  above `af78f13`, including both inventory checks and seven Release suites.
  Its separate clean acceptance receipt for `e7ff1cef` passed whitespace,
  strict C++17 Release configure and build, all seven CTest suites, prompt
  eligibility and reports, repository integrity and all 13 repository tests.
  The LAN9253 budget example reported 592 B and 640 B used as expected.
- Two fresh independent reviews confirmed the corrected register rights,
  byte and event effects, and the five-profile probe replay against the
  cited sources. They found no acceptance blockers. The expected frames
  and identities remain independent of production code.
- On the accepted sources, the isolated reversed decoder failed all 25
  identity cases as expected. The temporary UBSan write harness passed
  all 4,608 cases again. Another 1,600 direct READ and FASTREAD cases on
  LAN9253 and LAN9254 checked AL Control and watchdog acknowledgements
  across early CS, lost replies, late return and failed release. Each
  checked the received prefix and isolation of a second chip on the bus.
- All 27 shipped files still matched the three phase b extractions, with
  YAML content compared for the ESP-IDF manifest. Closure changes only
  this report, the report index and the ledger. The checker selected
  [prompt 6](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/6_host-framing.md) after closure.

Hosted GCC, Clang, sanitizer, package and ESP32-S3 jobs remain deferred.
No local Clang or ASan run, hardware access, bench measurements,
interoperability or conformance evidence.
