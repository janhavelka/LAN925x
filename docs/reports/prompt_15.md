# Prompt 15 — Expose link and application register handshakes

Status: PARTIAL
Revision: 6565010dbed71251555e4c0c06f1c4fd0567fe76
Output: al-dl
Checks: PASS

## Evidence

### Phase b implementation

The wrapper reported clean main equal to origin/main at the revision
above. Eligibility selected 15 with 14 complete. Rechecked the
[checked-writes producer](prompt_13.md), its DATA staging and
single-launch behavior, [startup](prompt_11.md), field ownership and
[recovery](prompt_14.md) against the current source, tests and manifests.
Results below cover the working changes on that base.

- [Controller.h](../../include/LAN925x/Controller.h) and
  [AlDl.cpp](../../src/AlDl.cpp) add stepped and blocking operations.
  The controller retains the validated Device Emulation setting.
  [CoreAccess](../../src/CoreAccess.cpp) keeps the same session through
  the final field, with one absolute deadline and reserves for later
  frames. No general write grant or read-modify-write. See the
  [limits and recovery](../architecture.md#link-and-al-registers).
  The source list and both export manifests include the new source.
- [FieldAccess](../../src/FieldAccess.cpp) adds the
  [passive masks](../reference/register-catalog.md#passive-reads).
  The link snapshot checks the descriptor against verified straps,
  distinguishes alias from address and reports configured ports only
  in the three decoded masks. The raw masked DL registers retain their
  defined fields. No snapshot consumes AL Control.
- [OperationResult](../../include/LAN925x/OperationResult.h) appends
  operation identifiers. Rebuild consumers for the controller change.
  Keep separate progress for the AL Control read and alias, code and
  status writes. The caller chooses status and code. Neither successful
  consumption nor an error triggers a transition or another attempt.

### Source and direction review

Verified all 32 cached PDFs offline. Reviewed the three
[Microchip editions](../reference/README.md) for four-wire SPI
`0x80` with external configuration EEPROM and synthetic revisions.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Pin mux, PDI and chip mode | 12–16, 242, 296 | 13–14, 311, 368 | 13–15, 332, 390–391 |
| CSR read and write figures | 12-10 and 12-11, 209–210 | 11-12 and 11-13, 277–278 | 11-12 and 11-13, 298–299 |
| DATA and CMD including alignment note 4 | 217–218 | 287–288 | 308–309 |
| Descriptor, address and alias | 229, 231 | 299, 301 | 320, 322 |
| DL Control, offset and status | 236–239 | 305–308 | 326–329 |
| AL notes 8–9, code and RUN override | 239–241 | 308–310 | 329–331 |
| Device Emulation and event bit 0 | 243, 253 | 312, 324 | 333, 346 |

Port Descriptor, station address, DL Control and DL Status are
PDI read-only. DL Control bit 24 enables the alias. Bit 19 is defined
only on LAN9252. The PDI can replace the alias on all three parts.
AL Control has an R/WC hazard label. Note 8 assigns acknowledgement
to either byte read. Expose one word read and no PDI write. The
[event notes](../reference/events-and-clocks.md#who-acknowledges-each-al-event)
explain the bit 8 reference versus byte `0x0141[0]`.

AL Status is PDI-writable only with Device Emulation off. Status Code
is separately R/W. The operation refuses the whole pair when emulation
is on. It checks startup before CS and the live configuration before
staging either word. Exclude reloads. The manuals give no order.
Code first follows stack practice and leaves a visible partial update
if the second write fails. A valid status change disables RUN override.

### Model, review and checks

Extended the [chip model](../../tests/support/ChipModel.h) before
implementing the operation. Updated the [inventory](../reference/chip-inventory.json)
and registered [al_dl](../../tests/test_al_dl.cpp). Extended
[field_access](../../tests/test_field_access.cpp) and
[csr_write](../../tests/test_csr_write.cpp) for passive and denied access.

- The race fixture rejects a second network request until the first
  read executes. A single `02 03 04 20 01 02 C0` launches the read.
  Request B arrives before DATA. Both with and without a lost DATA
  reply, B remains pending alongside the SM2 event. Only an explicit
  second consume clears B. With the same valid EEPROM status and
  Device Emulation on, the model mirrors requests without an event.
- Exercised exact wire bytes, CS, RX, counts, effects and bounds for
  both APIs at 20, 40 and 80 MHz on every supported chip mode.
  Injected seven faults per exchange across the four operations
  (840 cases). Another 96 cases varied clocked launch prefixes from
  zero to seven bytes with identical unknown progress. Only complete
  frames took effect. Checked reentry, abandonment, a second controller,
  stopped time, loss of generation, silent refusals and startup recovery.
  Fixed the initial recovery test to use a fresh deadline after a late
  return.
- Two fresh parallel read-only reviews covered sources and independent
  vectors. The rights review found no blocker. Confirmed the vector
  finding on all three models. Abandonment after exchange 8 of a
  single-poll pair left the code complete with no open flag. Now
  `writePossiblyCommitted` stays set through the gap until status
  completes. Added regressions for abandonment, expiry and reset there.
  Resolve `csrCommandOutstanding` before reuse and restore the whole
  bus on `busNotReleased`. Resolve possible consumption with the peer.
  Native and cleanup errors remain separate. No retained transfer,
  FIFO or buffer obligations arise.
- GCC 15.1 strict C++17 Debug with workflow warnings, trapping UBSan,
  libstdc++ assertions, no RTTI or exceptions passed isolated headers
  and all 17 suites with features OFF and ON. Inventory checks passed
  309 rows, 132 selectors and 11 rejected mutations.
- Verified all 41 files per corrected extraction including the serialized
  component manifest as YAML. PlatformIO 6.2.0 and 6.1.19 used separate
  cached SCons and passed both native clients. The upgrade check was
  unavailable. Both CMake consumer modes passed. On each extraction
  an optimized NDEBUG UBSan run passed the AL/DL suite, 5,632 port mask
  combinations and 24 success or exhaustion cases at 65,535 polls.
  Maximum successes used 327,690 exchanges for a snapshot, 196,614
  for a pair and 65,538 for a consume or alias write. The work space
  measured 704 bytes on Windows x86-64.
- ESP-IDF 6.1.1 at `051e4c4e` with Xtensa GCC 15.2 built the ESP32-S3
  consumer, offline and declared compile-only configurations. Verified
  all eleven component source paths and objects per build. Activation
  lacked esp-clangd. Used the pinned environment helper and process-local
  paths and version. Stopped the stalled earlier compiler cache build
  and built the corrected extraction without that cache.

After LF normalization, repacked all three packages and compared the
41 files per extraction with the tested packages. Only line endings
in the changelog and AlDl.cpp differed. Reran both UBSan modes.
All 1,793 documentation links passed the offline check. Whitespace
passed and eligibility still selected 15 with 14 complete.

Phase c still requires independent review of the full checkpoint.
Wrapper Release and repository receipts and phase d acceptance are
pending. Hosted GCC, Clang, sanitizer, package and target jobs remain
deferred. No local Clang or ASan run, hardware, physical timing, master
interoperability or conformance evidence. Peer measurements remain with
[prompt 69](../prompts/69_manager-capture.md).
