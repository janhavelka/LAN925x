# 2 — Add bounded SPI transport and read-only discovery

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).
See [SEQUENCE.json](SEQUENCE.json) for inputs and dependencies.

## Objective and boundaries

Implement a caller-owned SPI service contract and a bounded probe for the declared profile and access mode.

## Source audit

Check [SPI rules](../spi.md), hardware reset completion and the mode-specific locations of BYTE_TEST, HW_CFG and ID_REV.

## Complete implementation work

Specify chip-select lifetime, transfer limits, byte order, timeouts and buffer ownership. Use scripted transfers and a controllable clock. Poll only allowed registers before readiness. Report mismatches without attempting writes.

## Verification and exit criteria

Exercise cold start, deadlines, wrong byte order, stuck lines, mode mismatch and reset during probe. Assert bounded traffic and a failed probe that leaves writes disabled.

## Documentation and delegation

Publish the callback contract and exact probe transcripts. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `discovery`.
