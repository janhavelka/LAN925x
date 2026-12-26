# Prompt 41 — Run the console on Arduino-hosted ESP32-S3

Status: PARTIAL
Revision: d8fc4e1f9dc8cdd5e8ee54ef2b812177ebaebd31
Output: arduino-console
Checks: PASS

## Evidence

### Phase b delivery

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected [41](../prompts/41_arduino-console.md) with 40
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

Phase c independent review and wrapper verification remain pending.
Hosted CI deferred, including Linux PlatformIO 6.1.19, Clang and ASan.
No target execution, hardware access, timing measurements, fixture
qualification, interoperability or conformance evidence.
