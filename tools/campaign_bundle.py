"""Freeze campaign inputs and review file-only rehearsals and attended records."""
from hashlib import sha256
from itertools import chain
from os import walk
from pathlib import Path
import re
import campaign as c
from campaign_firmware import board_header, option_flags


CASES = range(65, 86)
HEX = re.compile(r"[0-9a-f]{64}")
BASELINES = {f"compat-{part}-{mhz}": (part, mhz * 1_000_000, 4, 100)
             for part in (9252, 9253, 9254) for mhz in (20, 40)}
BASELINES.update({"compat-9254-40-sync0-ack": (9254, 40_000_000, 4, 0),
                  "compat-9254-20-sync1-timed": (9254, 20_000_000, 64, 100),
                  "compat-9254-40-sync1-ack": (9254, 40_000_000, 64, 0)})
CONTROL_FLAGS = {"default": [], "driver-absent": ["LAN925X_NO_DRIVER=ON"],
                 "diagnostic": ["LAN925X_EXERCISER=ON"]}
CONTROLS = tuple(CONTROL_FLAGS)
MAX_FILE = 64_000_000
MAX_RECORDS = 4096
PROVENANCE = ("sdk_config_sha256", "sdk_dependencies_sha256", "component_sha256")
REPORTS = {"campaign-summary.json", "trial-inventory.json", "rehearsal.json",
           *(f"case-{n}.json" for n in CASES)}


def file_hash(path, maximum=MAX_FILE):
    digest = sha256()
    size = 0
    with path.open("rb") as stream:
        while chunk := stream.read(min(65536, maximum - size + 1)):
            size += len(chunk)
            c.require(size <= maximum, "oversized frozen input")
            digest.update(chunk)
    c.require(size > 0, "empty frozen input")
    return digest.hexdigest()


def recipe_plan():
    cases = c.plan()["cases"]
    c.require([case["id"] for case in cases] == list(CASES), "incomplete case plan")
    c.require(all(d < case["id"] for case in cases for d in case["depends_on"]), "dependency order")
    return [{k: v for k, v in case.items() if k != "status"} for case in cases]


def profiles():
    for name, (part, hz, route, pulse) in BASELINES.items():
        profile = c.sample_profile(part, hz)
        image = bytearray.fromhex(profile["image"])
        image[3:5] = bytes((route, pulse))
        image[14] = c.image_crc(image)
        yield name, dict(profile, image=image.hex())
    for name in c.VARIANTS:
        yield name, c.optional_profile(name)


def source_inputs():
    roots = ("src", "include", "cmake", "tools", "scripts", "tests", "examples")
    extensions = {".cpp", ".h", ".py", ".cmake", ".txt", ".json", ".ini", ".cmd", ".md",
                  ".defaults", ".yml"}
    explicit = (".gitattributes", "START_HERE.md", "docs/README.md",
                "CMakeLists.txt", "library.json", "idf_component.yml", "AGENTS.md", "README.md",
                "CHANGELOG.md", "LICENSE", "CONTRIBUTING.md", "docs/architecture.md",
                "docs/decisions.md", "docs/campaign-baseline.md", "docs/campaign-rehearsal.md",
                "docs/hardware.md", "docs/spi.md", "docs/prompts/README.md", "docs/verification.md",
                "docs/reference/boards.md", "docs/reference/README.md", ".github/workflows/ci.yml",
                "docs/prompts/COMMON.md", "docs/prompts/COVERAGE.md", "docs/prompts/SEQUENCE.json",
                "docs/reference/chip-inventory.json", "docs/reference/sources.json",
                "docs/reports/prompt_64.md", "docs/reports/prompt_86.md", "docs/reports/prompt_87.md",
                "docs/reports/prompt_88.md", "docs/reports/prompt_89.md", "docs/reports/prompt_90.md",
                "docs/reports/prompt_91.md", "docs/reports/prompt_92.md")
    paths = {c.ROOT / name for name in explicit}
    for directory in roots:
        for parent, subdirs, files in walk(c.ROOT / directory):
            subdirs[:] = [name for name in subdirs
                          if not name.startswith((".", "build", "managed_components", "__pycache__"))]
            paths.update(Path(parent, name) for name in files if Path(name).suffix in extensions)
    paths.update((c.ROOT / "docs/prompts").glob("[0-9]*_*.md"))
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


