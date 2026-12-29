# Prompt 41 — Run the console on Arduino-hosted ESP32-S3

Status: COMPLETE
Revision: ae5e65a98ca8d365b4d55fa07e903b93b0d16fc7
Output: arduino-console
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the phase b base
`d8fc4e1f9dc8cdd5e8ee54ef2b812177ebaebd31`.
Eligibility selected [41](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/41_arduino-console.md) with 40
complete. Reviewed [standalone evidence](prompt_39.md), the shared
console, cases, [S3 adapter constraints](../reference/esp-idf.md),
examples, package inputs and the local workflow. Results below cover
the working changes on this base.

The [checkout example](../../examples/02_arduino_bringup_cli/README.md)
defaults to an empty setup and one delay per loop. A numeric opt-in
selects the private build-time declaration. Check device, both revisions,
four-wire SPI 80h mode 0, board ceiling, external EEPROM, straps, pins
and firmware identity before initialization. Reserve SPI for one owner.
The [adapter](../../examples/02_arduino_bringup_cli/src/main.cpp)
checks the configured divider at open and after transaction acquisition.
The [shared port](../../examples/esp_idf_bringup/main/Port.h) stages
one aligned frame up to 64 bytes with manual CS. No new chip operation,
case, register inventory row, public API or manifest dependency.

