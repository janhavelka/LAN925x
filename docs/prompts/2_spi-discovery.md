# 2 — Add bounded SPI transport and read-only discovery

Apply [COMMON.md](COMMON.md) and [AGENTS.md](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [1](1_profile-audit.md)

## Objective and boundaries

Implement a caller-owned SPI service contract and a bounded probe for the declared profile and access mode.

## Source audit

Check [SPI rules](../spi.md), hardware reset completion and the mode-specific locations of BYTE_TEST, HW_CFG and ID_REV.
Compare the [host and core maps](../reference/registers.md#address-spaces-and-readiness)
and test the final transmitted byte as well as received data.

## Complete implementation work

Specify the [per-call, per-command and operation limits](../architecture.md#driver-contract-for-later-stages), byte order and borrowed buffer lifetime. Use a typed status with native detail, known progress, possible effects and cleanup outcome. Use scripted transfers and a controllable clock.

Reject unsupported declarations before traffic. Keep this probe to host reads through ID_REV. Only poll the documented pre-ready registers before READY. A host match leaves the core unverified. Defer confirmation of the loaded PDI and resources to [stage 11](11_verify-compatibility.md), or [stage 49](49_direct-reads.md) for `0x82`.

## Verification and exit criteria

Exercise cold start, deadlines, a stalled clock, wrong byte order, stuck lines, incompatible host signatures, reset, short and late returns and CS release failure. Assert bounded traffic and zero writes even on a host match. Test two independent instances.

## Documentation and delegation

Publish the callback contract and exact probe transcripts. Review the evidence against the exact profile.

## Checkpoint and report

Update [progress](PROGRESS.md) and the [stage report](../reports/index.md) for `discovery`.
