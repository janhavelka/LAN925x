# Prompt 54 — Raise the direct SPI rate with SETCFG, WAIT_ACK and longer frames

Status: PARTIAL
Revision: 78f21bbe118f31a61b1ce8b6f69c1287c0cf8755
Output: direct-rates
Checks: PASS

## Evidence

### Phase b, long spans and offline SETCFG

The first checkpoint started from `08fcaa2ebf1f5ffb96a8b3a2e0b23cd3a2b1979f`.
Eligibility selected [54](../prompts/54_direct-rates.md) with 53 complete.
Checked [direct parity](prompt_53.md) against the current startup recipe,
system and core framing, direct span planning, model and tests. Results
below cover working changes on that base.

- Added the default-off `LAN925X_ENABLE_DIRECT_RATES` option on top of
  `LAN925X_ENABLE_DIRECT_SPI`, [DirectRates.cpp](../../src/DirectRates.cpp),
  source list and both exports. The existing `SpiPort` and static profile
  retain their defaults. The private synchronous system layer borrows
  the controller or free probe's stable profile to keep sessions inside
  their existing workspaces. Temporary profile arguments are rejected.
- [Profile options](../architecture.md#direct-rate-options) select a
  higher continuous clock and one command per direct RAM span separately.
  Reset counts cover startup through 14,754,098 Hz. At the next hertz
  the first FASTREAD violates 610 ns. The controller checks the board
  ceiling, external EEPROM and both revisions. No direct LAN9252 or
  compatibility fallback. Model revisions are synthetic.
- [DirectPlan](../../include/LAN925x/DirectPlan.h) encodes all 14-bit
  positive lengths. DirectRam and DirectWrite reject insufficient port
  or caller storage, overlap and invalid windows before CS. A contiguous
  transfer stays inside the 8 KiB map. Fixed and descending FASTREAD
  still require aligned whole DWORDs. SystemAccess and the independent
  [chip model](../../tests/support/ChipModel.h) locate status after
  the complete length. No heap or larger internal transfer buffers.
- `planDirectConfig` chooses or checks the three single-lane triples
  and returns a 40-byte SETCFG frame without issuing traffic. It checks
  first and following reads and both write modes including a one-byte
  tail. READ remains unavailable above 30 MHz. This first checkpoint
  left live configuration and segmented waits open.

### Source and wire review

Verified the [cached editions](../reference/README.md) and compared the
paired pages below. DS00001909A p. 242 lists only 80h for LAN9252 SPI.
Two parallel read-only reviews covered source rights and independent
length, deadline and fault vectors for this checkpoint. Rechecked the
length order, sampling index and workspace lifetime against the code.

| DS00003421B | DS00003422B | Interpretation |
| --- | --- | --- |
| 142–148 | 163–169 | Tables 9-1 to 9-3 give 39 data bytes at offsets 0–38. Use those indices despite the last label in figure 9-1. SETCFG takes no address, length or dummy. |
| 151–153, 160 | 172–174, 181 | Figures 9-6 and 9-7 and application notes. Use the boundary count alone. READ and byte WRITE forbid a zero second count with a nonzero third. |
| 166–172 | 187–193 | Sections 9.2.7 and 9.3. Keep system DWORDs separate. Exclude padding and dummy bytes from length. Preserve masked effects and prefetch. |
| 172–178 | 193–199 | Section 9.3.2.3, figures 9-19 to 9-24 and table 9-4. Internal waits are preliminary. No credit for the pin hold time, output delay or WAIT_ACK between commands. |
| 13, 24, 315 | 13, 24, 336 | Pin 10 shares PME and strap functions. Check 0150 bits 1–0 for polarity and buffer type. Bit 2 enables interrupt samples independently. |

For 128 bytes at `1003`, use the explicit low-seven-bit field in §9.2
despite the ambiguous byte-order wording. `0B 50 03 80 01` plus one
dummy, three pads and data takes 137 bytes. Index 5 carries status.
At 12 MHz reserve 92 µs. `02 D0 03` and the same payload take 131 bytes
and 90 µs including the two-tick hold. Equality with the deadline fails.
The [timing guide](../spi.md#direct-timing) derives the 80 MHz SETCFG
vector. FASTREAD uses 6/0/3 and WRITE uses 0/2/4. The table defaults
remain in the other slots at this clock.

### Focused checks

[direct_rates](../../tests/test_direct_rates.cpp) checks both maps, the
127/128 transition, 255 and 8192 byte transfers, every length through
`FF 7F`, a fixed 16,380-byte plan and illegal window crossings. Tested
the current clock limit and offline counts around 14.75, 20, 40 and
80 MHz. Checked the full 80 MHz command against a literal vector.

Mailbox tests inject refusal, cuts at bytes four and five, lost RX,
late return, reset and failed release. Only the complete length starts
the first fetch. A failed release can leave three bytes pending until
CS rises. Check `busNotReleased`, `bufferPossiblyOpened`,
`writePossiblyCommitted`, possible handshakes and the absence of all
other open flags. Follow [recovery](../architecture.md#recovery) with
no automatic replay. On a shared bus a reset during the length reports
both a short transfer and a generation change. The second controller
keeps its own clock and chunking.

The first strict build diagnosed an array bounds warning in the test
vector insertion. Switched to literal headers. Corrected the shared-bus
test to expect `LengthMismatch` with `generationChanged` when the reset
also stops clocks. The driver preserves both observations.

Passed on this working diff with GCC, strict C++17 and active checks
in Release. These results cover this checkpoint only.

- Six suites (`direct_timing`, `direct_reads`, `direct_writes`,
  `direct_rates`, `system_frames`, `chip_model`) and header compilation
  with direct alone, rates alone and both. Rates alone leaves direct
  disabled. All 57 suites passed with all features and CLI maintenance
  in Release and Debug with trapping UBSan and libstdc++ assertions.
- Verified 86 files in each PlatformIO and ESP-IDF extraction. The
  omitted client, isolated headers, archive audits and both CMake
  consumer settings passed. Confirmed the new symbols absent from
  both default archives. Rebuilt each extraction with both direct
  options and passed `direct_rates` linked to each archive on the host.
- Inventory self-tests passed for 309 rows, 132 selectors and 21
  rejection cases. Whitespace and eligibility passed. Prompt 54
  remains next. The wrapper owns the default native and repository
  checks, commit and synchronization.

### Phase b, SETCFG startup and recovery

The wrapper verified main equal to origin/main at the revision above.
Its preceding checkpoint receipt passed 57 native suites, inventory,
whitespace, eligibility and repository checks. The results here cover
changes on top of that revision. Rechecked the cached editions and the
paired SPI pages above. Two fresh parallel reviews checked source
interpretation and independent wire and failure vectors. Verified
the reported counts, reset domains and timing against the changes.

- Extended [ChipModel](../../tests/support/ChipModel.h) first. It
  keeps separate count slots, applies a complete command and restores
  defaults on chip and digital reset. A short command makes no claim
  about which slots real silicon might have changed. The driver treats
  any possible clocks as uncertain. Table 6-1 and reset descriptions
  on pp. 46–49 of both B editions leave SPI active on core-only reset.
- `SpiProfile::setConfig` defaults to false. On LAN9253/54 direct SPI
  [startup](../../src/CompatibilityStartup.cpp) reserves the entire
  sequence. Only a matched host ID permits the addressless SETCFG in
  [DirectRates](../../src/DirectRates.cpp). Confirm BYTE_TEST and
  PDI Control through the new framing (53 pp. 376, 311 and 54 pp. 398,
  332). Continue the existing external EEPROM checks. Neither read
  establishes individual count values or board timing.
- Controller tracks the attempted generation and confirmation.
  A lost reply, abandoned confirmation or mismatch blocks further CS
  in that generation, including after invalidation. Retain
  `writePossiblyCommitted`, resolve `busNotReleased` first and follow
  [recovery](../architecture.md#recovery). The member probe reuses
  confirmed counts. A new generation requires known SPI defaults.
  [Reset](../../src/Reset.cpp) budgets the recovery reads by reset domain.
  The passive fixture case refuses profiles that would write SETCFG.
- SystemAccess, DirectPlan, CoreAccess, DirectWrite and DirectRam
  account for gaps in transfers and reservations. Short commands can
  use caller storage if wire bytes exceed 135. Without long frames
  the driver chooses a fitting chunk before opening the span.
  At 80 MHz a 64-byte port fits 18 aligned write bytes
  (`3 + 18 + 13×2 + 4×4`) or 32 aligned read bytes
  (`4 + 6 + 32 + 7×3`). Each command uses 63 wire bytes.

The [wire reconstruction](../spi.md#direct-timing) at 80 MHz gives
three initial nine-byte reads, 40 bytes of SETCFG, 14 for BYTE_TEST
and 157 for 13 core reads including the 11-byte PDI Control check.
With no extra polls this is 18 exchanges and 238 bytes per direction.
At 23.8 µs wire time a 24 µs exclusive budget fails and 25 µs passes
on the stalled model clock. The 59-byte digital reset minimum assumes
an accepted first recovery read. The initial test failed because the
model ignores that CS. Separate cases now check the immediate response
and the extra poll.

### SETCFG checks

- [Rate tests](../../tests/test_direct_rates.cpp) passed on both direct
  maps around 14.75, 20, 40 and 80 MHz, including rejection above
  80 MHz. Checked 12 MHz without the high-clock option, 25 MHz READ
  gaps, timer writes, masked writes, chunked RAM, single-command
  127/128-byte spans at all lanes and 8192 bytes at 80 MHz. Also checked
  fixed and descending byte-write plans, including an 81,914-byte wire
  size for the fixed 16,383-byte request.
- At SETCFG and each confirmation injected pre-CS refusal, short
  transfer, lost RX, late return, failed release, unknown clocks,
  reset at retirement and reset before publication. Also corrupted
  both samples and abandoned each pending check. Asserted attempts,
  native and cleanup errors, open flags, no replay, generation
  recovery and isolation on a shared bus. LAN9252 stays on compatibility
  SPI. No configured traffic is enabled by the build flags alone.
- Passed strict GCC C++17 Release header builds and the six suites
  above plus `reset_recovery` and `fixture_cases` with direct alone,
  rates alone and both. All 57 passed with all options and maintenance
  in Release and Debug with trapping UBSan and libstdc++ assertions.
  The parity suites still use their static runtime profiles.
- Verified 86 files in each ESP-IDF and PlatformIO package. Standalone
  checks and both consumer settings passed for each extraction. Checked
  default archives for absent rate symbols and ran `direct_rates` linked
  against each extracted library built with both options. Inventory
  self-tests passed for 309 rows, 132 selectors and 21 rejection cases.

### Remaining work

Continue phase b. Add bounded held-CS
segments, WAIT_ACK wiring and loaded configuration checks, stuck levels,
late segment and pause tests. Exercise changed framing throughout the
direct parity suites individually and together. Extend and build the
ESP32-S3 port with pinned 6.1.1 in both settings. A live case or
console command needs a port that can hold CS, verified board timing
and safe framing recovery. Keep the existing passive case read-only.

Full independent phase c review and clean phase d acceptance remain.
Hosted CI is deferred. No Clang or AddressSanitizer result, hardware,
interoperability or conformance evidence. Physical qualification of
these options belongs to [79](../prompts/79_rates-capture.md).
