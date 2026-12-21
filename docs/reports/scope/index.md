# Scope review reports

Use one row per started [scope review](../../scope-prompts/README.md)
in sequence order. Follow the [checkpoint format](../index.md#checkpoint-format)
including the matching title, revision, status, output and checks. Keep
each `prompt_N.md` in this directory. The [scope ledger](../../scope-prompts/PROGRESS.md)
uses this form for that row.

~~~text
STATUS [report](../reports/scope/prompt_N.md)
~~~

Report the reviewed diff, retained features, any change and the test evidence
even if all code was kept. Never reuse a driver report with the same number.

| Stage | Report | Revision | Status |
| --- | --- | --- | --- |