def case_passed(summary, number, outcome):
    source = {"simulated": "model", "compared": "serial"}[outcome]
    proof = summary["proof"].get(str(number))
    rows = [r for r in summary["rows"] if r["case"] == number]
    if not (summary["source"] == source and proof and outcome in proof["results"]):
        return False
    if number == 74:
        return summary["baseline"] == outcome
    return any(r["status"] == outcome for r in rows) and all(
        (r["status"] == outcome and r.get("evidence")) or
        (r["optional"] and r["request"] in proof["exclusions"] and
         r["status"] in ("unsupported", "unknown", "pulse-mode", "pin-route",
                         "not-fitted", "not-authorized", "unavailable", "denied"))
        for r in rows)


def reports_for(summaries, cases, outcome, reviewed_dependencies=()):
    """Derive public rows from evaluator results. Private workspace paths stay local."""
    events = {}
    for case in cases:
        n = case["id"]
        rows = []
        for report in summaries:
            if str(n) not in report["proof"]:
                continue
            row = {k: report[k] for k in ("profile_ref", "build_ref", "image_ref", "seal", "source",
                                           "limits", "part", "pdi", "hz")}
            row.update(passed=case_passed(report, n, outcome), proof=report["proof"][str(n)],
                       trials=[r for r in report["rows"] if r["case"] == n])
            if n == 74:
                # This is a derived profile record. Never assemble its prerequisites
                # from separate boards, builds or capture sessions.
                prior = [d for d in case["depends_on"] if d in CASES]
                row["passed"] &= all(case_passed(report, d, outcome) for d in prior)
                row.update(consumer_qualification=report["consumer_qualification"],
                           open_conflicts=report["open_conflicts"],
                           evidence_by_case={str(d): c.digest([r for r in report["rows"] if r["case"] == d])
                                             for d in prior},
                           measured_hz=[r["metrics"]["measured_hz"] for r in report["rows"]
                                        if r["case"] == 66 and r["status"] == outcome and
                                        "measured_hz" in r.get("metrics", {})])
            rows.append(row)
        dependencies = [d for d in case["depends_on"] if d in CASES]
        status = ("dependency" if any(d not in reviewed_dependencies and
                                     events.get(str(d), {}).get("status") != outcome for d in dependencies)
                  else outcome if any(r["passed"] for r in rows)
                  else "blocked" if rows else "missing")
        events[str(n)] = dict(case=n, output=case["output"], dependencies=dependencies,
                              status=status, physical_credit=False, profiles=rows)
    summary = dict(source="model" if outcome == "simulated" else "serial-review",
                   physical_credit=False,
                   complete=set(events) == set(map(str, CASES)) and
                   all(row["status"] == outcome for row in events.values()),
                   cases={n: row["status"] for n, row in events.items()})
    return {**{f"case-{n}.json": value for n, value in events.items()}, "campaign-summary.json": summary}


def publish(directory, summaries, cases, outcome, reviewed_dependencies=(), *, writer=c.write):
    reports = reports_for(summaries, cases, outcome, reviewed_dependencies)
    if directory is not None:
        for name, value in reports.items():
            writer(directory / name, value)
    return reports["campaign-summary.json"]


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
    wrong_setup = dict(rows[0]["setup"], silicon=p["silicon"] + 1)
    refused("unrecognized observed silicon",
            lambda: c.evaluate(b, [dict(rows[0], setup=wrong_setup)], issue=True, cases=cases))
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


def trial_inventory(name, bundle, rows, report):
    p = bundle["profile"]
    header = board_header(bundle)
    slots = []
    if "campaignTrials[]{" in header:
        slots = header.split("campaignTrials[]{", 1)[1].split("};", 1)[0].strip().splitlines()
        c.require(len(slots) == len(bundle["requests"]), "missing selector slot")
    results = iter(r["observation"] for r in rows if r["event"] == "result")
    for trial, row in zip(bundle["requests"], report["rows"], strict=True):
        c.require(row["status"] == trial.get("blocked", "simulated"), "unexercised trial")
        path = "excluded" if trial.get("blocked") else "target" if trial["send"] else "equipment"
        selector = "{},"
        if path == "target":
            args = "".join(f", {value}" for value in trial["args"])
            selector = f'{{bringup::Action::{trial["action"]}{args}}},'
            c.require(slots, "target trial without firmware")
        if slots:
            c.require(slots[trial["request"]-1].strip() == selector, "wrong selector or equipment path")
        if path != "excluded":
            # Prove this specific comparator requires independent evidence.
            incomplete = next(results).copy()
            del incomplete[next(iter(incomplete))]
            try:
                c.compare_capture(p, trial, incomplete)
            except ValueError:
                pass
            else:
                raise ValueError(f"{name} {trial['name']} accepted a missing observation")
        yield dict(profile=name, case=trial["case"], request=trial["request"],
                   trial=trial["name"], action=trial["action"], status=row["status"],
                   attended_path=path, evidence=row.get("evidence"))


