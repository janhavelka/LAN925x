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
    for number, (signal, route) in enumerate(result["wiring"].items(), 1):
        pads = fixture.SPI_PADS[profile["part"]] if name in cb.BASELINES else {}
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
            ("digest mismatch", lambda d: d["eeprom"].update(sha256="0" * 64)),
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
