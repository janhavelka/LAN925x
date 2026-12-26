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
or `9254`. The optional second argument selects `normal`, `busy` (another
owner), `unwired` (unverified pins), `release` (first CS release fails)
or `late` (late sixth exchange, the first CSR launch for a cold
`validate`). The model starts in generation 5 with synthetic revisions
1234h and 5678h, four-wire SPI 80h mode 3 at 40 MHz and a 64-word
external EEPROM. The bytes of the synthetic image equal their offsets.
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

| Live command | Observation or effect | Maximum exchanges |
| --- | --- | --- |
| `probe` | Read-only host ID and revision. Leaves a cold controller closed. | 5 |
| `validate` | Run compatibility startup and report EEPROM status. | 57 |
| `field I` | Masked SM Status, I from 0 to 3 on 52 or 0 to 7 on 53/54. | 4 |
| `diagnostics` | Complete passive snapshot, returning its AL request. | 130 |
| `phy I` | Claim MI, read identifier MSB of integrated A (0) or B (1), restore selectors and data, release. | 284 |
| `events` | Read AL mask and request, return raw request without acknowledgement. | 8 |
| `clock` | Read and latch both halves of System Time in ns. | 8 |
| `eeprom W` | Claim, read and release at word W. Return the little-endian window of 4 bytes on 52 or 8 on 53/54. | 1,112 |
| `consume-al` | Read AL Control once. Can release a pending state request. | 4 |
| `watch N` | N consecutive free-running counter samples, in ticks. | N |
| `stress N` | N consecutive SM0 Status reads. | 4 × N |
| `case NAME` | Run a [named case](../common/README.md) with index zero where applicable. | See `help` |

Validate before live operations other than probe and startup. Passive
reads may wake the chip, write CSR commands and reload the PDI watchdog.
Keep the [peer and ownership conditions](../common/README.md#console-bindings)
in force. The model's clock and timers require explicit stimulus and can
return identical samples. N is 1 through 8. Batches share one 2 ms
deadline and publish only after all samples succeed. Other cases use
the single budget in `help`, including cleanup.

The 4 ms limit for managed reads includes up to 32 MI status polls or
256 EEPROM status polls. Each poll uses four SPI exchanges. Both reads
require an observed busy command followed by idle. Exhaustion while busy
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
`cached`, `simulated`, `measured`, `cancelled` or `failed`. Only the
fixture binding can report measured. The host uses a process start
timestamp as its boot ID. Match it and the version declaration before
interpreting data. Never repeat an effect after a missing reply.

The operation line describes the last public call, including native
and cleanup errors. The exchange count and limit cover the request.
The ten `open` digits follow [OpenConditions](../../include/LAN925x/OperationResult.h)
in order, from transfer retirement and CS release through outstanding
MI command. A 1 means work remains. The progress line separates ESC
target and last reliable CMD from the host offset. Missing samples
there use -1. Effect codes 0, 1 and 2 mean none, possible and completed.
Scratch restoration uses none, unverified and verified. Follow the
[recovery table](../../docs/architecture.md#recovery) on failure.

Feed bytes to [Lan925xCli](../common/Lan925xCli.h) from the serialized
owner. Pass the same generation variable read by the port, a fresh boot
ID and an explicit firmware ID. Keep the runner and port alive. Use a
bounded synchronous sink that copies the supplied line before returning.
Do not reenter the parser or change generation from the sink. A null
sink disables input. The host waits on standard streams outside the SPI
deadline. Neither the host model nor this parser ships in the library.
