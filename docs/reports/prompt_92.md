# Prompt 92 — Guide the operator through approvals, execution and recovery

Status: COMPLETE
Revision: 5f56638caffe5948c529cc780b9cc375f7527bcc
Output: operator-workflow
Checks: PASS

## Evidence

The [guided CLI](../../tools/lan925x_hil.py) shows the frozen scope,
connections, limits, equipment, exclusions, prerequisite reviews and
current request. The [operator procedure](../campaign-rehearsal.md#guided-operator-workflow)
separates preparation, admission, action approval, measurement,
restoration and independent review. Case 65 and external observations
use file issuance with empty target command lists.

The [workflow](../../tools/campaign_operator.py) checks preparation and
admission before opening the console. After the passive greeting, the
operator makes one explicit decision on the displayed boot and request.
The decision binds the fixture, exact permit, admission and prior
boundary review. The serial journal bounds the decision, issuance and
confirmation against the same monotonic clock. The host allows eight
seconds from selector start and reuses the ten-second firmware parser.

Measurement records bind the original observation separately from the
supervisor's restored state. Collection checks release and restoration
against the observed setup. A distinct reviewer signs the verified
boundary before the next request. Pause and resume preserve that
boundary's evidence and fixture claim. The status view identifies
failed and outstanding requests and shows the independent recovery
checks. An interrupted or uncertain request cannot issue again.

## Local verification

Evidence paths are relative to `C:/esp/build/p92`.

| Scope | Results and evidence |
| --- | --- |
| Operator scenarios | The [registered operator tests](../../tests/test_campaign_operator.py) passed a file observation and a firmware trial with the compiled host parser, denied an intrusive action, and refused an incomplete prerequisite before opening a stream. The tests compared exact emitted bytes, permit digests, the private log and redacted replay. They covered separate measurement and restoration, lost reply, changed admission, changed independent review, changed measurement and failed restoration. |
| Timing | `timing.log` records fake link operations and scripted operator delays. Run start to confirmation return measured 1.400, 3.545, 6.197 and 7.926 seconds in the four accepted runs. The near-expiry run returned 7.898 seconds after selector start. The late decision sent only the selector. The CTest scenarios also exercised decisions immediately before and after the host cutoff. |
| Stop and recovery | `cancel-audit.log` records cancellation at the first response fragment. Seven original bytes and the uncertain effect survived close. `claim-audit.log` records refusal to resume or admit after loss of the claim. The operator tests verified reviewed pause and resume, retained decisions and refusal to reissue after a simulated restart. |
| Retained evidence | `retained.log` matched all 243 rehearsal recipes, 24 report hashes, 4,987 simulated comparisons and 397 exclusions. It rechecked the pinned SDK and six compiled receipts, the reviewed serial replay and all eight archived equipment imports from [91](prompt_91.md). The root CMake change registers the host test. Effective firmware inputs matched the retained receipts. |
| Host and packages | Strict GCC 15.1 C++17 passed 73 default Release, 74 all-feature Release and 74 Debug trapping UBSan checks. See `host-*.xml` and `host-audit.log` for the inventory, archive and budget checks. Both packers verified 93 files per export. All eight extracted consumer checks passed. See `package-default.log` and `package-all.log`. |
| Repository | Repository integrity, repository regressions, prompt metadata and whitespace checks passed. Prompt 93 is next. |

Real operator response times, terminal and endpoint behavior, instrument
provenance and independent stop and restoration evidence remain open
for attended work. The results here use scripted input, fake time and
streams, synthetic equipment files and retained compile-only evidence.
Hosted host, package, Arduino and ESP-IDF jobs remain deferred and
unverified, including Clang and ASan. Merge and release requirements
remain in force.
