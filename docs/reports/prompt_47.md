# Prompt 47 — Measure the PHY signal quality on LAN9253 and LAN9254

Status: PARTIAL
Revision: 1299df0988430186120ce2b78e511656d576d9bf
Output: signal-quality
Checks: PASS

## Evidence

### Phase b · Chip model

The wrapper verified main equal to origin/main at the revision above
after [46](prompt_46.md) closed. Eligibility selected [47](../prompts/47_signal-quality.md).
Checked [14](prompt_14.md) against Reset.cpp and test_reset.cpp and
[45](prompt_45.md) against Mii.cpp, PhyMmd.cpp and test_mmd.cpp.
Selected PHY reset already has a separate scope. Keep signal quality
outside the general MMD read list and reuse the checked selection path.

Verified 32 cached PDFs and compared original [Microchip pages](../reference/README.md).
LAN9252 DS00001909A table 11-14 pp. 175–176 ends device 30 at index 15.
The signal quality fields and sequence match across LAN9253 and LAN9254
in section 10.2.14 and tables 10-9, 10-12, 10-15 and 10-16. Indices below
are decimal in MMD 30 unless marked direct.

| DS00003421B | DS00003422B | Interpretation for the model |
| --- | --- | --- |
| 199, 204–205 | 220, 225–226 | Direct register 20 on both PHYs receives 0x0400, 0, 0x0400. Write 0x7200 to the declared test register, then 0x4401 to direct 20. Neither test register is tabulated. |
| 235–236, 255–256 | 256–257, 276–277 | Indirect via 13 and 14. Read-only 16 holds the 16-bit mean slicer error. At 17 and 18 bit 9 invalidates each 9-bit MSE independently. |
| 257 | 278 | Read-only 19 gives current SQI in 3–1 and lowest SQI in 7–5 without validity bits. At 20 each peak byte independently encodes 0–63, invalid 64–254 or pending 255. Worst peak occupies the high byte. |
| 200–202, 258 | 221–223, 279 | Write bit 15 of control 21 with reserved bits zero. It self-clears. Follow the register descriptions for a new worst-value interval on capture. The prose names configuration for capture and reads for restart. |
| 259 | 280 | Configuration 22 has peak scale 15–14 and filter 13–10, MSE scale 9–8, persistent reset 7, square mode 6, enable 5 and MSE filter 4–0. Interpret the three-digit default for the four-bit peak filter as 5, yielding 0x146E. |
| 200, 260 | 221, 281 | Thresholds 23–29 use bits 8–0. Equality qualifies for the higher index. Latch thresholds, mode, scales and filters on enable rising from zero. Enable defaults high. |

Extended [ChipModel](../../tests/support/ChipModel.h) and
[chip_model](../../tests/test_chip_model.cpp) on this base. Recorded
model coverage on all 17 owned [inventory rows](../reference/chip-inventory.json).
Raw four-wire SPI 0x80 frames exercise both integrated PHYs with a synthetic
external configuration EEPROM. The LAN9252 model rejects test entry and DCQ access.
LAN9253/54 vectors cover order, enable edges, read-only fields, threshold
boundaries, frozen results, MSE 511 and bit 9, peak 63/64/254/255, unread
captures and isolated reset. Stimuli enter after filtering and scaling.
Exceptional codes use single-sample windows. No analog filter, mixed
validity or sampling cadence is inferred.

Direct register 21 is a synthetic fixture input only. The actual
PHY_TSTWRITE address and test exit remain undocumented. See the
[questions for Microchip](../hardware.md#documentation-conflicts-and-errata).
The model assumes selected PHY reset ends test mode. The entire feature
remains bench-unverified until [75](../prompts/75_phy-capture.md).
No console command or fixture case is safe without a confirmed address,
isolated links and verified recovery for both PHYs.

### Checks and remaining work

GCC 15.1 strict C++17 builds of test_chip_model.cpp passed directly
with O2 and NDEBUG and with O1, trapping UBSan and libstdc++ assertions.
The inventory self-test passed 309 rows and all 21 rejection cases.
These results cover the model changes only. Public and package inputs
are unchanged. Wrapper checks are pending. Hosted CI deferred.

Continue phase b with the default-off option, separate implementation,
bounded prepare, capture and read calls, declaration checks, per-field
validity and reset recovery. Add public wire and fault vectors, passive
snapshot and disabled-build checks, update exports and API documentation,
then verify option combinations, sanitizers, packages and target builds.
Independent review and acceptance remain open. No hardware evidence.
