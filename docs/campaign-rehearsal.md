# Campaign rehearsal and attended handoff

The [integrated rehearsal](reports/prompt_93.md) covers the fixture, serial
transport, equipment and guided operator workflows with fake endpoints.
It supersedes the [historical rehearsal freeze](reports/prompt_88.md).
Before attended work, independently review each actual private declaration,
its build and a new freeze. Keep the synthetic and attended workspaces separate.

The [case specifications](prompts/README.md#hil-cases) own the procedures.
The [baseline worksheets](campaign-baseline.md) describe capture channels
and the [optional profiles](reports/prompt_87.md#case-coverage) identify
their adapters, limits and negative controls. The runner works on files
unless the operator explicitly selects [serial firmware capture](#serial-firmware-capture).
The independent supervisor, peer, instruments and named operator control
equipment, isolation and recovery.

## Rehearse and freeze

Start from the reviewed checkout with its declared line endings. The
source map hashes exact bytes. Keep that checkout and the SDK build
directories at their original paths for verification. A separate copy
of the same source can have different line endings or build paths.

```powershell
python tools/lan925x_hil.py --campaign-plan
python tools/lan925x_hil.py --campaign rehearse --workspace C:/esp/build/campaign-run
```

Use a fresh private workspace. This command prepares and imports synthetic
records for the six compatibility configurations, three alternate clock
route and acknowledgement configurations, and the entire optional matrix.
It writes `trial-inventory.json`, one `case-N.json` per case, `campaign-summary.json`, and
the per-profile worksheets and summaries. A successful full rehearsal
has 21 simulated cases and zero physical credit. Add `--variant NAME`
for a single profile. The single-profile report intentionally leaves
uncovered cases incomplete. Find names with `--campaign-plan`.
The inventory ties each comparison to its compiled selector or external
step. Rehearsal checks the slot and rejects an incomplete observation
for every enabled trial. Case 74 derives its clock measurements and
prerequisite evidence from a single compatibility profile. A stopped
trial cannot count as a documented exclusion.

Compile the headers and settings for the reviewed profiles using the
[pinned SDK build](../examples/esp_idf_bringup/README.md#optional-campaign-builds).
The private freeze catalogue contains `toolchains`, `images`, `provenance`
and `fixtures`. With an empty fixture list, omit `fixture_scope`. With a
nonempty list, set `fixture_scope` to `synthetic` for test declarations.
Reserve `attended` for separately reviewed actual fixtures. Never mix
the two in a catalogue or promote a simulated session to attended work.
Use an image row for every rehearsal profile plus `default`,
`driver-absent` and `diagnostic`. Each row supplies the local artifact
stem `path`, application binary and ELF hashes `sha256` and
`elf_sha256`, and the ordered CMake `flags` list. Equipment-only
profiles use the driver-absent artifact. The diagnostic image uses the
ordinary declared exerciser and its single-case console. Existing
diagnostic commands remain available through `--list` and `--case`.
Use an application image and ELF from the same pinned SDK link. Freeze
checks the application's embedded ELF digest against the supplied ELF.
For each attended session, add a `fixtures` list entry with `workspace`
pointing to the prepared session and an `image` entry in the same format as
an image row. Paths may be absolute or relative to the catalogue. Use an
empty list for a rehearsal-only freeze. The resulting manifest binds each
reviewed profile seal to the binary and ELF hashes without recording paths.
Use the [private fixture preparation workflow](../examples/esp_idf_bringup/README.md#private-fixture-preparation)
to generate and verify the fixture catalogue entry from a blank declaration.
New freezes require the private declaration and a checked compile receipt
for every fixture. Older serial worksheets remain available for replay.
Keep the build directories in place. The equipment entry must match both
hashes of the catalogue's `driver-absent` control.

For example, prepare a compatibility session in the fresh rehearsal
directory. Use the pinned ESP-IDF 6.1.1 shell and its console Python for
the build. Stop after creating the template until the independent inputs
and EEPROM image have been supplied and reviewed.

```powershell
$session = 'C:/esp/build/campaign-run/sessions/RUN'
python tools/campaign_fixture.py template --workspace $session --profile compat-9254-40
# Fill the private declaration and place its EEPROM image in the session.
python tools/campaign_fixture.py check --workspace $session
python tools/campaign_fixture.py prepare --workspace $session
python tools/campaign_fixture.py build --workspace $session --idf-path C:/esp/v6.1.1/esp-idf
python tools/campaign_fixture.py verify --workspace $session
```

Build the three controls once in fresh private directories. For an
equipment-only session, prepare its own declaration as above with its
selected profile, then bind the driver-absent control to that session.

```powershell
python tools/campaign_fixture.py control --profile default --workspace C:/esp/build/controls/default
python tools/campaign_fixture.py control --profile diagnostic --workspace C:/esp/build/controls/diagnostic
$control = 'C:/esp/build/controls/driver-absent'
python tools/campaign_fixture.py control --profile driver-absent --workspace $control
$equipment = 'C:/esp/build/campaign-run/sessions/EQUIPMENT_RUN'
python tools/campaign_fixture.py build --workspace $equipment --driver-absent $control
python tools/campaign_fixture.py verify --workspace $equipment
```

Copy each verified `catalogue-entry.json` into `fixtures`. Resolve its
`workspace` and image `path` relative to the session's parent and adjust
both for the catalogue location. For the controls, use the `image` object
from each `compile-receipt.json` with `path` set to the corresponding
`app/lan925x_bringup` stem. Keep declarations, receipts and both image
files available for manual issuance and prerequisite review as well as
guided use. A legacy worksheet can only be replayed offline.

The toolchain record names `source_revision`, `esp_idf`, `compiler`,
`linker`, `python`, `cmake`, `ninja`, `platformio`, `sdk_python` and
the SHA-256 values `sdk_config_sha256`, `sdk_dependencies_sha256` and
`component_sha256`. In the catalogue's `provenance` object, map these
three SHA-256 field names to the local configuration, SDK dependency
inventory and component input inventory files. Keep those files and the
underlying version reports beside the catalogue. Once the source review
and local checks pass, freeze the verified artifacts and replay the
recorded rehearsal.

```powershell
python tools/lan925x_hil.py --campaign freeze --workspace C:/esp/build/campaign-run --artifacts C:/esp/build/artifacts.json
python tools/lan925x_hil.py --campaign verify --workspace C:/esp/build/campaign-run --artifacts C:/esp/build/artifacts.json --bundle-digest REVIEWED_SEAL
```

For a synthetic catalogue use the following freeze and verification
commands in place of the pair above. Use a fresh rehearsal workspace
for every freeze. The catalogue scope and command must agree.

```powershell
python tools/lan925x_hil.py --campaign freeze --synthetic --workspace C:/esp/build/campaign-run --artifacts C:/esp/build/synthetic.json
python tools/lan925x_hil.py --campaign verify --workspace C:/esp/build/campaign-run --artifacts C:/esp/build/synthetic.json --bundle-digest REVIEWED_SYNTHETIC_SEAL
```

The synthetic manifest permits offline verification and refuses both
attended interfaces. A separate rehearsal-only catalogue uses `"fixtures": []`.
Keep both seals with their catalogues. The verifier replays the profile
records, recomputes the cases and workload, and checks the private build
receipts, binary and ELF pairs, and the original seal. The
`fixture_receipts` map pins the compile receipt digest for each fixture,
including the dependency and tool fingerprints. The verifier requires
all three provenance files. Retain older format 3 bundles without these
bindings as historical evidence only.

Record the printed format 3 seal independently of `campaign-bundle.json`.
Keep the 21 case reports, campaign summary, trial inventory and
`rehearsal.json` next to it. Freeze rederives these files from the
profile records and reruns the negative controls. The attended command
checks their exact file hashes. An older handoff needs a new rehearsal
and freeze before use.
Reviewers should retain the manifest and immutable source snapshot.
Changes in covered source, case definitions, fixture declarations or the
manifest require a new freeze. Confirm each new board image offline and
repeat affected checks for changes to source, timing, adapter or limits.
Retain the previous manifest and sessions when making a new freeze. Keep
the synthetic and attended files in separate directories.

The private storage plan includes the 243 profile workspaces, the 24
aggregate JSON reports, both manifests and catalogues, and the pinned
binary, ELF, link map, configuration and build receipts. Keep per-session
admissions, decisions, permits, raw transcripts and original instrument
exports alongside the review and restoration records. Check free space
for the retained SDK outputs and export size before setup. Record the
seal outside the workspace and review redacted reports before sharing.
The [integrated run](reports/prompt_93.md) used about 80 MB for a full
rehearsal before adding builds. Budget separately for the matrix and
the original exports. The importer bounds each export at 8 MB and
the exports for one acquisition at 32 MB.

The [scripted timing evidence](reports/prompt_93.md#integrated-controls-and-timing)
measured 1.430 to 7.423 simulated seconds from run start through
confirmation. In the near-expiry run the selector window took 7.385
seconds, including 7.202 seconds for the decision. Capture and close took
15.010 more simulated seconds. Keep setup and review outside these
approval windows. The [integrated run](reports/prompt_93.md) took 18.490
simulated seconds from the start of the serial step through close with a
3.350-second decision delay. Budget separately for acquisition, restoration
and independent review on the actual equipment. A late decision must expire.

A real session leaves less time for the decision. After each approval the
runner replays all earlier evidence and checks the inputs again within the
eight seconds. It measures this work before opening the port and reserves
twice the measured time. Another half second covers the durable records
and the dispatch after the answer. The prompt shows the rest as
`available_s`. A [separately published permit](#serial-firmware-capture)
has the same limit. The greeting also takes its time from this window,
normally milliseconds. On the quiet development PC one replay took 1.0 to
1.1 seconds with 267 completed compatibility requests. The prompt before the
last request showed 5.4 to 5.5 seconds. An approval at that limit was
confirmed at most 6.5 seconds after the selector. With 59 completed
requests the prompt showed 7.1 seconds. While large builds ran beside the
session, one replay took 13 to 23 seconds and the runner refused the
request. Run nothing else on the PC during a session.

Every replay reads the original exports again. With 1 MB per request the
last prompt showed 5.0 seconds. With 8 MB per request the replay took
3.3 seconds and the runner refused the last request. It refuses if less than
three seconds would remain, before it opens the port or reserves the
attempt, so the same admission can run later. Plan the export sizes and
the PC for the last request of a session. A file request makes the same
reservation within its 60 seconds.

## Attended use

### Guided operator workflow

Only the separately authorized attended phase may use these commands
with real equipment. First verify the new private freeze and complete
the [fixture authorization](#file-issuance) including prerequisite signoffs.
Use the reviewed seal held separately from the manifest.

The [operator CLI](../tools/campaign_operator.py) displays the frozen
scope, connections, limits, equipment, exclusions, prerequisite reviews
and current recovery state. Its output describes evidence and pending
actions. The approval prompt is a separate step for the current request.

```powershell
$session = 'C:/esp/build/campaign-run/sessions/RUN'
$bundle = 'C:/esp/build/campaign-run/campaign-bundle.json'
$seal = 'REVIEWED_SEAL'
$handoff = @('--campaign','operator','--workspace',$session,'--bundle',$bundle,'--bundle-digest',$seal)
python tools/lan925x_hil.py @handoff --step status
```

Prepare the fixture and authorization first. Arrange the equipment,
confirm reset-line isolation, arm the independent stop and assemble the
admission, saved state and preflight checks before starting the selector.
Preparation leaves `safety.permission` false. Record the independently
confirmed permission in the admission's `setup.safety.permission` for
the authorized session. Leave the frozen profile unchanged.
Keep the prerequisite sessions, their closed reports and their independent
case signoffs available. Admission pins the signoff digests together with
the current fixture, operator, reviewed boundary and draft.
Use `operator-admission.json` for a file-only trial with a complete
independent admission. For a firmware trial use `serial-admission.json`
with null boot and greeting, and the reviewed `serial-endpoint.json`.
The preview validates the draft and binds it to the current evidence.
Leave the draft and the endpoint file unchanged after `admit`. An edit shows
`stopped` and `admit` cannot be repeated. Only the exact admitted content
continues.

```powershell
python tools/lan925x_hil.py @handoff --step admit
# File-only request
python tools/lan925x_hil.py @handoff --step run --live
# For a firmware request use this command instead
# python tools/lan925x_hil.py @handoff --step run --live --port ENDPOINT
```

The file path presents the current trial and boot before authorizing its
equipment request. It sends zero console commands. The file decision
and issuance must finish within 60 seconds. Keep `operator-issuance-N.json`
with the decision and permit. It binds the original decision digest and
issuance time even before a measurement arrives. The firmware path
opens the admitted endpoint and sends the passive selector once. It
displays the actual boot and request with the eligible actions. Only a
lowercase `y` approves the displayed request. On Windows the first key
decides without Enter, and any other key denies the request. On Linux and
macOS type `y` and press Enter. The runner reads the submitted line and
ignores spaces around the `y`. Any other line, also an empty one, denies
the request. A `y` without Enter lets it expire. A denied or expired
request stops the trial for good. Use an interactive
terminal for input and output. Keys queued before the challenge finishes
printing are discarded. The host retains its eight-second window
from selector start through confirmation. The firmware retains its
ten-second window after emitting its greeting. A late or absent decision
expires. `operator-decision-N.json` binds the decision and its timing
to the permit, fixture and boot. The private serial journal supplies the
selector, issuance and confirmation timestamps on the same clock.

Put the original measurements in the [private equipment
layout](campaign-baseline.md#import-independent-equipment-exports).
The measurement step checks the captured values and fixes their
evidence digest. The supervisor's restoration fields can still be null
at this stage. Complete independent restoration and release under the
equipment procedure, then enter the observed restoration fields and
collect both records. Collection checks that the measurement still
matches. The operator and reviewer use different names. The reviewer
signs the exact restored evidence at the boundary before the next request.

`measure` and `collect` are single attempts. First check that every planned
file is in `equipment-N` and, for `collect`, that every restoration field is
filled. A missing file or field stops the trial for good. These steps
replace `equipment-import`, which refuses a guided request.

```powershell
python tools/lan925x_hil.py @handoff --step measure
python tools/lan925x_hil.py @handoff --step collect
python tools/lan925x_hil.py @handoff --step review --reviewer REVIEWER
python tools/lan925x_hil.py @handoff --step pause
python tools/lan925x_hil.py @handoff --step resume
# At the final reviewed boundary
python tools/lan925x_hil.py @handoff --step finish
```

Pause is available only after independent review of a restored request
and before the next action. Resume verifies that fixture and
evidence before allowing another admission. Use `--step finish` after
the last independently reviewed restoration. On interruption, use
`--step status` for the first failure, outstanding requests, restore
channels and independent recovery checks. A stopped exchange can have
effects even when no response arrived. Retain the decisions, claim,
transcript and original equipment records. Use the independent stop for
equipment. The `serial-stop` file additionally requests host-side
cancellation. A failed or uncertain trial stays stopped.
If the file is left over after the last reviewed restoration, the
independent reviewer may remove it once the reason for the stop is
resolved. It must be gone before `finish`. Removing it never continues a
stopped trial.

### File issuance

This procedure belongs to [94](prompts/94_hil-campaign.md). Before any
connection, agree on the fixture, exact scope and timed recovery plan.
Use one authoritative bundle directory for all issued requests. Create
`sessions/RUN` under that directory, with a unique run name. Start with
the [blank private declaration](../examples/esp_idf_bringup/README.md#private-fixture-preparation)
for the selected profile, then check, prepare and compile it offline.

Keep the generated blank `worksheet.jsonl`, header and switches unchanged.
Fill a working copy and append completed records to `private.jsonl`.
Leave room for the original instrument exports in separate private storage.

Keep the instrument map, full image and operator identity in the session.
Use the `requests` entries in `frozen.json` as the profile checklist. For
each eligible trial, confirm its equipment, permissions, preflight
conditions, ordered steps and restore channels. Check the recorded
exclusions and each profile's applicable cases before signing off.

Before the first admission record, review the independent image, part,
pin directions, idle and interlock levels, fitted options, calibration,
bench limits and isolation. Build the resulting private header and verify
its image and seal offline. Place the inspected application at
`firmware.bin`, add the catalogue entry, and freeze the reviewed bundle
before connecting. External adapter profiles bind the frozen driver-absent
image. Connection requires the operator's separate fixture authority.

Complete the generated `authorization-template.json` and save it as
`authorization.json` with the named `operator`, reviewed
`bundle` seal, `profile_seal` from the generated declaration,
`fixture_ref` and reviewed `firmware_sha256`. The fixture reference is
SHA-256 of compact, sorted UTF-8 JSON with the board, assembly, schematic,
order, marking, design, silicon and package keys from the profile.
The `prerequisites` object maps each external case dependency to its
completed session directory name. The independent reviewer checks that
session's serial records and writes `case-N-review.json` with the `bundle`
and `evidence` from its `review.json` and their own `reviewer` name. The
case must pass on the same fixture.

Run the file workflow once per fresh admission with the retained seal.

```powershell
python tools/lan925x_hil.py --campaign attend --live --equipment --workspace C:/esp/build/campaign-run/sessions/RUN --bundle C:/esp/build/campaign-run/campaign-bundle.json --bundle-digest REVIEWED_SEAL
```

`--equipment` binds the request to the [export import](campaign-baseline.md#import-independent-equipment-exports).
The import refuses a request issued without it, and the same request cannot
be issued again. Keep the option with `--inspect` and `--port`. Only
`--finish` runs without it.

For manual file issuance, use the passive `campaign`
console selector to obtain the boot greeting for a firmware trial. The
firmware waits at most ten seconds for the confirmation. Complete the
independent setup checks and prepare the admission fields before selecting
the parser. Capture the greeting and append the fresh admission to
`private.jsonl`. Use the same command with `--inspect` to
obtain the pending permit fields. The operator separately approves the listed actions
for this boot and saves the authorization object as the named
`permit-N.json`. The `through_admission` digest covers the complete
ordered log through that admission, including saved values and prior
restoration. An edited admission invalidates the permit. Check the distinct approvals in the worksheet before
signing, including word write, reload, intrusive frames, power, reset,
scan, or fault injection. Remove `--inspect` to issue the file record.
Only after that succeeds may the operator transfer the exact confirmation
line to the already waiting console. An empty list selects the independent
equipment step. For automatic serial capture, follow the procedure
below from the start of the trial. Never select the console twice.

Copy the issued request into the private log, then append the bounded
result with the original target lines and the independently verified
restore record. Leave all new outputs inhibited until the case procedure
and permissions allow otherwise. Use the actual time origin and field
units from the worksheet. Keep raw instruments and peer records alongside
the normalized log. The attended command accepts at most 4,096 records
and 64 MB per log, with 5 MB per record. Keep a separate workspace for
each changed configuration and archive completed logs.

Use the [equipment export import](campaign-baseline.md#import-independent-equipment-exports)
to assemble and check the result and restore records against original
scope, supervisor, peer and external-host records.

### Serial firmware capture

The file workflow handles admission and equipment-only requests. After
the fixture is claimed and the independent checks for the next firmware
trial are ready, put its admission in `serial-admission.json`. Use the
worksheet fields with `tag.boot` and `greeting` left null. In the same
private session, `serial-endpoint.json` supplies `endpoint`,
`fixture_ref` from the authorization and `reset_lines_isolated: true`.
Use an independently checked connection with the reset and boot control
lines physically isolated. The optional pySerial backend requests
inactive RTS and DTR before opening at 115200 baud. Some OS drivers can
change line levels during open.

Add `--port ENDPOINT` to the attended command with `--live`. Leave
`--inspect` and `--finish` off. Keep the approved `authorization.json`
and the prepared admission and endpoint declaration unchanged. The
explicit endpoint must match the private declaration. This opens a
quiet, ready console once after checking the bundle, fixture, claim,
prerequisites and admission. Opening and checking for queued input have
a two-second budget. The separate two-second greeting budget starts
before the one `campaign` line. The runner records the actual greeting
and writes `pending-permit-N.json` for the separate approval. Next to
`file` and `authorization` this file shows the time for the permit.
`available_s` is the rest in seconds when the file was written.
`deadline_ns` is the limit on the runner's clock. Another Python process
on the same PC can compare it with `time.perf_counter_ns()`. This is
QueryPerformanceCounter on Windows and `CLOCK_MONOTONIC` on Linux, with
one reference point for all processes. The value is not valid on another
PC, after a restart or in a separate Linux time namespace. The runner
looks for the permit about every 10 milliseconds and must find it before
the limit. Leave time for that and for writing the file. A permit found
later stops the attempt before confirmation, even if it was written in
time. The timing is not part of the approved object or its digest. The
request digest includes `"transport": "serial"` and
`"acquisition": "equipment"` alongside the usual `event`, `tag` and
`commands` fields. Check it against the planned
commands with the actual boot from the admission. An authorized process
publishes the approved `authorization` object as `permit-N.json`
atomically. An existing permit before the greeting is refused.

The runner rechecks authority and the exact admission, saves
`request-N.json` and appends the request after the admission in
`private.jsonl`. It verifies the saved issuance before sending the
one confirmation. Both manual and guided issuance compare the persisted
history through the appended request with the approved admission and
expected request. A mismatch stops the attempt before confirmation.
Keep the claim, request and stopped journal. The host allows eight
seconds from selector start through confirmation. The runner must find the
permit before the time [reserved for the replay](#rehearse-and-freeze). The [guided workflow](#guided-operator-workflow)
includes the terminal decision in this window. Keep each guided session
on that path through independent review and closure.

The host polls through the profile's `wait_ms` from confirmation start,
even after a result. It then requests one final nonblocking read of up to
512 bytes from the PC queue. The worker must reply less than 50 ms
after the window ends. This allowance covers the reply to that read.
There is no further poll. The journal timestamps host observations.
It cannot establish the exact arrival time of bytes at the PC.
Replay uses the same reply limit. Closing has a separate one-second
budget including retirement of a stalled serial worker.

Capture is limited to 256 KiB and 1,024 bytes per line. Both campaign
builds park the main task after flushing output. The terminal result
must be the last line. Partial bytes, SDK or restart text and another
result after it invalidate capture, including on the final read.
A reset trial reports reset, generation and fresh startup in order.
A planned cut ends at dispatch and requires independent recovery evidence.
Creating `serial-stop` in the session requests cancellation.
`transport-N.jsonl` retains original bytes, monotonic timestamps,
write progress and cleanup outcomes. `serial-transcript-N.json` is
the candidate for the existing result record. Append only the independently
observed result and restore records after capture. Keep the pending permit,
transport journal and transcript together for replay. Both replay and
attended comparison require the journal and transcript for a serial
request. They check the bytes, ordering, deadlines, write counts and
clean closure against the issued request and result. A transport capture
gives no credit for a hardware result, retirement or restoration.
Keep the transport journal after interruption. The reserved attempt
and fixture claim prevent another selector or confirmation for that
request, including after process restart. A stopped capture or uncertain
close requires independent review. Use the independent supervisor for
isolation and recovery. Closing the serial worker cannot stop a dispatched
operation on the target.

Pause after verified retirement, release and restoration. Re-admit with a
fresh boot before the next request. If the owner restarts after a command
could have taken effect, preserve the saved request and every available
trace. An unresolved issued request cannot be issued again, including
after a restart. A claim in `sessions/.fixture-claims` prevents issuance
from another session for that fixture. Isolate the fixture and let the independent operator
decide how to establish a safe state. Use only a prescribed recovery row
with complete independent cut, retirement, restore and fresh-admission
evidence. For a lost reply without that evidence, close the affected
profile, retain it as stopped, and return to offline preparation before
another operation on that fixture. Preserve the claim and records for
review. The operator must independently establish and authorize a safe
boundary before a replacement bundle and session. Do not retry the
disputed command.

Use the attended command with `--finish` to close the run and generate
the redacted per-case comparison reports. The `campaign-review` directory
replays the lab's closed sessions and records the overall comparison at
that point. Those outputs retain status, provenance digests, limits,
metrics and exclusions.

If publication stops, repeat `--finish` or the guided `--step finish`
in the same session. This replays evidence without issuing another
request or opening a port. Retain the original case and summary files.
A differing or damaged report stops closure and identifies the file.
The runner flushes and syncs each temporary file beside its destination
before renaming it. Leftover `.json.tmp` files carry no evidence.
Each attempt rebuilds the aggregate from the current comparison and all
other closed sessions, also after `review.json` exists. A deleted, cut or
changed file in `campaign-review` is replaced before the claim is
released. The marker must match the replay first. Guided status continues
to prescribe `finish` until the release. A `serial-stop` file blocks the
guided `finish`, also when it appears while the reports are published.
Status shows `stopped` with that request while the claim is held. Repeat
`finish` after the reviewer has removed the file. A failed session keeps its claim for independent recovery.

The reports remain comparison records until the independent physical
review under 94. The operator checks the archived evidence before
updating the campaign ledger.
