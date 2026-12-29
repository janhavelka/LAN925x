# Prompt 35 — Exercise the public chip API from a standalone client

Status: COMPLETE
Revision: 58023938fe19d92436b79f26812c3f6ff392c076
Output: portable-client
Checks: PASS

## Evidence

### Phase b delivery

Phase b began with main equal to origin/main at
`037cefb41cfbb979f5027abd1e3a54a63ffd0861`.
Eligibility selected [35](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/35_portable-consumer.md) with 34
complete. Checked the producer reports for [recovery](prompt_14.md),
[external EEPROM](prompt_28.md), [host timers](prompt_31.md),
[pins](prompt_32.md), [diagnostics](prompt_33.md) and
[stack access](prompt_34.md) against the current source, tests and
package inputs. Results below cover the working changes on this base.

- The [portable client](../../examples/portable/Client.h) uses public
  operations through one synchronous dispatch per start or check. The
  owner serializes the whole sequence and shares one stop flag per bus.
  The [launcher](../../examples/portable/main.cpp) supplies the host
  models, a mock wakeup, opaque images and external reset stimulus.
- [CMake](../../CMakeLists.txt) builds the launcher with examples in
  a full checkout and registers three separate [contract cases](../../tests/test_portable.cpp)
  with tests enabled. See the [commands](../../examples/README.md#two-controllers-in-a-full-checkout).
  The source list and export lists stay unchanged. No new silicon rows
  belong to this prompt.
- All three parts use synthetic design revision 1234h, silicon revision
  5678h, CHIP_MODE 00, four-wire Microchip SPI 0x80 mode 3, 40 MHz actual
  clock and board ceiling, and external EEPROM with one address byte.
  LAN9253/54 declare SPI configuration zero. No pad drive, provisioning,
  stack, application service or interpretation of image bytes.

### Source and firmware review

Verified all 32 cached PDFs offline and checked these printed pages
of the [Microchip data sheets](../reference/README.md). The example
uses the existing startup, event, FIFO, time and diagnostic operations.

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| First SCS# rise and BYTE_TEST | 104 | 145 | 166 |
| FIFO sequence and valid bytes | 210–213 | 279–281 | 300–302 |
| PDI Control and EEPROM note 10 | 242 | 311 | 332 |
| AL mask and request | 250, 252–253 | 321, 323–324 | 343, 345–346 |
| Manager status and activation | 274–275 | 345–346 | 367–368 |
| PDI system time latch | 278 | 349 | 371 |

Two fresh parallel read-only reviews covered firmware use and independent
vectors. No missing chip primitive, private driver dependency or example
logic in public headers. The [adapter limitations](prompt_34.md#adapter-review)
still apply. The model supplies stable, enabled mappings. A passive manager
snapshot alone cannot prove those conditions. Diagnostics can restart the
PDI watchdog. System time capture supplies no synchronization verdict.

The firmware review found that recovery from an uncertain mask write
needed a public routing check. Confirmed the [recovery rule](../architecture.md#recovery)
and added a stepped poll after each affected restart. It sees the entire
reset mask 0x00FFFF0F and a deliberately masked manager activation still
pending. The vector review suggested changing activation as the recheck
starts. The completed image stays private and the old transmit window
fails before CS. Both additions passed on each part.

### Simulation and limits

Each case rotates the first and second device through 52/53, 53/54
and 54/52. A 128-byte adapter is capped at 64 wire bytes per exchange.
The model charges 16 µs per completed callback, with no scheduler delay.
One absolute deadline 2,000 µs from entry covers each operation including
the whole event pass. Each dispatch checks elapsed time against 2 ms and
the exclusive 32 ms ceiling. The normal peak was three exchanges and
48 µs. A deliberately late callback reached 2,000 µs and failed.

| Operation | Maximum exchanges per start / check | Maximum total | Observed successful total |
| --- | --- | --- | --- |
| Cold startup, 52 / 53–54 | 1 / 2 | 53 / 57 | 52 / 56 |
| Checked PDI byte | 2 / 2 | 4 | 4 |
| Mask replacement with readback | 3 / 2 | 8 | 8 |
| Poll or recheck | 2 / 2 | 8 | 8 |
| Passive manager status | 2 / 2 | 16 | 16 |
| One 112-byte image in either direction | 3 / 2 | 60 | 8 |
| System timestamp | 2 / 2 | 8 | 8 |
| Two-port diagnostics, 52 / 53–54 | 1 / 2 | 114 / 118 | 114 / 118 |
| Bind, revoke or notify | 0 | 0 | 0 |

Two polls per host phase, one EEPROM pair and one poll per CSR or
FIFO wait. With 28 padded words even one word per grant bounds a read
or write at 60 exchanges. Poll, read and recheck together allow 76
and used 24. SM2 at 0x1100 and SM3 at 0x1250 each reserve three copies.
Compared exact FIFO frames, CS, RX lengths, delivery and pending events.
Read payloads split 60 + 52 bytes on LAN9252 and 56 + 56 on LAN9253/54.
Writes split 60 + 52 on all three. A denied read preserves the notification.
Explicit revocation between transactions rejects a saved window silently.

- `portable_independent` loses a reply after an accepted mask launch.
  The other device completes its work while the first command remains
  outstanding. The write can complete without another host exchange.
  External reset and startup restore access without replay. Also checked
  short, late and reset interruptions and a lost second FIFO payload.
- `portable_refusal` refuses the first exchange before CS. The native
  error survives, readiness and the mask are unchanged and both clients
  can continue on the shared bus.
- `portable_release` fails CS release at the mask launch. Both clients
  stop, including discovery. The owner invalidates both bindings, restores
  CS and exclusivity, resets both devices and advances generations.
  Only fresh startup restores data access.

### Phase b checks

- The first focused run incorrectly expected the model's sleep wakeup
  flag after reset. Checked the reset path and replaced that assertion
  with both BYTE_TEST frames and the zero reply before the first CS rise.
  All three focused cases passed after correction and after review fixes.
- Strict C++17 Debug with trapping UBSan and libstdc++ assertions passed
  all 39 suites and the launcher with features off and on. The inventory
  self-test passed 309 rows, 132 selectors and 11 rejection cases.
- Verified 62 files each in PlatformIO 6.1.19, managed 6.2.0 and ESP-IDF
  extractions. Both PlatformIO native clients and the extracted CMake
  target and source consumers passed. A temporary headless CMake client
  built and ran against the component's library files alone with tests
  and examples absent. It checked startup refusal on an empty port.
  Both feature settings passed. Explicit client instantiation used only
  public library headers. Optimized NDEBUG UBSan replays against the same
  library passed all three cases in both settings.
- ESP-IDF 6.1.1 at `051e4c4e` failed wrapper activation because esp-clangd
  was unavailable. Used the installed side-by-side tools with process-local
  paths. The packaged consumer, offline and compile-only declared ESP32-S3
  builds each produced 31 component objects, ELF and binary.

### Phase c independent review

Phase c began with main equal to origin/main at
`7a6ef3e7b59358e0b6b047e1d70051c2381d1eba`.
The native receipt on `037cefb` covered the phase b working changes.
Both inventory checks, whitespace, configure, build, 39 suites,
eligibility, reports and both repository checks passed.

Reviewed the eight-file change with two fresh parallel read-only reviews
of source rights and test vectors. Verified the 32 cached originals and
rechecked the pages above. SM3 starts at register 0818h. Only the network
can change its start address and only while disabled. See DS00001909A
p. 272, Table 12-17 and note 35, DS00003421B p. 343 and DS00003422B
p. 365, Table 11-20 and note 39. The remap test changes the simulated
network configuration after disabling SM3. The client only reads it.

Reproduced four failures on each part before changing
[Client.h](../../examples/portable/Client.h). The public
[mapping lifetime API](../architecture.md#mapping-lifetime) covers all
four cases. No missing chip primitive, private dependency or change to
public headers, package inputs or the prompt 34 adapter exceptions.

- A withdrawal during manager sampling could produce a fresh token.
  A mismatched live span also left old tokens usable. Keep a candidate
  for the declared span private across the read. Check the observed span
  and epoch before returning it and revoke saved bindings on mismatch.
- A withdrawal during recheck could publish a completed image without
  any AL indication. A refusal before CS could hide a disabled SM3 and
  leave the old send usable. Check the token again before exposing bytes.
  Revoke on an incomplete wake pass or observed activation. Keep the
  completed FIFO result and first recheck error separately. Only
  `received` supplies bytes to the caller.

### Phase c checks

- The [contract tests](../../tests/test_portable.cpp) now reach both
  startup maxima with one low READY sample. A nine-byte port forces 28
  one-word bursts per direction, 60 exchanges per image and 76 for the
  event pass (1,216 µs simulated). The 64-byte cases retain their counts.
  Checked that a stopped bus prevents even the new binding observation.
  A lost second read payload leaves FIFO and buffer obligations despite
  a completed model handoff. Startup stays silent until external reset
  advances the generation. No replay.
- Both strict C++17 Debug configurations with trapping UBSan and
  libstdc++ assertions passed all 39 suites and the launcher. The
  inventory self-test passed 309 rows, 132 selectors and 11 rejections.
- Verified a fresh 62-file ESP-IDF extraction. Built and ran the stripped
  headless client, instantiated the portable client against public headers
  and passed the three optimized NDEBUG UBSan replays with features off
  and on. Corrected a temporary compiler flag filter that picked up the
  output switch during the first compile-only check.
- A temporary optimized sweep withdrew ownership at each of 16 manager
  exchanges. At each of eight recheck exchanges it separately injected
  withdrawal, pre-CS refusal and failed release. All 120 cases per feature
  setting passed across the three chips. No withdrawn image escaped and
  no saved send reached CS.
- Matched all 62 package inputs in each phase b extraction, comparing
  the component manifest as YAML. Reran both PlatformIO native clients
  and both CMake consumer modes successfully. Verified the unchanged
  ESP-IDF 6.1.1 application inputs and three ESP32-S3 builds with 31
  component objects, ELF and binary each. No target rebuild this phase.

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the revision
above. Both inventory checks passed on the phase c changes. The clean
acceptance receipt passed whitespace, strict C++17 Release configure
and build, 39 suites including all three portable cases, the offline
budget example, eligibility, reports, repository integrity and 13
repository tests. LAN9253 used 592 and 640 bytes with four managers.

Two fresh parallel read-only reviews found no blocker. Rechecked the
phase c diff, ownership split, example and shared source list. The
client uses public chip operations throughout. The simulated transport
stays in the checkout. The caller still owns mapping approval, bus
recovery and reset generation. Verified 32 cached PDFs and rechecked
SPI startup, FIFO, PDI selection, AL events, manager changes and time
capture on all three parts against the cited pages.

- Both Debug UBSan builds passed 39 suites and the launcher again.
  Separate strict Release builds ran the launcher with tests disabled
  and all three portable cases with examples disabled. The inventory
  self-test passed 309 rows, 132 selectors and 11 rejection cases.
- Rebuilt the stripped headless consumer from the verified component
  with both feature settings. Public-only client instantiation, the
  three optimized UBSan cases and all 120 fault injections passed in
  each setting. Normal dispatch peaked at three exchanges and 48 µs.
- Matched all 62 package inputs against the earlier extractions.
  Both PlatformIO native clients and both CMake consumer modes passed
  again. Verified the three unchanged ESP32-S3 builds against their
  application inputs, SDK version, target, 31 component objects, ELF
  and binary. No target rebuild was needed for closure.

Closure changes only this report, the index and the ledger. Eligibility
selects [36](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/36_fixture-cases.md) with 35 complete.
Hosted CI deferred. Clang and ASan unrun. These are host simulations and
compile checks only. No hardware, physical timing, stack interoperability
or conformance evidence.
