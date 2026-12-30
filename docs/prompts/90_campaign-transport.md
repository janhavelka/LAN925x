# 90 — Connect the campaign runner to a bounded serial transport

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).
Work offline only. No device discovery, hardware traffic, provisioning or flashing.

Prerequisites in [sequence](SEQUENCE.json) · [89](89_fixture-configuration.md)

## Deliverable

Extend [the existing CLI](../../tools/lan925x_hil.py) to carry attended
campaign requests through an explicitly selected serial endpoint. Keep
the [file workflow](../campaign-rehearsal.md), single-case diagnostics and
offline replay usable. Build and verify this path with fake streams only.

1. Separate framing and bounded transport from the [campaign state machine](../../tools/campaign.py).
   Share the existing console and [firmware parser](../../examples/esp_idf_bringup/main/main.cpp).
   All ordinary invocations stay offline. Require explicit live selection,
   endpoint, verified bundle, fixture, prerequisites and operator authority
   before opening a port. Never discover ports or reset a target on open.
2. For a firmware trial, request the passive greeting once. Bind it to
   the current image, profile, boot and trial. Use [the existing issuance
   checks](../../tools/campaign_bundle.py) and fixture claim. Persist issuance
   before sending only the approved confirmation for this greeting.
   Never resend the selector or replay an uncertain command.
3. Bound reads, writes, response size, cancellation and close. Retain
   timestamps, original bytes, known progress, partial replies, uncertain
   effects and cleanup errors in the private record. Preserve independent
   stop and recovery control. An equipment-only trial opens no console.
   Case 65 performs no SPI transaction.

## Acceptance tests

Exercise real framing and parsing with a fake clock and paired endpoints.
Compare a successful exchange to the firmware parser and the file replay.
Check fragmented data, timeout before confirmation, stale boot, wrong seal,
missing permit, a short write, late or lost reply, cancellation and process
restart at each issuance boundary. Assert exact bytes and command counts.
Verify no retry or duplicate across sessions. A preflight refusal opens
no port. After the greeting, a missing permit or stale boot must withhold
confirmation and close the port within budget.
Leave the operator interaction to [92](92_operator-workflow.md).

## Review and checkpoint

Record `campaign-transport` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
Include the checks, negative controls and unresolved inputs. Claim no physical results.
