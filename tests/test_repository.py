#!/usr/bin/env python3
"""Offline regression checks for documentation and the package boundary."""

import io
import json
from pathlib import Path
import sys
import tarfile
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from check_package import verify
import check_repository
from check_repository import check_docs, check_manifests, check_reference_index
from fetch_references import read_sources
from generate_version import render


class DocumentationTests(unittest.TestCase):
    def test_reference_rows_stay_with_their_editions(self):
        index = (ROOT / "docs/reference/README.md").read_text(encoding="utf-8")
        sources = read_sources()
        check_reference_index(index, sources)
        first, second = list(sources.values())[:2]
        for bad in (index.replace(first["url"], second["url"], 1),
                    index.replace(first["edition"], second["edition"], 1),
                    index.replace(first["use"], "Wrong source.", 1),
                    index.replace(" MiB", " bytes", 1), index + index):
            with self.assertRaises(ValueError):
                check_reference_index(bad, sources)

    def test_local_headings_and_external_revisions(self):
        with TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "docs").mkdir()
            (root / "examples").mkdir()
            (root / "examples/README.md").touch()
            (root / "docs/guide.md").write_text(
                "## SPI access\n```sh\n# Hidden\n```\n## SPI access\n[Second](#spi-access-1)\n",
                encoding="utf-8")
            source = "https://github.com/vendor/project/blob/"
            pdf = next(iter(read_sources().values()))
            page = root / "README.md"
            with patch.multiple(check_repository, ROOT=root, DOCS=root / "docs"):
                page.write_text("[Guide](docs/guide.md#spi-access)\n"
                                f"[PDF]({pdf['url']}#page={pdf['pages']})\n"
                                f"[Code]({source}{'a' * 40}/driver.c#L8)\n", encoding="utf-8")
                self.assertEqual(check_docs(), 2)
                for bad in ("docs/guide.md#hidden", "#missing", source + "main/driver.c",
                            pdf["url"] + "#page=0", f"{pdf['url']}#page={pdf['pages'] + 1}",
                            "https://ww1.microchip.com/downloads/unknown.pdf"):
                    page.write_text(f"[Bad]({bad})", encoding="utf-8")
                    with self.assertRaises(ValueError):
                        check_docs()


class PackageTests(unittest.TestCase):
    def setUp(self):
        self.pio = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))
        self.idf = (ROOT / "idf_component.yml").read_text(encoding="utf-8")

    def test_idf_requires_explicit_exclusion_and_inclusion(self):
        check_manifests(self.pio, self.idf)
        exclusion = '  exclude: ["**/*"]\n'
        for malformed in (self.idf.replace(exclusion, ""),
                          self.idf.replace(exclusion, exclusion * 2),
                          self.idf.replace("  include:", "  other:"),
                          self.idf.replace("**/*", "docs/*")):
            with self.assertRaises(ValueError):
                check_manifests(self.pio, malformed)

    def test_same_unreviewed_path_in_both_lists(self):
        self.pio["export"]["include"].append("tests/local.cpp")
        with self.assertRaises(ValueError):
            check_manifests(self.pio, self.idf + '    - "tests/local.cpp"\n')

    def test_public_header_and_version(self):
        self.pio["headers"] = ["LAN925x.h"]
        with self.assertRaises(ValueError):
            check_manifests(self.pio, self.idf)
        generated = render("10.2.3-rc.4+local")
        self.assertIn(b'VERSION[] = "10.2.3-rc.4+local"', generated)
        self.assertIn(b'VERSION_MAJOR = 10', generated)
        for invalid in ("01.2.3", "1.2.3-01", "1.2.3-", "1.2.4294967296", None):
            with self.assertRaises(ValueError):
                render(invalid)

    def test_check_archive_uses_original_inventory_and_bytes(self):
        original = ("src/file.cpp", b"reviewed")
        expected = dict([original])
        with TemporaryDirectory() as temp:
            archive = Path(temp) / "library.tar.gz"
            for entries in ([], [original, original], [(original[0], b"changed")],
                            [original, ("../outside", b"")], [original, ("notes.md", b"")]):
                with tarfile.open(archive, "w:gz") as package:
                    for name, data in entries:
                        info = tarfile.TarInfo(name)
                        info.size = len(data)
                        package.addfile(info, io.BytesIO(data))
                with self.assertRaises(ValueError):
                    verify(archive, expected, component=False)


if __name__ == "__main__":
    unittest.main()
