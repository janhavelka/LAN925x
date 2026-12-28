# 86 — Implement the campaign runner and compatibility measurements

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [64](64_complete-checks.md)

## Deliverable

Prepare cases 65–74 for [one attended campaign](89_hil-campaign.md).
This is implementation work. Use host simulations, synthetic instrument
records, injected faults and compile-only firmware. No device discovery,
ports, flashing, bench traffic or new hardware claims.

Read [verification](../verification.md#physical-run), the linked case
procedures, the [inventory](COVERAGE.md) and reports 7, 36–40 and 64.
Trace [the CLI](../../examples/common/Lan925xCli.h), [shared cases](../../examples/common/FixtureCases.h),
[ESP32-S3 app](../../examples/esp_idf_bringup/README.md) and [runner](../../tools/lan925x_hil.py).
Preserve the model default, one-case interface, identity checks and lost-reply
rules. Extend the existing runner with an explicit campaign mode. Derive
the plan from `hil_cases` and the chip inventory. Keep one case registry.

## Implementation and limits

Build the request, independent comparison, refusal, interruption and
restoration paths for **every** trial in the linked specifications. For
meter, operator and network-peer actions, ship numbered instructions,
defined input units, required channels, bounded waits, importers and
evaluation rules. A human can change connections or supply a measurement.
No one should need to author a command, decoder or program on the bench.

| Case | Deliver and demonstrate offline |
| --- | --- |
| [65](65_fixture-admission.md) | Validate exact board identity, pin map, straps, levels, recovery path, approved limits and calibration fields. Refuse missing, conflicting or unknown declarations before any traffic. Re-admit each setup. |
| [66](66_wire-capture.md) | Prepare read-only 20/40 MHz configurations and loaded runs. Decode pin timing, dummy count, uncertainty and margin from independent captures. Check the no-edge refusal. |
| [67](67_startup-capture.md) | Complete stepped and blocking startup in the bring-up app. Export raw fields and timing per call. Compare with independent image and strap data. Test mismatch before image access. Build both paths now. |
| [68](68_ram-capture.md) | Generate every length, alignment and alias control, sentinels, intentional mismatch, latency and interruption. Require an independent reference path and separate the disputed upper window. |
| [69](69_manager-capture.md) | Script the peer handoff, map and AL comparisons, launch without a pop, partial mailbox, repeat, overrun and remap. Verify consumption exactly once. |
| [70](70_interrupt-capture.md) | Correlate ISR, owner and CS times. Script edge loss, masks, repeated sources, test-clock routing and independent watchdog expiry without a refreshing diagnostic. |
| [71](71_clock-capture.md) | Implement clock rollover, pulse and latch comparisons, missing reference, delay compensation and jitter analysis. Isolate disputed write trials from ordinary operation. |
| [72](72_services-capture.md) | Split timer, pin, link and EEPROM observations. Provide independent references, ownership refusals and restoration for each. Keep missing equipment local to that group. |
| [73](73_load-recovery.md) | Generate fixed workloads, competing load and each specified reset or retirement fault. Compute latency, jitter, throughput and misses from timestamps. Verify no replay or stale generation. |
| [74](74_profile-evidence.md) | Produce the redacted profile report from case records. Reject mixed builds, images, identities or missing limits. Trace one passing, failed and unavailable result without upgrading any claim. |

Freeze limits and expected vectors before a run. Keep serial and model
records distinct. Bind each observation to a run ID, profile, build, boot,
request and generation. Preserve raw evidence privately and write a separate
public summary. Never retry a disputed effect. In bench-only builds use the
existing closed-controller path for pre-reviewed frames, followed by fresh
startup. Never broaden production rights.

## Acceptance tests

Register offline tests in CTest. Extend [runner replays](../../tests/test_hil.py)
and [case tests](../../tests/test_fixture_cases.cpp). Run every group with
valid and corrupted records, unknown admission fields, conflicting pins,
missing peer data, stale boot, reset, interrupted operation, duplicate
result and failed cleanup. Prove stops and downstream exclusions, including
an unrelated group that can still run after a local missing input. Verify
the monitor never performs a second consuming read to recover evidence.
Compile the pinned SDK images, the console and the default silent build.
Use non-I/O seams for target-only paths. No mock may grant physical credit.

Record `campaign-baseline` in the [report](../reports/index.md) and
[ledger](PROGRESS.md). Map cases to commands, firmware paths, evidence
parsers, independent checks and test names. Leave every physical row untouched.
