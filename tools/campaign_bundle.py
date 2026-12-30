"""Freeze campaign inputs and review file-only rehearsals and attended records."""
from hashlib import sha256
from pathlib import Path
import re
import campaign as c
from campaign_firmware import board_header, option_flags


CASES = range(65, 86)
HEX = re.compile(r"[0-9a-f]{64}")
BASELINES = {f"compat-{part}-{mhz}": (part, mhz * 1_000_000)
             for part in (9252, 9253, 9254) for mhz in (20, 40)}
CONTROLS = ("default", "driver-absent", "diagnostic")
MAX_FILE = 64_000_000
MAX_RECORDS = 4096


def file_hash(path, maximum=MAX_FILE):
    with path.open("rb") as stream:
        data = stream.read(maximum + 1)
    c.require(0 < len(data) <= maximum, "empty or oversized frozen input")
    return sha256(data).hexdigest()


def recipe_plan():
    cases = c.plan()["cases"]
    c.require([case["id"] for case in cases] == list(CASES), "incomplete case plan")
    c.require(all(d < case["id"] for case in cases for d in case["depends_on"]), "dependency order")
    return [{k: v for k, v in case.items() if k != "status"} for case in cases]


def profiles():
    for name, args in BASELINES.items():
        yield name, c.sample_profile(*args)
    for name in c.VARIANTS:
        yield name, c.optional_profile(name)


def source_inputs():
    roots = ("src", "include", "cmake", "tools", "scripts", "tests", "examples")
    extensions = {".cpp", ".h", ".py", ".cmake", ".txt", ".json", ".ini", ".cmd", ".md"}
    explicit = ("CMakeLists.txt", "library.json", "idf_component.yml", "AGENTS.md", "README.md",
                "CONTRIBUTING.md", "docs/campaign-baseline.md", "docs/campaign-rehearsal.md",
                "docs/prompts/COMMON.md", "docs/prompts/COVERAGE.md", "docs/prompts/SEQUENCE.json",
                "docs/reference/chip-inventory.json", "docs/reference/sources.json",
                "docs/reports/prompt_64.md", "docs/reports/prompt_86.md", "docs/reports/prompt_87.md")
    paths = {c.ROOT / name for name in explicit}
    for directory in roots:
        paths.update(p for p in (c.ROOT / directory).rglob("*")
                     if p.is_file() and p.suffix in extensions and
                     not any(s.startswith((".", "build", "managed_components"))
                             for s in p.relative_to(c.ROOT / directory).parts[:-1]))
    paths.update(p for p in (c.ROOT / "docs/prompts").glob("[678][0-9]_*.md"))
    return {p.relative_to(c.ROOT).as_posix(): file_hash(p) for p in sorted(paths)}


def checked_records(path):
    c.require(path.stat().st_size <= MAX_FILE, "oversized campaign log")
    for number, row in enumerate(c.import_records(path), 1):
        c.require(number <= MAX_RECORDS, "too many campaign records")
        yield row


def records_to(path, rows):
    with path.open("x", encoding="utf-8") as stream:
        for row in rows:
            stream.write(c.encode(row) + "\n")


def result(directory, bundle, cases, issued=None):
    return c.evaluate(bundle, checked_records(directory / "private.jsonl"),
                      issued=issued, cases=cases)


def case_passed(summary, number, outcome):
    proof = summary["proof"].get(str(number))
    rows = [r for r in summary["rows"] if r["case"] == number]
    return bool(proof and (number == 74 or rows) and outcome in proof["results"]
                and all(r["status"] == outcome or r["optional"] for r in rows)
                and not any(r["status"] == "failed" for r in rows))


