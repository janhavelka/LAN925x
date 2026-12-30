# Bring-up console

The [host program](main.cpp) uses an in-memory SPI model. It has no
serial port or hardware discovery. From a full checkout run

```sh
cmake -S . -B build -DLAN925X_BUILD_EXAMPLES=ON -DLAN925X_BUILD_TESTS=ON
cmake --build build --parallel 2
ctest --test-dir build -R "console_|fixture_cases" --output-on-failure --no-tests=error
./build/lan925x_cli 9253
```

Send one request per line on standard input. For example,

```text
1 version
2 selftest
3 validate
4 field 3
5 case link
6 watch 2
```

The first argument selects the simulation, `9252` (default), `9253`
or `9254` for 80h. Configure with `-DLAN925X_ENABLE_DIRECT_SPI=ON`
to add `9253-82` and `9254-82` for 82h. This option defaults off.
The optional second argument selects `normal`, `busy` (another
owner), `unwired` (unverified pins), `release` (first CS release fails)
or `late` (first PDI read on a cold `validate`, exchange six for CSR
launch or five for direct FASTREAD). The model starts in generation 5
with synthetic revisions 1234h and 5678h, four-wire SPI mode 3 at 40 MHz
(80h) or 10 MHz (82h) and a 64-word external EEPROM. The bytes of the synthetic image equal their offsets.
The host declares an isolated peer, assigned interfaces, reserved
scratch and reset isolation only for the simulation.

## Requests

Use increasing decimal request numbers from 1 through 4294967295 per
boot. Separate tokens with spaces or tabs. Send printable ASCII, at most
four tokens of 16 bytes each and 96 bytes total before LF or CRLF.
Only LF dispatches. Overflow discards the rest through LF. A complete
valid number is spent even on a bad command. Invalid or truncated
numbers return ID zero. A repeated or lower number returns `stale`
without traffic. At EOF an incomplete line has no effect.

Construction is silent. `help` lists commands and cases. `version` prints
the firmware ID, library version, source, profile and maintenance setting
in one line. The host model uses firmware ID 1. Missing declarations
print as -1. `selftest` checks the declaration, cached capacity and case
metadata, then reports pass, fail and skip counts. Every live case counts
as skipped. These commands and `case resources` use no port callbacks.

| Live command | Observation or effect | Maximum exchanges (80h / 82h) |
| --- | --- | --- |
| `probe` | Read-only host ID and revision. Leaves a cold controller closed. | 5 |
| `validate` | Run startup and report EEPROM status. | 57 / 18 |
| `field I` | Masked SM Status, I from 0 to 3 on 52 or 0 to 7 on 53/54. | 4 / 1 |
| `diagnostics` | Complete passive snapshot, returning its AL request. | 130 / 34 |
| `phy I` | Claim MI, read identifier MSB of integrated A (0) or B (1), restore selectors and data, release. | 284 / 71 |
| `events` | Read AL mask and request, return raw request without acknowledgement. | 8 / 2 |
| `clock` | Read and latch both halves of System Time in ns. | 8 / 2 |
| `eeprom W` | Claim, read and release at word W. Return the little-endian window of 4 bytes on 52 or 8 on 53/54. | 1,112 / 278 |
| `consume-al` | Read AL Control once. Can release a pending state request. | 4 / 1 |
| `watch N` | N consecutive free-running counter samples, in ticks. | N |
| `stress N` | N consecutive SM0 Status reads. | 4 × N / N |
| `case NAME` | Run a [named case](../common/README.md) with index zero where applicable. | See `help` |

Where only one number appears, it applies to both maps. Direct `link` and
`scratch` take five exchanges each and `pdi-error` shares the diagnostics limit.

