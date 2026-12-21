# Start here

For product selection see [the comparison](docs/device-support.md),
[hardware](docs/hardware.md) and [PDFs](docs/reference/README.md).
Read [AGENTS.md](AGENTS.md) before changing files.

| Goal | AgentCore folder | Next eligible prompt from the repository root |
| --- | --- | --- |
| [Build and test chip features](docs/prompts/START_HERE.md) | `docs/prompts` | `python3 scripts/check_promptset.py --next` |
| [Audit and trim scope if needed](docs/scope-prompts/START_HERE.md) | `docs/scope-prompts` | `python3 scripts/check_promptset.py --set scope --next` |

On Windows use `python` when appropriate. Both commands are read-only.
Each set has its own sequence, progress and reports. Choose one eligible
stage, verify its inputs and stop after its checkpoint. The [feature map](docs/prompts/COVERAGE.md)
separates the standalone driver, CLI, scripted tests and physical cases.
The [current API](docs/architecture.md#current-api) and [evidence](docs/verification.md)
describe what already works.

## Selecting work in AgentCore

For the shortest path to the standalone software checkpoint use
`python3 scripts/check_promptset.py --target 52 --next`. This filters
the suggestion to that stage and its prerequisites, keeping optional
work available separately. Use the same flag with any numbered goal.

AgentCore can stop on a blocker or pending CI. Its first open item can
differ from an eligible row, especially after reopening a completed
review. Check both the runner history and the current ledger. Finish
pending CI verification before dependent work. If the selection differs,
use **Choose prompts…**, clear the preselection and select the eligible
filename only. Recheck the ledger at each checkpoint. An empty suggestion
can mean that remaining work is blocked.
