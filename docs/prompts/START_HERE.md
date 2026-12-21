# Start or resume implementation

Read [AGENTS.md](../../AGENTS.md), the [plan](README.md), [common rules](COMMON.md)
and [coverage map](COVERAGE.md). Select `docs/prompts` in AgentCore.
From the repository root run

```sh
python3 scripts/check_promptset.py --next
```

The command only suggests work. Verify the [ledger](PROGRESS.md), current
artifacts and [reports](../reports/index.md) before starting one eligible
stage. The [host probe](../host-probe.md) is the baseline for
[operation results](3_operation-result.md). The [standalone check](52_standalone-checks.md)
is the first end-to-end software target. For a narrower goal, follow just
the listed prerequisites of that feature. A missing board cannot block
software tests.

Run `python3 scripts/check_promptset.py --target 52 --next` to stay
on the standalone path. See [runner selection](../../START_HERE.md#selecting-work-in-agentcore)
for blocked or reopened rows.

Review blocked rows when inputs become available. An empty queue may mean
some rows are waiting on equipment or proof. For a scope audit instead,
use the [separate review set](../scope-prompts/START_HERE.md).