Validate before live operations other than probe and startup. Passive
reads may wake the chip, write CSR commands and reload the PDI watchdog.
Keep the [peer and ownership conditions](../common/README.md#console-bindings)
in force. The model's clock and timers require explicit stimulus and can
return identical samples. N is 1 through 8. Batches share one 2 ms
deadline and publish only after all samples succeed. Other cases use
the single budget in `help`, including cleanup.

The 4 ms limit for managed reads includes up to 32 MI status polls or
256 EEPROM status polls. Each poll uses four SPI exchanges on 80h
or one on 82h. Both reads require an observed busy command followed by
idle. Exhaustion while busy
leaves the claim and command unresolved. Stop and follow the recovery
table before any further access. These limits need fixture verification.

The consuming case requires the verb `consume-al`. The generic case
form refuses it. Only a separate `-DLAN925X_CLI_MAINTENANCE=ON` build
accepts `case scratch CONFIRM` and `case digital-reset CONFIRM`.
`LAN925X_ENABLE_ALL` leaves this choice alone. Scratch also needs a fresh
owner declaration at LF. The host withdraws it after reset. Reset also
requires isolation and closes access. After the final check the console
advances the owner's generation for a started digital reset operation,
including a failed guard read that revoked access. A first refusal
before CS preserves readiness. Revalidation cannot renew MI and EEPROM
assignments. The host model leaves both withdrawn until a new process.

## Replies and integration

Each reply line starts with decimal request and boot IDs. For example,
with boot ID 17 the cached request `9 case resources` on 52 returns

```text
9 17 sample 0 value=4096 windowBytes=0
9 17 end cached generation=5 calls=0
```

Expect exactly one final `end RESULT generation=G calls=C`. Results are
`ok`, `invalid`, `stale`, `denied` or a case outcome of `blocked`, `skipped`,
`cached`, `simulated`, `measured`, `console`, `cancelled` or `failed`.
The [Arduino binding](../02_arduino_bringup_cli/README.md) reports
`console` on live success. Only the fixture binding can report
`measured`. The host uses a process start timestamp as its boot ID.
Match it and the version declaration before interpreting data. Never
repeat an effect after a missing reply.

The operation line describes the last public call, including native
and cleanup errors. The exchange count and limit cover the request.
The ten `open` digits follow [OpenConditions](../../include/LAN925x/OperationResult.h)
in order, from transfer retirement and CS release through outstanding
MI command. A 1 means work remains. The progress line separates ESC
target and last reliable CMD from the host offset. Missing samples
there use -1. Effect codes 0, 1 and 2 mean none, possible and completed.
Scratch restoration uses none, unverified and verified. Follow the
[recovery table](../../docs/architecture.md#recovery) on failure.

Rebuild the console when updating the runner. The first line of `help`
now ends with `progress=case,index`. Each `progress` line appends the
executed case and zero-based index, for example `case=field index=3`
for `field 3`. Aliases report the underlying case. Cached results have
no operation or progress line. The runner stops at `help` if the console
does not advertise these fields.

Feed bytes to [Lan925xCli](../common/Lan925xCli.h) from the serialized
owner. Pass the same generation variable read by the port, a fresh boot
ID and an explicit firmware ID. Keep the runner and port alive. Use a
bounded synchronous sink that copies the supplied line before returning.
Do not reenter the parser or change generation from the sink. A null
sink disables input. The host waits on standard streams outside the SPI
deadline. Neither the host model nor this parser ships in the library.

## Run a named case

From the checkout root with Python 3.10 or later, try

```sh
python3 tools/lan925x_hil.py --list
python3 tools/lan925x_hil.py --dry-run --part 9253 --case eeprom
python3 tools/lan925x_hil.py --dry-run --part 9254 --direct --case events
python3 tools/lan925x_hil.py --part 9253 --case eeprom --output build/eeprom.jsonl
ctest --test-dir build -R "^fixture_runner$" --no-tests=error --output-on-failure
```

Listing reads the [inventory](../../docs/reference/chip-inventory.json).
Dry run prints the plan. Neither opens a port or starts a process.
The [script](../../tools/lan925x_hil.py) defaults to a new LAN9252 model
process in `build/lan925x_cli` and the startup case. Use `--exe PATH` for
another build location. Select one name per run. Indexed cases use
index zero. LAN9252 reserves the PDI error code, so `pdi-error` exits
nonzero before opening either backend on that part. Except for resources,
probe and startup, the runner first executes startup. Select `consume-al`
explicitly. Scratch and digital reset also need `--confirm CONFIRM` and a
maintenance build. The owner still checks equipment, assignments, pins
and scratch at dispatch.

The runner checks version, effects and case limits before issuing any case,
then checks version again after each success. For a live result it checks
the case and index, sample width, terminal register, exchange count,
wire totals and reported effects. For indirect reads it also checks the
last ESC target and completed command. For example, `consume-al` needs
four exchanges for a two-byte CSR read at `0120h`. On 82h it takes one
seven-byte FASTREAD. The final direct core read reports phase 21, the
ESC offset and `cmd=-1`. Scratch must report the
inverse of the saved DWORD and a verified restore. A clock sample needs a
completed latch.

Each request has a single `--timeout-ms` budget (default 3000, range
1 to 60000) across send and all reply lines. The console's SPI deadlines
and exchange counts remain separate. A stale ID, reboot, wrong profile,
unexpected generation, missing line or failed operation ends the run.
There is no retry or resume. A started digital reset changes generation
even under one boot.

Keep the JSON Lines record private. The default destination is a new
file in `bench-local/`. An existing output is never overwritten. The
plan records expectations separately from the received lines. The script
flushes each request to the log before sending it. If the run ends
without a matching observation, assume the command could have executed.
Preserve the log and resolve all [recovery obligations](../../docs/architecture.md#recovery)
before further access. Only a final `complete` with a zero exit reports
a successful run. A skipped case exits nonzero. Cached and simulated
results provide no physical evidence.

### Serial configuration

Use only after [fixture admission](../../docs/prompts/94_case-65-fixture-admission.md)
and separate approval for the selected case and any startup. Check
the [owner requirements](../common/README.md#console-bindings), including
peer isolation, assignments and reset wiring. Opening a port can toggle
control lines. Require an exclusive, clean console with a known boot
and no pending input, echo or unrelated logging.

The optional pySerial backend needs `--port DEVICE --profile FILE --case NAME`
and uses 115200 baud, 8N1. No discovery, fallback or automatic reset.
`--direct` selects only the host model. A serial profile declares
`pdi` as 128 or 130. The latter requires LAN9253/54 at 10 to 12 MHz.
Prepare the private JSON file from independent declarations. Supply each
field once. The [host profile](../../docs/host-probe.md) excludes design
revision `FFFF` even for cached lookups through this runner.

- `fixture` identifies the admission record with board, wiring, image,
  firmware build, equipment, safe limits and recovery.
- `boot`, `generation` and `first` give the current boot ID, reset
  generation and next unused request number. Reserve the entire range
  in the dry run for this owner. Never reuse numbers within a boot.
- `version` is an object containing every field of the
  [version line](../common/Lan925xCli.h) as a decimal integer except
  the strings `library` and `source`. Require `source` equal to `fixture`.
  Name the exact firmware ID, part and revisions, PDI, mode, actual clock,
  board ceiling, external EEPROM geometry, straps, SPI configuration
  and maintenance setting. Do not copy the synthetic profile to a board.

Only this backend accepts a fixture's `measured` reply. A reply still
needs the [worksheet and physical evidence](../../docs/verification.md#physical-run).
