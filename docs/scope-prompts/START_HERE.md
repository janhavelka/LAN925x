# Start or resume the scope review

Select `docs/scope-prompts` in AgentCore. Read [AGENTS.md](../../AGENTS.md),
the [plan](README.md) and [rules](COMMON.md). From the root run

```sh
python3 scripts/check_promptset.py --set scope --next
```

Compare the suggestion with the [ledger](PROGRESS.md), [reports](../reports/scope/index.md)
and actual files. Choose one eligible review. This set can run before, between
or after driver milestones. Pause implementation in the same files while
reviewing them. A completed review covers the recorded revision only.
Preserve the frozen inventory during this review. Track each correction
as a tested diff against it and reassess affected rows. For subsequent
drift, reopen the affected inventory and downstream rows, retaining
prior evidence. See [runner selection](../../START_HERE.md#selecting-work-in-agentcore)
when resuming a blocked or previously completed row.