def publish(directory, summaries, cases, outcome, reviewed_dependencies=()):
    """Derive public rows from evaluator results. Private workspace paths stay local."""
    events = {}
    for case in cases:
        n = case["id"]
        rows = []
        for report in summaries:
            if str(n) not in report["proof"]:
                continue
            rows.append(dict(profile_ref=report["profile_ref"], build_ref=report["build_ref"],
                             image_ref=report["image_ref"], seal=report["seal"], source=report["source"],
                             passed=case_passed(report, n, outcome),
                             limits=report["limits"],
                             trials=[r for r in report["rows"] if r["case"] == n]))
        dependencies = [d for d in case["depends_on"] if d in CASES]
        status = ("dependency" if any(d not in reviewed_dependencies and
                                     events.get(str(d), {}).get("status") != outcome for d in dependencies)
                  else outcome if any(r["passed"] for r in rows)
                  else "blocked" if rows else "missing")
        events[str(n)] = dict(case=n, output=case["output"], dependencies=dependencies,
                              status=status, physical_credit=False, profiles=rows)
    if directory is not None:
        for n, value in events.items():
            c.write(directory / f"case-{n}.json", value)
    summary = dict(source="model" if outcome == "simulated" else "serial-review",
                   physical_credit=False,
                   complete=all(row["status"] == outcome for row in events.values()),
                   cases={n: row["status"] for n, row in events.items()})
    if directory is not None:
        c.write(directory / "campaign-summary.json", summary)
    return summary


def independent_load(bundle, rows, summary):
    limits = bundle["profile"]["limits"]
    for record in rows:
        trial = bundle["requests"][record["tag"]["request"] - 1]
        if record["event"] != "result" or trial["action"] != "Load":
            continue
        data = record["observation"]
        windows = data["samples_us"]
        spans = [[end - start, start - scheduled, sum(b - a for a, b in sessions)]
                 for (scheduled, start, end), sessions in zip(windows, data["sessions_us"])]
        measured = summary["rows"][trial["request"]-1]["metrics"]
        for k, values in zip(("latency_us", "jitter_us", "busy_us"), zip(*spans)):
            c.require(measured[k] == dict(maximum=max(values), mean=sum(values)/len(values)),
                      "independent workload statistics disagree")
        elapsed = windows[-1][2] - windows[0][0]
        c.require(measured["duration_us"] == elapsed and
                  measured["bytes_s"] == len(bytes.fromhex(data["bytes_hex"])) * len(windows) * 1e6 / elapsed and
                  measured["misses"] == sum(end - scheduled > limits["deadline_us"]
                                            for scheduled, _, end in windows), "independent workload rate")


def negatives(cases):
    """Cross-case and restart controls without a port, clock callback or transport."""
    p = c.sample_profile()
    b = c.freeze(p, cases)
    rows = list(c.model_records(b))
    checked = []

    def refused(name, fn):
        try:
            fn()
        except (ValueError, FileExistsError):
            checked.append(name)
        else:
            raise ValueError(f"rehearsal accepted {name}")

    for key, value in (("equipment", "reader"), ("approvals", "scratch")):
        altered = dict(p, **{key: [entry for entry in p[key] if entry != value]})
        alternate = c.freeze(altered, cases)
        report = c.evaluate(alternate, c.model_records(alternate), cases=cases)
        c.require(report["baseline"] == "blocked" and
                  "dependency" in publish(None, [report], cases, "simulated")["cases"].values(),
                  "blocked dependency rehearsal")
        checked.append(key)
    refused("unknown silicon", lambda: c.freeze(dict(p, silicon=65535), cases))
    refused("duplicate trial", lambda: c.evaluate(b, [*rows, *rows[:4]], cases=cases))
    refused("duplicate record key", lambda: c.decode('{"event":0,"event":1}'))
    i = next(i for i, row in enumerate(rows) if row["event"] == "admit"
             and b["requests"][row["tag"]["request"]-1]["action"] == "Load")
    admission, request, evidence, restored = rows[i:i+4]
    for name, bad in (
        ("mixed image", [dict(admission, tag=dict(admission["tag"], image="other"))]),
        ("missing result", [admission, request]),
        ("restart after possible effect", [admission, request, dict(admission, tag=dict(admission["tag"], boot=1))]),
        ("wrong timing units", [admission, request, dict(evidence, elapsed_ms=evidence["elapsed_ms"] * 1000)]),
        ("failed restoration", [admission, request, evidence, dict(restored, isolated=False)]),
    ):
        report = c.evaluate(b, rows[:i] + bad, cases=cases)
        c.require(report["first_failure"] == request["tag"]["request"], "lost first failure")
        refused(name, lambda: c.evaluate(b, rows[:i] + bad, issue=True, cases=cases))
    c.require(c.evaluate(b, rows[:i+1], issue=True, cases=cases) == request and
              c.evaluate(b, rows[:i+5], issue=True, cases=cases) == rows[i+5], "safe pause or fresh admission")
    checked.append("fresh admission after verified restoration")
    return checked