The [case runner](../../examples/common/FixtureCases.h) and
[parser](../../examples/common/Lan925xCli.h) distinguish `source=console`
and `end console` from simulated and measured results. Cached and
failed replies retain their original labels. No peer, reset, scratch,
MII or EEPROM management grants. Maintenance stays disabled. Even
passive cases can issue CSR commands, wake the part or refresh its
PDI watchdog. Stop on uncertainty and follow the
[recovery table](../architecture.md#recovery).

### Sources and limits

Checked the installed [pioarduino 55.03.311 release](https://github.com/pioarduino/platform-espressif32/releases/tag/55.03.311),
Arduino-ESP32 3.3.11 and IDF 5.5.5 headers and S3 flags. The
[SPI class](https://github.com/espressif/arduino-esp32/blob/189089bb76e74978dc95abebefdad42b0d421ba9/libraries/SPI/src/SPI.cpp#L196-L220)
acquires a lock without a finite timeout. The
[HAL transfer](https://github.com/espressif/arduino-esp32/blob/189089bb76e74978dc95abebefdad42b0d421ba9/cores/esp32/esp32-hal-spi.c#L1538-L1610)
reads whole TX words, programs exact bit lengths and spins on update
and completion. The [divider conversion](https://github.com/espressif/arduino-esp32/blob/189089bb76e74978dc95abebefdad42b0d421ba9/cores/esp32/esp32-hal-spi.c#L1755-L1775)
uses the APB frequency on S3. Check electrical timing separately.
The 64-bit timer can detect late completion only after return.
Transfer and unlock have no status. Requested counts assume complete
transfer and retirement. Independent supervision and isolation remain
necessary. Bench qualification uses the ESP-IDF port.

Verified the 32 cached PDFs. Reviewed DS00001909A table 10-3 and figures
10-17/18 p. 119, notes 3–5, and DS00003421B and DS00003422B table 9-4
pp. 178 and 199 respectively, notes 11–12 and the sampling caution.
READ stops at 30 MHz. The higher rate uses FASTREAD. The adapter's
1 µs delay requests for CS setup, hold and inactive time give no
measurement of actual margins.

Two parallel read-only reviews covered sources and rights and independent
vectors. Checked the [DevKitC-1 header tables](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html#header-block)
and [pin restrictions](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/api-reference/peripherals/gpio.html).
Excluded absent GPIO33/34, straps, native USB and both LED positions
in addition to flash and UART0. The build targets the N8 variant.
Added assertions for the probe value and both watch samples.
The [runtime](https://github.com/espressif/arduino-esp32/blob/189089bb76e74978dc95abebefdad42b0d421ba9/cores/esp32/main.cpp#L51-L68)
can set UART0 pins before setup. Silence applies to the application.
The [serial write](https://github.com/espressif/arduino-esp32/blob/189089bb76e74978dc95abebefdad42b0d421ba9/cores/esp32/HardwareSerial.cpp#L586-L589)
returns the requested length. A simulated short write tests the sink
failure path only.

### Focused checks

- Strict GCC C++17 Debug, trapping UBSan, libstdc++ assertions, RTTI
  and exceptions off. Seven focused CTest suites passed with options
  and maintenance off, then with both on. Ran
  [arduino_console](../../tests/test_arduino_console.cpp), idf_port,
  idf_exerciser, fixture_cases, console_wire, console_transcript and
  fixture_runner. Model vectors covered LAN9252/53/54 at 20 and 40 MHz,
  synthetic 1234h/5678h revisions, external EEPROM, three exact probe
  frames, 51/55 startup exchanges, silent refusals, CRLF, duplicate
  requests, stopped output, late completion and failed CS release.
- Ten temporary host stub trials of the actual setup and loop passed.
  Checked absent and zero opt-in, normal FASTREAD, zero boot ID, busy
  SPI, failed begin, one-Hz mismatch at open and after acquisition,
  failed release and a late transfer without replay.
- Both fresh 62-file extractions passed ten standalone header builds,
  CMake target and source consumers, archive checks and external client
  checks. Managed PlatformIO native ran the 112-byte consumer. Neither
  package exports the new example, test, adapter or shared console.
- Added the [external build](../../scripts/build_arduino.py) to the
  [workflow](../../.github/workflows/ci.yml) without changing triggers.
  Parsed the YAML locally. Managed PlatformIO 6.2.0 initially failed
  to import SCons 4.11.1 with the shared 4.8.1 directory. Used a
  process-local package directory with copies of installed tools and
  SCons 4.11.1. Scoped the RTTI flag to application sources to remove
  C compiler warnings. Both final builds passed through the repository
  wrapper with Xtensa GCC 14.2.0. No global setting change.
- Verified all 31 driver objects and the application object per image
  recorded `-std=gnu++17 -fno-rtti`. All 92 dependency files per
  image excluded checkout paths. Matched the seven copied example
  inputs. Console strings, SPI begin and transfer, and LAN925x symbols
  appeared only in the declared image. The offline ELF retains framework
  constructors. Its setup returns immediately and loop only calls delay.

| ESP32-S3 build | Reported static RAM bytes | Reported flash bytes |
| --- | ---: | ---: |
| Default offline | 22,008 | 270,901 |
| Synthetic LAN9253 at 40 MHz | 22,568 | 338,709 |

### Phase c independent review

The wrapper verified main equal to origin/main at the phase c base
`93b54b601d7c06ea32da05d8d93d53e09c63dff2`.
Its phase b edit receipt on `d8fc4e1` passed both inventory checks,
whitespace, strict Release configure and build, 45/45 native suites,
eligibility, reports, repository integrity and 17 repository tests.

Reviewed the entire 16-file change against [prompt 41](https://github.com/janhavelka/LAN925x/blob/2d377755fb592395975bb030145d168cbecf743c/docs/prompts/41_arduino-console.md),
the standalone evidence and the shared console and port contracts.
Two fresh parallel read-only reviews covered sources and rights and
independent vectors. No Arduino dependency entered the portable driver,
source list or package manifests. The new CMake target is test-only.
Rechecked all 32 cached PDFs, the timing tables and notes above and
figures 9-22/23 on LAN9253 p. 177 and LAN9254 p. 198. Checked the SPI
configuration fields on pp. 315 and 336 respectively, including note 15.

- The [board instructions](../../examples/02_arduino_bringup_cli/README.md)
  now distinguish the three common startup fields from the extra SPI
  field on LAN9253/54. They cover pending writes, idle CS during boot
  and receiver margin. The [shared reply list](../../examples/01_bringup_cli/README.md#replies-and-integration)
  now includes `console`. The runner refused that source in three
  otherwise valid synthetic fixture profiles before any connection.
- Matched the installed SPI class, HAL, serial, runtime and delay sources
  to Arduino-ESP32 3.3.11. Its [microsecond delay](https://github.com/espressif/arduino-esp32/blob/189089bb76e74978dc95abebefdad42b0d421ba9/cores/esp32/esp32-hal-misc.c#L216-L229)
  can finish at the next integer microsecond for a request of one.
  The adapter now uses the [S3 ROM delay](https://github.com/espressif/esp-idf/blob/b774170ff46c393eeb5e495ea37936038d3f4f4f/components/esp_rom/include/esp_rom_sys.h#L86-L91)
  at initialization and for all three CS intervals. The installed
  header matched IDF 5.5.5. Keep the 240 MHz CPU clock fixed for
  [delay calibration](https://github.com/espressif/esp-idf/blob/b774170ff46c393eeb5e495ea37936038d3f4f4f/components/esp_rom/include/esp_rom_sys.h#L147-L154).
  Check the 5/5/50 ns setup, hold and inactive minima on a fixture.
- The [adapter test](../../tests/test_arduino_console.cpp) now checks
  missing declarations, cached capacity, two distinct ordered ticks
  and suppression of the entire batch after loss of the second reply.
  A disposable parser repeated the last tick twice. The original test
  passed that mutation. The revised test rejected it on all three parts
  at both speeds.

### Phase c checks

- The seven focused trapping UBSan suites above passed with options
  and maintenance off, then on. A temporary model sweep interrupted
  each of 51/55/55 startup exchanges at both rates with a short transfer,
  reply loss, reset, late return or failed CS release. All 1,610 runs
  stopped at the injected exchange without publishing or replaying.
  All 76 lost replies after CSR launch preserved the outstanding CSR flag.
- A temporary host stub initially included the IDF entry point. Fixed
  the include order in the harness and passed 69 Arduino setup and loop
  trials. The application stayed silent with `LAN925X_ARDUINO_BOARD`
  undefined or set to 0 or 2. All six declared profiles covered probe
  success, boot ID failure, busy SPI,
  failed begin, CS preload, configuration, assertion and release errors,
  divider mismatch at open and acquisition, and late completion.
- Matched 62 inputs per prior extraction, comparing the serialized
  component manifest as YAML. Reran both CMake consumer modes for each,
  the omitted and linked clients and the native 112-byte example.
  Repacked PlatformIO and built both S3 images outside the checkout
  through the managed wrapper with the same process-local tools.
  Matched all seven example inputs and checked the flags on 32 objects
  and isolation of 92 dependency files per image. The offline ELF still
  returns from setup and only calls delay in loop. Only the declared
  image links SPI begin and transfer and driver symbols. Its application
  object references the ROM delay at all four sites.

| Phase c ESP32-S3 build | Reported static RAM bytes | Reported flash bytes |
| --- | ---: | ---: |
| Default offline | 22,008 | 270,901 |
| Synthetic LAN9253 at 40 MHz | 22,568 | 338,653 |

### Phase d acceptance

The wrapper verified clean main equal to origin/main at the revision
above. The phase c edit receipt on `93b54b6` passed both inventory checks,
45 native suites and repository checks. Clean acceptance on `ae5e65a`
passed whitespace, strict C++17 Release with options and maintenance off,
45/45 suites, the budget example, eligibility, reports, repository
integrity and 17 repository tests. The LAN9253 layouts used 592 and
640 bytes with four SyncManagers.

Two fresh parallel read-only reviews covered sources and rights and
independent vectors. Reviewed all 17 prompt paths against the S3
constraints, example conventions and package inputs. Verified the 32
cached PDFs and rechecked the timing, SPI configuration, divider and
ROM delay sources above. No blocking findings. The workflow adds only
the Arduino build job. The portable core and manifests remain independent
of Arduino.

- All seven focused trapping UBSan suites passed with options and
  maintenance off and again with both on. Rebuilt the startup sweep.
  All 1,610 fault cases passed, including 76 lost replies after CSR launch.
- Rebuilt the temporary setup and loop harness. All 69 trials passed.
  The vector review identified that the registered Arduino test checks
  the cached label and call count while [fixture_cases](../../tests/test_fixture_cases.cpp)
  checks the underlying capacity. The harness also compared the complete
  cached reply at both speeds. LAN9252 returned 4,096 bytes and LAN9253/54
  returned 8,192. No extra SPI exchange occurred and the next request
  stayed queued until the next loop.
- Fresh 62-file PlatformIO and ESP-IDF extractions passed ten standalone
  header checks each, both CMake consumer modes, archive and isolation
  checks and external clients. The native PlatformIO image ran the
  112-byte measurement example.
- Both S3 images built outside the checkout through the repository
  wrapper from a fresh PlatformIO extraction. Sizes matched phase c.
  Verified all seven copied inputs, GNU C++17 and disabled RTTI on
  32 objects per image, and 92 dependency files per image free of
  checkout paths. Offline setup returns immediately and loop calls
  only `delay(1)`. Only the declared image links the SPI begin and
  transfer routines and driver symbols. Its application object has
  four ROM delay calls.

Only the ledger, index and this report changed at closure. Arduino
results are console evidence only. Bench qualification uses the ESP-IDF port.
Hosted CI deferred, including Linux PlatformIO 6.1.19, Clang and ASan.
No target execution, hardware access, timing measurements, fixture
qualification, interoperability or conformance evidence.
