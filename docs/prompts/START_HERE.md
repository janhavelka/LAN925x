# Start or resume implementation

Read [AGENTS.md](../../AGENTS.md), the [plan](README.md) and [common rules](COMMON.md).
Select `docs/prompts` in AgentCore. From the repository root run

```sh
python3 scripts/check_promptset.py --next
```

This offline command only suggests an eligible prompt. A fresh run starts with
[stage 1](1_profile-audit.md). Check the [ledger](PROGRESS.md) and [reports](../reports/index.md)
against the actual artifacts before executing the requested work.
Revisit blocked stages when prerequisites become available. An empty queue
can mean that remaining stages depend on missing evidence.