def rehearse(directory, variant):
    cases = recipe_plan()
    directory.mkdir(parents=True)
    reports = []
    c.require(variant is None or variant in set(BASELINES) | c.VARIANTS.keys(), "unknown rehearsal profile")
    for name, p in profiles():
        if variant and name != variant:
            continue
        work = directory / name
        work.mkdir()
        c.write(work / "profile.json", p)
        c.campaign("prepare", work, cases=cases)
        bundle = c.read(work / "frozen.json")
        rows = list(c.model_records(bundle))
        records_to(work / "private.jsonl", rows)
        report = result(work, bundle, cases)
        c.require(report["baseline"] == "simulated" and not report["physical_credit"], "profile stopped")
        independent_load(bundle, rows, report)
        c.write(work / "summary.json", report)
        reports.append(report)
    negative = negatives(cases)
    summary = publish(directory, reports, cases, "simulated")
    c.require(summary["complete"] == (variant is None), "rehearsal did not cover all cases")
    if variant is None:
        absent = [r for r in reports if "85" not in r["proof"]]
        c.require(not publish(None, absent, cases, "simulated")["complete"], "missing case credited")
    c.write(directory / "rehearsal.json", dict(source="model", profiles=len(reports),
                                               physical_credit=False, negatives=negative))
    print(f"{len(reports)} profiles, {sum(x == 'simulated' for x in summary['cases'].values())} of 21 cases rehearsed")


def firmware_inputs(catalog_path, bundles):
    catalog = c.read(catalog_path)
    c.keys(catalog, ("toolchains", "images"), "firmware catalogue")
    tools = catalog["toolchains"]
    c.keys(tools, ("source_revision", "esp_idf", "sdk_config_sha256", "compiler",
                   "linker", "python", "cmake", "ninja", "platformio", "sdk_python",
                   "sdk_dependencies_sha256", "component_sha256"), "toolchain catalogue")
    c.require(all(type(v) is str and v.strip() for v in tools.values()) and
              tools["esp_idf"] == "051e4c4eb20346e043cdd47bc388fde75ff8af63" and
              re.fullmatch(r"[0-9a-f]{40}", tools["source_revision"]) and
              all(HEX.fullmatch(tools[k]) for k in ("sdk_config_sha256", "sdk_dependencies_sha256",
                                                    "component_sha256")), "unverified toolchain")
    c.keys(catalog["images"], set(bundles) | set(CONTROLS), "missing or unknown firmware configuration")
    result = {}
    for name, row in catalog["images"].items():
        c.keys(row, ("path", "sha256", "elf_sha256", "flags"), "firmware entry")
        base = Path(row["path"])
        image, elf = base.with_suffix(".bin"), base.with_suffix(".elf")
        c.require(file_hash(image, 1_048_576) == row["sha256"] and file_hash(elf) == row["elf_sha256"],
                  "changed firmware artifact")
        data = image.read_bytes()
        with elf.open("rb") as stream:
            c.require(data[0] == 0xe9 and stream.read(4) == b"\x7fELF", "firmware format")
        bundle = bundles.get(name)
        if bundle:
            p = bundle["profile"]
            s3 = p["adapter"].startswith("s3-")
            flags = option_flags(p) if "option" in p else baseline_flags(bundle)
            c.require(flags == row["flags"], "firmware feature flags changed")
            c.require((bundle["seal"].encode() in data) == s3, "firmware selection seal")
        else:
            s3 = False
            c.require(row["flags"] == {"default": [], "driver-absent": ["LAN925X_NO_DRIVER=ON"],
                                       "diagnostic": ["LAN925X_EXERCISER=ON"]}[name], "control build flags")
        c.require((b"campaign %s %lu" in data) == s3, "unexpected campaign selector")
        if name == "diagnostic":
            c.require(b"CONFIRM" in data and b"selftest" in data, "missing diagnostic console")
        result[name] = {k: row[k] for k in ("sha256", "elf_sha256", "flags")}
    return tools, result


