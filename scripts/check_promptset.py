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


def report_row(directory, prompt, state, output):
    n = prompt["id"]
    name = f"prompt_{n}.md"
    content = (directory / name).read_text(encoding="utf-8")
    fields, _, evidence = content.partition("\n## Evidence\n")
    lines = fields.splitlines()
    require(lines and lines[0] == f"# Prompt {n} — {prompt['title']}" and evidence.strip(),
            f"{name} needs a matching title and evidence")
    for key in ("Status", "Revision", "Output", "Checks"):
        require(sum(line.startswith(key + ":") for line in lines) == 1,
                f"{name} needs exactly one {key} field")
    revision = re.findall(r"^Revision: ([0-9a-f]{40})$", fields, re.M)
    checks = re.findall(r"^Checks: (PASS|BLOCKED|FAIL|NOT RUN)$", fields, re.M)
    require(len(revision) == len(checks) == 1 and f"Status: {state}" in lines and
            f"Output: {output}" in lines, f"{name} has inconsistent metadata")
    require(state != "COMPLETE" or checks == ["PASS"], f"{name} needs passing checks")
    return f"| {n} | [report]({name}) | {revision[0]} | {state} |"


def check(plan=PLAN, report_dir=REPORTS, target=None):
    data = json.loads((plan / "SEQUENCE.json").read_text(encoding="utf-8"))
    prompts = data["prompts"]
    require(data["version"] == 2 and isinstance(prompts, list) and prompts,
            "Expected a nonempty version 2 prompt sequence")
    require(data.get("runner_ci") == "deferred",
            "Expected runner_ci to be deferred for the entire promptset")
    ledger = table(plan / "PROGRESS.md", r"^\| \[\d")
    require(len(ledger) == len(prompts), "Unexpected number of progress rows")
    report_path = "../" + report_dir.relative_to(plan.parent).as_posix()
    done, outputs, files, reports, index, report_files = set(), {}, {}, [], [], set()
    physical = set()
    eligible = []
    for prompt, row in zip(prompts, ledger):
        n, name, title = prompt["id"], prompt["file"], prompt["title"]
        require("runner_ci" not in prompt, f"Prompt {n} cannot override runner_ci")
        deps, output = prompt["depends_on"], prompt["produces"]
        require(type(n) is int and n == len(outputs) + 1 and not prompt.get("archived") and
                re.fullmatch(fr"{n}_[a-z0-9-]+\.md", name), f"Invalid prompt {n}")
        require(prompt["kind"] in {"software", "physical"} and prompt["phase"] and title,
                f"Missing prompt metadata for {n}")
        require(isinstance(deps, list) and len(set(deps)) == len(deps) and
                all(type(d) is int and d in outputs for d in deps),
                f"Invalid or forward dependency in prompt {n}")
        if prompt["kind"] == "physical":
            physical.add(n)
        else:
            require(physical.isdisjoint(deps), f"Software prompt {n} requires a physical prompt")
        require(prompt["consumes"] == [outputs[d] for d in deps],
                f"Input mismatch in prompt {n}")
        require(isinstance(output, list) and len(output) == 1 and
                re.fullmatch(r"[a-z0-9-]+", output[0]) and output[0] not in outputs.values(),
                f"Invalid output in prompt {n}")
        outputs[n] = output[0]
        files[n] = name
        body = (plan / name).read_text(encoding="utf-8")
        require(body.startswith(f"# {n} — {title}\n") and f"`{output[0]}`" in body,
                f"Title or output mismatch in {name}")
        inputs = ", ".join(f"[{d}]({files[d]})" for d in deps) or "None"
        require(f"Prerequisites in [sequence](SEQUENCE.json) · {inputs}" in body.splitlines(),
                f"Prerequisite links mismatch in {name}")
        require(f"]({report_path}/index.md)" in body and "](PROGRESS.md)" in body,
                f"Wrong checkpoint links in {name}")
        if n in physical:
            require("](COMMON.md#physical-work)" in body, f"Missing bench rules in {name}")
        prefix = f"| [{n}]({name}) | {title} | "
        index.append(prefix + (", ".join(map(str, deps)) or "None") + " |")
        state = row.split("|")[-2].strip().split(" ")[0]
        require(state in STATES, f"Bad state for prompt {n}")
        link = ""
        if state != "NOT_STARTED":
            link = f" [report]({report_path}/prompt_{n}.md)"
            reports.append(report_row(report_dir, prompt, state, output[0]))
            report_files.add(f"prompt_{n}.md")
        require(row == f"{prefix}{state}{link} |", f"Check progress row {n}")
        ready = done.issuperset(deps)
        if state == "COMPLETE":
            require(ready, f"Missing prerequisite for completed prompt {n}")
            done.add(n)
        elif ready and state in {"NOT_STARTED", "PARTIAL"}:
            eligible.append(n)
    require(index == table(plan / "README.md", r"^\| \[\d"), "Plan index mismatch")
    require(set(files.values()) == {p.name for p in plan.glob("[0-9]*.md")}, "Prompt file mismatch")
    require(reports == table(report_dir / "index.md", r"^\| \d"), "Report index mismatch")
    require(report_files == {p.name for p in report_dir.glob("prompt_*.md")}, "Report file mismatch")
    if target is not None:
        require(target in files, f"Unknown target prompt {target}")
        # Dependencies precede their consumers, so a single reverse pass suffices.
        needed = {target}
        for prompt in reversed(prompts):
            if prompt["id"] in needed:
                needed.update(prompt["depends_on"])
        eligible = [n for n in eligible if n in needed]
    candidate = files[eligible[0]] if eligible else None
    return candidate, len(done), len(prompts)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", type=int, help="limit selection to a prompt and its prerequisites")
    parser.add_argument("--next", action="store_true", help="show first eligible prompt")
    args = parser.parse_args()
    try:
        candidate, complete, count = check(target=args.target)
    except (OSError, KeyError, TypeError, ValueError) as error:
        sys.exit(f"Plan check failed: {error}")
    print(f"Checked {count} prompts, {complete} complete")
    print("Hosted CI deferred for the entire promptset. Run required local checks.")
    if args.next or args.target is not None:
        print(f"docs/prompts/{candidate}" if candidate else "No eligible prompt")
