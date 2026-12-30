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
BASELINE = (*range(1, 65), 86)
CAMPAIGN = 94
STATES = {"NOT_STARTED", "PARTIAL", "BLOCKED", "COMPLETE"}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def table(file, prefix):
    return [line for line in file.read_text(encoding="utf-8").splitlines()
            if re.match(prefix, line)]


def report_row(directory, n, state, title=None, output=None):
    name = f"prompt_{n}.md"
    content = (directory / name).read_text(encoding="utf-8")
    fields, _, evidence = content.partition("\n## Evidence\n")
    lines = fields.splitlines()
    heading = lines and re.fullmatch(fr"# Prompt {n} — (.+)", lines[0])
    require(heading and (title is None or heading[1] == title) and evidence.strip(),
            f"{name} needs a matching title and evidence")
    for key in ("Status", "Revision", "Output", "Checks"):
        require(sum(line.startswith(key + ":") for line in lines) == 1,
                f"{name} needs exactly one {key} field")
    revision = re.findall(r"^Revision: ([0-9a-f]{40})$", fields, re.M)
    checks = re.findall(r"^Checks: (PASS|BLOCKED|FAIL|NOT RUN)$", fields, re.M)
    keys = re.findall(r"^Output: ([a-z0-9-]+)$", fields, re.M)
    require(len(revision) == len(checks) == len(keys) == 1 and f"Status: {state}" in lines and
            (output is None or keys[0] == output), f"{name} has inconsistent metadata")
    require(state != "COMPLETE" or checks == ["PASS"], f"{name} needs passing checks")
    return f"| {n} | [{heading[1]}]({name}) | `{keys[0]}` | {revision[0]} | {state} |", keys[0]


