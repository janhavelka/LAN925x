# Prompt 59 — Use direct mapped access on the parallel bus

Status: COMPLETE
Revision: d463f62f123f096b29e5efe702bfc04c1b67674f
Output: parallel-direct
Checks: PASS

## Evidence

The resumed checkout contained the implementation and its acceptance tests in
`d463f62f123f096b29e5efe702bfc04c1b67674f`, with no later edits or pending
review repairs. The implementation base was `fa685077044d7dd754383c07e3f03ce8df90601c`.
That base includes the reviewed [HBI plans](prompt_57.md) and
[compatible HBI controller](prompt_58.md), plus the [direct write and
window seam](prompt_52.md) and [SPI parity suites](prompt_53.md).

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
| Single ALE | ALELO carries 27C0h. BE0 enabled, physical D[7:0] carries 7Dh. | 53 Figs. 8-52, 8-54 and 8-55, Tables 8-5, 8-7 and 8-8. 54 Figs. 8-63, 8-65 and 8-66 and the same table numbers. |
| Dual ALE | ALEHI carries 27h then ALELO carries C0h. Same BE and data lane. | The single-ALE timing figures and tables also apply to dual ALE. The address phases are in §8.6.1 on both parts. |
| Indexed | At pair 1, write 0100h to 08h and 800Fh to 0Ah to set index 00010F80h. Read or write DATA at 0Ch with 7Dh in D[7:0]. | 53 Figs. 8-57, 8-59 and 8-60, Tables 8-10, 8-12 and 8-13. 54 Figs. 8-73, 8-75 and 8-76, Tables 8-15, 8-17 and 8-18. |
| Separate | A carries 0F80h, END_SEL selects big endian, and BE0 enables D[7:0]. | 54 Figs. 8-68, 8-70 and 8-71, Tables 8-10, 8-12 and 8-13. |

The figures give a 32 ns posted strobe with no pending write, up to
280 ns waiting on a prior 16-bit write, and up to 280 ns for a
non-posted write's internal cycle. For a 16-bit read, allow 315 ns
to ACK plus 5 ns to data, or 260 ns more when a write is pending.
For 8-bit the corresponding data limits are 240 ns and 440 ns, and
the write bound is 200 ns. Allow 20 ns more for delayed read ACK in
fixed timing. On a posted indexed access the first index write uses
the prior-write bound when needed, the second index write sees the first,
and the DATA strobe sees the second. Retain the planner's 13 ns recovery
and the conservative 160 ns multiplexed core-write interval derived from
AN3764 Table 7.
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
  The resumed builds and CTest replay confirmed these counts. The first
  replay reproduced the sandbox's named-pipe denial in `fixture_runner`.
  The passing run used console Python and the retained process-local
  anonymous-pipe adapter. The Windows named-pipe backend remains
  unverified. See `resume-verified.log` and `resume-results.xml` in
  each configuration under `C:/esp/build/p59`.
- The host results reconcile all 867 inventory part variants. GNU nm
  confirmed that the default archive omits HBI symbols. The default and
  parallel-only archives passed the writable-object and import audit.
  The budget example reported 592 B and 640 B for LAN9253.
- Both packers verified and extracted 91 files. Each extracted CMake
  consumer passed with the exported target and the direct source list.
  Dependencies resolved to the extraction, and the HBI parity test
  passed against each of the four builds. PlatformIO native printed
  the 112-byte measurement result. The resumed check matched extracted
  files against the checkout and reran all four consumer and parity
  configurations and the native executable. Package logs are under
  `C:/esp/build/p59/final`, including `resume-packages.log`.
- The pinned ESP-IDF v6.1.1 launcher failed again at activation because
  esp-clangd is missing locally. See `C:/esp/build/p59/resume-idf-launcher.log`.
  The retained ESP32-S3 configuration, SDK archives and linker scripts
  were used with Xtensa GCC 15.2.0 to rebuild all 54 extracted sources
  and the example, verify the HBI symbols in the archive and link the
  example ELF. Fresh SDK configuration and target execution remain
  unverified. The resumed compile and link evidence is in
  `C:/esp/build/p59/final/xtensa` and `C:/esp/build/p59/final/resume-xtensa.log`.
- Repository checks, 21 repository tests, inventory and prompt
  validation, whitespace and 32 cached PDF hashes passed. The repository
  and package checks used the process-local temporary-directory helper
  so their scratch folders inherit access inside the sandbox. The ledger
  checker identifies [prompt 60](../prompts/60_parallel-port.md) as next.

A console case needs the parallel port adapter from
[prompt 60](../prompts/60_parallel-port.md). No hardware, port access
or live test was used. Timing measurements, hardware recovery and
interoperability remain assigned to [case 81](../prompts/81_parallel-capture.md)
under [campaign 89](../prompts/89_hil-campaign.md). Hosted CI is deferred.
Hosted GCC, Clang, sanitizer, package, Arduino and ESP-IDF jobs remain
unverified. AgentCore owns Git writes and publication.