def rehearsal_record(cases, count):
    return dict(source="model", profiles=count, physical_credit=False, negatives=negatives(cases))


def rehearse(directory, variant):
    cases = recipe_plan()
    directory.mkdir(parents=True)
    reports = []
    inventory = []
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
        report = c.evaluate(bundle, checked_records(work / "private.jsonl"), cases=cases)
        c.require(report["baseline"] == "simulated" and not report["physical_credit"], "profile stopped")
        independent_load(bundle, rows, report)
        inventory.extend(trial_inventory(name, bundle, rows, report))
        c.write(work / "summary.json", report)
        reports.append(report)
    summary = publish(directory, reports, cases, "simulated")
    c.require(summary["complete"] == (variant is None), "rehearsal did not cover all cases")
    if variant is None:
        absent = [r for r in reports if "85" not in r["proof"]]
        c.require(not publish(None, absent, cases, "simulated")["complete"], "missing case credited")
    c.write(directory / "rehearsal.json", rehearsal_record(cases, len(reports)))
    c.write(directory / "trial-inventory.json", inventory)
    print(f"{len(reports)} profiles, {sum(x == 'simulated' for x in summary['cases'].values())} of 21 cases rehearsed")


def check_tools(tools):
    c.keys(tools, ("source_revision", "esp_idf", "sdk_config_sha256", "compiler",
                   "linker", "python", "cmake", "ninja", "platformio", "sdk_python",
                   "sdk_dependencies_sha256", "component_sha256"), "toolchain catalogue")
    c.require(all(type(v) is str and v.strip() for v in tools.values()) and
              tools["esp_idf"] == "051e4c4eb20346e043cdd47bc388fde75ff8af63" and
              re.fullmatch(r"[0-9a-f]{40}", tools["source_revision"]) and
              all(HEX.fullmatch(tools[k]) for k in PROVENANCE), "unverified toolchain")


def image_pair(base, flags, expected=None):
    image, elf = base.with_suffix(".bin"), base.with_suffix(".elf")
    record = dict(sha256=file_hash(image, 1_048_576), elf_sha256=file_hash(elf), flags=flags)
    if expected is not None:
        c.require(record == expected, "changed firmware artifact")
    data = image.read_bytes()
    with elf.open("rb") as stream:
        c.require(data[0] == 0xe9 and stream.read(4) == b"\x7fELF", "firmware format")
    # The pinned S3 builder embeds the ELF hash in the application descriptor.
    c.require(data[32:36] == bytes.fromhex("3254cdab") and data[176:208].hex() == record["elf_sha256"],
              "application and ELF do not match")
    return data, record


def firmware_inputs(catalog_path, bundles, cases, *, synthetic=False):
    catalog = c.read(catalog_path)
    fields = ("toolchains", "images", "fixtures", "provenance")
    if isinstance(catalog, dict) and catalog.get("fixtures"):
        fields += ("fixture_scope",)
    c.keys(catalog, fields, "firmware catalogue")
    c.require(type(catalog["fixtures"]) is list and len(catalog["fixtures"]) <= MAX_RECORDS,
              "invalid fixture catalogue")
    if catalog["fixtures"]:
        # Omitting a command-line switch must never turn a synthetic catalogue
        # into authority for attended admission.
        c.require(catalog["fixture_scope"] == ("synthetic" if synthetic else "attended"),
                  "fixture scope conflicts with freeze mode")
    else:
        c.require(not synthetic, "synthetic freeze requires a verified fixture")
    tools = catalog["toolchains"]
    check_tools(tools)
    paths = catalog["provenance"]
    c.keys(paths, PROVENANCE, "firmware provenance catalogue")
    provenance = {key: file_hash(catalog_path.parent / paths[key]) for key in PROVENANCE}
    c.require(all(digest == tools[key] for key, digest in provenance.items()), "changed firmware provenance")
    c.keys(catalog["images"], set(bundles) | set(CONTROLS), "missing or unknown firmware configuration")

    def checked_image(row):
        c.keys(row, ("path", "sha256", "elf_sha256", "flags"), "firmware entry")
        return image_pair(catalog_path.parent / row["path"], row["flags"],
                          {k: row[k] for k in ("sha256", "elf_sha256", "flags")})

    result = {}
    for name, row in catalog["images"].items():
        data, result[name] = checked_image(row)
        bundle = bundles.get(name)
        if bundle:
            p = bundle["profile"]
            s3 = p["adapter"].startswith("s3-")
            flags = option_flags(p) if "option" in p else baseline_flags(bundle)
            c.require(flags == row["flags"], "firmware feature flags changed")
            c.require((bundle["seal"].encode() in data) == s3, "firmware selection seal")
        else:
            s3 = False
            c.require(row["flags"] == CONTROL_FLAGS[name], "control build flags")
        c.require((b"campaign %s %lu" in data) == s3, "unexpected campaign selector")
        if name == "diagnostic":
            c.require(b"CONFIRM" in data and b"selftest" in data, "missing diagnostic console")
        elif not s3:
            c.require(b"Offline. No host probe." in data and b"CONFIRM" not in data, "expected inert firmware")
    fixtures, receipts = {}, {}
    for row in catalog["fixtures"]:
        from campaign_fixture import verified_fixture_inputs
        c.keys(row, ("workspace", "image"), "fixture entry")
        workspace = (catalog_path.parent / row["workspace"]).resolve()
        bundle = prepared(workspace, cases)
        p = bundle["profile"]
        # Older serial worksheets are replay inputs. They carry no evidence of
        # the private wiring or the SDK build required for a new freeze.
        c.require(p["source"] == "serial" and "fixture_declaration_sha256" in p
                  and bundle["seal"] not in fixtures, "invalid fixture declaration")
        binary, image = checked_image(row["image"])
        verified, receipt = verified_fixture_inputs(workspace, bundle, tools)
        c.require(verified == image, "unverified fixture catalogue entry")
        if p["adapter"].startswith("s3-"):
            flags = option_flags(p) if "option" in p else baseline_flags(bundle)
            c.require(image["flags"] == flags and b"campaign %s %lu" in binary
                      and bundle["seal"].encode() in binary, "changed fixture image or flags")
        else:
            c.require(image == result["driver-absent"], "equipment profile requires the driver-absent image")
        fixtures[bundle["seal"]] = image
        receipts[bundle["seal"]] = receipt
    return tools, result, fixtures, provenance, receipts


