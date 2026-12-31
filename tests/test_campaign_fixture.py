"""Verify fixture preparation with private synthetic inputs and file-only artifacts."""

from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import campaign_fixture as fixture
import campaign as c
import campaign_bundle as cb
from test_campaign_bundle import stub_image


def declaration(directory, name):
    profile = dict(cb.profiles())[name] if name in cb.BASELINES else c.optional_profile(name)
    result = fixture.template(name)
    image = bytes.fromhex(profile["image"])
    directory.mkdir()
    (directory / "image.eep").write_bytes(image)
    board = result["board"]
    for key in board:
        board[key] = profile[key]
    board.update(run=directory.name, profile="private-profile-89", board="private-board-89",
                 assembly="private-assembly-89", schematic="private-schematic-89",
                 build="private-build-89", order=f"LAN{profile['part']}-TEST",
                 marking="private-marking-89", calibration="private-calibration-89",
                 recovery="private-recovery-89", errata="private-errata-89", partner="private-peer-89",
                 firmware=890001)
    if "option" in board:
        board["option"].pop("variant")
        board["option"].update(pin_map_ref="private-map-89", medium_ref="private-medium-89")
    pads = fixture.fixed_pads(name, profile)
    for number, (signal, route) in enumerate(result["wiring"].items(), 1):
        route.update(esc_pad=pads.get(signal, number),
                     connector=dict(reference="private-connector-89", contact=str(number)),
                     direction=profile["directions"][signal])
        route["mcu_gpio" if "mcu_gpio" in route else "adapter_channel"] = profile["pins"][signal]
    result.update(fitted_options="private-fitted-89", clock_reference="private-clock-89",
                  recovery_equipment="private-recovery-89", silicon_reference="private-silicon-89",
                  planned_actions=profile["approvals"],
                  eeprom=dict(file="image.eep", sha256=cb.sha256(image).hexdigest(),
                              origin="private-EEPROM-origin-89"))
    result["interlocks"] = dict.fromkeys(result["interlocks"], "private-interlock-89")
    c.write(directory / fixture.DECLARATION, result)
    return result


