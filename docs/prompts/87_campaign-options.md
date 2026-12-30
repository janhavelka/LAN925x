# 87 — Implement the optional profiles and equipment procedures

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · None

Start from the [baseline runner and evidence](../reports/prompt_86.md).
Review the existing optional paths and tests before filling gaps.

## Deliverable

Extend [the same runner](../../tools/lan925x_hil.py), its adapters, the
[checkout-only firmware](../../examples/esp_idf_bringup/README.md) and
its offline tests to cover every trial in cases 75–85. Use only simulated
traffic, synthetic or retained captures and compile-only builds. Read
reports 40–64 for the offered configurations and refusals. Preserve disabled
builds, independent pin evidence, power limits and the external peer boundary.

## Implementation and limits

For each linked case prepare all configuration variants, declared
equipment steps and operator prompts, expected vectors, unit-aware capture
checks, evidence imports, failure exits, cleanup and restoration. Reuse 86's
checks when a method repeats. Never reuse another board's result.

| Case | Deliver and demonstrate offline |
| --- | --- |
| [75](94_case-75-phy-capture.md) | Partner, cable and companion-port comparisons, mode, loopback and TDR scripts. Leave signal quality blocked without the vendor-confirmed test address. Refuse guesses. |
| [76](94_case-76-eeprom-capture.md) | Rehearse exact-word bounds, protection and ownership, image backup, verified restore, byte comparison, reload and cold-start validation on a synthetic image. Require separate approval and sacrificial media. A lost reply prevents repetition. |
| [77](94_case-77-wake-capture.md) | Per-state and per-cause packet controls, current and wake timing, ambiguous causes, extended PHY defaults and post-wake revalidation. |
| [78](94_case-78-direct-capture.md) | Direct-mode profile checks, baseline trial reuse with independent framing and timing vectors, interruption and confirmed retirement. |
| [79](94_case-79-rates-capture.md) | Separate option trials and limits for dummy counts, long payloads, clock and WAIT_ACK. Refuse unmeasured polarity, drive or margins. Exercise stuck ACK and reset. |
| [80](94_case-80-lanes-capture.md) | Entry, transfer, scratch restoration and exit per lane arrangement. Check contention, turnaround and fallback. Stop on ambiguous mode. |
| [81](94_case-81-parallel-capture.md) | Width and PDI selection, strobe and release timing, first transaction, byte enables, fixed waits and WAIT_ACK, posted write, interrupted DWORD and scratch recovery. |
| [82](94_case-82-beckhoff-capture.md) | Image-bound SPI mode, event and wait timing, inter-access margins and isolated missing-final-byte control. Verify rejection of a wrong interface. |
| [83](94_case-83-emulation-capture.md) | Initial load and reload with each supported emulation interface, independent peer comparison, answer faults, reset and recovery. Reject external EEPROM straps. |
| [84](94_case-84-digital-capture.md) | Peer-only walking patterns, external image and pin comparison, update, watchdog, link and safe-inactive checks. Prove zero host driver activity. |
| [85](94_case-85-board-options.md) | Topology-specific link, clock and reset comparisons plus separately permitted scan records, normal boot and isolation checks. Support external instruments without adding a stack. |

Keep unsupported, not fitted, not authorized and unknown outcomes explicit
and distinct from pass. A documented equipment-only step must have a tested
input, evaluation rule and refusal path. No instruction to write test code
may remain for the operator. If a necessary operation or importer is
missing, implement it and register regressions here. A missing board does
not excuse an unfinished software path.

## Acceptance tests

Run registered host checks for all variants with success, out-of-limit,
missing and crossed-profile evidence. Exercise partial and uncertain effects,
lost replies, refused transitions, wrong pin direction, failed restoration,
identity changes and interruption before the final record. Prove an
unauthorized or unsafe setup cannot issue a command. Build the actual
required firmware variants with the pinned SDK. Verify unavailable optional
paths remain absent in default builds. Keep all synthetic evidence labelled.

Record `campaign-options` in the [report](../reports/index.md) and
[ledger](PROGRESS.md). Link each case to its build, commands, operator
steps, evaluators and negative tests. Leave all bench results open.
