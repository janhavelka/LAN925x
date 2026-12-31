# Prompt 93 — Rehearse the complete operator workflow and freeze the tested bundle

Status: COMPLETE
Revision: f3ebb26174fcf3876693f6505f29e59f7a210e62
Output: integrated-bundle
Checks: PASS

## Evidence

The tested worktree adds full offline verification and a synthetic
attendance guard in `tools/campaign_bundle.py` and `tools/lan925x_hil.py`,
a bundle regression in `tests/test_campaign_bundle.py`, and the updated
operator handoff. The source above includes the prompt 92 review repairs
after `d5926ba4c1e088a93c22ce3bab289fdb452272e1`. The two
format 3 manifests share a hash of the source map
`df20867c70773e49e2e465880c7bc6aa387572095c5002603b5c4890971c7994`
and plan digest
`27d2254fe608611aa2c3f16af1c4f22870b461c81ff8df5ad7d10b6d24745c21`.
The source map includes the case instructions, test vectors, acceptance
limits, workflows and the five reviewed preparation-stage reports.

| Private workspace under `C:/esp/build/p93` | Verified seal | Local scope |
| --- | --- | --- |
| `off/campaign-bundle.json` | `dbc39815c38d9660852e51172fbc6752409ce48db65c5e2b75502594a646e7b5` | Rehearsal with an empty fixture catalogue |
| `syn/campaign-bundle.json` | `27088e3eda58cd223176de6d295e2e6115f214b4b2e0911d4dfa9d713ddea6aa` | Two synthetic fixture bindings with the attended CLI disabled |

Both use ESP-IDF 6.1.1 at `051e4c4eb20346e043cdd47bc388fde75ff8af63`.
The compatibility fixture was compiled from the clean source copy.
The digital fixture verified against a fresh driver-absent control.
The synthetic manifest uses that fresh control for its `driver-absent`
entry. Both keep the retained 243 matrix image records. Each manifest
binds 246 binary and ELF pairs, the configuration and dependency
inventories, 243 recipes and 24 reports. The catalogue paths and original
records stay in private storage. `freeze-off.log` and `freeze-syn.log`
record offline verification against each original seal.

### Coverage and independent checks

`coverage.py` and `coverage.json` compare the register, chip inventory,
case links and prerequisites, exact generated selector slots, evidence
and restoration records, and workload arithmetic. All 5,384 trial rows
matched the independent [88](prompt_88.md) inventory exactly. The counts
remain 243 profiles, 3,691 target selections, 1,296 equipment comparisons
and 397 exclusions. The 21 case report files and all 24 freeze report
hashes matched. The independent computation covered all 36 workload
records and checked latency, jitter, busy time, duration, misses,
throughput and the reported model elapsed times.

| Stage | Reviewed evidence and checks |
| --- | --- |
| [88](prompt_88.md), rehearsal and selectors | Fresh clean-copy CLI rehearsal, byte comparison against the retained inventory and independent arithmetic. Removing just case 85 left 20 simulated cases and an incomplete aggregate. |
| [89](prompt_89.md), fixture preparation | Clean-copy blank templates refused preparation until filled. Both synthetic bindings were verified with actual compiled artifacts. `matrix-audit.log` rechecked 247 retained SDK image pairs including the earlier fixture smoke test, selector declarations, link maps, 28 SDK submodule pins and all 12 Arduino output hashes. `retained.log` rechecked six prior compile receipts. Effective embedded inputs matched. The historical root CMake difference registers host tests after the ESP-IDF component return. |
| [90](prompt_90.md), transport | Fresh compiled host-parser replay and fake streams exercised missing and changed greetings, conflicting permits, short writes, partial reads, lost responses and cancellation. The retained replay preserved the first failure at request 3 and nine declared exclusions. Its 265 later stopped requests remained stopped. |
| [91](prompt_91.md), equipment | Eight retained exports re-evaluated. Fresh equipment tests checked capture provenance and the guided integration acquired and restored independent synthetic records through the operator interface. No excluded or stopped trial received physical credit. |
| [92](prompt_92.md), operator | Reviewed the final workflow edits and reran the registered operator tests. `interruptions.log` records seven fresh refusal and interruption scenarios. A second workflow instance retained the request identity and claim through restart. |
| 93, integration | `integrated.log` covers the CLI and bound fixture profiles. The fake serial run sent a selector and one approved confirmation. It measured, restored and reviewed two requests and refused to close the incomplete profile. The file-only profile closed after review with seven declared exclusions and emitted zero console bytes. Its aggregate remained incomplete. All reports have zero physical credit. |

The integrated script swapped the synthetic gate only inside its test
process, injected fake time, approval and streams, and asserted that
the real endpoint constructor was never called. Both unmodified
attended interfaces refused the synthetic seal. An unbound fixture,
missing authorization, conflicting authorization and changed fixture
firmware were refused. `isolation.log` covers power interruption in the
model, rejected live arguments and the one-case omission.
`negative.log` records refusals after 15 input changes covering source,
instructions, test vectors, coverage, the marker, a case report,
private replay, worksheet order, limits, a selector, build flags,
dependencies, binary, ELF and fixture declaration. The original
synthetic seal verified after restoring the inputs.

The successful serial run through close took 18.480 simulated seconds
including the serial response window on the fake clock. The rehearsal-only
workspace used about 80 MB. The synthetic compatibility build and
driver-absent control used about 111 MB and 79 MB respectively, excluding
the retained matrix. See the [operator handoff](../campaign-rehearsal.md)
for the approval windows, storage layout, stop, recovery and review
procedure.

### Local verification and open inputs

Strict GCC C++17 passed 73 default Release tests, 74 all-feature
Release tests and 74 Debug trapping UBSan tests. See `host-default`,
`host-all` and `host-ubsan` for JUnit and chip coverage, and the
`host-*.log` files for the Release archive checks. The final affected
Release reruns passed ten tests each in `final-default.xml` and
`final-all.xml`. Each packer
verified 93 files per export. All eight isolated consumers passed
under `pkg-default` and `pkg-all`.
`repository.log`, `repository-regressions.log`, `promptset.log` and
`whitespace.log` record repository integrity, all 23 repository
regressions, prompt metadata and whitespace checks.

Reviewed each stage locally against the retained independent reviews
and independently recomputed the integrated evidence. The separate
AgentCore reviewer audit is pending. Actual private fixture declarations,
builds, authorities, calibration, endpoint timing, and independently
witnessed stop and restoration are still required before physical entry.
No physical case was started. Hosted CI is deferred and unverified,
including host Clang and ASan, packages, Arduino and ESP-IDF.
Merge and release requirements remain in force.
