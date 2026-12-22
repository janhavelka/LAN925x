# Start or resume implementation

Read [AGENTS.md](../../AGENTS.md), the [plan](README.md), [common rules](COMMON.md)
and [coverage map](COVERAGE.md). From the repository root run

```sh
python3 scripts/check_promptset.py --next
```

The command only suggests work. Verify the [ledger](PROGRESS.md), current
artifacts and [reports](../reports/index.md) before starting one eligible
prompt. A missing board cannot block software prompts.
The [CI deferral](COMMON.md#commits-ci-and-unattended-runs) applies to every
selection, including physical prompts, reviews and resumed runs.

| Goal | Command |
| --- | --- |
| First complete software target, the [standalone check](39_standalone-checks.md) | `python3 scripts/check_promptset.py --target 39 --next` |
| Shortest path to a board that passes startup validation | `--target 67` |
| One measured `0x80` baseline | `--target 74` |

To run many prompts in a row see [running with AgentCore](../../START_HERE.md#run-the-prompts-with-agentcore).
Review blocked rows when inputs become available. An empty queue may mean
that the remaining rows wait for equipment or proof.
