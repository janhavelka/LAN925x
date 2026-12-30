# Named fixture cases

The [case runner](FixtureCases.h) is a checkout-only C++17 example.
Use the same header with a scripted port or an independently admitted
target. In a host build with tests enabled, run
`ctest --test-dir build -R "^fixture_cases$" --no-tests=error --output-on-failure`.
The [test](../../tests/test_fixture_cases.cpp) uses an in-memory model.

Use one `FixtureCases` per chip and one `CaseBus` per bus. A single
owner serializes synchronous calls and keeps the port context alive.
Construction and lookup call neither port callback. Use
`findCase(name, pdi)` to select `cases` (80h, the default) or
`directCases` (82h with `LAN925X_ENABLE_DIRECT_SPI`). Check the result
for the accepted part group, PDI, effect, equipment,
startup requirement, scratch extent, maximum exchanges, time budget
and expected observation. Select one name and the intended effect.
Never iterate the list to run live tests.

```cpp
using namespace lan925x::examples;
// The caller supplies the model port and an explicit Setup.
CaseBus bus;
FixtureCases runner(bus, Source::Model, port, setup);
auto result = runner.run("startup", Effect::Passive);
if (result.outcome == Outcome::Simulated) {
    auto ticks = runner.run("free-run", Effect::Passive);
    // Keep ticks with its outcome and generation.
}
```

Declare both revisions, external EEPROM, CHIP_MODE, four-wire SPI
and verified, uncontested wiring. Select 80h on any part or 82h on
LAN9253/54 with [direct timing](../../docs/spi.md#direct-timing),
10 to 12 MHz and at least nine bytes per exchange. Passive cases can
wake the part, issue CSR read commands and refresh the PDI watchdog.
Only the cached lookup needs no live board declarations beyond part
and PDI. It returns capacity in bytes. Startup checks the loaded KiB
field. A snapshot samples registers in order and returns one selected
value. With CHIP_MODE 2 or 3 the snapshot includes the third port's
error and lost-link counters. The diagnostic case reports the AL
request. Its PDI error variant skips LAN9252 before callbacks.

- Use an isolated test peer for AL Control. A complete read can release
  a pending request when Device Emulation is off. Read completion alone
  cannot prove an event was pending.
- Supply `{0x0FFC, 4}` as the third argument to the reversible case only
  after initializing and reserving that User RAM word against other
  writers in the current generation. Each run needs a fresh declaration.
  On 80h the runner reserves a host read frame per exchange. On 82h
  it reserves three nine-byte reads, two seven-byte writes and four
  microseconds for posted writes. It rechecks the remaining wire time
  before writing the pattern.
  Leave margin for scheduling and transport overhead on the actual port.
  The owner can signal `cancel()` from a synchronous callback. The runner
  finishes the current public operation. After a confirmed write it
  restores and checks the original even on cancellation. Cleanup failure
  takes precedence over cancellation. A mismatch or uncertain operation
  stops traffic immediately. A generation change or clock failure through
  final publication invalidates the restoration check. Retain the saved
  word and treat `Restore::Unverified` as requiring independent inspection.
- Digital reset requires isolated outputs and reset recovery. It can
  reload the EEPROM and invalidate RAM. Honor `advanceGeneration` after
  return and run a fresh startup before further access.

One absolute deadline includes cleanup. The returned fixed-size record
keeps the total exchange count and the last operation's details, including
native errors and open conditions. On indirect access, inspect
`escAddress` and `lastCommand` for the core target and last reliable
command sample. The physical host offset stays in `detail.offset`.
For a direct core operation `escAddress` identifies the ESC target and
`lastCommand` is absent. A lost read can still acknowledge a source.
Only a confirmed first refusal before CS leaves the bus usable after
a failed transfer. When stopped, follow
the [recovery table](../../docs/architecture.md#recovery) for every affected
chip before replacing the bindings. Never replay a possible effect.

Keep cached, skipped, blocked, failed and cancelled records separate from
successful observations. `Source::Model` produces simulated observations.
Only use `Source::Fixture` with an [admitted fixture](../../docs/prompts/94_case-65-fixture-admission.md).
A measured observation still needs its profile, trace and limits.
The [Arduino example](../02_arduino_bringup_cli/README.md) uses
`Source::Console`. Its successful live calls return `Outcome::Console`.
The Arduino SPI API cannot certify transfer completion or retirement.
The [inventory](../../docs/reference/chip-inventory.json) links cases by
name or identifies missing equipment and unsafe accesses. A case may
exercise only a subset of a register's available operations.

## Console bindings

The [host console](../01_bringup_cli/README.md) shares this owner.
The fourth argument of `run` is a zero-based SM index for `field`, an
integrated PHY index for `phy` or a word address for `eeprom`. It defaults
to zero. Only `field` and `free-run` accept a fifth argument above one.
Both support up to eight samples under one unchanged deadline. The sixth
argument can point to a `Samples` array, updated only on full success.
`Case::maxCalls` bounds one sample. `Record::maxCalls` bounds all samples,
including failed attempts. A successful batch also returns its last
value in the record. Cancellation withholds partial batches. For `clock`
and `eeprom`, combine `high` with that low DWORD and use `bytes` for width.

`Effect::ManagedRead` requires an isolated peer and stable assignment.
Declare `miiAssigned` only with verified PHY wiring and exclusive management
access. Declare `eepromAssigned` with the fitted `eepromWords` and reserved
external interface. Keep other writers, reloads and forced takeover excluded
through release. Revoke the binding on loss of these assumptions. See
[MII](../../docs/architecture.md#mii-management) and
[external EEPROM](../../docs/architecture.md#external-eeprom-read).
The runner withdraws both declarations on a digital reset request that
revokes access or an observed change of generation. To resume managed
reads, obtain fresh assignments and replace the binding before startup.
The controller still checks ownership on the chip. Retain the claim,
address write, command and release effects even if no value was published.