def baseline_flags(bundle):
    enabled = [t for t in bundle["requests"] if not t.get("blocked")]
    flags = ["LAN925X_EXERCISER=ON", "LAN925X_CAMPAIGN=ON"]
    for selector, flag in (("Launch", "LAN925X_BENCH_FRAME"), ("Extension", "LAN925X_BENCH_FRAME"),
                           ("IrqClock", "LAN925X_ENABLE_IRQ_CLOCK_TEST"), ("Start", "LAN925X_ENABLE_SYNC_START"),
                           ("clock-0920", "LAN925X_ENABLE_CLOCK_CONTROLS"), ("Alias", "LAN925X_ENABLE_UPPER_FIFO_WINDOW")):
        if flag + "=ON" not in flags and any(selector in (t["action"], t["name"]) for t in enabled):
            flags.append(flag + "=ON")
    return flags


def check_reports(directory, outputs):
    c.keys(outputs, REPORTS, "missing rehearsal report")
    fingerprints = {}
    for name, value in outputs.items():
        path = directory / name
        c.require(c.encode(c.read(path)) == c.encode(value), f"changed rehearsal report {name}")
        fingerprints[name] = file_hash(path)
    return fingerprints


def bundle_inputs(directory, catalogue, *, synthetic=False):
    cases = recipe_plan()
    bundles, reports, recipes, inventory = {}, [], {}, []
    for name, p in profiles():
        work = directory / name
        bundle = c.freeze(p, cases)
        c.require(c.encode(prepared(work, cases)) == c.encode(bundle),
                  "changed rehearsal recipe")
        bundles[name] = bundle
        rows = list(checked_records(work / "private.jsonl"))
        report = c.evaluate(bundle, rows, cases=cases)
        independent_load(bundle, rows, report)
        c.require(report["baseline"] == "simulated" and not report["physical_credit"]
                  and c.encode(c.read(work / "summary.json")) == c.encode(report), "unrehearsed or changed profile")
        inventory.extend(trial_inventory(name, bundle, rows, report))
        reports.append(report)
        recipes[name] = dict(seal=bundle["seal"], procedure_sha256=c.digest(bundle["requests"]),
                             worksheet_sha256=file_hash(work / "worksheet.jsonl"),
                             evidence_sha256=file_hash(work / "private.jsonl"),
                             summary_sha256=c.digest(report))
    outputs = reports_for(reports, cases, "simulated")
    c.require(outputs["campaign-summary.json"]["complete"], "missing campaign case")
    outputs["trial-inventory.json"] = inventory
    outputs["rehearsal.json"] = rehearsal_record(cases, len(reports))
    fingerprints = check_reports(directory, outputs)
    tools, images, fixtures, provenance, receipts = firmware_inputs(catalogue, bundles, cases, synthetic=synthetic)
    body = dict(format=3, sources=source_inputs(), plan=c.digest(cases), recipes=recipes, reports=fingerprints,
                toolchains=tools, images=images, fixtures=fixtures, provenance=provenance, fixture_receipts=receipts)
    if synthetic:
        body["synthetic"] = True
    return body


