#!/usr/bin/env python3
"""Audit the requested stock fixture without distributing its ROM contents."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile

PROFILES = {
    "XD-A8500": (
        (0x4634c, "4f227fc01f7a1f691f58e10035108f02"),
        (0x2d89bc, "4f227ffcd1962f52d596410be608d794"),
        (0x25514, "2fc62fd62fe64f22b015ec016d0dd24a")),
    "XD-D6600": (
        (0x47020, "4f227fc01f7a1f691f58e10035108f02"),
        (0x2f980c, "4f227ffcd1572f52d557410be608d755"),
        (0x24ad6, "2fc62fd62fe64f22b015ec016d0dd246")),
}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("fixture", type=Path)
    p.add_argument("report", type=Path)
    a = p.parse_args()
    found = {name: [] for name in PROFILES}
    candidates = []
    with zipfile.ZipFile(a.fixture) as z:
        for i in z.infolist():
            if not re.fullmatch(r"ROM32A.*\.BIN", Path(i.filename).name, re.I):
                continue
            if i.file_size < 0x300000 or i.file_size > 64 << 20:
                continue
            rom = z.read(i)
            matches = [name for name, sig in PROFILES.items()
                       if all(rom[off:off+16] == bytes.fromhex(h) for off,h in sig)]
            candidates.append({"path": i.filename, "size": len(rom),
                               "sha256": hashlib.sha256(rom).hexdigest(), "matches": matches})
            for name in matches:
                found[name].append(i.filename)
    result = {"roms": candidates, "profiles": found,
              "missing": [name for name, paths in found.items() if not paths],
              "stock_launch_tested": False}
    a.report.parent.mkdir(parents=True, exist_ok=True)
    a.report.write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2))
    if result["missing"]:
        raise SystemExit("missing fingerprint-matched ROM(s): " + ", ".join(result["missing"]))


if __name__ == "__main__":
    main()
