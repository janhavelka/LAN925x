# Start here

For product selection see [the comparison](docs/device-support.md),
[hardware](docs/hardware.md) and [PDFs](docs/reference/README.md).
Read [AGENTS.md](AGENTS.md) before changing files.

The [implementation plan](docs/prompts/README.md) in `docs/prompts` builds and
tests the library one prompt at a time. Show the next eligible prompt with

```sh
python3 scripts/check_promptset.py --next
```

Add `--target 39` to stay on the path to the first complete software target.
On Windows use `python` when appropriate. The command is read-only. The
[feature map](docs/prompts/COVERAGE.md) shows which prompt covers which chip
function. The [current API](docs/architecture.md#current-api) and
[evidence](docs/verification.md) describe what already works.

## Hosted CI during development

Every runner uses [deferred hosted CI](docs/prompts/COMMON.md#commits-ci-and-unattended-runs)
for the entire promptset, including reviews and resumed work. Run the
required local checks and keep pushing reviewed changes. GitHub Actions
can still run on push and pull request. No prompt needs its result.

After the whole plan, verify the exact final published commit separately.
Use an existing run first, dispatch only if needed and verify any fixes on
their own revision. Required merge and release checks still apply.

## Run the prompts with AgentCore

AgentCore runs a selected list with Codex or Claude Code, one prompt at a
time with separate review. It reads the order from
[SEQUENCE.json](docs/prompts/SEQUENCE.json) and skips completed rows.

1. Run **AgentCore: Run Prompts** and choose `docs/prompts`.
2. Choose the remaining software prompts through 88. Leave 89 for the
   attended session. Check any unfinished review before advancing.
3. Let reviews advance after local verification.

Prompt 64 verifies the driver. [86–88](docs/prompts/README.md#campaign-preparation-and-measurement)
prepare all measurements and rehearse one campaign offline. Stop the
unattended queue after 88. Preview the plan from the checkout with
`python3 tools/lan925x_hil.py --campaign-plan`. It accesses no hardware.

Run [89](docs/prompts/89_hil-campaign.md) separately with explicit permission,
equipment and the frozen handoff from 88. The original 65–85 instructions are
case specifications within 89. They retain individual evidence and gates.
Neither software completion nor a pause for hardware starts a CI handoff.

Add these to the VS Code **user** settings first. A repository cannot set
them. Codex needs the first two and Claude Code all three. Adjust the paths.

```json
"agentcore.pushCommits": true,
"agentcore.additionalDirectories": ["C:\\esp\\build", "C:\\pio"],
"agentcore.claudeAllowedTools": [
  "Bash(python *)", "Bash(cmake *)", "Bash(ctest *)", "Bash(g++ *)",
  "Bash(git status *)", "Bash(git diff *)", "Bash(git log *)",
  "Bash(scripts/pio.cmd *)", "Bash(C:/esp/idf.cmd *)",
  "Bash(C:/esp/v6.1.1/tools/python_env/idf6.1_py3.12_env/Scripts/python.exe *)"
]
```

- The additional folders are the short ESP-IDF build folder and the
  PlatformIO core folder. Both must exist. PlatformIO writes there even for a
  build with installed packages. Use the ESP-IDF version of the
  [CI workflow](.github/workflows/ci.yml).
- Claude Code denies every other command that would need approval.
- `agentcore.stageTimeoutMinutes` is 60 by default. Raise it if a long prompt
  such as 14, 21, 34 or 58 stops on time.
- `agentcore.codexNetworkAccess` is optional. It lets a session compare a
  cited web page.

One prompt can also be run without AgentCore. Give Codex or Claude Code the
prompt file and ask it to follow [AGENTS.md](AGENTS.md). That session then
commits and pushes its own work.

After a stop compare the runner history with the
[ledger](docs/prompts/PROGRESS.md). To repeat a reopened prompt select only
its file. An empty suggestion can mean that the remaining work is blocked.
