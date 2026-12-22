# Start or resume implementation

Read [AGENTS.md](../../AGENTS.md), the [plan](README.md), [common rules](COMMON.md)
and [coverage map](COVERAGE.md). Select `docs/prompts` in AgentCore.
From the repository root run

```sh
python3 scripts/check_promptset.py --next
```

The command only suggests work. Verify the [ledger](PROGRESS.md), current
artifacts and [reports](../reports/index.md) before starting one eligible
stage. The [standalone check](39_standalone-checks.md) is the first complete
software target. For a narrower goal follow only its listed prerequisites.
A missing board cannot block software tests.

Run `python3 scripts/check_promptset.py --target 39 --next` to stay
on the standalone path. Use `--target 57` for the shortest path to a board
that passes startup validation, or `--target 64` for one measured `0x80`
baseline. See [runner selection](../../START_HERE.md#selecting-work-in-agentcore)
for blocked or reopened rows.

Review blocked rows when inputs become available. An empty queue may mean
some rows are waiting on equipment or proof. For a scope audit instead,
use the [separate review set](../scope-prompts/START_HERE.md).
