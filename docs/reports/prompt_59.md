# Prompt 59 — Use direct mapped access on the parallel bus

Status: COMPLETE
Revision: fa685077044d7dd754383c07e3f03ce8df90601c
Output: parallel-direct
Checks: PASS

## Evidence

The starting tree includes the reviewed [HBI plans](prompt_57.md) and
[compatible HBI controller](prompt_58.md), plus the [direct write and
window seam](prompt_52.md) and [SPI parity suites](prompt_53.md).
The prompt 59 ledger had no earlier checkpoint at this revision.

The default-off `LAN925X_ENABLE_PARALLEL_BUS` option now admits 0x90–0x95
on LAN9253 and LAN9254 and 0x96–0x97 on LAN9254. The controller reads the
upper system map, checks the loaded PDI and HBI settings, and selects
native core byte or aligned word accesses. System accesses still use
complete DWORDs. Indexed modes use the declared byte order and index
byte enables. External 16-bit modes refuse byte requests when the BE
pins are open. Startup reads the affected passive fields in aligned
words on those boards. The [window engine](../architecture.md#direct-parallel-controller)
reuses the direct SPI handoff rules and covers all 8 KiB through 2FFFh.

### Source and timing review

Verified the three pinned data sheets and AN3764 against the [source
index](../reference/README.md#manufacturer-pdfs). Checked their revision
histories in DS00001909A Table 20-1 and DS00003421B/DS00003422B Table A-1.
DS00001909A §9 from p. 62 and the selection table on p. 296 establish
the compatible interface. DS00003421B and DS00003422B §8 from p. 68,
especially §§8.1.1, 8.3 and 8.4.3, describe the direct map, open-pin
behavior, indexed enables and native access width. The selection tables
on pp. 368 and 390 establish the device limits. Checked the HBI pin
descriptions on p. 22 and 0150h/0152h on pp. 316/320 and 337/342.
The LAN9253 extended configuration text calls the non-posted setting
“Following host read cycle”. The write sequence in §8.4.3.1 and the
non-posted timing figures place the internal write at the leading
write edge and require data to be valid at that edge.

Rebuilt the following read and write vectors for byte 0F81h on a 16-bit
big-endian bus. The example write data is 7Dh. The read uses the same
address and enable and captures the low physical byte.

| Family | Address and data | Timing figures and tables reviewed |
| --- | --- | --- |
| Single ALE | ALELO carries 27C0h. BE0 enabled, physical D[7:0] carries 7Dh. | 53 pp. 120–128, Tables 8-5, 8-7 and 8-8. 54 pp. 131–139, the corresponding tables. |
| Dual ALE | ALEHI carries 27h then ALELO carries C0h. Same BE and data lane. | The multiplexed timing tables for both parts and the two-phase diagrams in §8.6.1. |
| Indexed | At pair 1, write 0100h to 08h and 800Fh to 0Ah to set index 00010F80h. Strobe DATA at 0Ch with 7Dh in D[7:0]. | 53 pp. 132–140, Tables 8-10, 8-12 and 8-13. 54 pp. 153–161, Tables 8-15, 8-17 and 8-18. |
| Separate | A carries 0F80h, END_SEL selects big endian, and BE0 enables D[7:0]. | 54 pp. 141–150, Tables 8-10, 8-12 and 8-13. |

The figures give a 32 ns posted strobe with no pending write, up to
280 ns waiting on a prior 16-bit write, and up to 280 ns for a
non-posted write's internal cycle. For a 16-bit read, allow 315 ns
to ACK plus 5 ns to data, or 260 ns more when a write is pending.
For 8-bit the corresponding data limits are 240 ns and 440 ns, and
the write bound is 200 ns. Allow 20 ns more for delayed read ACK in
fixed timing. Retain the planner's 13 ns recovery and the conservative
160 ns multiplexed core-write interval derived from AN3764 Table 7.
The adapter must meet direction, data and ACK-release timing in
addition to the strobe duration.

Use fixed timing during discovery and startup, with conservative
allowances for index writes before the timing fields have been
confirmed. Use the loaded 0150h declaration and 0152h delay and write
policy once startup succeeds. The model tests both legal driven WAIT
configurations and fixed timing with the WAIT output disabled. The
timing plan carries a pending posted write into the next access,
including local index and system cycles. The release bound for a
posted mapped write tail includes internal completion before the
controller publishes a completed handoff.

### Host review and verification

- `parallel-direct` ran 168 combinations of device, PDI, byte order,
  wait method and write policy. It checked the native cycles and byte
  counts, a read immediately after a posted write, masked User RAM and
  RAM handoffs spanning 1FFFh/2000h and ending at 3000h. It compared
  effects with 0x82 on both parts, including the upper system word,
  AL acknowledgement and one manager handoff per image. The suite
  checks the simulated chip reset keys and fresh startup. LAN9252
  refuses every direct mode. LAN9253 also refuses 0x96/0x97.
- The model generated all four 030Eh HBI violations on each larger
  part from shortened strobes and reserved addresses. The diagnostic
  API observed the address and busy bits for both read and write.
  The source layouts are DS00003421B pp. 327–328 and DS00003422B
  pp. 349–350. These are simulated violations.
- The fault tests cover open BE, both stuck WAIT levels, a short
  deadline before selection, mismatched loaded configuration and
  an interrupted native word. Late return, changed generation,
  failed release and possible write and buffer effects are retained
  independently. The confirmed prefix stays at one byte. No FIFO or
  CSR engine was launched. The [external-reset rule](../architecture.md#recovery)
  blocks further cycles until a later reset and generation change.
  A second binding continues independently.
- Strict GCC C++17 Release passed 62/62 default, 62/62 parallel-only
  and 63/63 all-feature CTest suites. The all-feature Debug build with
  trapping UBSan and libstdc++ assertions passed 63/63. The all-feature
  runs exercise the prerequisite direct SPI suites and compatible HBI.
  Simulated fixture tests used console Python and the retained
  process-local anonymous-pipe adaptation. The Windows named-pipe
  backend is unverified in this sandbox. Logs and JUnit results
  are under `C:/esp/build/p59`.
- The host results reconcile all 867 inventory part variants. GNU nm
  confirmed that the default archive omits HBI symbols. The default and
  parallel-only archives passed the writable-object and import audit.
  The budget example reported 592 B and 640 B for LAN9253.
- Both packers verified and extracted 91 files. Each extracted CMake
  consumer passed with the exported target and the direct source list.
  Dependencies resolved to the extraction, and the HBI parity test
  passed against each of the four builds. PlatformIO native printed
  the 112-byte measurement result. Final package logs are under
  `C:/esp/build/p59/final`.
- The pinned ESP-IDF v6.1.1 launcher still lacks esp-clangd locally.
  The retained ESP32-S3 configuration, SDK archives and linker scripts
  were used with Xtensa GCC 15.2.0 to rebuild all 54 extracted sources
  and the example, verify the HBI symbols in the archive and link the
  example ELF. Fresh SDK configuration and target execution remain
  unverified. Compile and link evidence is in `C:/esp/build/p59/final/xtensa`.
- Repository checks, 21 repository tests, inventory and prompt
  validation, whitespace and 32 cached PDF hashes passed. The repository
  and package tests used the process-local temporary-directory helper
  so their scratch folders inherit access inside the sandbox.

A console case needs the parallel port adapter from
[prompt 60](../prompts/60_parallel-port.md). No hardware, port access
or live test was used. Timing measurements, hardware recovery and
interoperability remain assigned to [case 81](../prompts/81_parallel-capture.md)
under [campaign 89](../prompts/89_hil-campaign.md). Hosted CI is deferred.
Hosted GCC, Clang, sanitizer, package, Arduino and ESP-IDF jobs remain
unverified. AgentCore owns Git writes and publication.
