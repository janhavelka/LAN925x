# Compatibility campaign preparation

[Cases 65–74](reports/prompt_86.md#paths-and-independent-checks) cover one board and one
four-wire compatibility profile per workspace. The runner operates on
files only. This stage grants no physical permission. [Integrated rehearsal](prompts/93_integrated-rehearsal.md)
and [attended entry](prompts/94_hil-campaign.md) remain prerequisites.
Keep workspaces, build headers, peer exports and raw instrument files
outside source control. Use a new directory for every profile.

## Offline rehearsal

From the checkout run the following with a console Python interpreter.
Here `bench-local/example86` must be fresh.

```sh
python tools/lan925x_hil.py --campaign-plan
python tools/lan925x_hil.py --campaign sample --workspace bench-local/example86
python tools/lan925x_hil.py --campaign prepare --workspace bench-local/example86
python tools/lan925x_hil.py --campaign simulate --workspace bench-local/example86
```

1. The plan reads `hil_cases` and joins each case to its non-excluded
   inventory variants. The sample writes `profile.json`. Its values are
   fictional. For another synthetic profile use a fresh sample, change the
   rate to 20000000 or 40000000 before preparation and keep source `model`.
   [The tests](../tests/test_campaign.py) exercise each part and reciprocal
   SYNC and LATCH routes.
2. Preparation validates declarations and writes `frozen.json`, the private
   [SDK table](../examples/esp_idf_bringup/README.md#compatibility-capture-build)
   and a blank `worksheet.jsonl`. Read each request's three instructions in
   order. Blocked requests have no send list or callable table entry.
   The seal is SHA-256 over compact sorted JSON without the seal field.
   Freeze the workspace with the reviewed binaries and instrument settings.
   A seal detects input drift. It cannot authenticate equipment.
3. Simulation fills `private.jsonl` and evaluates it once. To check a retained
   run copy the profile, frozen file and unmodified private log to a
   fresh directory. For serial evidence include every original
   `request-N.json`, including the last one. Retain the authorization,
   permits and [equipment exports](#import-independent-equipment-exports)
   for equipment trials. Use `--campaign replay --workspace DIRECTORY`. Both
   routes write a new `summary.json` and refuse to overwrite evidence.
   A missing result, wrong tag, timeout, unaccounted operation, failed
   cleanup or restore stops the sequence. A blocked equipment group can be
   skipped only as declared before preparation.

## Admission and recording contract

1. A separate serial profile requires exact order, markings, design,
   silicon and ESC build word, assembly and schematic revisions, errata
   review, adapter, firmware ID, build identity, source, run and profile IDs.
   Record the external reader dump as lowercase hex in byte order starting
   at zero. Supply the physical address width and sampled strap word.
   Match the first 14 configuration bytes to their checksum at byte 14.
   Use the declared SPI2 adapter, ESC build word zero and Device
   Emulation off. AL Control must remain with the PDI. Verify the
   `service_pads` map separately, including RUN polarity, GPIO0,
   excluded GPIO1 and the isolated input for injected load edges.
   Do not derive the expected image from a PDI read. The fixture owner
   verifies isolation, supply and host selection, jumpers, ground, strap
   bias, recovery and every safety declaration. List all occupied pins
   including debug pins. Repeat on a separately frozen debugger profile if
   needed. A changed image, board, route, build or rate starts a new profile.
2. List only present equipment and separately granted approvals. Record
   the instrument calibration ID, permitted probe loading in pF and
   calibrated worst-case uncertainties. Freeze rail and logic thresholds
   in mV, receiver and timing limits in ps, delays and jitter in ns,
   clock error in ppm, load percentages and byte rate in bytes/s.
   Other duration suffixes are literal. The sample limits convey no
   recommendation. The independent supervisor bounds every trial including
   SDK acquisition and retirement by `wait_ms`. SDK polling can stall.
   Stop on loss of supervision or an unexpected level at any time.
3. Each enabled trial uses four JSON lines in the worksheet order. Fill
   the nulls with fresh observations. Keep exact keys and JSON types,
   integer readings and lowercase hex without prefixes. Lists of calls,
   sessions, FIFO words and bursts take the actual observed lengths.
   Keep the underlying acquisition and instrument settings with each
   request. Never paste an expected vector as a measurement.
4. For `admit`, repeat case 65 before any bus access. Match the complete
   setup, including reset width, oscillator startup, rail uncertainty,
   loading, JTAG, reserved, test and idle voltages. Record VDDIO,
   3.3 V analog, core and magnetics supplies in mV. Compare the measured
   magnetics rail with its declared nominal `magnetics_mv` and the absolute
   supply limits including error. Measure the interval
   from the last stable rail to reset release in us and strap setup and
   hold around release in ns. Apply [board limits](hardware.md#rails-and-ethernet)
   and [reset timing](hardware.md) with measurement error. Keep CS idle
   high and SCK low. Record the trial's `preflight` conditions as true
   only after checking each independently, including isolation before
   routing the test clock. Save the original state before issuing.
   For a firmware trial the first frozen line selects the campaign
   parser only. Its greeting supplies the seal, firmware number,
   fresh nonzero boot nonce
   and generation zero. Copy the full line to `greeting` and its boot to
   all four tags. For a peer-only trial use a unique acquisition number
   and an empty greeting. No host command belongs to that trial.
5. Use the [attended command](campaign-rehearsal.md#attended-use) for serial
   profiles. The offline `--campaign issue --workspace DIRECTORY` command
   checks model profiles through the new admission. Issuance writes one exclusive
   `request-N.json` and prints its compact JSON. This is the second line of
   the record. Persist it before any effect. Only the second command in the
   issued pair is the confirmation, bound to this boot. The selector was
   already used for the greeting. Firmware accepts the confirmation for
   ten seconds. An expired or lost confirmation ends the attempt. Never
   repeat either command to diagnose a missing answer. Keep each serial
   request file in place. Issuing the next command compares every
   preceding request file against the log.
6. For `result`, retain total elapsed ms, the independent observation
   and, for serial sources, the complete ordered array of firmware
   `transcript` lines from greeting through terminal report without line
   endings. Peer-only transcripts are empty. Preserve errors unchanged.
   Planned supervisor cuts have a separate boundary described below.
   `restore` needs isolation, verified retirement and owner release.
   Copy the pre-run `saved` map to `before` and independently measure
   `after`. Each field must match the byte count in `restore_bytes`.
   Use increasing byte addresses, little-endian words, one byte per
   binary level, and alphabetical pin names for `idle_levels` (CS, JTAG,
   reserved, SCK, test). Include guards around scratch data. Record SM
   configuration without live status, the two AL status words, IRQ
   configuration before enables and watchdog divider before PDI and
   process counts. Use peer backups for state whose read would consume
   evidence. Keep the 24-byte peer clock backup in the order offset
   (8), delay (4), speed start (2), filters (2), start time (8).
   Restore ownership and wiring separately. Never restore through an
   owner whose completion is in doubt. Follow the [recovery table](architecture.md#recovery)
   and require an independent decision before any further admission.

## Import independent equipment exports

Use the [campaign CLI](../tools/lan925x_hil.py) with the private session
workspace and the ordinal from its frozen request table. The plan lists
each required source, its worksheet fields and units, the time budgets,
the restore channels and the actions requiring separate authority.
The `required_stimuli` list names the drives that must appear in the
supervisor log. For a case 77 `sleep-access` trial record exactly one
`external-host` drive for the single observed frame. A second drive at
a different time also invalidates the capture. A recovery permission
alone does not imply a drive.
The scope or logic analyzer owns the remaining trace fields after the
dedicated supervisor, peer, reader, programmer and external-host
fields are assigned. Each instrument supplies its own trigger record.
The separate host also supplies the sleep-access and no-wait-byte
controls on otherwise MCU-driven profiles. The peer-only paths and case 65 have
empty target command lists. Case 74 derives its evidence from completed
comparisons. A frozen exclusion is displayed with its existing reason.

```powershell
python tools/lan925x_hil.py --campaign equipment-plan --workspace $session --request 2
python tools/lan925x_hil.py --campaign equipment-import --workspace $session --request 2
```

Add `--equipment` when inspecting and issuing the file request, or
when selecting the serial workflow. A model uses the same flag with
`--campaign issue`. This binds the acquisition requirement to the
issued request and, for attended work, its permit. The import refuses a
request issued without the option, and the same request cannot be issued
again. In a [guided session](campaign-rehearsal.md#guided-operator-workflow)
use the `measure` and `collect` steps. The import command refuses a
guided request.
Place only the planned files in `equipment-N/` within the private session.
Use one directory per request. Import
uses the current admission and issued request at the end of
`private.jsonl`. It validates the measurements and restoration with the
ordinary replay comparators, then writes `equipment-records-N.json`
with the result and restore records. Keep the original exports. Append
the two records in order for the next replay. Missing evidence stops the
current request and its dependents.

The version 1 export is UTF-8 JSON with duplicate keys refused. Use this
format directly for a recorded worksheet or translate a vendor export
into it and keep the original alongside it. The importer reads bounded
files and performs no equipment I/O.

| File | Required contents |
| --- | --- |
| `setup.json` | `format: 1`, the complete issued `tag`, `fixture` (the canonical profile digest described in the [optional build guide](../examples/esp_idf_bringup/README.md#optional-campaign-builds)), a shared `origin` for the verified time reference, `mode` (`recorded` for a declared fixture or `simulated` for a model), the profile's `calibration_set`, and `instruments` keyed by the plan's roles. Each instrument declares its identifier, calibration reference, signed `offset_ps`, `uncertainty_ps` and two-element `valid_ps` interval in the common time reference. |
| `ROLE.json` | The same format, tag, fixture, origin and mode. Include `role`, its planned `adapter`, the declared `instrument`, `calibration` and `uncertainty_ps`, and `markers_ps` with local `armed`, `start` and `end` timestamps. Supply exactly one `samples` entry for each planned field with 1-based `seq`, local `at_ps`, `field`, `unit` and `value`. A `worksheet` unit preserves the existing field format, including the individual units in a compound trace. Add the SHA-256 of `ROLE.raw` as `original_sha256` when retaining a native export. Use null when the JSON itself is the original. |
| `supervisor.json` | The role export adds `lifecycle` with `setup_ps`, `abort_ps` (null for ordinary completion) and `restored_ps` in the common time reference. Record independent `stop_available`, `isolated`, `retired` and `owner_released` booleans. Include the `before` and `after` bytes for every restore channel, and a `stimuli` list of approved `action` and common `at_ps` pairs. An observation without stimulus uses an empty list. |
| `authority.json` | For a plan with active permissions, record the separate operator decision with `operator`, the plan's ordered `actions`, canonical `request` and `admission` digests, the same `origin` and common `approved_ps` timestamp. The decision must precede the trigger. Include any separate `external-host`, `wake` or `fault-inject` actions in the plan. |
| `console.json` | Only for a file-issued fixture request with target commands, supply the existing ordered array of firmware lines. A marked serial request uses its existing verified transport transcript. Equipment-only requests omit this file and carry an empty transcript. |

Supply the following independent checks where the plan calls for them.
They stay in the private exports alongside the replay worksheet.

| Channel | Observation |
| --- | --- |
| Reader | `preflight_image_hex` is the complete image when the worksheet has no reader field. |
| Peer, injector, load or partner | Count `peer_writes`, `injections`, `load_events` or `link_changes` during the indicated quiet control or revalidation. Each must be zero. |
| Pulse source | Compare the signed `offset_ns` with the peer's clock difference. |
| Counter | Before the external sleep access, record `sleep_cycles` during `sleep_gate_us`. Apply the same CLK_25 tolerance and D3 stop check as the wake worksheet. |

Use the same observed synchronization events across sources. Add each
declared offset to its local timestamps. All sources must intersect at
each marker within their calibrated uncertainty. Include the full
uncertainty interval in the calibration validity period. For the supervisor,
`setup_ps` must be at least `uncertainty_ps` after the start of validity.
A recorded `restored_ps` must be at least that far before the end.
Both are already on the common timebase. Apply no further offset.
Restoration may remain open during measurement and must be present
at collection. Use distinct source identifiers. Each sample timestamp
must fall inside its local capture window. For the probe worksheet, use
reset exit as zero on the shared ps scale. Include the interval from
power application through the final CS release in the capture.
Verify clock alignment independently before declaring the offsets.
The importer checks setup, operation, abort and restoration budgets
against the supervisor timeline.
For a planned abort, round the worksheet's `fault_us` down from the
common trigger. Preserve the precise timestamp in `abort_ps` and the
matching fault stimulus. End stimulus at the abort. For wake trials
match the `wake` action to `stimulus_us` on the same trigger.
Keep an independent stop and restoration means for active equipment.
The import commands only check the recorded lifecycle and authority.
The limits are 8 MB per export and 32 MB per request.

Generate and run executable sample files outside the checkout.
The samples cover scope traces, power and supervisor observations,
silent controls, a clock comparison, a peer-only path, external-host
exports and a planned abort. All earlier rows in a sample workspace
are synthetic context for the selected request.

```powershell
$samples = 'C:/esp/build/equipment-samples'
python tests/test_campaign_equipment.py --samples $samples
python tools/lan925x_hil.py --campaign equipment-import --workspace "$samples/admission" --request 1
python tools/lan925x_hil.py --campaign equipment-import --workspace "$samples/scope-probe" --request 2
python tools/lan925x_hil.py --campaign equipment-import --workspace "$samples/silent-range" --request 104
python tools/lan925x_hil.py --campaign equipment-import --workspace "$samples/difference" --request 222
python tools/lan925x_hil.py --campaign equipment-import --workspace "$samples/peer" --request 2
python tools/lan925x_hil.py --campaign equipment-import --workspace "$samples/sleep-access" --request 76
python tools/lan925x_hil.py --campaign equipment-import --workspace "$samples/external-host" --request 2
python tools/lan925x_hil.py --campaign equipment-import --workspace "$samples/external-abort" --request 10
```

## Capture sequence and independent references

For the optional S3 declaration controls, use the admitted profile with
inert callbacks before SDK initialization. In [82](prompts/94_case-82-beckhoff-capture.md)
request a mode-0 Microchip compatibility probe against the Beckhoff settings
and require `op=1 phase=0 code=3`. In [83](prompts/94_case-83-emulation-capture.md)
poll the emulation service with the external EEPROM declaration and require
`op=93 phase=0 code=0`. All remaining fields must be zero. Verify absence of
bus activity separately. These lines prove software rejection only. An
`op=0` result gives no refusal evidence. Keep the stopped-host observation
separate, without host traffic.

1. **65 and 66.** With the fixture admitted, use a separate run for
   each cold, reset and loaded capture and the deliberately over-ceiling
   request. Start with LAN9252 READ at 20 MHz. Treat FASTREAD at 40 MHz
   and each other part independently. During the loaded probe a finite
   second task consumes CPU. Supply a calibrated edge train to the isolated
   sync input over the capture and compare the edge count. Measure at the
   receiver. Log power, reset exit, every CS transition, SCK transitions
   beginning with rising, MOSI including filler and dummy bytes, last four
   MISO bytes in wire order and the 32 valid and sample instants. Use one
   ps timebase. Record minimum MOSI setup and hold. Check the [pin limits](spi.md#pin-and-register-timing)
   with two timestamp errors, measured frequency, duty, CS gaps, worst
   receiver margin and latency. Reject extra frames or writes. The negative
   vector must produce zero edges. Include any ignored first BYTE_TEST
   or not-ready HW_CFG. Each permits at most one unsuccessful sample
   before the matching one. ID_REV must match on the first attempt.
2. **67.** Exercise blocking and stepped cold, warm and mismatch rows.
   Scope reset and READY. Log all call durations, the ordered host
   [offset, DWORD] pairs and raw ESC field triples in decimal. Check
   the `host` lines against the analyzer, including ignored transfers.
   Check loaded bytes 0, 1 and on 53/54 byte 2 against ESC
   0140, 0141 and 0150. Exclude unloaded clock bits 3 and 2 at 0141.
   Check the external address-width status, resources, ESC identity,
   Product ID and sampled straps separately. Compare the analyzer's
   chronological CSR command writes to the frozen byte offsets and
   widths. The inverted silicon expectation ends at 0E00 before straps
   or image access. The reader alone verifies the whole EEPROM.
3. **68.** Use an independent network master for both directions.
   Prove its path with the two reference bytes first. Disable managers.
   Save User RAM, selected bank and in-bank neighbors. The frozen vectors
   give byte starts, exact lengths, pattern and direction. Apply A5 to
   each available immediate neighbor in address order. Capture packed
   address/length, start word, each credit and its DWORDs in bus order,
   initial and final command and first/last CS times. Check zero read
   credits or sixteen write credits at idle. A 64-byte session fits
   fourteen DWORDs with the five-byte FASTREAD header and fifteen with
   the other headers. The evaluator strips head and
   tail lanes, checks write filler, credit, busy, guards and both copies.
   Require exactly the injected byte-2 discrepancy in the lane control.
   Keep the 1000, 1FFF and 2000 alias control and all upper results
   separate. Never infer a resolution of [D12](decisions.md) from a model.
4. **69.** Have the peer install the frozen SM0 and FMMU0 only. Addresses
   in these instructions are hex. Use complete bytes, logical 2000,
   physical 1000, length 16 decimal and matching direction. For inbound
   use ECAT write and for outbound ECAT read. Capture initial ownership,
   first byte, penultimate byte and final release. Record mailbox full
   transitions and whole or 6/9/1 spans. Compare both endpoints. The
   owner refuses an open transfer, empty inbound mailbox or full
   outbound mailbox from the original status sample. Toggle
   repeat high then low within the 10 ms acknowledgement window. For
   overrun send the three distinct frozen images. Record the peer's
   three published buffer indices and the released index (0–2). Match
   the final pair against SM0 status bits 5:4 in the `status` line and
   verify a single read of the latest bytes. For remap move SM0
   within 500 ms of the map line. The owner checks the new base before
   revoking the old token. Confirm no old payload access. Have the
   peer issue AL Control 2 and verify status, code and alias. For launch
   only, use four bytes and observe release externally before any FIFO
   pop. Independently reset and restore the map after the fresh startup.
5. **70.** Isolate IRQ. For AL stimuli the campaign owner sets AL mask
   bit 0. Have the master post AL Control 2 once. For combined sources
   post at timer expiry. For a repeated cause post 40–80 us after timer
   clear in the owner's 100 us window. The PDI acknowledges Control by
   one two-byte read. Keep the mask, event request and raw interrupt
   status before and after the pass. Correlate ISR, owner and first CS
   with the physical assertion, acknowledgement, inactive interval and
   recheck in us. Use a common origin. The third timestamp on the
   `irq` line is `select_us`, the owner's last sample before select.
   Capture `first_cs_us` at the pin and use that edge for latency.
   Absent edges use -1 for the missing timestamp. Distinguish a masked
   timer, registration after assertion and deliberate ISR suppression.
   Recheck masks and events without reading Control again. A masked
   timer remains latched. Record -1 for its absent physical edges and
   acknowledgement. Resolve the saved state under independent control.
   For watchdogs configure 0400, 0410 and 0420 with the frozen divider
   and counts. Use a dedicated refresh manager with Control bit 6.
   Log every qualifying access and both unsaturated counter pairs.
   Set zero at the last DL Status read or peer write of the stopped
   source. Time the other twelve accesses from 0 through 110 ms in
   10 ms steps. Check each offset and interval against the frozen
   tolerance including uncertainty. Compute expiry
   from the final refresh. No diagnostic poll or zero-count inference.
   The isolated crystal test requires a disconnected receiver and an
   independent cycle counter gated for 1000 us. Restore IRQ_CFG and wiring.
6. **71.** Trigger port receive captures with two peer writes to 0900.
   Bracket the low-word wrap. Compare local elapsed ns to trigger
   spacing and system elapsed ns to its own timebase. Apply both signs
   of the 100 ns 092C stimulus. Record filter depth and hold each sign
   until consecutive peer readings are steady before the request.
   Keep the raw firmware word exact. Check direction separately from
   magnitude as in [case 71](prompts/94_case-71-clock-capture.md).
   Use only the routed channel per image and
   repeat with the reciprocal image. Set the latch to PDI-owned single
   event, stimulate the selected edge and for pending add a second
   rising edge 100 ns later. Record the original time without another
   consume. For both routes allow `jitter_ns` per 1 ms reference
   interval and at most `min(50, jitter_ns)` ns deviation for both the
   second edge interval and 092C magnitude. Include both timestamp errors.
   For SYNC use five 1 ms references, missing index 2 or loss
   after index 1 where directed. Use the pulse length from image bytes
   4–5 in units of 10 ns. Normalize active-low pulses to asserted high
   for analysis. Capture each assertion in `edges_ns` and its return
   edge in `falling_ns`. A separate zero-length image selects `ack`.
   Hold one assertion until the single status acknowledgement and log
   its release.
   Compare edge order, count and delay-corrected errors. Inhibit outputs
   for all clock writes. Give PDI assignment only to the specified
   cycle and activation writes. For 0910 use the LATCH0 input profile,
   compare the stimulus and the peer's time difference, and keep it
   separate from time setting. Isolate the two disputed 0990 launches.
   Keep both observed high words as findings. Disable and restore
   through the peer.
7. **72.** Run each available group independently. Count FREE_RUN ticks
   modulo 2³² against 10 ms. For GPT measure two IRQ assertions without
   reloading and two separate acknowledgements. Restore the stopped
   timer and IRQ configuration. On benign loads compare RUN and GPO0
   at inactive, active and inactive levels in mV and verify the GPIO1
   refusal. RUN uses steady code 15 for 10 ms. Apply the declared
   polarity. Restore automatic LED mode and output levels. The refusal
   sends a well-formed GPIO1 request on a closed controller whose port
   has no bus, so a driver without the check cannot drive the pad. It
   proves the connection check only if output pair 0 is enabled and no
   MII is selected (CHIP_MODE below 2). Otherwise MII ownership or the
   disabled pair also refuses it, as the worksheet states.
   Unplug and replug A then B in separate five-second
   windows. Capture three link samples, both partner and companion state,
   PHY status 31 and receive counters before and after. Compare
   negotiation completion at both stable samples with the 100FD
   strap and PHY 31. Use the actual
   CHIP_MODE mapping for PHY A. Return MI ownership. For EEPROM, the
   peer either retains ownership or hands off before the command.
   Compare word indices 0, 2, 4 at twice the byte offset per word against
   4-byte (52) or 8-byte (53/54) reader windows. Preserve any command
   rejection in the private result and stop on it. Never program EEPROM.
8. **73.** Reserve 1100 and both adjacent bytes. Save all three regions,
   seed A5 guards at 10FF and 1140 (or 1200 for 256 bytes), and verify
   both before restoration. Inject CPU occupation including a competing
   bus reservation with CS inactive before each operation. Record each
   scheduled, start and finish timestamp, every CS pair and independently
   measured CPU and competing slot durations in us. For periodic and fault
   trials apply the [case 73 bounds](prompts/94_case-73-load-recovery.md)
   to both durations and keep the bus slot inside the CPU interval.
   For each data sample
   log `sessions_us` from idle check to completion, excluding the separate
   snapshot. Enter `fifo_polls_words` as one [poll count, DWORD count]
   pair per burst and a final [poll count, 0]. Count the successful poll
   each time. The runner reconstructs each CS length and checks its
   minimum wire duration. Verify the master's
   bytes for each sample and an unchanged pending AL cause across the
   passive snapshot. The owner also compares each read with the pattern.
   The evaluator calculates jitter, latency, total busy time, throughput
   and deadline misses. Record maxima and means as sample statistics.
   Inject one fault per trial. For command resets log the decoded
   `reset_keys` bytes at ESC 0041 or the `reset_ctl` DWORD at host 01F8.
   Leave the unused list empty. For chip reset, verify three consecutive
   byte writes of `52 45 53` (hex). Set the first entry in `transitions_us`
   to CS rising on the final CSR command. Record the next CS assertion in
   `first_recovery_cs_us`, including the first ignored BYTE_TEST. The gap
   must cover 80,000 µs after allowing for timestamp uncertainty. Record
   the end of fresh startup separately in the last entry.
   Record host reset, shared reset and
   owner halt at the fault separately from recovery. For a host-only
   reset keep the ESC running until isolation. For the retirement test
   halt the owner without either reset. For the FIFO cut, host-only, shared and
   retirement trials cut at the first write burst. Retain the transcript
   through request only, and independently capture the first burst
   interval, accepted count, first four bytes via the peer, write times, open
   flags and each ordered recovery transition. Use one supervisor timebase
   through the next validation. Mark isolation, confirmed SDK retirement,
   exclusive release with CS high and recovery reset release in order.
   Record `reset_assert_us` for that recovery pulse after release of
   the bus. Resolve the live FIFO by reset and reconcile the possible
   write by independent peer observation. Only an observed cut
   with supervisor release and a fresh validation is expected. A lost
   reply by itself never proves a cut. Re-admit on a new boot for the
   separate read-only revalidation. Keep all old commands retired.
9. **74.** Inspect the redacted summary for case keys, profile digest,
   limits, metrics, excluded routes, unresolved conflicts and each
   trial's line range and digest. Trace digests over compact sorted JSON
   arrays of the private records. Keep failed and unavailable rows with
   their own status. The comparison grants no consumer qualification,
   physical credit, interoperability or conformance. Only reviewed
   evidence under 94 can change physical rows.