def baseline_flags(bundle):
    enabled = [t for t in bundle["requests"] if not t.get("blocked")]
    flags = ["LAN925X_EXERCISER=ON", "LAN925X_CAMPAIGN=ON"]
    for selector, flag in (("Launch", "LAN925X_BENCH_FRAME"), ("Extension", "LAN925X_BENCH_FRAME"),
                           ("IrqClock", "LAN925X_ENABLE_IRQ_CLOCK_TEST"), ("Start", "LAN925X_ENABLE_SYNC_START"),
                           ("clock-0920", "LAN925X_ENABLE_CLOCK_CONTROLS"), ("Alias", "LAN925X_ENABLE_UPPER_FIFO_WINDOW")):
        if flag + "=ON" not in flags and any(selector in (t["action"], t["name"]) for t in enabled):
            flags.append(flag + "=ON")
    return flags


def freeze_campaign(directory, catalogue):
    cases = recipe_plan()
    bundles, reports, recipes = {}, [], {}
    for name, p in profiles():
        work = directory / name
        bundle = c.freeze(p, cases)
        c.require(c.encode(c.read(work / "frozen.json")) == c.encode(bundle) and
                  (work / "BoardConfig.h").read_text(encoding="utf-8") == board_header(bundle),
                  "changed rehearsal recipe")
        bundles[name] = bundle
        report = result(work, bundle, cases)
        c.require(report["baseline"] == "simulated" and not report["physical_credit"], "unrehearsed profile")
        reports.append(report)
        recipes[name] = dict(seal=bundle["seal"], procedure_sha256=c.digest(bundle["requests"]),
                             evidence_sha256=file_hash(work / "private.jsonl"),
                             summary_sha256=c.digest(report))
    c.require(publish(None, reports, cases, "simulated")["complete"], "missing campaign case")
    tools, images = firmware_inputs(catalogue, bundles)
    body = dict(format=1, sources=source_inputs(), plan=c.digest(cases), recipes=recipes,
                toolchains=tools, images=images)
    payload = dict(body, seal=c.digest(body))
    c.write(directory / "campaign-bundle.json", payload)
    print(payload["seal"])


def verify_manifest(path, expected, cases):
    m = c.read(path)
    c.keys(m, ("format", "sources", "plan", "recipes", "toolchains", "images", "seal"), "bundle fields")
    c.require(HEX.fullmatch(expected) and m["format"] == 1 and
              m["seal"] == expected == c.digest({k: v for k, v in m.items() if k != "seal"}),
              "changed campaign bundle")
    c.require(m["sources"] == source_inputs() and m["plan"] == c.digest(cases), "changed frozen source or plan")
    return m


def fixture_ref(p):
    fields = ("board", "assembly", "schematic", "order", "marking", "design", "silicon", "package")
    return c.digest({k: p[k] for k in fields})


def binding(directory, manifest, cases):
    p = c.read(directory / "profile.json")
    c.require(p["source"] == "serial" and p["run"] == directory.name, "distinct attended session required")
    bundle = c.freeze(p, cases)
    c.require(c.encode(c.read(directory / "frozen.json")) == c.encode(bundle), "changed attended profile")
    c.require((directory / "BoardConfig.h").read_text(encoding="utf-8") == board_header(bundle),
              "changed private build declaration")
    auth = c.read(directory / "authorization.json")
    c.keys(auth, ("operator", "bundle", "profile_seal", "fixture_ref", "firmware_sha256", "prerequisites"),
           "missing fixture authorization")
    c.require(type(auth["operator"]) is str and auth["operator"].strip() and
              (auth["bundle"], auth["profile_seal"], auth["fixture_ref"]) ==
              (manifest["seal"], bundle["seal"], fixture_ref(p)), "authorization identity mismatch")
    image = directory / "firmware.bin"
    c.require(file_hash(image, 1_048_576) == auth["firmware_sha256"], "changed fixture firmware")
    if p["adapter"].startswith("s3-"):
        data = image.read_bytes()
        c.require(data[0] == 0xe9 and b"campaign %s %lu" in data and bundle["seal"].encode() in data,
                  "firmware belongs to another fixture or image")
    else:
        c.require(auth["firmware_sha256"] == manifest["images"]["driver-absent"]["sha256"],
                  "equipment profile requires the frozen driver-absent image")
    return bundle, auth


def permit_for(auth, bundle, request):
    return dict(bundle=auth["bundle"], operator=auth["operator"], request=c.digest(request),
                actions=bundle["requests"][request["tag"]["request"]-1]["permissions"])


