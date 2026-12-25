# Prompt 14 — Provide chip resets and one recovery table

Status: PARTIAL
Revision: ab8c8d50cf1def16cc6b39a1f87121a7b19dd5a2
Output: reset-recovery
Checks: PASS

## Evidence

### Phase b · Reset simulation

The wrapper verified main equal to origin/main at the revision above.
Eligibility selected 14 with 13 complete. Compared the [startup](prompt_11.md)
and [write](prompt_13.md) contracts with the controller, core access and
tests. This change extends the [chip model](../../tests/support/ChipModel.h),
the registered [chip_model suite](../../tests/test_chip_model.cpp) and
three register rows in the [inventory](../reference/chip-inventory.json).
Public and package inputs are unchanged.

Verified the 32 cached PDFs offline. Reviewed the [reset scopes](../reference/registers.md#reset-scopes)
and [reset circuit](../hardware.md#oscillator-and-reset) against the
[manuals](../reference/README.md).

| Evidence | DS00001909A | DS00003421B | DS00003422B |
| --- | --- | --- | --- |
| Table 6-1, reset domains, strap notes and RESET_CTL | 38–42 | 46–50 | 46–50 |
| First CS rise, BYTE_TEST and READY | 104 | 145 | 166 |
| PDI reset key and progress | 235 | 304 | 325 |
| Product ID strap fields | 292 note 40 | 363 note 44 | 385 note 44 |

For four-wire SPI 0x80 with a synthetic external EEPROM on each part,
the hand-written frames exercise one RESET_CTL request at a time.
Digital and core reset discard a busy CSR command, reload the PDI and
preserve the sampled straps and PHY settings. Only digital reset invokes
the system register reset hook of these two. The newer Table 6-1 omits
the core column. Pages 49–50 describe the core reset and its self-clearing
bit. The model scripts release through READY and a post-initialization
CS rise. PHY A and B have independent NASR markers. A second write at
101 µs leaves the selected bit due to clear at 102 µs.

The model refuses a PDI write to core 0040. For 0041 it counts consecutive
core commands, allowing system DATA and CMD traffic between keys.
An intervening core read returns prior progress and breaks the sequence
in this simulation. Losing the launch reply after 52, 45 or 53 takes
2, 5 or 8 CS sessions respectively in these raw vectors, which omit
driver idle checks. The final accepted key resets the host without
reporting CMD completion. The caller's generation stays unchanged.
A shared RST# net can restart the MCU as well.

Two parallel read-only reviews found early strap sampling and a stuck
engine fault applied after the final launch. Corrected both. The tests
change strap inputs at 79,999 µs and check the latched value at release,
preserving XTAL_MODE and CLK_25_EN on 53/54. A fault after any prefix
of zero through six bytes of the last CMD leaves BUSY set without a
core write or RST# assertion on all three parts.

### Checks and limits

GCC 15.1 strict C++17 at -O2 with NDEBUG, trapping UBSan, libstdc++
assertions and workflow warnings passed chip_model, compatibility_startup,
csr_write and field_access as focused executables. The inventory self-test
passed 309 rows, 132 selectors and 11 rejected mutations. The wrapper's
native and repository checks for this diff are pending.

The 80 ms and 102 µs release points are simulated minimum holds. No
measured timing, hardware, interoperability or conformance evidence.
The model exercises full DWORD compatibility writes. Treat a short
reset transfer as uncertain in the driver. Hosted CI remains deferred.

Continue phase b with public start and check calls, owner notifications,
the recovery table and public fault tests including host reboot with
BUSY, two controllers and generation changes. Update the board and
register evidence as those calls land. Package and target checks,
independent phase c review and clean phase d acceptance remain open.
