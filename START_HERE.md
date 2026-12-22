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

## Run the prompts with AgentCore

AgentCore runs a selected list with Codex or Claude Code, one fresh session
per prompt plus reviews. It reads the order from
[SEQUENCE.json](docs/prompts/SEQUENCE.json) and skips completed rows.

1. Choose the folder `docs/prompts`.
2. Pick prompts by hand. Start with **3 to 39**, the standard library. Then
   run **40 to 64**, the ESP32-S3 tools, the optional functions and the check
   of the complete library.
3. Leave **65 to 85** out. They need a board, instruments and a person who
   grants permission. Without them the queue stops at the first one.

The queue pauses at prompts 7, 14, 21, 35, 39, 40, 41, 53, 54, 56, 60 and 64
until hosted CI has passed for the pushed commit. Check the run, then select the
pending prompt again and choose **Record CI pass**.

Add these to the VS Code **user** settings first. A repository cannot set
them. Codex needs the first two and Claude Code all three. Adjust the paths.

```json
"agentcore.pushCommits": true,
"agentcore.additionalDirectories": ["C:\\esp\\build", "C:\\pio"],
"agentcore.claudeAllowedTools": [
  "Bash(python *)", "Bash(cmake *)", "Bash(ctest *)", "Bash(g++ *)",
  "Bash(git status *)", "Bash(git diff *)", "Bash(git log *)",
  "Bash(scripts/pio.cmd *)", "Bash(C:/esp/idf.cmd *)"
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
