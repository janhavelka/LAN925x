# Resume campaign preparation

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
| Finish implementation and rehearse every case offline | `python3 scripts/check_promptset.py --target 93` |
| Check readiness for the attended campaign | `python3 scripts/check_promptset.py --target 94` |

Targets 65–85 select the campaign and its preparation. They cannot dispatch
an individual bench prompt. Preview the full list and software still due with
`python3 tools/lan925x_hil.py --campaign-plan`. This reads local metadata only.

For [AgentCore](../../START_HERE.md#run-the-prompts-with-agentcore), select
only the remaining software stages through 93. Stop before 94.
Review blocked rows when inputs become available. An empty queue may mean
that the remaining rows wait for equipment or proof.