def freeze_campaign(directory, catalogue, *, synthetic=False):
    body = bundle_inputs(directory, catalogue, synthetic=synthetic)
    payload = dict(body, seal=c.digest(body))
    c.write(directory / "campaign-bundle.json", payload)
    print(payload["seal"])


def verify_manifest(path, expected, cases):
    m = c.read(path)
    fields = ("format", "sources", "plan", "recipes", "reports", "toolchains", "images", "fixtures", "seal",
              "provenance", "fixture_receipts")
    if isinstance(m, dict) and "synthetic" in m:
        fields += ("synthetic",)
        c.require(m["synthetic"] is True, "invalid synthetic bundle marker")
    c.keys(m, fields, "bundle fields")
    c.require(HEX.fullmatch(expected) and m["format"] == 3 and
              m["seal"] == expected == c.digest({k: v for k, v in m.items() if k != "seal"}),
              "changed campaign bundle")
    c.require(m["sources"] == source_inputs() and m["plan"] == c.digest(cases), "changed frozen source or plan")
    names = set(BASELINES) | c.VARIANTS.keys()
    c.keys(m["recipes"], names, "incomplete rehearsal recipes")
    c.keys(m["images"], names | set(CONTROLS), "incomplete firmware matrix")
    check_tools(m["toolchains"])
    c.keys(m["provenance"], PROVENANCE, "incomplete firmware provenance")
    c.require(all(m["provenance"][key] == m["toolchains"][key] for key in PROVENANCE),
              "changed firmware provenance")
    for row in m["recipes"].values():
        c.keys(row, ("seal", "procedure_sha256", "worksheet_sha256", "evidence_sha256", "summary_sha256"),
               "incomplete recipe")
        c.require(all(HEX.fullmatch(v) for v in row.values()), "invalid recipe fingerprint")
    c.require(type(m["fixtures"]) is dict and all(HEX.fullmatch(k) for k in m["fixtures"]),
              "invalid fixture catalogue")
    c.keys(m["fixture_receipts"], m["fixtures"], "missing fixture receipt")
    c.require(all(HEX.fullmatch(value) for value in m["fixture_receipts"].values()), "invalid fixture receipt")
    for image in (*m["images"].values(), *m["fixtures"].values()):
        c.keys(image, ("flags", "sha256", "elf_sha256"), "incomplete image binding")
        c.require(HEX.fullmatch(image["sha256"]) and HEX.fullmatch(image["elf_sha256"])
                  and type(image["flags"]) is list, "invalid image binding")
    c.keys(m["reports"], REPORTS, "incomplete rehearsal reports")
    for name, fingerprint in m["reports"].items():
        c.require(file_hash(path.parent / name) == fingerprint, "changed rehearsal reports")
    return m


def verify_campaign(directory, catalogue, expected):
    manifest = verify_manifest(directory / "campaign-bundle.json", expected, recipe_plan())
    body = bundle_inputs(directory, catalogue, synthetic=manifest.get("synthetic", False))
    c.require(c.digest(body) == expected, "changed frozen rehearsal inputs")
    print(expected)


def fixture_ref(p):
    fields = ("board", "assembly", "schematic", "order", "marking", "design", "silicon", "package")
    return c.digest({k: p[k] for k in fields})


def prepared(directory, cases):
    p = c.read(directory / "profile.json")
    declared = "fixture_declaration_sha256" in p
    if declared:
        from campaign_fixture import declared_profile
        c.require(c.encode(p) == c.encode(declared_profile(directory)), "changed fixture declaration")
    bundle = c.freeze(p, cases)
    c.require(c.encode(c.read(directory / "frozen.json")) == c.encode(bundle), "changed attended profile")
    if declared:
        c.require(c.read(directory / "authorization-template.json") == c.authorization_template(bundle),
                  "changed blank authorization template")
    c.require((directory / "BoardConfig.h").read_text(encoding="utf-8") == board_header(bundle),
              "changed private build declaration")
    flags = option_flags(p) if "option" in p else baseline_flags(bundle)
    c.require((directory / "build-flags.txt").read_text(encoding="utf-8").splitlines() == flags,
              "changed firmware switches")
    template = checked_records(directory / "worksheet.jsonl")
    c.require(all(c.encode(a) == c.encode(b) for a, b in zip(template, c.forms(bundle), strict=True)),
              "changed worksheet")
    return bundle


