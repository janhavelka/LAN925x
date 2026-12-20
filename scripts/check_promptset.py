#!/usr/bin/env python3
"""Check the plan and report metadata offline. Never execute a prompt."""

import argparse
import json
from pathlib import Path
import re
import sys

DOCS = Path(__file__).resolve().parents[1] / "docs"
PLAN = DOCS / "prompts"
REPORTS = DOCS / "reports"
STATES = {"NOT_STARTED", "PARTIAL", "BLOCKED", "COMPLETE"}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def table(file, prefix):
    return [line for line in file.read_text(encoding="utf-8").splitlines()
            if re.match(prefix, line)]


def report_row(stage, state, output):
    n = stage["id"]
    name = f"prompt_{n}.md"
    content = (REPORTS / name).read_text(encoding="utf-8")
    fields, _, evidence = content.partition("\n## Evidence\n")
    lines = fields.splitlines()
    require(lines and lines[0] == f"# Prompt {n} — {stage['title']}" and evidence.strip(),
            f"{name} needs a matching title and evidence")
    revision = re.findall(r"^Revision: ([0-9a-f]{40})$", fields, re.M)
    checks = re.findall(r"^Checks: (PASS|BLOCKED|FAIL|NOT RUN)$", fields, re.M)
    require(len(revision) == len(checks) == 1 and f"Status: {state}" in lines and
            f"Output: {output}" in lines, f"{name} has inconsistent metadata")
    require(state != "COMPLETE" or checks == ["PASS"], f"{name} needs passing checks")
    return f"| {n} | [report]({name}) | {revision[0]} | {state} |"


def check():
    data = json.loads((PLAN / "SEQUENCE.json").read_text(encoding="utf-8"))
    stages = data["prompts"]
    require(data["version"] == 2 and isinstance(stages, list) and stages,
            "Expected a nonempty version 2 prompt sequence")
    ledger = table(PLAN / "PROGRESS.md", r"^\| \[\d")
    require(len(ledger) == len(stages), "Unexpected number of progress rows")
    done, outputs, files, reports, index, report_files = set(), {}, set(), [], [], set()
    candidate = None
    for stage, row in zip(stages, ledger):
        n, name, title = stage["id"], stage["file"], stage["title"]
        deps, output = stage["depends_on"], stage["produces"]
        require(type(n) is int and n > 0 and n not in outputs and
                re.fullmatch(fr"{n}_[a-z0-9-]+\.md", name), f"Invalid stage {n}")
        require(stage["kind"] in {"software", "hardware"} and stage["phase"] and title,
                f"Missing stage metadata for {n}")
        require(isinstance(deps, list) and len(set(deps)) == len(deps) and
                all(type(d) is int and d in outputs for d in deps),
                f"Invalid or forward dependency in stage {n}")
        require(stage["consumes"] == [outputs[d] for d in deps],
                f"Input mismatch in stage {n}")
        require(isinstance(output, list) and len(output) == 1 and
                re.fullmatch(r"[a-z0-9-]+", output[0]) and output[0] not in outputs.values(),
                f"Invalid output in stage {n}")
        outputs[n] = output[0]
        files.add(name)
        prompt = (PLAN / name).read_text(encoding="utf-8")
        require(prompt.startswith(f"# {n} — {title}\n") and f"`{output[0]}`" in prompt,
                f"Title or output mismatch in {name}")
        prefix = f"| [{n}]({name}) | {title} | "
        index.append(prefix + (", ".join(map(str, deps)) or "None") + " |")
        state = row.split("|")[-2].strip().split(" ")[0]
        require(state in STATES, f"Bad state for stage {n}")
        link = ""
        if state != "NOT_STARTED":
            link = f" [report](../reports/prompt_{n}.md)"
            reports.append(report_row(stage, state, output[0]))
            report_files.add(f"prompt_{n}.md")
        require(row == f"{prefix}{state}{link} |", f"Check progress row {n}")
        ready = done.issuperset(deps)
        if state == "COMPLETE":
            require(ready, f"Missing prerequisite for completed stage {n}")
            done.add(n)
        elif ready and not candidate and state in {"NOT_STARTED", "PARTIAL"}:
            candidate = name
    require(index == table(PLAN / "README.md", r"^\| \[\d"), "Plan index mismatch")
    require(files == {p.name for p in PLAN.glob("[0-9]*.md")}, "Prompt file mismatch")
    require(reports == table(REPORTS / "index.md", r"^\| \d"), "Report index mismatch")
    require(report_files == {p.name for p in REPORTS.glob("prompt_*.md")}, "Report file mismatch")
    return candidate, len(done), len(stages)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--next", action="store_true", help="show first eligible stage")
    args = parser.parse_args()
    try:
        candidate, complete, count = check()
    except (OSError, KeyError, TypeError, ValueError) as error:
        sys.exit(f"Plan check failed: {error}")
    print(f"Checked {count} stages, {complete} complete")
    if args.next:
        print(f"docs/prompts/{candidate}" if candidate else "No eligible stage")