def check(plan=PLAN, report_dir=REPORTS, target=None, *, campaign=False):
    data = json.loads((plan / "SEQUENCE.json").read_text(encoding="utf-8"))
    prompts = data["prompts"]
    require(data["version"] == 2 and isinstance(prompts, list) and prompts,
            "Expected a nonempty version 2 prompt sequence")
    require(data.get("runner_ci") == "deferred",
            "Expected runner_ci to be deferred for the entire promptset")
    # Cases retain their original evidence keys and prerequisites. Only the
    # final campaign goes to a runner, even for an old --target 65..85.
    cases = data.get("hil_cases", [])
    require(isinstance(cases, list), "Expected a list of HIL cases")
    if "hil_cases" in data or prompts[0]["id"] == 87:
        require([p["id"] for p in cases] == list(range(65, 86)) and
                all(p["kind"] == "physical" for p in cases), "Expected HIL cases 65 through 85")
        require([p["id"] for p in prompts] == list(range(87, CAMPAIGN + 1)) and
                [p["id"] for p in prompts if p["kind"] == "physical"] == [CAMPAIGN],
                "Only the final campaign may dispatch physical work")
        require(not prompts[0]["depends_on"] and
                all(p["depends_on"] == [p["id"] - 1] for p in prompts[1:]),
                "The HIL campaign requires all preparation stages in order")
    else:
        require([p["id"] for p in prompts] == list(range(1, len(prompts) + 1)),
                "Invalid prompt order")
    records = prompts + cases
    ledger = table(plan / "PROGRESS.md", r"^\| \[\d")
    require(len(ledger) == len(records), "Unexpected number of progress rows")
    report_path = "../" + report_dir.relative_to(plan.parent).as_posix()
    outputs, files, reports, index, report_files = {}, {}, [], [], set()
    # Finished instructions are no longer runnable. Their checked reports
    # still supply inputs to the retained case specifications.
    if cases:
        for n in BASELINE:
            row, outputs[n] = report_row(report_dir, n, "COMPLETE")
            reports.append(row)
            report_files.add(f"prompt_{n}.md")
            files[n] = f"{report_path}/prompt_{n}.md"
        require(len(set(outputs.values())) == len(outputs), "Duplicate baseline output")
    done = set(outputs)
    physical = set()
    eligible, states = [], {}
    for pos, (prompt, row) in enumerate(zip(records, ledger)):
        is_case = pos >= len(prompts)
        n, name, title = prompt["id"], prompt["file"], prompt["title"]
        require("runner_ci" not in prompt, f"Prompt {n} cannot override runner_ci")
        deps, output = prompt["depends_on"], prompt["produces"]
        file_prefix = f"{CAMPAIGN}_case-{n}-" if is_case else f"{n}_"
        require(type(n) is int and not prompt.get("archived") and
                re.fullmatch(fr"{file_prefix}[a-z0-9-]+\.md", name), f"Invalid prompt {n}")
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
        label = f"Case {n}" if is_case else str(n)
        require(body.startswith(f"# {label} — {title}\n") and f"`{output[0]}`" in body,
                f"Title or output mismatch in {name}")
        inputs = ", ".join(f"[{d}]({files[d]})" for d in deps) or "None"
        require(f"Prerequisites in [sequence](SEQUENCE.json) · {inputs}" in body.splitlines(),
                f"Prerequisite links mismatch in {name}")
        require(f"]({report_path}/index.md)" in body and "](PROGRESS.md)" in body,
                f"Wrong checkpoint links in {name}")
        if cases and n == 87:
            require(f"]({files[86]})" in body, "Missing baseline report in prompt 87")
        if n in physical:
            require("](COMMON.md#physical-work)" in body, f"Missing bench rules in {name}")
        if is_case:
            owner = 86 if n <= 74 else 87
            require(prompt["prepare"] == owner and all(d < n for d in deps),
                    f"Wrong preparation or dependency in case {n}")
            require(f"[campaign {CAMPAIGN}]({files[CAMPAIGN]})" in body,
                    f"Missing campaign link in case {n}")
            coverage = f"| {n} | " if owner == 86 else f"| [{n}]({name}) | "
            require(table(plan / files[owner], re.escape(coverage)),
                    f"Missing offline coverage for case {n}")
        prefix = f"| [{n}]({name}) | {title} | "
        index.append(prefix + (", ".join(map(str, deps)) or "None") + " |")
        state = row.split("|")[-2].strip().split(" ")[0]
        require(state in STATES, f"Bad state for prompt {n}")
        states[n] = state
        ready = done.issuperset(deps)
        if cases and n == CAMPAIGN:
            ready = all(p["id"] in done for p in prompts[:-1])
            # Keep blocked evidence on file while repairing and re-freezing a build.
            require(state in {"NOT_STARTED", "BLOCKED"} or ready, "Finish software before starting HIL")
        if is_case and state != "NOT_STARTED":
            require(states[CAMPAIGN] != "NOT_STARTED", f"Case {n} needs a campaign record")
            require(state == "BLOCKED" or all(p["id"] in done for p in prompts[:-1]),
                    "Finish software before starting HIL cases")
        link = ""
        if state != "NOT_STARTED":
            link = f" [report]({report_path}/prompt_{n}.md)"
            report, _ = report_row(report_dir, n, state, title, output[0])
            reports.append(report)
            report_files.add(f"prompt_{n}.md")
        require(row == f"{prefix}{state}{link} |", f"Check progress row {n}")
        if state == "COMPLETE":
            require(ready, f"Missing prerequisite for completed prompt {n}")
            done.add(n)
        elif not is_case and ready and state in {"NOT_STARTED", "PARTIAL"}:
            eligible.append(n)
    if cases and states[CAMPAIGN] == "COMPLETE":
        require(all(p["id"] in done for p in cases), "Incomplete HIL case evidence")
    require(index == table(plan / "README.md", r"^\| \[\d"), "Plan index mismatch")
    require({p["file"] for p in records} == {p.name for p in plan.glob("[0-9]*.md")}, "Prompt file mismatch")
    require(reports == table(report_dir / "index.md", r"^\| \d"), "Report index mismatch")
    require(report_files == {p.name for p in report_dir.glob("prompt_*.md")}, "Report file mismatch")
    if campaign:
        require(cases, "Missing HIL campaign")
        return {
            "mode": "offline-plan",
            "campaign": files[CAMPAIGN],
            "status": states[CAMPAIGN],
            "unfinished_software": [p["id"] for p in prompts if p["kind"] == "software"
                                     and p["id"] not in done],
            "cases": [dict(id=p["id"], title=p["title"], file=p["file"],
                           prepare=p["prepare"], output=p["produces"][0],
                           depends_on=p["depends_on"], status=states[p["id"]])
                      for p in cases],
        }
    if target is not None:
        require(target in files, f"Unknown target prompt {target}")
        if cases and 65 <= target <= 85:
            target = CAMPAIGN
        # Dependencies precede their consumers, so a single reverse pass suffices.
        needed = {target}
        for prompt in reversed(prompts):
            if prompt["id"] in needed:
                needed.update(prompt["depends_on"])
        eligible = [n for n in eligible if n in needed]
    candidate = files[eligible[0]] if eligible else None
    return candidate, sum(p["id"] in done for p in prompts), len(prompts)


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
