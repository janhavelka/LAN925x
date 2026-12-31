#!/usr/bin/env python3
"""Prepare and compile private campaign fixture declarations without a device."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

import campaign as c
import campaign_bundle as cb
from campaign_firmware import option_flags
from campaign_options import digital_pads


DECLARATION = "fixture-declaration.json"
CONTROLS = cb.CONTROL_FLAGS
APP = c.ROOT / "examples/esp_idf_bringup"
DIAGNOSTIC_BOARD = c.ROOT / "tests/boards/exerciser.h"
FIRMWARE = "lan925x_bringup"
SDK_REVISION = "051e4c4eb20346e043cdd47bc388fde75ff8af63"
TOOL_VERSIONS = {"cmake": "4.0.3", "ninja": "1.12.1", "xtensa-esp32s3-elf-g++": "15.2.0",
                 "xtensa-esp32s3-elf-ld": "2.45"}


def fixed_pads(name, profile):
    """Package pins, independent of the connector and controller numbering.

    DS00001909A tables 3-1/3-2 and DS00003421B/DS00003422B table 3-1.
    Board-level clock and bus groups still require the independent pin map.
    """
    part = profile["part"]
    wide = part == 9254
    if profile["pdi"] == 4:
        return dict(zip(("io0", "io1", "io2", "io3", "outvalid"), digital_pads(part)))
    if profile["adapter"] == "equipment":
        return {"reset": 11, "signal-detect-a": 9, "signal-detect-b": 10,
                **({"mii-rxclk": 49 if wide else 36, "refclk": 32 if wide else 25}
                   if "mii-rxclk" in profile["directions"] else {})}
    if profile["adapter"].endswith("-hbi"):
        data = ((21, 15, 14, 48, 62, 63, 49, 52, 53, 26, 30, 29, 28, 20, 19, 41) if wide else
                (17, 13, 12, 35, 49, 50, 36, 39, 40, 19, 23, 22, 21, 16, 15, 33))
        address = ((41, 32, 36, 33, 34, 12, 13, 17, 18, 23, 24, 25, 40, 42, 44, 45) if wide else
                   (33, 25, 29, 26, 27))
        # Separate-address LAN9254 routes BE[1:0] on dedicated pads.
        be = (47, 64) if profile["pdi"] & 6 == 6 else address[3:5]
        return {**{f"ad{i}": pad for i, pad in enumerate(data)},
                **{f"a{i}": pad for i, pad in enumerate(address)},
                "cs": 35 if wide else 28, "rd": 38 if wide else 31, "wr": 37 if wide else 30,
                "ale-low": address[1], "ale-high": address[2], "end-sel": 46,
                "be0": be[0], "be1": be[1], "wait": 10}
    pads = (dict(sck=26, mosi=21, miso=15, cs=63, irq=57, sync0=43, sync1=22, sio2=14, sio3=48)
            if wide else dict(sck=19, mosi=17, miso=13, cs=50, irq=44, sync0=34, sync1=18, sio2=12, sio3=35))
    pads.update(wait=10, waitack=10, errled=9)
    if name in cb.BASELINES:
        pads["sync"] = pads["sync0" if cb.BASELINES[name][2] == 4 else "sync1"]
    return pads


def workspace(path):
    directory = path.resolve()
    c.require(not directory.is_relative_to(c.ROOT), "use a private workspace outside the checkout")
    return directory


def reference(name):
    if name in cb.BASELINES:
        part, hz, _, _ = cb.BASELINES[name]
        return c.sample_profile(part, hz)
    return c.optional_profile(name)


def empty_fields(example):
    if isinstance(example, dict):
        return {key: empty_fields(value) for key, value in example.items()}
    return None


def template(name):
    sample = reference(name)
    board = empty_fields({k: v for k, v in sample.items()
                          if k not in ("source", "image", "pins", "directions", "safety", "approvals")})
    if "option" in board:
        board["option"].pop("variant")
    host = sample["adapter"].startswith("s3-")
    return dict(format=1, selected_profile=name, board=board, fitted_options=None,
                silicon_reference=None, clock_reference=None, recovery_equipment=None,
                eeprom=dict(file=None, sha256=None, origin=None),
                wiring={signal: dict(esc_pad=None, connector=dict(reference=None, contact=None),
                                     direction=None, **({"mcu_gpio": None} if host else {"adapter_channel": None}))
                        for signal in sample["pins"]},
                interlocks=dict.fromkeys(k for k in c.SAFETY if k != "permission"),
                planned_actions=None)


def missing_fields(shape, actual, prefix=""):
    if not isinstance(shape, dict):
        if actual is None or (isinstance(actual, str) and actual.strip().lower() in
                              ("", "unknown", "none", "tbd", "absent", "unavailable", "?")):
            yield prefix
        return
    c.require(isinstance(actual, dict), f"expected object at {prefix or 'declaration'}")
    c.require(set(actual) <= set(shape), f"unexpected fields at {prefix or 'declaration'}")
    for key, value in shape.items():
        field = f"{prefix}.{key}" if prefix else key
        if key not in actual:
            yield field
        else:
            yield from missing_fields(value, actual[key], field)


def declared_profile(directory):
    directory = workspace(directory)
    data = c.read(directory / DECLARATION)
    c.require(isinstance(data, dict) and type(data.get("format")) is int and data["format"] == 1
              and type(data.get("selected_profile")) is str, "fixture declaration format or profile")
    name = data["selected_profile"]
    shape = template(name)
    missing = list(missing_fields(shape, data))
    c.require(not missing, "missing declarations: " + ", ".join(missing))
    expected = reference(name)
    p = dict(data["board"])
    c.require(p["run"] == directory.name and re.fullmatch(r"[a-zA-Z0-9_-]+", directory.name),
              "board.run must match the private workspace name (letters, digits, _ or -)")
    for key in ("part", "pdi", "hz", "adapter"):
        c.require(p[key] == expected[key], f"selected profile conflicts with board.{key}")
    for field in ("silicon_reference", "clock_reference", "fitted_options", "recovery_equipment"):
        c.require(type(data[field]) is str, f"invalid {field}")
    c.require(all(type(v) is str for v in data["interlocks"].values()), "interlock reference required")
    eeprom = data["eeprom"]
    c.require(all(type(v) is str for v in eeprom.values()) and cb.HEX.fullmatch(eeprom["sha256"]),
              "EEPROM origin, path or hash")
    relative = Path(eeprom["file"])
    c.require(not relative.anchor and ".." not in relative.parts, "use a relative EEPROM image path")
    image = (directory / relative).resolve()
    c.require(image.is_relative_to(directory) and image.is_file(),
              "EEPROM image must be inside the private workspace")
    with image.open("rb") as stream:
        content = stream.read(524289)
    c.require(128 <= len(content) <= 524288 and cb.sha256(content).hexdigest() == eeprom["sha256"],
              "EEPROM image length or digest mismatch")
    if "option" in p:
        p["option"] = dict(p["option"], variant=name)
    else:
        _, _, route, pulse = cb.BASELINES[name]
        c.require(content[3] & 0x44 == route and any(content[4:6]) == bool(pulse),
                  "EEPROM SYNC routing or pulse mode conflicts with the selected profile")
    pads, contacts, pins, directions = set(), set(), {}, {}
    host = expected["adapter"].startswith("s3-")
    endpoint = "mcu_gpio" if host else "adapter_channel"
    fixed = fixed_pads(name, expected)
    for signal, wire in data["wiring"].items():
        pad, connector = wire["esc_pad"], wire["connector"]
        c.require(type(pad) is int and 1 <= pad <= (80 if p["part"] == 9254 else 64),
                  f"invalid ESC pad for {signal}")
        c.require(all(type(v) is str for v in connector.values()), f"invalid connector for {signal}")
        contact = (connector["reference"].strip().casefold(), connector["contact"].strip().casefold())
        c.require(pad not in pads and contact not in contacts, "conflicting ESC pad or connector contact")
        c.require(signal not in fixed or pad == fixed[signal], f"ESC pad conflicts with {signal}")
        pads.add(pad)
        contacts.add(contact)
        c.require(type(wire[endpoint]) is int and wire[endpoint] not in pins.values(),
                  f"conflicting or unsupported pins at wiring.{signal}.{endpoint}")
        pins[signal] = wire[endpoint]
        directions[signal] = wire["direction"]
        c.require(directions[signal] == expected["directions"][signal],
                  f"selected profile conflicts with wiring.{signal}.direction")
    p.update(source="serial", image=content.hex(), pins=pins, directions=directions,
             safety=dict.fromkeys(c.SAFETY, True), approvals=data["planned_actions"],
             fixture_declaration_sha256=c.digest(data))
    p["safety"]["permission"] = False
    c.admit(p)
    return p


def prepare(directory):
    profile = declared_profile(directory)
    bundle = c.freeze(profile, cb.recipe_plan())
    generated = ("profile.json", "frozen.json", "BoardConfig.h", "build-flags.txt", "worksheet.jsonl",
                 "authorization-template.json", "authorization.json", "private.jsonl")
    c.require(not any((directory / name).exists() for name in generated), "use a fresh private workspace")
    c.write(directory / "profile.json", profile)
    c.write_preparation(directory, bundle)


def firmware_sources():
    paths = [c.ROOT / name for name in ("CMakeLists.txt", "idf_component.yml")]
    for directory in (c.ROOT / "src", c.ROOT / "include", c.ROOT / "cmake",
                      c.ROOT / "examples/common", APP, APP / "main"):
        entries = directory.glob("**/*") if directory not in (APP, APP / "main") else directory.iterdir()
        paths.extend(path for path in entries if path.is_file() and
                     path.suffix in (".h", ".cpp", ".txt", ".cmake", ".yml", ".defaults"))
    return c.digest({p.relative_to(c.ROOT).as_posix(): cb.file_hash(p) for p in paths})


def output(args, env=None):
    return subprocess.check_output(args, env=env, encoding="utf-8", stderr=subprocess.PIPE).strip()


def sdk_inputs(idf, env):
    def git(path, *args):
        return output(["git", "-C", str(path), *args], env)

    def check(path, revision, relative):
        c.require(git(path, "rev-parse", "HEAD") == revision and
                  not git(path, "status", "--porcelain", "--untracked-files=no", "--ignore-submodules=all"),
                  "SDK revision or tracked input changed")
        revisions = {relative: revision}
        for line in git(path, "ls-tree", "-r", "HEAD").splitlines():
            if line.startswith("160000 commit "):
                entry, child = line.split("\t", 1)
                revisions.update(check(path / child, entry.split()[2], f"{relative}/{child}"))
        return revisions

    c.require((idf / "tools/idf.py").is_file(), "ESP-IDF checkout unavailable")
    revisions = check(idf, SDK_REVISION, ".")
    tools = {}
    for name, version in TOOL_VERSIONS.items():
        path = shutil.which(name, path=env["PATH"])
        c.require(path is not None, f"pinned {name} is unavailable")
        actual = output([path, "--version"], env).splitlines()[0]
        c.require(re.search(rf"(?<![\d.]){re.escape(version)}(?![\d.])", actual),
                  f"incorrect {name} version")
        tools[name] = dict(version=actual, sha256=cb.file_hash(Path(path), 200_000_000))
    python = output([sys.executable, "--version"], env)
    c.require(python.startswith("Python 3.12."), "use the pinned SDK console Python")
    dependencies = c.decode(output([sys.executable, "-m", "pip", "list", "--format=json",
                                    "--disable-pip-version-check"], env))
    return dict(revision=SDK_REVISION, dependencies=c.digest(revisions), tools=tools, python=python,
                python_packages=c.digest(dependencies))


def enabled_definitions(command):
    """Reject overrides, bare defines and non-boolean spellings in generated commands."""
    definitions = re.findall(r'(?:^|\s)-([DU])\s*(LAN925X_\w+)(\S*)', command)
    # Only these options are emitted as explicit zeroes by main/CMakeLists.txt.
    # Others, including BOARD_DECLARED and EXERCISER, are tested with #ifdef.
    optional = {"LAN925X_CAMPAIGN", "LAN925X_OPTION_CAMPAIGN", "LAN925X_CLI_MAINTENANCE", "LAN925X_BENCH_FRAME"}
    c.require(all(kind == "D" and (value == "=1" or (value == "=0" and name in optional))
                  for kind, name, value in definitions)
              and len({name for _, name, _ in definitions}) == len(definitions),
              "ambiguous compiled feature definitions")
    return {name + "=ON" for _, name, value in definitions if value == "=1"}


def inspect_build(directory, flags, selector, *, board=None, idf=None):
    build = directory / "app"
    cache = dict(re.findall(r"^([^#/\s][^:\n]*):\w+=(.*)$",
                            (build / "CMakeCache.txt").read_text(encoding="utf-8"), re.M))
    switches = {f"{k}=ON" for k, value in cache.items() if
                k.startswith(("LAN925X_ENABLE_", "LAN925X_EXERCISER", "LAN925X_CAMPAIGN",
                              "LAN925X_OPTION_CAMPAIGN", "LAN925X_NO_DRIVER", "LAN925X_BENCH_FRAME",
                              "LAN925X_CLI_MAINTENANCE")) and value.upper() not in ("OFF", "FALSE", "NO", "0", "")}
    c.require(switches == set(flags), "compiled firmware switches changed")
    c.require(cache.get("IDF_TARGET") == "esp32s3"
              and Path(cache.get("LAN925X_ROOT", "")).resolve() == c.ROOT
              and Path(cache.get("SDKCONFIG", "")).resolve() == directory / "sdkconfig",
              "compiled target, component or SDK configuration changed")
    description = c.read(build / "project_description.json")
    c.require(description["target"] == "esp32s3" and description["git_revision"] == "v6.1.1"
              and Path(description["project_path"]).resolve() == APP
              and Path(description["build_dir"]).resolve() == build
              and Path(description["config_file"]).resolve() == directory / "sdkconfig"
              and Path(description["config_defaults"]).resolve() == APP / "sdkconfig.defaults"
              and (description["app_bin"], description["app_elf"]) == (FIRMWARE + ".bin", FIRMWARE + ".elf"),
              "ESP-IDF project inputs changed")
    c.require((Path(cache["LAN925X_BOARD"]).resolve() == board if board else not cache.get("LAN925X_BOARD")),
              "compiled board input changed")
    if board:
        c.require(cb.file_hash(build / "esp-idf/main/BoardConfig.h") == cb.file_hash(board),
                  "compiled board header changed")
    commands_path = build / "compile_commands.json"
    commands_hash = cb.file_hash(commands_path)
    commands = c.decode(commands_path.read_text(encoding="utf-8"))
    application, = (row["command"] for row in commands if Path(row["file"]).resolve() == APP / "main/main.cpp")
    library = [row["command"] for row in commands if Path(row["file"]).resolve().is_relative_to(c.ROOT / "src")]
    if idf is not None:
        # Check the tools actually selected by CMake while the SDK is active.
        c.require(Path(description["idf_path"]).resolve() == idf
                  and Path(cache["PYTHON"]).resolve() == Path(sys.executable).resolve(),
                  "compiled SDK or interpreter changed")
        for key, name in (("CMAKE_COMMAND", "cmake"), ("CMAKE_MAKE_PROGRAM", "ninja"),
                          ("CMAKE_LINKER", "xtensa-esp32s3-elf-ld")):
            c.require(Path(cache[key]).resolve() == Path(shutil.which(name)).resolve(),
                      "compiled SDK tool changed")
        compiler = Path(shutil.which("xtensa-esp32s3-elf-g++")).resolve()
        for command in [application, *library]:
            token = re.match(r'^("[^"]+"|\S+)', command)
            c.require(token and Path(token[0].strip('"')).resolve() == compiler, "compiled C++ tool changed")

    response = build / "toolchain/cxxflags"
    c.require("LAN925X_" not in response.read_text(encoding="utf-8"), "unexpected SDK feature override")

    expected_app = set(flags) - {"LAN925X_NO_DRIVER=ON"}
    if board:
        expected_app.add("LAN925X_BOARD_DECLARED=ON")
    expected_library = {flag for flag in flags if flag.startswith("LAN925X_ENABLE_")}
    # LAN925X_NO_DRIVER is selected by CMake omitting the library component.
    c.require(enabled_definitions(application) == expected_app
              and all(enabled_definitions(command) == expected_library for command in library)
              and bool(library) != ("LAN925X_NO_DRIVER=ON" in flags), "compiled feature definitions changed")
    binary, image = cb.image_pair(build / FIRMWARE, flags)
    c.require((b"campaign %s %lu" in binary) == bool(selector)
              and (not selector or selector.encode() + b"\0" in binary), "stale firmware selector or seal")
    link_map = (build / (FIRMWARE + ".map")).read_text(encoding="utf-8", errors="replace")
    linked = link_map.split("Linker script and memory map", 1)[1].split("Cross Reference Table", 1)[0]
    c.require(("campaignTrials" in linked) == ("campaignSeal" in linked) == bool(selector)
              and "spi_device_queue_trans" not in linked,
              "unexpected compiled selector or queued transport")
    if not selector:
        if flags == CONTROLS["diagnostic"]:
            c.require(b"CONFIRM" in binary and b"selftest" in binary and "spi_device_polling_start" in linked,
                      "diagnostic console unavailable")
        else:
            c.require(b"Offline. No host probe." in binary and b"CONFIRM" not in binary
                      and "spi_bus_initialize" not in linked and "Controller.cpp.obj" not in linked,
                      "expected driver-inactive control")
    return image, dict(sdkconfig=cb.file_hash(directory / "sdkconfig"),
                       cxxflags=cb.file_hash(response),
                       cache=cb.file_hash(build / "CMakeCache.txt"),
                       linked=cb.file_hash(build / (FIRMWARE + ".map")),
                       commands=commands_hash, project=cb.file_hash(build / "project_description.json"))


def compile_image(directory, idf, flags, selector=None, board=None):
    c.require(not any((directory / name).exists() for name in ("app", "sdkconfig", "compile-receipt.json")),
              "use a fresh SDK build directory")
    env = dict(os.environ, IDF_PATH=str(idf), IDF_COMPONENT_MANAGER="0", GIT_OPTIONAL_LOCKS="0",
               IDF_PYTHON_ENV_PATH=str(Path(sys.executable).parent.parent), PYTHONUTF8="1")
    sdk = sdk_inputs(idf, env)
    inputs = firmware_sources()
    settings = ["IDF_TARGET=esp32s3", f"LAN925X_ROOT={c.ROOT}", f"SDKCONFIG={directory / 'sdkconfig'}",
                f"SDKCONFIG_DEFAULTS={APP / 'sdkconfig.defaults'}", *flags]
    if board:
        settings.append(f"LAN925X_BOARD={board}")
    command = [sys.executable, str(idf / "tools/idf.py"), "-C", str(APP), "-B", str(directory / "app")]
    for setting in settings:
        command.extend(["-D", setting])
    with (directory / "build.log").open("xb") as log:
        result = subprocess.run([*command, "build"], env=env, stdout=log, stderr=subprocess.STDOUT)
    c.require(result.returncode == 0, "compile failed, inspect the private build log")
    image, inputs_used = inspect_build(directory, flags, selector, board=board, idf=idf)
    c.require(inputs == firmware_sources() and sdk == sdk_inputs(idf, env), "build inputs changed during compile")
    return dict(format=1, sdk=sdk, sources=inputs, build_inputs=inputs_used, image=image)


def verified_compile(directory, flags, selector=None, board=None):
    receipt = c.read(directory / "compile-receipt.json")
    image, inputs = inspect_build(directory, flags, selector, board=board)
    c.keys(receipt, ("format", "sdk", "sources", "build_inputs", "image"), "compile receipt format")
    sdk = receipt["sdk"]
    c.keys(sdk, ("revision", "dependencies", "tools", "python", "python_packages"), "SDK receipt format")
    c.keys(sdk["tools"], TOOL_VERSIONS, "SDK tool receipt format")
    for name, version in TOOL_VERSIONS.items():
        tool = sdk["tools"][name]
        c.keys(tool, ("version", "sha256"), "tool fingerprint format")
        c.require(re.search(rf"(?<![\d.]){re.escape(version)}(?![\d.])", tool["version"])
                  and cb.HEX.fullmatch(tool["sha256"]), "unverified SDK tool fingerprint")
    c.require(receipt["format"] == 1 and sdk["revision"] == SDK_REVISION
              and sdk["python"].startswith("Python 3.12.")
              and all(cb.HEX.fullmatch(sdk[key]) for key in ("dependencies", "python_packages"))
              and receipt["sources"] == firmware_sources()
              and receipt["build_inputs"] == inputs and receipt["image"] == image,
              "compile receipt or build inputs changed")
    return receipt


def check_catalogue_sdk(receipt, tools):
    sdk = receipt["sdk"]
    c.require(tools["esp_idf"] == sdk["revision"] and tools["sdk_python"] == sdk["python"]
              and tools["sdk_config_sha256"] == receipt["build_inputs"]["sdkconfig"],
              "catalogue SDK or configuration mismatch")
    for key, name in (("cmake", "cmake"), ("ninja", "ninja"),
                      ("compiler", "xtensa-esp32s3-elf-g++"), ("linker", "xtensa-esp32s3-elf-ld")):
        c.require(tools[key].casefold() == sdk["tools"][name]["version"].casefold(),
                  "catalogue SDK tool mismatch")


def verified_fixture_inputs(directory, bundle, tools=None):
    """Return the image and receipt digest from the same verification."""
    directory = workspace(directory)
    c.require("fixture_declaration_sha256" in bundle["profile"], "missing private fixture declaration")
    binding = c.read(directory / "fixture-build.json")
    c.keys(binding, ("format", "profile_seal", "control", "compile"), "fixture build receipt format")
    c.require(binding["format"] == 1 and binding["profile_seal"] == bundle["seal"], "stale fixture binding")
    p = bundle["profile"]
    if p["adapter"].startswith("s3-"):
        c.require(binding["control"] is None, "unexpected equipment control")
        flags = option_flags(p) if "option" in p else cb.baseline_flags(bundle)
        receipt = verified_compile(directory, flags, bundle["seal"], directory / "BoardConfig.h")
    else:
        c.require(type(binding["control"]) is str, "equipment requires the driver-absent control")
        receipt = verified_compile(workspace(Path(binding["control"])), CONTROLS["driver-absent"])
    if tools is not None:
        check_catalogue_sdk(receipt, tools)
    _, image = cb.image_pair(directory / "firmware", receipt["image"]["flags"])
    c.require(binding["compile"] == c.digest(receipt) and receipt["image"] == image,
              "fixture image or ELF changed")
    return image, binding["compile"]


def verified_fixture(directory, bundle, tools=None):
    image, _ = verified_fixture_inputs(directory, bundle, tools)
    return image


def build_fixture(directory, idf, control=None):
    bundle = cb.prepared(directory, cb.recipe_plan())
    c.require("fixture_declaration_sha256" in bundle["profile"], "prepare a fixture declaration first")
    for name in ("firmware.bin", "firmware.elf", "fixture-build.json", "catalogue-entry.json",
                 "authorization.json", "private.jsonl"):
        c.require(not (directory / name).exists(), "use a fresh fixture build")
    p = bundle["profile"]
    if p["adapter"].startswith("s3-"):
        c.require(control is None, "only an equipment profile uses the driver-absent control")
        flags = option_flags(p) if "option" in p else cb.baseline_flags(bundle)
        receipt = compile_image(directory, idf, flags, bundle["seal"], directory / "BoardConfig.h")
        c.write(directory / "compile-receipt.json", receipt)
        compiled = directory
    else:
        c.require(control is not None, "equipment requires a compiled driver-absent control workspace")
        compiled = workspace(control)
        receipt = verified_compile(compiled, CONTROLS["driver-absent"])
    for suffix in (".bin", ".elf"):
        with (compiled / "app" / (FIRMWARE + suffix)).open("rb") as source, (
                directory / ("firmware" + suffix)).open("xb") as target:
            shutil.copyfileobj(source, target)
    c.write(directory / "fixture-build.json",
            dict(format=1, profile_seal=bundle["seal"], control=str(compiled) if control else None,
                 compile=c.digest(receipt)))
    image = verified_fixture(directory, cb.prepared(directory, cb.recipe_plan()))
    c.write(directory / "catalogue-entry.json",
            dict(workspace=directory.name, image=dict(path=f"{directory.name}/firmware", **image)))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=("template", "check", "prepare", "build", "control", "verify"))
    parser.add_argument("--workspace", type=Path, required=True)
    parser.add_argument("--profile", choices=sorted(set(cb.BASELINES) | c.VARIANTS.keys() | CONTROLS.keys()))
    parser.add_argument("--idf-path", type=Path, default=Path(os.environ.get("IDF_PATH", ".")))
    parser.add_argument("--driver-absent", type=Path)
    args = parser.parse_args(argv)
    try:
        directory = workspace(args.workspace)
        c.require(not args.profile or args.command in ("template", "control"),
                  "the declaration selects the fixture profile")
        c.require(not args.driver_absent or args.command == "build", "driver-absent input requires build")
        if args.command == "template":
            c.require(args.profile and args.profile not in CONTROLS, "select a fixture profile")
            directory.mkdir(parents=True, exist_ok=True)
            c.write(directory / DECLARATION, template(args.profile))
        elif args.command == "check":
            c.freeze(declared_profile(directory), cb.recipe_plan())
        elif args.command == "prepare":
            prepare(directory)
        elif args.command == "control":
            c.require(args.profile in CONTROLS, "select a control profile")
            directory.mkdir(parents=True, exist_ok=True)
            c.write(directory / "compile-receipt.json",
                    compile_image(directory, args.idf_path.resolve(), CONTROLS[args.profile],
                                  board=DIAGNOSTIC_BOARD if args.profile == "diagnostic" else None))
        elif args.command == "build":
            build_fixture(directory, args.idf_path.resolve(), args.driver_absent)
        else:
            bundle = cb.prepared(directory, cb.recipe_plan())
            image = verified_fixture(directory, bundle)
            c.require(c.read(directory / "catalogue-entry.json") ==
                      dict(workspace=directory.name, image=dict(path=f"{directory.name}/firmware", **image)),
                      "catalogue entry changed")
    except ValueError as error:
        # Validation errors use fixed messages and declaration field names.
        # Exceptions from parsers may include private data.
        print(str(error) if type(error) is ValueError else "invalid private input", file=sys.stderr)
        return 1
    except (OSError, KeyError, TypeError, IndexError, subprocess.SubprocessError):
        print("private input, build output or installed SDK unavailable", file=sys.stderr)
        return 1
    print(f"{args.command}: offline fixture preparation passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
