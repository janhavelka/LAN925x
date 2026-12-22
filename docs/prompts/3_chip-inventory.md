# 3 — Record every chip register and function in one inventory

Apply [common rules](COMMON.md) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [1](1_profile-audit.md)

## Source audit

Register tables of all three [data sheets](../reference/README.md): system
table 5-1 (52 p. 34, 53/54 p. 42), core maps (52 pp. 214–226, 53 pp. 284–296,
54 pp. 305–317), PHY and MMD tables and the functional chapters. Use
[the coverage map](COVERAGE.md) for ownership.

## Implementation and limits

Create `docs/reference/chip-inventory.json`, the only inventory. One row per
register or chip function gives space (system, core, RAM, PHY, MMD, pin),
address, name, PDI read and write rights, effect, reset default, source pages,
disposition, owning prompt and test names. Put differences between the parts
inside the row. Dispositions are `operation`, `observation`, `refusal`,
`peer`, `board` and `excluded` with a reason. Group banks only when width,
rights and effects agree.

Transcribe rows from the data sheets before opening
[Registers.h](../../include/LAN925x/Registers.h), then reconcile the two. Give
each of these an explicit row and owner. HW_CFG link and LED controls on
53/54. PMT_CTRL ECAT_DIS and LED_DIS. Core `0x0007`, `0x0008`, `0x0040`,
`0x0100`, `0x0141`, `0x0142`, `0x0518–0x051A`, `0x0984`, `0x0F00`, `0x0F10`
and `0x0F18`. General and energy-detect PHY power-down, Energy Efficient
Ethernet and address rewrite. External PHY management. SETCFG, EQIO and
RSTQIO. The IRQ clock output test mode. The signal quality index. Every host
interface with its PDI values per part.

The library implements every chip function that the host can use
([L925-D19](../decisions.md)). `excluded` therefore needs a reason in the
silicon, such as a register that only the network can write. Lack of a current
user is no reason.

Add `scripts/check_inventory.py` and run it with the repository checks. A
later prompt fills in tests for its own rows. No driver code changes here.

## Acceptance tests

Remove a row, name an unknown prompt, duplicate an address, omit a page and
drop one existing selector from the file. Each must fail the checker. Compare
the row count per register table with a separate manual count from the PDF.
Report every conflict between the tables and the headers.

## Review and checkpoint

Pick ten rows per part at random and check rights, default and page against
the original PDF, including its footnotes.

Record `chip-inventory` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