def session_authorization(directory, manifest, bundle):
    p = bundle["profile"]
    c.require(p["source"] == "serial" and p["run"] == directory.name, "distinct attended session required")
    auth = c.read(directory / "authorization.json")
    c.keys(auth, ("operator", "bundle", "profile_seal", "fixture_ref", "firmware_sha256", "prerequisites"),
           "missing fixture authorization")
    c.require(type(auth["operator"]) is str and auth["operator"].strip() and
              (auth["bundle"], auth["profile_seal"], auth["fixture_ref"]) ==
              (manifest["seal"], bundle["seal"], fixture_ref(p)), "authorization identity mismatch")
    return auth


def binding(directory, manifest, cases):
    from campaign_fixture import verified_fixture_inputs

    bundle = prepared(directory, cases)
    auth = session_authorization(directory, manifest, bundle)
    p = bundle["profile"]
    image = manifest["fixtures"].get(bundle["seal"])
    c.require(image is not None, "fixture image is outside the reviewed bundle")
    # Legacy worksheets are replay inputs only. Every attended path, including
    # manual file issuance and prerequisite review, needs the compile receipt.
    verified, receipt = verified_fixture_inputs(directory, bundle, manifest["toolchains"])
    c.require(verified == image, "unverified fixture image")
    c.require(receipt == manifest["fixture_receipts"][bundle["seal"]], "changed frozen fixture receipt")
    flags = option_flags(p) if "option" in p else baseline_flags(bundle)
    if p["adapter"].startswith("s3-"):
        c.require(image["flags"] == flags, "fixture feature mismatch")
    else:
        c.require(image == manifest["images"]["driver-absent"], "wrong external fixture image")
    binary = directory / "firmware.bin"
    c.require(file_hash(binary, 1_048_576) == image["sha256"]
              == auth["firmware_sha256"], "changed fixture firmware")
    data = binary.read_bytes()
    c.require(data[176:208].hex() == image["elf_sha256"] and
              (bundle["seal"].encode() in data) == p["adapter"].startswith("s3-"),
              "wrong fixture build or selector")
    return bundle, auth


def permit_for(auth, bundle, request, prefix):
    n = request["tag"]["request"]
    actions = bundle["requests"][n-1]["permissions"]
    if request.get("workflow") == "operator":
        from campaign_equipment import contract
        # Include separate equipment drives such as an external host frame.
        actions = list(dict.fromkeys([*actions, *contract(bundle, n)["actions"]]))
    return dict(bundle=auth["bundle"], operator=auth["operator"], request=c.digest(request),
                through_admission=prefix, actions=actions)


def check_permit(directory, auth, bundle, n, request, prefix):
    expected = permit_for(auth, bundle, request, prefix)
    c.require(c.read(directory / f"permit-{n}.json") == expected,
              "missing separate authorization for this admission, action and boot")
    if request.get("workflow") == "operator":
        from campaign_operator import check_decision
        return check_decision(directory, auth, request, expected)
    c.require(not (directory / f"operator-decision-{n}.json").exists(), "missing operator binding")


def attended_result(directory, bundle, auth, cases, *, issue=False, pending=(), offline=False):
    # Bind approval to the exact saved state and all prior recovery evidence,
    # even when an edited admission would independently meet the limits.
    c.require(not (offline and issue), "offline comparison cannot issue")
    prefix = sha256()
    admission = None
    guided = False

    def records():
        nonlocal admission
        for row in chain(checked_records(directory / "private.jsonl"), pending):
            prefix.update((c.encode(row) + "\n").encode())
            if isinstance(row, dict) and row.get("event") == "admit":
                admission = prefix.hexdigest()
            yield row

    def issued(n):
        nonlocal guided
        request = c.read(directory / f"request-{n}.json")
        if request.get("workflow") == "operator":
            guided = True
        c.require(not guided or request.get("workflow") == "operator", "missing operator approval")
        if not offline:
            check_permit(directory, auth, bundle, n, request, admission)
        elif ("workflow" in request or request.get("acquisition") == "equipment"
              or (directory / f"permit-{n}.json").exists()):
            # A portable console-only replay may lack permits. Never ignore
            # a retained permit if an acquisition marker has been stripped.
            try:
                approval = c.read(directory / "authorization.json")
                c.require(approval["profile_seal"] == bundle["seal"]
                          and approval["fixture_ref"] == fixture_ref(bundle["profile"])
                          and type(approval["operator"]) is str and approval["operator"].strip(),
                          "wrong equipment authorization")
                check_permit(directory, approval, bundle, n, request, admission)
            except OSError as error:
                raise ValueError("unavailable equipment approval") from error
        return request

    report = c.evaluate(bundle, records(), issue=issue, issued=issued, cases=cases, capture_directory=directory)
    if guided and not issue and report["first_failure"] is None:
        # Earlier reviews are pinned by the following approval. Bind the
        # final review to the session report that prerequisite checks replay.
        last = next(r["request"] for r in reversed(report["rows"]) if r["status"] == "compared")
        review = directory / f"operator-review-{last}.json"
        if review.is_file():
            report["boundary_review"] = c.digest(c.read(review))
    return report, admission


