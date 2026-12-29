# Verify and correct the eight LAN925x engineering findings

Run this standalone maintenance prompt once from the repository root.
Review all [eight findings](../README.md#findings-to-resolve), implement
any confirmed offline fixes and verify the resulting diff in this session.
The [December 29 review](https://github.com/janhavelka/LAN925x/commit/f188fb31b24c341bee1f1044fe6d0062fd243b6d)
already corrected the summaries. Start from the current tree. A finding
can be accurate and already covered, or still require physical evidence.
Do not assume eight driver bugs.

## Entry and ownership

1. Follow [AGENTS.md](../../AGENTS.md), parent instructions,
   [START_HERE.md](../../START_HERE.md) and [COMMON.md](COMMON.md).
   Read the [public overview](../../README.md), [decisions](../decisions.md),
   [ownership contract](../architecture.md), [guide](../README.md),
   [contributor checks](../../CONTRIBUTING.md) and [workflow](../../.github/workflows/ci.yml).
   Check the branch, base SHA, staged and unstaged work, upstream and
   runner ownership before editing. Follow the applicable Git workflow.
   Preserve concurrent edits, especially campaign work.
2. Run `python scripts/check_promptset.py --next`. Inspect the
   [ledger](PROGRESS.md), [reports](../reports/index.md), [inventory](COVERAGE.md)
   and relevant source, tests and package inputs. This prompt has no
   sequence ID. Leave the queue, ledger and numbered reports intact.
   Do not start the suggested prompt or implement unrelated campaign work.
3. Keep all device work offline. Use synthetic declarations, fake clocks,
   simulated ports and retained evidence. No discovery, serial access,
   flashing, provisioning or hardware traffic. Only the separately authorized
   [campaign 89](89_hil-campaign.md) can establish physical results.
   Hosted CI is deferred. Do not dispatch, inspect, poll or wait for it.

## Delegate before editing

Spawn three read-only subagents. Give each the base SHA, repository rules,
the eight findings and its assignment below. Run in parallel where possible.
If slots are limited, run the reviews in waves. If delegation is unavailable,
record that limit and perform each review yourself.

- **Sources and boards** — Check items 1–3 and 5 against the original
  drawings, mux tables, register notes, reset scopes and applicable errata.
  Return exact editions, pages, disputed values and what the sources prove.
- **Timing and ownership** — Trace items 4–8 from the public calls through
  the implementation, example port and pinned SDK. Check side effects,
  failure paths, recovery and which claims require measurements.
- **Independent tests** — Derive the expected results for all eight items
  before looking at production helpers. Compare them with registered tests
  and offline case evaluators. Return concrete missing or contradictory
  vectors, including a negative control for each proposed behavior change.

Require file and symbol references, a verdict and evidence for each assigned
item. Subagents must make no edits, Git mutations or hardware accesses.
As lead, reconcile disagreements against primary sources and reproduce
reported failures. Own all edits, shared contracts, integration,
verification and any Git operations assigned to you by AGENTS.md.

## Work through each finding

Verify the [source manifest](../reference/README.md) with
`python scripts/fetch_references.py --verify`. Check the cited edition,
amendments, figures and footnotes. Record unavailable inputs and continue
independent work. Keep restricted material, private links, board identities
and raw captures out of Git.

For each item, trace the claim to its owner and check the existing tests
before adding any. Correct inaccurate guidance where it originates. Add
missing regression coverage to the closest registered suite. For any
behavior fix, first show a failing test, then make the smallest correction
in the shared path. Preserve the public C++17 API, default-off options,
caller ownership and current hardware restrictions. A supported claim
with adequate coverage needs evidence only.

### 1. Pin assignments

Compare [hardware](../hardware.md#documentation-conflicts-and-errata) and
[configuration](../config-area.md) against DS00003422B figure 3-1 and
table 3-1, DS00003663C table 2-1 and pp. 4, 8, 16, 31, 39, and DS50003032B
figure A-3. Check LAN9254 VDD33BIAS 74, IRQ 57, three-port SPI MII_LINK 62,
MII_LINKPOL 36, MII_RXCLK 49 and TXPB/TXNB 78/79 individually. Check
LAN9253 SYNC0/1 at 34/18 against DS00003421B table 3-1 and DS00003644B
pp. 2 and 30. Keep the LAN9254 OSCI correction separate. Distinguish ESC
package pads, connector contacts and MCU GPIOs. Check [DIGIO tests](../../tests/test_config_area.cpp)
only for functions they actually model. Leave assembled routing to cases 65 and 85.

### 2. LAN9253 substitution on the LAN9252 SPI board

Trace [DS50002604A figure A-1](../reference/boards.md#lan9252-spi-board).
For a declaration matching the grounded pads, check pin 8 crystal mode
with CLK_25 off, ERRLED disabled on 9, WAIT_ACK disabled on 10 and PME
kept off both 9 and 10. Compare DS00003421B pp. 34, 58, 141, 145, 275 and
315. Review [pin](../../tests/test_pins.cpp) and [wake](../../tests/test_wake.cpp)
refusals for declared conflicts. Verify no prohibited output write occurs.
Keep board assumptions out of the portable library. Actual continuity,
levels and drive remain with cases 65 and 72.

### 3. Upper compatibility FIFO window

Reconcile [the two address limits](../reference/registers.md#process-ram-limits)
with [ImageWindow.cpp](../../src/ImageWindow.cpp) and
[window tests](../../tests/test_image_window.cpp). On `0x80` test reads
and writes at `0x1FFF` for one byte and two bytes. Default access must
allow the first and reject the crossing before CS. With the extension,
test the first upper byte at `0x2000` and the last at `0x2FFF`. Reject
`0x2FFF` plus two bytes, a start at `0x3000` and an overflowing span. Only
LAN9253/54 with both `LAN925X_ENABLE_UPPER_FIFO_WINDOW` and
`FifoWindow::ExtendedUnverified` can use the extension. Keep 8 KiB sizing
and direct addressing independent. Check that [case 68](68_ram-capture.md)
compares distinct guarded patterns via an independent path. Leave aliasing open.

### 4. Direct SPI timing

Recompute [first-sample waits](../spi.md#direct-timing) using DS00003421B
and DS00003422B tables 9-1, 9-3 and §9.3.2.3. For both `0x82` parts,
continuous single-lane core and RAM reads with reset dummy counts at
20 MHz give READ 1 clock = 50 ns against 370 ns and FASTREAD 9 clocks =
450 ns against 610 ns. At 12 MHz FASTREAD gives 750 ns. Compare
[planner tests](../../tests/test_direct_plan.cpp) with [configured rates](../../tests/test_direct_rates.cpp)
and [held CS](../../tests/test_direct_segments.cpp). Distinguish insufficient
clocks from a rate outside the static profile. At 20 MHz verify that two
initial FASTREAD dummy bytes after SETCFG give 17 clocks (850 ns).
Check a stuck WAIT_ACK and a refusal before traffic. Keep host ID reads separate.
Cases 78–79 own receiver margins and electrical timing.

### 5. Reset scope and recovery

Trace [Reset.cpp](../../src/Reset.cpp) and [reset tests](../../tests/test_reset.cpp)
against [table 6-1 and §6.2.1.3](../reference/registers.md#reset-scopes).
Check three consecutive core byte writes to `0x0041` in order
(`0x52`, `0x45`, `0x53`). Verify the 80,000 µs minimum hold from the final
key, no early recovery traffic, interrupted keys, lost final reply and
no automatic replay. Distinguish digital, core and PHY `RESET_CTL` requests.
Check generation invalidation and startup after chip reset. Keep host-only
and shared-net restart scenarios distinct in [case 73](73_load-recovery.md).

### 6. ESP-IDF transaction lifetime

Compare the [pinned v6.1.1 driver](../reference/esp-idf.md#a-timeout-leaves-work-to-finish)
with [main.cpp](../../examples/esp_idf_bringup/main/main.cpp),
[Port.h](../../examples/esp_idf_bringup/main/Port.h) and
[port tests](../../tests/test_idf_port.cpp). Separate queue-space refusal,
timeout retrieving an accepted request and finite polling-end timeout.
The example uses `portMAX_DELAY`. Inject a late successful start and
verify retirement before CS release, unlock or buffer reuse. Reject stale
RX and preserve concurrent errors. A local deadline cannot prove a stalled
SDK call has retired. Keep independent supervisor evidence open for case 73.

### 7. SyncManager notification, FIFO launch and freshness

Check [handoff](../reference/process-data.md#open-and-close-a-buffer-exactly-once)
against [PramEngine.cpp](../../src/PramEngine.cpp), [engine tests](../../tests/test_pram_engine.cpp)
and [buffer tests](../../tests/test_buffer_handoff.cpp). Exercise all four
start lanes on `0x80` with a complete buffer of length `N = 64 - (start & 3)`
and then length `N + 1`. Lose the reply to an accepted read launch before
any FIFO pop. In both tests require zero confirmed host bytes,
`possibleBytes == N` and `opened == CoreEffect::Possible`. Require
`closed == CoreEffect::Possible` at N and `CoreEffect::None` at N + 1.
Refuse the launch before CS as a control. Expect zero possible payload
bytes and no opening or closure. Neither failure publishes an image or
replays the launch. Verify first-byte acknowledgement, a failed last
chunk and a stalled producer.
Keep sequence and age with the application. A matching working counter
cannot establish freshness. Immediate prefetch remains a model assumption
until [case 69](69_manager-capture.md) observes release with a peer.

### 8. Watchdog disable semantics

Compare [watchdog notes](../reference/events-and-clocks.md#two-hardware-watchdogs-and-a-separate-application-deadline),
[controller accessors](../../include/LAN925x/Controller.h) and
[watchdog tests](../../tests/test_watchdogs.cpp). Cross zero and nonzero
counts at `0x0410` and `0x0420` on all three parts. Preserve raw counts.
Check that the PDI interval is absent for zero PDI count and the process
interval is absent if either count is zero. Status `0x0440[0] = 1` cannot
distinguish active from disabled. Verify passive sampling skips the
acknowledging read. Keep process disable semantics open for [case 70](70_interrupt-capture.md).
Require independent expiry observations before claiming a silicon result.

## Verify and audit your own changes

1. Run the relevant registered tests with Release checks active. Use the
   [standalone checks](../../CONTRIBUTING.md#standalone-acceptance) below
   sequentially in fresh directories. Use `python3` where appropriate.

   ```sh
   python scripts/check_standalone.py host build/audit-default
   python scripts/check_standalone.py host build/audit-all --all
   python scripts/check_repository.py
   python tests/test_repository.py
   python scripts/check_promptset.py --next
   git diff --check
   ```

   For changed behavior run the affected fault vectors and UBSan checks.
   For public files or build inputs test both package extractions and
   consumers. For affected firmware compile the relevant declared and
   disabled images with the pinned SDK and existing wrappers. Follow
   [COMMON.md](COMMON.md#required-evidence) for changed operations.
2. Review the entire diff against the recorded base, including new files.
   Recalculate the timing and FIFO bounds independently. Challenge each
   change with a counterexample. Check for weaker assertions, duplicated
   tests, hidden I/O, widened access, unbounded waits, automatic replay,
   lost effects and unsupported hardware claims. Have a subagent review
   the final diff read-only. Verify its objections yourself, correct real
   problems and rerun affected checks. Check that the queue is unchanged
   by this work.
3. Follow the repository's manual or AgentCore handoff rules. Return
   eight numbered rows in the final response. Mark each item corrected,
   already covered, narrowed or unresolved. Give the source and code
   reference, correction or reason for no change, test evidence and
   remaining vendor or bench question. Include the base,
   files changed, actual check results, unresolved inputs, self-review
   findings, commit and upstream status where applicable. Distinguish
   host results, firmware builds and unmeasured hardware. Never create
   an empty commit or claim physical completion.
