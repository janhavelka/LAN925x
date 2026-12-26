# Prompt 35 — Exercise the public chip API from a standalone client

Status: PARTIAL
Revision: 037cefb41cfbb979f5027abd1e3a54a63ffd0861
Output: portable-client
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [35](../prompts/35_portable-consumer.md) with 34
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

Phase c independent review and phase d clean wrapper acceptance remain.
Hosted CI deferred. Clang and ASan unrun. These are host simulations and
compile checks only. No hardware, physical timing, stack interoperability
or conformance evidence.
