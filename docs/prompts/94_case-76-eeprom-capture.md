# Case 76 — Test one EEPROM word write and one reload

Case under [campaign 94](94_hil-campaign.md). Use the frozen procedure only.
Apply [bench rules](COMMON.md#physical-work) and [repository guidance](../../AGENTS.md).

Prerequisites in [sequence](SEQUENCE.json) · [43](../reports/prompt_43.md), [72](94_case-72-services-capture.md)

## Source audit

[Device and image requirements](../hardware.md#eeprom-and-initial-configuration)
and the fitted EEPROM's data sheet and recovery procedure.

## Fixture and procedure

Require separate permission for a sacrificial EEPROM and one exact word
outside configuration and identity. Verify the complete backup and an
offline restore with the [word-write procedure](87_campaign-options.md)
verified in [93](93_integrated-rehearsal.md).
Check assignment, ownership, write protection and busy. Issue
one write, then one reload. If the chip refuses the write from the PDI, record
that as the result for this part and revision.

Record the fitted memory's maximum programming time. On the write trial
decode one pre-read and one WRITE followed by 1 to 16 verification READs.
An idle bit-13-only verification error can occur during storage. Record
the `000` clear separately, then check at least 1 ms before the next READ,
with ownership, assignment, clean idle and address confirmed again.
See [maintenance bounds](../architecture.md#external-eeprom-maintenance).
Match the final count in `word address before after launch repeats` to
the verification READs after the first. Require zero repeats on the other
`word` lines. Reject a second WRITE, a second RELOAD or uncertain delivery.

## Acceptance tests

Show refusal without ownership. Read back with external equipment and compare
every other byte. Confirm a full startup after the reload and after a cold
cycle. Restore the backup. Stop on uncertainty. Even after checked release,
an exhausted readback requires independent verification and recovery.

## Review and checkpoint

Reconcile write count, physical address and restoration. A failed restore is a
failed case.

Record `eeprom-change` in the [report](../reports/index.md) and [ledger](PROGRESS.md).
