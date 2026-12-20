#!/usr/bin/env python3
"""Check repository links, plan, package inputs and the PDF index offline."""
import json
from pathlib import Path
import re
import sys
from urllib.parse import urlsplit

from check_promptset import check as check_plan
from fetch_references import read_sources


ROOT = Path(__file__).resolve().parents[1]
WEB = "https://github.com/janhavelka/LAN925x/"
DOCS = ROOT / "docs"


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def check_docs():
    count = 0
    for page in [*ROOT.glob("*.md"), *DOCS.rglob("*.md")]:
        body = re.sub(r"^(`{3}|~{3})[^\n]*\n.*?^\1[ \t]*$",
                      "", page.read_text(encoding="utf-8"), flags=re.M | re.S)
        for link in re.findall(r"\]\(([^ )]+)\)", body):
            path = urlsplit(link)
            for kind in ("tree", "blob"):
                if link.startswith(WEB + kind + "/main/"):
                    path = urlsplit(link.split("/main/", 1)[1])
                    dest = ROOT / path.path
                    break
            else:
                if path.scheme or not path.path:
                    continue
                dest = page.parent / path.path
            require(dest.resolve().is_relative_to(ROOT) and dest.exists(),
                    f"{page.name} has an invalid link to {link}")
            count += 1
    return count


def check_package():
    pio = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))
    idf = (ROOT / "idf_component.yml").read_text(encoding="utf-8")
    require(pio["name"] == "LAN925x" and f'version: "{pio["version"]}"' in idf,
            "Check library name/version")
    idf_files = re.findall(r'^    - "([^"]+)"$', idf, flags=re.M)
    files = pio["export"]["include"]
    require(files == idf_files and len(files) == len(set(files)),
            "Keep both package allowlists aligned")
    expected = {"CMakeLists.txt", "LICENSE", "CHANGELOG.md", "README.md",
                "library.json", "idf_component.yml", "examples/host/budget.cpp"}
    for subdir in ["src", "include"]:
        for name in (ROOT / subdir).rglob("*"):
            if name.suffix in {".h", ".hpp", ".cpp", ".c"}:
                expected.add(name.relative_to(ROOT).as_posix())
    require(set(files) == expected, "Review package contents and new sources")
    for name in files:
        require((ROOT / name).is_file(), f"Missing package file {name}")
    require("@AGENTS.md" in (ROOT / "CLAUDE.md").read_text(encoding="utf-8"),
            "Keep CLAUDE.md synchronized with AGENTS.md")


def check_references():
    folder = DOCS / "reference"
    index = (folder / "README.md").read_text(encoding="utf-8")
    sources = read_sources()
    for entry in sources.values():
        require(entry["url"] in index and entry["edition"] in index,
                f"Unindexed source {entry['id']}")
    for sheet in ("LAN925x-selection.pdf", "LAN925x-bring-up.pdf"):
        pdf = (folder / sheet).read_bytes()
        require(sheet in index and pdf.startswith(b"%PDF-") and pdf.rstrip().endswith(b"%%EOF"),
                f"Invalid or missing reference sheet {sheet}")
    return len(sources)


if __name__ == "__main__":
    try:
        check_package()
        links = check_docs()
        sources = check_references()
        _, complete, total = check_plan()
    except (OSError, KeyError, TypeError, ValueError) as error:
        sys.exit(f"Check failed: {error}")
    print(f"OK: packages, {links} links, {sources} primary PDFs indexed, "
          f"{complete}/{total} planned stages complete")