def prerequisite_cases(bundle, cases):
    local = set(map(int, bundle["cases"]))
    return {d for case in cases if case["id"] in local for d in case["depends_on"]
            if d in CASES and d not in local}


def prerequisite_directory(directory, session):
    c.require(type(session) is str and re.fullmatch(r"[a-zA-Z0-9_-]+", session)
              and session != directory.name, "invalid prerequisite session")
    prior = (directory.parent / session).resolve()
    c.require(prior.parent == directory.parent, "invalid prerequisite workspace")
    return prior


def check_prerequisites(directory, bundle, auth, manifest, cases):
    required = prerequisite_cases(bundle, cases)
    c.keys(auth["prerequisites"], [str(d) for d in required], "missing prior case review")
    for n in required:
        prior = prerequisite_directory(directory, auth["prerequisites"][str(n)])
        earlier, permission = binding(prior, manifest, cases)
        c.require(permission["fixture_ref"] == auth["fixture_ref"] and n in earlier["cases"],
                  "prerequisite belongs to another fixture or case")
        reviewed = c.read(prior / "review.json")
        scoped, _ = attended_result(prior, earlier, permission, cases)
        c.require(reviewed == dict(bundle=manifest["seal"], evidence=c.digest(scoped))
                  and scoped["first_failure"] is None and case_passed(scoped, n, "compared"),
                  "unreviewed or incomplete prerequisite")
        signoff = c.read(prior / f"case-{n}-review.json")
        c.keys(signoff, ("bundle", "evidence", "reviewer"), "invalid prior case review")
        c.require(type(signoff["reviewer"]) is str, "invalid reviewer")
        reviewer = signoff["reviewer"].strip().casefold()
        c.require(reviewer and reviewer not in (permission["operator"].strip().casefold(),
                                                auth["operator"].strip().casefold())
                  and signoff["bundle"] == manifest["seal"] and signoff["evidence"] == c.digest(scoped),
                  "missing independent prerequisite signoff")
    return required


def atomic_report(path, value):
    temporary = path.with_suffix(".json.tmp")
    temporary.unlink(missing_ok=True)
    c.write(temporary, value, durable=True)
    temporary.replace(path)


def verify_report(path, value):
    try:
        matches = c.encode(c.read(path)) == c.encode(value)
    except (OSError, ValueError, RecursionError) as error:
        raise ValueError(f"unreadable report {path.name}") from error
    c.require(matches, f"changed report {path.name}")


def retain_report(path, value):
    if path.exists():
        verify_report(path, value)
    else:
        atomic_report(path, value)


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
        report, _ = attended_result(session, bundle, auth, cases)
        c.require(c.read(session / "review.json") == dict(bundle=manifest["seal"], evidence=c.digest(report)),
                  "changed reviewed records")
        reports.append(report)
    review = directory / "campaign-review"
    # Until the claim is released, the aggregate is a draft. It may be
    # damaged or miss a session closed since the last attempt.
    review.mkdir(exist_ok=True)
    publish(review, reports, cases, "compared", writer=atomic_report)


def guided_session(directory):
    return any(directory.glob("operator-*-*.json"))


def check_paused(directory, number, boundary=None):
    pause = directory / f"operator-pause-{number}.json"
    resume = directory / f"operator-resume-{number}.json"
    if pause.exists() or resume.exists():
        c.require(pause.is_file() and resume.is_file() and c.encode(c.read(resume)) == c.encode(c.read(pause)),
                  "operator workflow is paused")
        if boundary is not None:
            c.require(c.encode(c.read(resume)) == c.encode(boundary), "stale resumed boundary")


