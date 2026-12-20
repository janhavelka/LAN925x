# Stage reports

Use one row per started prompt, in [sequence](../prompts/SEQUENCE.json) order.
Keep untouched stages in the [ledger](../prompts/PROGRESS.md) only.

| Stage | Report | Revision | Status |
| --- | --- | --- | --- |

## Checkpoint format

Use `PARTIAL`, `BLOCKED` or `COMPLETE` for started work. Replace the ledger's
`NOT_STARTED` with the status and a report link. Add a row above and a
matching `prompt_N.md` here. Use the actual numeric stage, title, output
identifier and tested 40-character commit. For uncommitted changes give
the inspected base SHA and identify the tested diff in the report.

~~~text
Ledger cell    STATUS [report](../reports/prompt_N.md)
Index row      | N | [report](prompt_N.md) | SHA | STATUS |
~~~

Use this report structure. Checks can be `PASS`, `FAIL`, `NOT RUN` or `BLOCKED`.
A complete stage needs passing checks and all required evidence.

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
