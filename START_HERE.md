# Start here

Use the [README](README.md) to build the host example, the
[engineering guide](docs/README.md) to select a part and the
[contributor checks](CONTRIBUTING.md) to verify changes. Read
[AGENTS.md](AGENTS.md) before editing.

## Resume qualification

Run these read-only commands from the repository root. On Windows,
use `python` if that is the interpreter name.

```sh
python3 scripts/check_promptset.py --next
python3 tools/lan925x_hil.py --campaign-plan
```

The [queue](docs/prompts/README.md) contains the remaining campaign work.
Compare the [ledger](docs/prompts/PROGRESS.md) with the actual tree and
[reports](docs/reports/index.md). The [feature map](docs/prompts/COVERAGE.md)
connects each host operation to its evidence and remaining measurements.
The original software instructions are available through Git history.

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

Review the [baseline runner](docs/reports/prompt_86.md) before resuming
[optional cases](docs/prompts/87_campaign-options.md). Finish
[rehearsal](docs/prompts/88_campaign-rehearsal.md) offline. Run
[89](docs/prompts/89_hil-campaign.md) separately with explicit permission,
equipment and a verified handoff. Cases 65–85 define measurements within
89 and retain individual evidence and gates.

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
- `agentcore.stageTimeoutMinutes` is 60 by default. Raise it if a long build
  exceeds the limit.
- `agentcore.codexNetworkAccess` is optional. It lets a session compare a
  cited web page.

One prompt can also be run without AgentCore. Give Codex or Claude Code the
prompt file and ask it to follow [AGENTS.md](AGENTS.md). That session then
commits and pushes its own work.

After a stop compare the runner history with the
[ledger](docs/prompts/PROGRESS.md). To repeat a reopened prompt select only
its file. An empty suggestion can mean that the remaining work is blocked.