def issue_request(directory, bundle, auth, claim, owner, request, prefix):
    n = request["tag"]["request"]
    check_paused(directory, n)
    c.require(request.get("workflow") == "operator" or not guided_session(directory),
              "request belongs to the guided workflow")
    path = directory / f"request-{n}.json"
    c.require(not path.exists(), "issued request is still unresolved; never repeat it")
    c.require((n == 1) != claim.exists(), "inconsistent fixture claim or missing request history")
    if claim.exists():
        c.require(c.read(claim) == owner, "fixture has another open or uncertain session")
    if request.get("transport") != "serial":
        c.require(not (directory / f"transport-{n}.jsonl").exists(), "serial attempt requires independent review")
    check_permit(directory, auth, bundle, n, request, prefix)
    claim.parent.mkdir(exist_ok=True)
    # A failed write leaves the fixture closed to every other session.
    if n == 1:
        c.write(claim, owner, durable=True)
    c.write(path, request, durable=True)


def session_paths(directory, manifest_path, expected):
    cases = recipe_plan()
    manifest_path = manifest_path.resolve()
    manifest = verify_manifest(manifest_path, expected, cases)
    c.require(not manifest.get("synthetic"), "synthetic bundle cannot authorize attended work")
    directory = directory.resolve()
    c.require(directory.parent == (manifest_path.parent / "sessions").resolve() and
              re.fullmatch(r"[a-zA-Z0-9_-]+", directory.name), "use a named workspace under bundle sessions")
    return directory, manifest, cases


def fixture_claim(directory, bundle, auth):
    claim = directory.parent / ".fixture-claims" / (auth["fixture_ref"] + ".json")
    owner = dict(bundle=auth["bundle"], session=directory.name, profile_seal=bundle["seal"])
    if claim.exists():
        c.require(c.read(claim) == owner, "fixture has another open or uncertain session")
    return claim, owner


def fixture_released(directory, bundle, auth):
    """Closed sessions only. review.json precedes the release, so a claim of
    another session can exist only after it."""
    claim = directory.parent / ".fixture-claims" / (auth["fixture_ref"] + ".json")
    if not claim.exists():
        return True
    held = c.read(claim)
    c.require(type(held) is dict and held.keys() == {"bundle", "session", "profile_seal"} and
              all(type(value) is str for value in held.values()), "invalid fixture claim")
    if held["session"] != directory.name:
        return True
    fixture_claim(directory, bundle, auth)
    return False


def attend(directory, manifest_path, expected, finish=False, inspect=False, *, endpoint=None, equipment=False):
    directory, manifest, cases = session_paths(directory, manifest_path, expected)
    bundle, auth = binding(directory, manifest, cases)
    dependencies = check_prerequisites(directory, bundle, auth, manifest, cases)
    review = directory / "review.json"
    closed = review.exists()
    c.require(not closed or (finish and endpoint is None), "attended profile closed")
    claim, owner = fixture_claim(directory, bundle, auth)
    guided = guided_session(directory)
    if guided:
        c.require(finish, "continue through the guided operator workflow")
        from campaign_operator import Workflow
        Workflow(directory, bundle, auth, cases).run("finish")
    if endpoint is not None:
        from campaign_transport import serial_trial
        c.require("fixture_declaration_sha256" in bundle["profile"], "serial requires a verified fixture declaration")
        serial_trial(directory, bundle, auth, cases, claim, owner, endpoint, equipment=equipment)
        print("Serial capture retained for independent comparison")
        return
    if finish:
        c.require(claim.exists(), "missing fixture claim")
        summary, _ = attended_result(directory, bundle, auth, cases)
        # A partial report remains available for review and cannot satisfy prerequisites.
        publish(directory, [summary], [case for case in cases if case["id"] in bundle["cases"]],
                "compared", dependencies, writer=verify_report if closed else retain_report)
        marker = dict(bundle=manifest["seal"], evidence=c.digest(summary))
        if closed:
            verify_report(review, marker)
        publish_attended(directory, summary, manifest, cases)
        retain_report(review, marker)
        c.require(summary["first_failure"] is None, "profile stopped; retain records for independent recovery")
        c.require(c.read(claim) == owner, "fixture claim changed before release")
        # The first check ran before the publication, which can take a while.
        c.require(not guided or not (directory / "serial-stop").exists(), "operator stop requested")
        claim.unlink()
        print("Profile compared; physical review required")
        return
    expected_request, prefix = attended_result(directory, bundle, auth, cases, issue=True)
    if equipment:
        expected_request["acquisition"] = "equipment"
    n = expected_request["tag"]["request"]
    path = directory / f"request-{n}.json"
    c.require(not path.exists(), "issued request is still unresolved; never repeat it")
    c.require((n == 1) != claim.exists(), "inconsistent fixture claim or missing request history")
    if inspect:
        print(c.encode(dict(file=f"permit-{n}.json",
                            authorization=permit_for(auth, bundle, expected_request, prefix))))
        return
    issue_request(directory, bundle, auth, claim, owner, expected_request, prefix)
    print(c.encode(expected_request))