def check_permit(directory, auth, bundle, n, request):
    c.require(c.read(directory / f"permit-{n}.json") == permit_for(auth, bundle, request),
              "missing separate authorization for this action and boot")


def issued_request(directory, auth, bundle, n):
    request = c.read(directory / f"request-{n}.json")
    check_permit(directory, auth, bundle, n, request)
    return request


def check_prerequisites(directory, bundle, auth, manifest, cases):
    local = set(map(int, bundle["cases"]))
    required = {d for case in cases if case["id"] in local for d in case["depends_on"]
                if d in CASES and d not in local}
    c.keys(auth["prerequisites"], [str(d) for d in required], "missing prior case review")
    for n in required:
        session = auth["prerequisites"][str(n)]
        c.require(type(session) is str and re.fullmatch(r"[a-zA-Z0-9_-]+", session)
                  and session != directory.name, "invalid prerequisite session")
        prior = (directory.parent / session).resolve()
        c.require(prior.parent == directory.parent, "invalid prerequisite workspace")
        earlier, permission = binding(prior, manifest, cases)
        c.require(permission["fixture_ref"] == auth["fixture_ref"] and n in earlier["cases"],
                  "prerequisite belongs to another fixture or case")
        reviewed = c.read(prior / "review.json")
        scoped = result(prior, earlier, cases, lambda i: issued_request(prior, permission, earlier, i))
        c.require(reviewed == dict(bundle=manifest["seal"], evidence=c.digest(scoped))
                  and case_passed(scoped, n, "compared"), "unreviewed or incomplete prerequisite")
    return required


def publish_attended(directory, summary, manifest, cases):
    reports = [summary]
    sessions = sorted(directory.parent.iterdir())
    c.require(len(sessions) <= MAX_RECORDS, "too many attended sessions")
    for session in sessions:
        if session == directory or not (session / "review.json").is_file():
            continue
        c.require(session.resolve().parent == directory.parent, "invalid reviewed workspace")
        bundle, auth = binding(session, manifest, cases)
        check_prerequisites(session, bundle, auth, manifest, cases)
        report = result(session, bundle, cases, lambda i: issued_request(session, auth, bundle, i))
        c.require(c.read(session / "review.json") == dict(bundle=manifest["seal"], evidence=c.digest(report)),
                  "changed reviewed records")
        reports.append(report)
    review = directory / "campaign-review"
    review.mkdir()
    publish(review, reports, cases, "compared")


def attend(directory, manifest_path, expected, finish=False, inspect=False):
    cases = recipe_plan()
    manifest_path = manifest_path.resolve()
    manifest = verify_manifest(manifest_path, expected, cases)
    directory = directory.resolve()
    c.require(directory.parent == (manifest_path.parent / "sessions").resolve() and
              re.fullmatch(r"[a-zA-Z0-9_-]+", directory.name), "use a named workspace under bundle sessions")
    bundle, auth = binding(directory, manifest, cases)
    dependencies = check_prerequisites(directory, bundle, auth, manifest, cases)
    c.require(not (directory / "review.json").exists(), "attended profile closed")
    issued = lambda n: issued_request(directory, auth, bundle, n)
    if finish:
        summary = result(directory, bundle, cases, issued)
        c.write(directory / "review.json", dict(bundle=manifest["seal"], evidence=c.digest(summary)))
        # A partial report remains available for review and cannot satisfy prerequisites.
        publish(directory, [summary], [case for case in cases if case["id"] in bundle["cases"]],
                "compared", dependencies)
        publish_attended(directory, summary, manifest, cases)
        c.require(summary["first_failure"] is None, "profile stopped; retain records for independent recovery")
        print("Profile compared; physical review required")
        return
    expected_request = c.evaluate(bundle, checked_records(directory / "private.jsonl"), issue=True,
                                  issued=issued, cases=cases)
    n = expected_request["tag"]["request"]
    path = directory / f"request-{n}.json"
    c.require(not path.exists(), "issued request is still unresolved; never repeat it")
    if inspect:
        print(c.encode(dict(file=f"permit-{n}.json", authorization=permit_for(auth, bundle, expected_request))))
        return
    check_permit(directory, auth, bundle, n, expected_request)
    c.write(path, expected_request)
    print(c.encode(expected_request))
