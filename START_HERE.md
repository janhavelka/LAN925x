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

1. Run **AgentCore: Run Prompts** and choose `docs/prompts`.
2. Choose **All remaining prompts**. Finished prompts are skipped.
3. When the queue pauses for CI, wait until the CI run of the shown commit is
   green. Then repeat steps 1 and 2 and choose **Record CI pass**. The queue
   goes on with the next prompt.

The queue pauses for CI at prompts 7, 14, 21, 35, 39, 40, 41, 53, 54, 56, 60
and 64. If CI failed, choose **Review fixes** instead.

After prompt 64 the software is finished. The queue then stops at prompt 65
with `BLOCKED`. That is expected. Prompts 65 to 85 measure a real board and
need instruments and explicit permission.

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
