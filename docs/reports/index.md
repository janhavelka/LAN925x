# Engineering reports

Reports 1–64 and 86 preserve the completed software work. Their original
instructions remain in [Git history](https://github.com/janhavelka/LAN925x/tree/2d377755fb592395975bb030145d168cbecf743c/docs/prompts).
Each report describes its own revision and scope. See the [verification
guide](../verification.md) for current limits.

Reports through 88 use the original numbering. References in those
reports to the former physical prompt 89 correspond to today's
[campaign 94](../prompts/94_hil-campaign.md). Case IDs 65–85 still
identify the same measurements.

Append started work in [queue order](../prompts/SEQUENCE.json). Keep
untouched tasks in the [ledger](../prompts/PROGRESS.md) only.
Under [94](../prompts/94_hil-campaign.md) append the started case records
65–85 in `hil_cases` order after the campaign summary. Keep the same
`prompt_N.md` metadata format and original evidence keys. They are
generated case reports, outside the dispatch queue.

| ID | Report | Output | Revision | Status |
| --- | --- | --- | --- | --- |
| 1 | [Verify silicon profiles and host interfaces](prompt_1.md) | `profile-matrix` | 8d3be307b6c8ed5cb7ce06c81a04ddee59a7d4b4 | COMPLETE |
| 2 | [Add bounded SPI transport and read-only discovery](prompt_2.md) | `discovery` | 8d3be307b6c8ed5cb7ce06c81a04ddee59a7d4b4 | COMPLETE |
| 3 | [Record every chip register and function in one inventory](prompt_3.md) | `chip-inventory` | 480fcb825f560c8c3a940b8de1999bd700d61918 | COMPLETE |
| 4 | [Preserve independent operation and transfer outcomes](prompt_4.md) | `operation-result` | 0b10fc3831d88f99f5aabd6f01f66bb19f864d91 | COMPLETE |
| 5 | [Build a scripted chip model for all host tests](prompt_5.md) | `chip-model` | e7ff1cef485f04f36310724de65476cfd9b45462 | COMPLETE |
| 6 | [Share system register framing and timing checks](prompt_6.md) | `host-frames` | 611aee133f08ec7568993dedda9c7c989fdc7b93 | COMPLETE |
| 7 | [Provide an ESP32-S3 SPI port and minimal bring-up app](prompt_7.md) | `idf-port` | f2eea999e412cd70af071b49b3dad8905f678493 | COMPLETE |
| 8 | [Define the closed startup validation recipe](prompt_8.md) | `startup-recipe` | c63b3c2782fc5fa3ce4712f61c5918c7ca2cde76 | COMPLETE |
| 9 | [Introduce the controller object and its access states](prompt_9.md) | `access-state` | bf5db38c2c8051d2f949286854c9f4f5ef14653e | COMPLETE |
| 10 | [Read one core field through a shared access seam](prompt_10.md) | `csr-read` | 29c87ece11139ebf70fd92be27088a333ae67f0f | COMPLETE |
| 11 | [Validate the loaded configuration before opening SPI 0x80](prompt_11.md) | `validated-compatibility` | 69c9c0fe1c1efe1620304ce5dd783c841ffea7ab | COMPLETE |
| 12 | [Enforce register ownership and read side effects](prompt_12.md) | `field-access` | 205b4544eb43ece2e16eea0df4397c8442327821 | COMPLETE |
| 13 | [Execute checked system and indirect register writes](prompt_13.md) | `checked-writes` | 46e66b01edacf211f3dad23b3a3f385f98a2e27f | COMPLETE |
| 14 | [Provide chip resets and one recovery table](prompt_14.md) | `reset-recovery` | 34a2ef0efcdc71b02a1148baee72f7f2340218a0 | COMPLETE |
| 15 | [Expose link and application register handshakes](prompt_15.md) | `al-dl` | 8a6a693ec0bc0eedc84b69190463351908d71054 | COMPLETE |
| 16 | [Observe SyncManagers and FMMUs and perform owned manager actions](prompt_16.md) | `mappings` | aab6f1ae93d11f5cccdb39882fba9cf549ca1add | COMPLETE |
| 17 | [Define the process RAM window and its partial spans](prompt_17.md) | `image-window` | 451395c211897419e22016b79f9f94ec9906a99e | COMPLETE |
| 18 | [Control FIFO launch, credits, completion and abort](prompt_18.md) | `pram-engine` | c6ac804d57067295cae582e1e747a499d764bf46 | COMPLETE |
| 19 | [Read process RAM through the compatibility FIFO](prompt_19.md) | `fifo-read` | 3e42332115794259162db1e4ceac6f504820ae5b | COMPLETE |
| 20 | [Write process RAM with explicit commitment uncertainty](prompt_20.md) | `fifo-write` | 179ed9641ef73f3f1e28b19defd13d0d41941cb9 | COMPLETE |
| 21 | [Transfer mailbox and process buffers and prove the handoff](prompt_21.md) | `buffer-handoff` | 0d0aecdbaf9118f942bd204c90683e7c102e6c21 | COMPLETE |
| 22 | [Configure host IRQ and acknowledge selected causes](prompt_22.md) | `host-irq` | e800354bb588cf01b9c2c7db531bde5198906514 | COMPLETE |
| 23 | [Service one bounded pass of pending AL events](prompt_23.md) | `event-service` | 170e5f8d168daaa6a8f26f4bb87ec20fa073e202 | COMPLETE |
| 24 | [Distinguish PDI and process data watchdogs](prompt_24.md) | `watchdog-status` | e887a10fcf5d05f0c6d8e0d53fcb78d0332e47bf | COMPLETE |
| 25 | [Read coherent distributed and buffer event times](prompt_25.md) | `dc-snapshots` | ccbae68a8b7868d4c5431378704ffcfa77c96b98 | COMPLETE |
| 26 | [Observe, acknowledge and configure SYNC0 and SYNC1](prompt_26.md) | `sync-pulses` | f66a667165ce984dcb854a7bd2708bb5cd0dda2d | COMPLETE |
| 27 | [Configure and consume hardware LATCH captures](prompt_27.md) | `latch-capture` | fc4935c23fac1ecd3a78bb84bf7397cc63f89f33 | COMPLETE |
| 28 | [Claim and read an external EEPROM window](prompt_28.md) | `eeprom-read` | 6042cdba3db4179bdaed930caebeead8fd2a2c4a | COMPLETE |
| 29 | [Serialize management access to the PHYs](prompt_29.md) | `mii-management` | 29e39b718d4d9eb28ec35198a95a18908e100206 | COMPLETE |
| 30 | [Observe PHY identity, link and error evidence](prompt_30.md) | `phy-observations` | 27e05edb773655e54899acfb84dd624e09ec61d5 | COMPLETE |
| 31 | [Operate the host timer and observe the free-running counter](prompt_31.md) | `host-timers` | 22a9480a2ee7b82f0c7ab0c352681ad5251599a1 | COMPLETE |
| 32 | [Operate GPIO and LED functions per package](prompt_32.md) | `pin-functions` | dd8baf2738be21b560bdf691ab099a288d6b0317 | COMPLETE |
| 33 | [Provide a bounded passive chip snapshot](prompt_33.md) | `diagnostic-view` | 918d8152f95859bc6d7be255fca78abbfc91be68 | COMPLETE |
| 34 | [Prove that a slave stack can sit on the public API](prompt_34.md) | `stack-access` | 709fd577630f26b8ecd24bb847f13cbb958f6687 | COMPLETE |
| 35 | [Exercise the public chip API from a standalone client](prompt_35.md) | `portable-client` | 58023938fe19d92436b79f26812c3f6ff392c076 | COMPLETE |
| 36 | [Build named chip test cases with explicit effects](prompt_36.md) | `fixture-cases` | f34172e8881dd6cc329e655d5e36d8d18aa7dd75 | COMPLETE |
| 37 | [Add one bounded test console shared by all examples](prompt_37.md) | `console` | 7d73350f82e67f416ccdec9dfc060d627cdd2264 | COMPLETE |
| 38 | [Automate chip tests from one host script](prompt_38.md) | `fixture-runner` | 19c58b679ce575b48fb23458cfa4da254196eb52 | COMPLETE |
| 39 | [Verify the complete standalone driver](prompt_39.md) | `standalone-evidence` | 3224c641de9a54acd74e3599d0467ef3c6d16cd3 | COMPLETE |
| 40 | [Run the console and cases on ESP32-S3](prompt_40.md) | `idf-exerciser` | 1bf8b551424fc73f87a75d55420dcbae436779d6 | COMPLETE |
| 41 | [Run the console on Arduino-hosted ESP32-S3](prompt_41.md) | `arduino-console` | ae5e65a98ca8d365b4d55fa07e903b93b0d16fc7 | COMPLETE |
| 42 | [Encode and check the ESC configuration area for every PDI](prompt_42.md) | `config-area` | 4b1a8f5074a23c8f24cc98ca417a637c6a37e0a0 | COMPLETE |
| 43 | [Write one EEPROM word and request a reload](prompt_43.md) | `eeprom-maintenance` | c6ef0883def04da95f907affd0b69445022a47c6 | COMPLETE |
| 44 | [Expose the remaining PDI-owned clock settings](prompt_44.md) | `clock-controls` | eceb49552b21e2bb6371c592ed3959593952ac2a | COMPLETE |
| 45 | [Access reviewed extended PHY registers](prompt_45.md) | `phy-mmd` | 77971e7c7dc9d9da45d6dfc01265f25715abf524 | COMPLETE |
| 46 | [Run loopback, cable tests and PHY mode changes](prompt_46.md) | `phy-maintenance` | f83cdca360ef78684940851110f7e807645ffe6d | COMPLETE |
| 47 | [Measure the PHY signal quality on LAN9253 and LAN9254](prompt_47.md) | `signal-quality` | f6b65242e4d40ec5c8e68ab64a374760a1d6949d | COMPLETE |
| 48 | [Enter and leave low-power states](prompt_48.md) | `power-states` | 4eca40a464c87d42ccc131282524be2ee9607cfa | COMPLETE |
| 49 | [Configure PHY wake sources and PME](prompt_49.md) | `wake-sources` | b926c6d7050890b2c372a706848adb60adf642b0 | COMPLETE |
| 50 | [Plan direct SPI commands and their internal waits](prompt_50.md) | `direct-timing` | 793cbaba5e6817d506594e8b0460473f10b72861 | COMPLETE |
| 51 | [Validate and read direct-mapped registers](prompt_51.md) | `direct-reads` | 7b740553feed2bac3d475fe053d96e92c6edf32e | COMPLETE |
| 52 | [Write direct registers and transfer process images](prompt_52.md) | `direct-writes` | e04eea4304a627ac993619b8e62a15ab2883a224 | COMPLETE |
| 53 | [Run the existing suites on both SPI modes](prompt_53.md) | `direct-parity` | 05f3c7c02e8dce3c687e0e77a13f1d257827cef1 | COMPLETE |
| 54 | [Raise the direct SPI rate with SETCFG, WAIT_ACK and longer frames](prompt_54.md) | `direct-rates` | ddb6e7b1e10302cb44b6e6e034910e318100bd66 | COMPLETE |
| 55 | [Add an optional multi-lane SPI transport](prompt_55.md) | `lane-transport` | ec9f83beca86b88e81324c04229ca6c04ed83124 | COMPLETE |
| 56 | [Drive four data lines from ESP32-S3](prompt_56.md) | `lane-port` | 36d3898301f24e59d7dc542db073789bc2efbd5f | COMPLETE |
| 57 | [Define the parallel bus port and plan its cycles](prompt_57.md) | `bus-cycles` | c9f3a2072e714dbffa00d20acb5c8a9302efd90d | COMPLETE |
| 58 | [Run the driver over the LAN9252-compatible parallel bus](prompt_58.md) | `parallel-legacy` | 524260a3b1d1f42e4b6410432b2f3fee8af05451 | COMPLETE |
| 59 | [Use direct mapped access on the parallel bus](prompt_59.md) | `parallel-direct` | 4a5a1e7c2b1205b193b5539cb28f256dd179bef3 | COMPLETE |
| 60 | [Drive the parallel bus from ESP32-S3](prompt_60.md) | `parallel-port` | 2d1d7c01faf9b5fe0ab2f80c8c0b90267a32535a | COMPLETE |
| 61 | [Add the Beckhoff SPI transport for PDI 0x05](prompt_61.md) | `beckhoff-spi` | b31e67e9d7307885c3cf0e21adb2e319432b7afa | COMPLETE |
| 62 | [Serve emulated EEPROM requests through the PDI](prompt_62.md) | `eeprom-emulation` | 06fcc8881a2cf70011195a14124baee7bc3ca810 | COMPLETE |
| 63 | [Boot an emulated EEPROM over the other host interfaces](prompt_63.md) | `emulation-modes` | 244961c3ffdbb6cf8bdcb230e1fbcbb3112afd78 | COMPLETE |
| 64 | [Verify the complete library with every optional function](prompt_64.md) | `complete-evidence` | 5502750f037dba034d31898aa1b5deeb13901321 | COMPLETE |
| 86 | [Implement the campaign runner and compatibility measurements](prompt_86.md) | `campaign-baseline` | 32941871d2e570727f2727efb2066f2636ef823d | COMPLETE |
| 87 | [Implement the optional profiles and equipment procedures](prompt_87.md) | `campaign-options` | 9eeae0e8860596d63457f9cfb07f9f7acc1c88ff | COMPLETE |
| 88 | [Rehearse all cases offline and freeze the HIL bundle](prompt_88.md) | `campaign-bundle` | 04e36d8078bb4cabbf9f1b3af9b47a7065781375 | COMPLETE |
| 89 | [Prepare private fixture declarations and verify the firmware build](prompt_89.md) | `fixture-build` | 03a4162a394cb19b7577306a17dde6b481107207 | COMPLETE |
| 90 | [Connect the campaign runner to a bounded serial transport](prompt_90.md) | `campaign-transport` | 9de172e795f7494a98b9b52e38acdc859b77e33b | COMPLETE |
| 91 | [Collect independent equipment and peer observations](prompt_91.md) | `equipment-observations` | 8691d15d5a51a239b0cbc7277846e6bc3454d08b | COMPLETE |
| 92 | [Guide the operator through approvals, execution and recovery](prompt_92.md) | `operator-workflow` | 2e10277385adf4dc7f2420f1d223c80fab1beeba | COMPLETE |
| 93 | [Rehearse the complete operator workflow and freeze the tested bundle](prompt_93.md) | `integrated-bundle` | 4ccffa789f2d410f20c6b60236fc6937869b1aa6 | COMPLETE |

## Checkpoint format

Use `PARTIAL`, `BLOCKED` or `COMPLETE` for started work. Replace the ledger's
`NOT_STARTED` with the status and a report link. Add a row above and a
matching `prompt_N.md` here. Use the actual prompt number, title, output
identifier and tested 40-character commit. For uncommitted changes give
the inspected base SHA and identify the tested diff in the report. That is
the normal case under AgentCore, which commits after the session.

~~~text
Ledger cell    STATUS [report](../reports/prompt_N.md)
Index row      | N | [TITLE](prompt_N.md) | `OUTPUT` | SHA | STATUS |
~~~

Use this report structure. Checks can be `PASS`, `FAIL`, `NOT RUN` or `BLOCKED`.
A complete prompt needs passing checks and all required evidence.
During [CI deferral](../prompts/COMMON.md#commits-ci-and-unattended-runs),
`PASS` covers the required local checks and applicable bench evidence.
Record hosted CI as deferred in the evidence and name any unrun checks.

~~~text
# Prompt N — TITLE

Status: STATUS
Revision: SHA
Output: OUTPUT
Checks: RESULT

## Evidence

List reviewed inputs, changed paths and symbols, checks and actual results.
Record the device, mode, board and traces where applicable. Describe any
missing inputs, untested paths and next actions.
~~~

Keep evidence public-safe. Exclude credentials, private consumer details,
restricted documents and unreviewed raw captures.
