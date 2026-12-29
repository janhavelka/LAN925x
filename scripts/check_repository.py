#!/usr/bin/env python3
"""Check repository links, plan, package inputs and the PDF index offline."""
import json
from pathlib import Path
import re
import sys
from urllib.parse import unquote, urlsplit

from check_promptset import check as check_plan
from check_inventory import check as check_chip_inventory
from fetch_references import read_sources
from generate_version import check_header


ROOT = Path(__file__).resolve().parents[1]
WEB = "https://github.com/janhavelka/LAN925x/"
DOCS = ROOT / "docs"


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def markdown_body(page):
    return re.sub(r"^(`{3}|~{3})[^\n]*\n.*?^\1[ \t]*$",
                  "", page.read_text(encoding="utf-8"), flags=re.M | re.S)


def heading_ids(body):
    # GitHub-style fragments for the simple ATX headings used in this tree.
    ids = set()
    for heading in re.findall(r"^#{1,6}[ \t]+(.+)$", body, re.M):
        base = re.sub(r"[^\w -]", "", heading.strip().lower()).replace(" ", "-")
        name, suffix = base, 0
        while name in ids:
            suffix += 1
            name = f"{base}-{suffix}"
        ids.add(name)
    return ids


def check_docs():
    count = 0
    pdf_pages = {s["url"]: s["pages"] for s in read_sources().values()}
    # Limit examples to the shipped overview and the source directories.
    # Installed components can include their own READMEs with unrelated links.
    examples = ROOT / "examples"
    for page in [*ROOT.glob("*.md"), *DOCS.rglob("*.md"), examples / "README.md", *examples.glob("*/README.md")]:
        body = markdown_body(page)
        for link in re.findall(r"\]\(([^ )]+)\)", body):
            path = urlsplit(link)
            if path.hostname == "ww1.microchip.com" and path.path.lower().endswith(".pdf"):
                url = path._replace(fragment="").geturl()
                require(url in pdf_pages, f"{page.name} links an unindexed PDF at {link}")
                if path.fragment.startswith("page="):
                    number = path.fragment[5:]
                    require(number.isdecimal() and 1 <= int(number) <= pdf_pages[url],
                            f"{page.name} links an invalid PDF page at {link}")
            if path.hostname == "github.com" and not link.startswith(WEB):
                source = re.match(r"^/[^/]+/[^/]+/(?:blob|tree)/([^/]+)", path.path)
                if source:
                    require(re.fullmatch(r"[a-f0-9]{40}", source[1]),
                            f"{page.name} needs a pinned source revision for {link}")
            for kind in ("tree", "blob"):
                if link.startswith(WEB + kind + "/main/"):
                    path = urlsplit(link.split("/main/", 1)[1])
                    dest = ROOT / path.path
                    break
            else:
                if path.scheme:
                    continue
                dest = page.parent / path.path if path.path else page
            require(dest.resolve().is_relative_to(ROOT) and dest.exists(),
                    f"{page.name} has an invalid link to {link}")
            if path.fragment and dest.suffix == ".md":
                require(unquote(path.fragment) in heading_ids(markdown_body(dest)),
                        f"{page.name} has an invalid heading link to {link}")
            count += 1
    return count


def package_files():
    expected = {"CMakeLists.txt", "LICENSE", "CHANGELOG.md", "README.md",
                "library.json", "idf_component.yml", "cmake/LAN925xSources.cmake",
                "examples/README.md", "examples/host/budget.cpp",
                "examples/consumer/CMakeLists.txt", "examples/consumer/platformio.ini",
                "examples/consumer/src/Measurement.h", "examples/consumer/src/main.cpp",
                "examples/esp_idf/CMakeLists.txt", "examples/esp_idf/main/CMakeLists.txt",
                "examples/esp_idf/main/main.cpp"}
    for subdir in ["src", "include"]:
        for name in (ROOT / subdir).rglob("*"):
            if name.suffix in {".h", ".hpp", ".cpp", ".c"}:
                expected.add(name.relative_to(ROOT).as_posix())
    return sorted(expected)


def check_manifests(pio, idf):
    require(pio["name"] == "LAN925x" and pio["headers"] == ["LAN925x/LAN925x.h"] and
            pio["build"] == {"includeDir": "include", "srcDir": "src"},
            "Check library name, header and build roots")
    check_header(pio["version"])
    files = package_files()
    require(pio["export"] == {"include": files}, "Review PlatformIO package contents")
    # Keep a canonical, dependency-free YAML subset for the offline check.
    # A loose scan of list items would miss removal of the exclude-all rule.
    expected = ['files:', '  exclude: ["**/*"]', '  include:']
    expected.extend(f'    - "{name}"' for name in files)
    lines = idf.splitlines()
    require(lines[:1] == [f'version: "{pio["version"]}"'] and
            [line.split(":")[0] for line in lines[1:3]] == ["description", "url"] and
            lines[3:] == expected, "Check ESP-IDF version and exact package allowlist")
    return files


def check_package():
    pio = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))
    idf = (ROOT / "idf_component.yml").read_text(encoding="utf-8")
    for name in check_manifests(pio, idf):
        path = ROOT / name
        require(path.is_file() and not path.is_symlink() and path.resolve().is_relative_to(ROOT),
                f"Missing or unsafe package file {name}")
    require("@AGENTS.md" in (ROOT / "CLAUDE.md").read_text(encoding="utf-8"),
            "Keep CLAUDE.md synchronized with AGENTS.md")


def check_reference_index(index, sources):
    rows = re.findall(r"^\| \[([^\]]+)\]\((https://ww1\.microchip\.com/[^)]+)\)"
                      r" \| ([^|]+) \| ([^|]+) \|$", index, re.M)
    expected = [(s["id"], s["url"], s["edition"], s["use"]) for s in sources.values()]
    for row in expected:
        require(row in rows, f"Missing or mismatched reference row for {row[0]}")
    require(len(rows) == len(expected), "Check for duplicate or stale reference rows")
    pages = sum(s["pages"] for s in sources.values())
    size = sum(s["bytes"] for s in sources.values()) / 1024**2
    require(f"{len(sources)} PDFs ({pages:,} pages)" in index and f"{size:.1f} MiB" in index,
            "Update reference document count, pages and download size")


def check_references():
    folder = DOCS / "reference"
    index = (folder / "README.md").read_text(encoding="utf-8")
    sources = read_sources()
    check_reference_index(index, sources)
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
        inventory_rows = check_chip_inventory()
        _, complete, total = check_plan()
    except (OSError, KeyError, TypeError, ValueError) as error:
        sys.exit(f"Check failed: {error}")
    print(f"OK: packages, {links} links, {sources} primary PDFs indexed, {inventory_rows} chip inventory rows, "
          f"{complete}/{total} current prompts complete")
