# Prompt 92 — Guide the operator through approvals, execution and recovery

Status: COMPLETE
Revision: 2e10277385adf4dc7f2420f1d223c80fab1beeba
Output: operator-workflow
Checks: PASS

## Evidence

Reviewed `d5926ba` and `2e10277` against `5f56638` and tested the
repairs in this worktree. The review began on `main`, two commits ahead
of the local tracking ref, with no pending edits. AgentCore owns Git
synchronization and publication.

The [guided CLI](../../tools/lan925x_hil.py) shows the frozen scope,
connections, limits, equipment, exclusions, prerequisite reviews and
current request. The [operator procedure](../campaign-rehearsal.md#guided-operator-workflow)
separates preparation, admission, action approval, measurement,
restoration and independent review. Case 65 and external observations
use file issuance with empty target command lists.

The [workflow](../../tools/campaign_operator.py) checks preparation and
admission before opening the console. After the passive greeting, the
operator makes one explicit decision on the displayed boot and request.
The decision binds the fixture, exact permit, admission, prerequisite
signoffs and prior boundary review. The [serial journal](../../tools/campaign_transport.py)
bounds the decision, issuance and confirmation against the same monotonic
clock. The host allows eight seconds from selector start. The
[firmware](../../examples/esp_idf_bringup/main/main.cpp) starts its
ten-second wait after flushing the greeting. The existing protocol
accommodated the scripted decisions, so both endpoints keep their framing.

Measurement records bind the original observation separately from the
supervisor's restored state. Collection checks release and restoration
against the observed setup. A distinct reviewer signs the verified
boundary before the next request. Pause and resume preserve that
boundary's evidence and fixture claim. The status view identifies
failed and outstanding requests and shows the independent recovery
checks. An interrupted or uncertain request cannot issue again.

## Independent review

Evidence paths are relative to `C:/esp/build/p92v`. The original checks
under `p92` and `p92a` remain intact. `controls.log` rechecks the
checkpoint's refusal of self-review, manual issuance in a guided session,
stale pause evidence, premature decisions and edits during durable issuance.

The probes in `before.log` and `after.log` exposed and verified these fixes.

- A different valid draft could replace the admitted serial setup before
  opening. A changed wiring declaration during human review also allowed
  confirmation. The workflow verifies the draft, endpoint, prior log,
  fixture, firmware and prerequisite signoffs again. A draft substitution
  opened no stream. Changed wiring allowed only the passive selector.
- Editing the file decision within its time window before measurement
  could pass comparison. The file issuance receipt now pins its digest
  and issuance time within the 60-second window. Keep earlier experimental
  guided records for inspection. They lack the new bindings and cannot
  authorize a continuation.
- Pause worked before any verified restoration, and an incomplete session
  with a closure marker still displayed measurement. Pause now needs a
  reviewed restoration. Closure checks the retained report digest.
  Interrupted actions display recovery and keep the original claim.
  `closure.log` checks independent review, claim release, seven retained
  exclusions and rejection of an edited final reviewer.
- When a changed declaration blocked live validation, the CLI lost the
  operator identity during replay and blamed the first completed trial.
  `status.log` shows recovery with the retained identity. Request 1 stays
  compared, request 2 remains outstanding and permission stays false.

The scripted Windows keyboard in `keys.log` supplied stale approvals
before and during challenge output. Only a fresh response passed.
`interruptions.log` covers silence, denial, keyboard interruption, late
validation, process exits at both writes and a changed transcript.
All seven retained the claim and review and refused another issue.

The source and rights review found no new chip operation, external code,
restricted inputs or public package dependency. The extra CLI steps
use existing cases. No new firmware case or inventory row was needed.

## Local verification

| Scope | Results and evidence |
| --- | --- |
| Operator scenarios | The [registered operator tests](../../tests/test_campaign_operator.py) scripted the firmware trial with the compiled host parser and a digital peer observation with no target commands. Independent calculations checked the ordered admission, request and permit digests. The only approved serial bytes were `campaign\n` and `86 53 2 CONFIRM\n`. The private evidence matched the redacted replay. The tests denied an intrusive action and refused an incomplete prerequisite before opening. They covered separate measurement and restoration, lost reply, changed admission, changed prerequisite or boundary review, changed measurement and failed restoration. |
| Timing | `timing.log` includes scripted human delays, polling, fake link operations, validation, issuance and confirmation return. Run start to confirmation return took 1.430, 3.575, 6.227 and 7.956 simulated seconds. The near-expiry run took 7.918 seconds from selector start including 7.735 seconds for the decision. Capture and close took another 14.997 seconds. The late decision sent only the selector. CTest also checked both sides of expiry. |
| Stop and recovery | `cancel_audit.log` records cancellation at the first response fragment. Seven original bytes and the uncertain effect survived close. `claim_audit.log` records refusal to resume or admit after loss of the claim. The operator tests verified reviewed pause and resume, retained decisions and refusal to reissue after a simulated restart. |
| Retained evidence | `retained.log` matched all 243 rehearsal recipes, 24 report hashes, 4,987 simulated comparisons and 397 exclusions. It rechecked the pinned SDK and six compiled receipts, the reviewed serial replay and all eight archived equipment imports from [91](prompt_91.md). The root CMake change registers the host test. Effective firmware inputs matched the retained receipts. |
| Host and packages | Strict GCC 15.1 C++17 passed 73 default Release, 74 all-feature Release and 74 Debug trapping UBSan checks. See `host-*/results.xml`, `host-*/coverage.csv` and `host-*.log`. The Release archive audits passed. Both packers verified 93 files per export. All eight extracted consumer checks passed. See `export-default.log` and `export-all.log`. |
| Final checks | After the last status fix, `final-default.xml` covers the seven campaign suites. `final-all.xml` and `final-ubsan.xml` cover transport and operator with the two other compiled parsers. The operator suite includes 13 tests. Repository integrity, all 23 repository regressions, prompt metadata and whitespace checks passed. Prompt 93 is next. |

Real operator response times, terminal and endpoint behavior, instrument
provenance and independent stop and restoration evidence remain open
for attended work. The results here use scripted input, fake time and
streams, synthetic equipment files and retained compile-only evidence.
Hosted host, package, Arduino and ESP-IDF jobs remain deferred and
unverified, including Clang and ASan. Merge and release requirements
remain in force.