class FixturePreparation(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cases = cb.recipe_plan()

    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.work = Path(work.name).resolve()

    def replace_declaration(self, directory, data):
        (directory / fixture.DECLARATION).unlink()
        c.write(directory / fixture.DECLARATION, data)

    def test_templates_never_inherit_rehearsal_values(self):
        def blank(value):
            return all(map(blank, value.values())) if isinstance(value, dict) else value is None

        for name, profile in cb.profiles():
            with self.subTest(profile=name):
                data = fixture.template(name)
                self.assertEqual(data.pop("selected_profile"), name)
                self.assertEqual(data.pop("format"), 1)
                self.assertTrue(blank(data))
                self.assertEqual(data["wiring"].keys(), profile["pins"].keys())
                for wire in data["wiring"].values():
                    self.assertEqual("mcu_gpio" in wire, profile["adapter"].startswith("s3-"))
                    self.assertNotEqual("mcu_gpio" in wire, "adapter_channel" in wire)
        with self.assertRaisesRegex(ValueError, "outside the checkout"):
            fixture.workspace(c.ROOT / "build" / "example")

    def test_external_phy_clocks(self):
        for part, rx, ref in ((9252, 36, 25), (9253, 36, 25), (9254, 49, 32)):
            with self.subTest(part=part):
                name = f"board-{part}-mii"
                directory = self.work / name
                data = declaration(directory, name)
                wiring = data["wiring"]
                self.assertNotIn("mii-txclk", wiring)
                self.assertEqual(wiring["mii-rxclk"]["direction"], "in")
                self.assertEqual(wiring["refclk"]["direction"], "out")
                wiring["mii-rxclk"]["esc_pad"] = rx
                wiring["refclk"]["esc_pad"] = ref
                self.replace_declaration(directory, data)
                fixture.declared_profile(directory)
                for role in ("mii-rxclk", "refclk"):
                    for field, wrong in (("esc_pad", 6), ("direction", "in" if role == "refclk" else "out")):
                        original = wiring[role][field]
                        wiring[role][field] = wrong
                        self.replace_declaration(directory, data)
                        with self.assertRaisesRegex(ValueError, role):
                            fixture.declared_profile(directory)
                        wiring[role][field] = original
                wiring["mii-txclk"] = dict(esc_pad=6, direction="in", adapter_channel=6,
                                           connector=dict(reference="J1", contact="6"))
                self.replace_declaration(directory, data)
                with self.assertRaisesRegex(ValueError, "unexpected fields at wiring"):
                    fixture.declared_profile(directory)
        for medium in ("copper", "fiber"):
            name = "board-9252-" + medium
            directory = self.work / name
            data = declaration(directory, name)
            for pad in (2, 25):
                data["wiring"]["refclk"]["esc_pad"] = pad
                self.replace_declaration(directory, data)
                fixture.declared_profile(directory)

    def test_blank_and_refusals(self):
        directory = self.work / "private-placeholder"
        directory.mkdir()
        blank = fixture.template("compat-9254-40")
        c.write(directory / fixture.DECLARATION, blank)
        self.assertIsNone(blank["board"]["silicon"])
        self.assertIsNone(blank["wiring"]["sck"]["direction"])
        self.assertIsNone(blank["planned_actions"])
        self.assertNotIn("synthetic", c.encode(blank))
        stderr = StringIO()
        with redirect_stderr(stderr):
            self.assertEqual(fixture.main(["prepare", "--workspace", str(directory)]), 1)
        for field in ("board.silicon", "eeprom.origin", "wiring.sck.direction"):
            self.assertIn(field, stderr.getvalue())
        self.assertNotIn(directory.name, stderr.getvalue())
        self.assertFalse((directory / "BoardConfig.h").exists())

        mutations = (
            ("silicon identity", lambda d: d["board"].update(silicon=65535)),
            ("selected profile", lambda d: d["board"].update(part=9257)),
            ("conflicting ESC pad", lambda d: d["wiring"]["sync"].update(esc_pad=d["wiring"]["sck"]["esc_pad"])),
            ("conflicting ESC pad", lambda d: d["wiring"]["sync"].update(connector=d["wiring"]["sck"]["connector"])),
            ("conflicting or unsupported pins",
             lambda d: d["wiring"]["sync"].update(mcu_gpio=d["wiring"]["sck"]["mcu_gpio"])),
            ("wiring.sck.direction", lambda d: d["wiring"]["sck"].update(direction="in")),
            ("digest mismatch", lambda d: d["eeprom"].update(sha256="0" * 64)),
            ("relative EEPROM", lambda d: d["eeprom"].update(file="../outside.eep")),
            ("EEPROM layout", lambda d: d["board"].update(address_bytes=2)),
            ("unexpected fields", lambda d: d.update(authorization=dict(operator="copied"))),
        )
        for number, (message, mutate) in enumerate(mutations):
            with self.subTest(message=message):
                directory = self.work / f"refusal-{number}"
                data = declaration(directory, "compat-9254-40")
                mutate(data)
                self.replace_declaration(directory, data)
                with self.assertRaisesRegex(ValueError, message):
                    fixture.prepare(directory)
                self.assertFalse((directory / "BoardConfig.h").exists())

    def test_compile_inspection(self):
        # File-only compiler output double. The pinned SDK checks use actual links.
        directory = self.work / "private-build"
        declaration(directory, "direct-9254-10")
        fixture.prepare(directory)
        bundle = cb.prepared(directory, self.cases)
        flags = (directory / "build-flags.txt").read_text().splitlines()
        board = directory / "BoardConfig.h"
        build = directory / "app"
        (build / "esp-idf/main").mkdir(parents=True)
        (build / "esp-idf/main/BoardConfig.h").write_bytes(board.read_bytes())
        (directory / "sdkconfig").write_text("CONFIG_IDF_TARGET_ESP32S3=y")
        (build / "toolchain").mkdir()
        (build / "toolchain/cxxflags").write_text("-fno-rtti")
        cache = dict(IDF_TARGET="esp32s3", LAN925X_ROOT=c.ROOT, SDKCONFIG=directory / "sdkconfig",
                     LAN925X_BOARD=board, **dict(flag.split("=") for flag in flags))
        (build / "CMakeCache.txt").write_text("".join(f"{key}:STRING={value}\n" for key, value in cache.items()),
                                              encoding="utf-8")
        c.write(build / "project_description.json", dict(
            target="esp32s3", git_revision="v6.1.1", project_path=str(fixture.APP), build_dir=str(build),
            config_file=str(directory / "sdkconfig"), config_defaults=str(fixture.APP / "sdkconfig.defaults"),
            app_bin=fixture.FIRMWARE + ".bin", app_elf=fixture.FIRMWARE + ".elf"))
        commands = [dict(file=str(fixture.APP / "main/main.cpp"), command=(
            "c++ -DLAN925X_BOARD_DECLARED=1 -DLAN925X_CAMPAIGN=1 -DLAN925X_EXERCISER=1 "
            "-DLAN925X_ENABLE_DIRECT_SPI=1 -DLAN925X_OPTION_CAMPAIGN=1")),
                    dict(file=str(c.ROOT / "src/Controller.cpp"), command="c++ -DLAN925X_ENABLE_DIRECT_SPI=1")]
        c.write(build / "compile_commands.json", commands)
        stem = build / fixture.FIRMWARE
        stem.with_suffix(".map").write_text("Linker script and memory map\ncampaignTrials campaignSeal")
        stem.with_suffix(".elf").write_bytes(b"\x7fELFtest")
        binary = stub_image(b"campaign %s %lu " + bundle["seal"].encode() + b"\0")
        stem.with_suffix(".bin").write_bytes(binary)

        def inspect():
            return fixture.inspect_build(directory, flags, bundle["seal"], board=board)

        image, inputs = inspect()
        self.assertEqual(image["flags"], flags)
        self.assertEqual(inputs["sdkconfig"], cb.file_hash(directory / "sdkconfig"))
        stem.with_suffix(".bin").write_bytes(binary.replace(bundle["seal"].encode(), b"0" * 64))
        with self.assertRaisesRegex(ValueError, "stale firmware selector"):
            inspect()
        stem.with_suffix(".bin").write_bytes(binary)
        stem.with_suffix(".elf").write_bytes(b"\x7fELFother")
        with self.assertRaisesRegex(ValueError, "application and ELF"):
            inspect()
        stem.with_suffix(".elf").write_bytes(b"\x7fELFtest")
        for extra in (" -ULAN925X_CAMPAIGN", " -DLAN925X_ENABLE_POWER=2", " -DLAN925X_EXERCISER=0",
                      " -DLAN925X_BENCH_FRAME=1"):
            altered = [dict(commands[0], command=commands[0]["command"] + extra), commands[1]]
            (build / "compile_commands.json").write_text(c.encode(altered), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "compiled feature definitions"):
                inspect()
        with self.assertRaisesRegex(ValueError, "ambiguous compiled feature"):
            fixture.enabled_definitions("c++ -DLAN925X_BOARD_DECLARED=0")

    def test_receipt_must_match_catalogue(self):
        sdk = dict(revision=fixture.SDK_REVISION, python="Python 3.12.10",
                   tools={name: dict(version=v) for name, v in fixture.TOOL_VERSIONS.items()})
        receipt = dict(sdk=sdk, build_inputs=dict(sdkconfig="a" * 64))
        tools = dict(esp_idf=sdk["revision"], sdk_python=sdk["python"], sdk_config_sha256="a" * 64,
                     cmake="4.0.3", ninja="1.12.1", compiler="15.2.0", linker="2.45")
        fixture.check_catalogue_sdk(receipt, tools)
        for key in tools:
            with self.subTest(key=key), self.assertRaisesRegex(ValueError, "catalogue SDK"):
                fixture.check_catalogue_sdk(receipt, dict(tools, **{key: "b" * 64}))

    def test_selected_package_mux(self):
        for name, signal, pad in (
                ("compat-9252-20", "sync", 34), ("compat-9254-40-sync1-ack", "sync", 22),
                ("direct-9254-10", "sck", 26), ("direct-9253-12", "cs", 50),
                ("lanes-9253-82-sqi", "sio2", 12), ("wake-9254-waitack", "waitack", 10),
                ("digital-9254", "outvalid", 63), ("digital-9252", "io1", 39),
                ("hbi-9253-93-fixed", "be0", 26), ("hbi-9254-97-fixed", "be0", 47)):
            with self.subTest(profile=name):
                directory = self.work / name
                data = declaration(directory, name)
                self.assertEqual(data["wiring"][signal]["esc_pad"], pad)
                fixture.declared_profile(directory)
                data["wiring"][signal]["esc_pad"] = 1
                self.replace_declaration(directory, data)
                with self.assertRaisesRegex(ValueError, "ESC pad conflicts with " + signal):
                    fixture.declared_profile(directory)

    def test_pulse_uses_both_eeprom_bytes(self):
        for name in ("compat-9254-40-sync0-ack", "compat-9254-40"):
            directory = self.work / name
            data = declaration(directory, name)
            path = directory / "image.eep"
            image = bytearray(path.read_bytes())
            image[4:6] = b"\x00\x01"
            image[14] = c.image_crc(image)
            path.write_bytes(image)
            data["eeprom"]["sha256"] = cb.sha256(image).hexdigest()
            self.replace_declaration(directory, data)
            if name.endswith("-ack"):
                with self.assertRaisesRegex(ValueError, "pulse mode"):
                    fixture.declared_profile(directory)
            else:
                fixture.declared_profile(directory)

    def test_outputs_and_binding(self):
        for name in ("compat-9254-40", "direct-9254-10", "digital-9254"):
            with self.subTest(profile=name):
                work = self.work / name
                data = declaration(work, name)
                output = StringIO()
                with redirect_stdout(output):
                    self.assertEqual(fixture.main(["prepare", "--workspace", str(work)]), 0)
                self.assertEqual(output.getvalue(), "prepare: offline fixture preparation passed\n")
                bundle = cb.prepared(work, self.cases)
                self.assertFalse(bundle["profile"]["safety"]["permission"])
                self.assertEqual(bundle["profile"]["fixture_declaration_sha256"], c.digest(data))
                auth = c.read(work / "authorization-template.json")
                self.assertIsNone(auth["operator"])
                self.assertIsNone(auth["bundle"])
                self.assertIsNone(auth["firmware_sha256"])
                self.assertFalse((work / "authorization.json").exists())
                c.write(work / "authorization.json", dict(auth, operator="copied"))
                with self.assertRaisesRegex(ValueError, "fresh fixture build"):
                    fixture.build_fixture(work, self.work)
                (work / "authorization.json").unlink()
                auth_path = work / "authorization-template.json"
                auth_path.write_text(c.encode(dict(auth, operator="copied")), encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "changed blank authorization template"):
                    cb.prepared(work, self.cases)
                auth_path.write_text(c.encode(auth), encoding="utf-8")
                forms = list(cb.checked_records(work / "worksheet.jsonl"))
                self.assertTrue(forms)
                self.assertIsNone(forms[0]["greeting"])
                self.assertIsNone(forms[0]["tag"]["boot"])
                observation = c.observation(bundle["profile"], bundle["requests"][0])
                with self.assertRaisesRegex(ValueError, "independent vector mismatch"):
                    c.compare_capture(bundle["profile"], bundle["requests"][0], observation)
                observation["safety"]["permission"] = True
                c.compare_capture(bundle["profile"], bundle["requests"][0], observation)
                flags = work / "build-flags.txt"
                old = flags.read_text(encoding="utf-8")
                self.assertEqual(old.splitlines() == fixture.CONTROLS["driver-absent"], name == "digital-9254")
                flags.write_text(old + "LAN925X_ENABLE_ALL=ON\n", encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "changed firmware switches"):
                    cb.prepared(work, self.cases)
                flags.write_text(old, encoding="utf-8")
                # The copied approval still carries the old declaration seal.
                data["wiring"][next(iter(data["wiring"]))]["connector"]["reference"] += "-changed"
                self.replace_declaration(work, data)
                with self.assertRaisesRegex(ValueError, "changed fixture declaration"):
                    cb.prepared(work, self.cases)
                for path in (work / n for n in ("profile.json", "frozen.json", "BoardConfig.h",
                                                "build-flags.txt", "worksheet.jsonl", "authorization-template.json")):
                    path.unlink()
                fixture.prepare(work)
                changed = cb.prepared(work, self.cases)
                self.assertNotEqual(bundle["seal"], changed["seal"])
                c.write(work / "authorization.json", dict(auth, operator="test", bundle="bundle"))
                with self.assertRaisesRegex(ValueError, "authorization identity mismatch"):
                    cb.binding(work, dict(seal="bundle"), self.cases)


if __name__ == "__main__":
    unittest.main()
