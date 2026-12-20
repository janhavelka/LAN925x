"""Populate a local, ignored collection of original manufacturer PDFs on request."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
from tempfile import NamedTemporaryFile
from urllib.parse import urlparse
from urllib.request import urlopen


DIRECTORY = Path(__file__).resolve().parents[1] / "docs" / "reference"
CACHE = DIRECTORY / "cache"


def read_sources():
    manifest = json.loads((DIRECTORY / "sources.json").read_text(encoding="utf-8"))
    if manifest["schema_version"] != 1 or not manifest["sources"]:
        raise ValueError("Unsupported or empty reference index")
    docs = {}
    files = set()
    for doc in manifest["sources"]:
        key, name = doc["id"], doc["file"]
        if (not re.fullmatch(r"[a-zA-Z0-9-]+[.]pdf", name)
                or key in docs or name in files
                or not re.fullmatch("[0-9a-f]{64}", doc["sha256"])
                or not 1 <= doc["pages"] <= 10000
                or not 0 < doc["bytes"] < 32 * 1024**2
                or not doc["url"].startswith("https://ww1.microchip.com/downloads/")):
            raise ValueError(f"Bad reference entry {key}")
        docs[key] = doc
        files.add(name)
    return docs


def verify(file, doc):
    data = file.read_bytes()
    if (len(data) != doc["bytes"] or not data.startswith(b"%PDF-")
            or hashlib.sha256(data).hexdigest() != doc["sha256"]):
        raise ValueError(f"{file.name} differs from pinned {doc['edition']}. "
                         "Review the revision before replacing anything.")


def ensure(doc, offline=False):
    target = CACHE / doc["file"]
    if target.exists() or offline:
        verify(target, doc)
        return
    CACHE.mkdir(parents=True, exist_ok=True)
    with urlopen(doc["url"], timeout=45) as response:
        if urlparse(response.geturl()).scheme != "https":
            raise ValueError("Expected HTTPS manufacturer download")
        data = response.read(doc["bytes"] + 1)
    with NamedTemporaryFile(dir=CACHE, delete=False) as handle:
        temp = Path(handle.name)
        handle.write(data)
    try:
        verify(temp, doc)
        if target.exists():
            verify(target, doc)
        else:
            temp.replace(target)
    finally:
        if temp.exists():
            temp.unlink()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ids", nargs="*", help="one or more source IDs, default all")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--list", action="store_true", help="show available documents offline")
    mode.add_argument("--verify", action="store_true", help="verify local files offline")
    args = parser.parse_args()
    docs = read_sources()
    unknown = set(args.ids).difference(docs)
    if unknown:
        parser.error("Unknown source IDs: " + ", ".join(sorted(unknown)))
    failed = False
    for key in args.ids or docs:
        doc = docs[key]
        if args.list:
            print(key, doc["edition"], doc["title"])
            continue
        try:
            ensure(doc, args.verify)
            print("OK", doc["file"])
        except (OSError, ValueError) as error:
            print(f"{key}: {error}", file=sys.stderr)
            failed = True
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
