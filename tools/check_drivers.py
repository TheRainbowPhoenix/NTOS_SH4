#!/usr/bin/env python3
"""Fail the build if a board could ask for a driver its image does not hold.
usage: check_drivers.py NEPTUNE.IMG SYSTEM tag[,tag] [tag[,tag] ...]
Each argument after SYSTEM is one board's tags (hal/boards.c)."""
import sys
from lsimage import read

def main(image, hive, boards):
    held = {name.lower() for name, _ in read(image)}
    services, current = [], None
    for line in open(hive, encoding="ascii"):
        line = line.strip()
        if line.startswith("[Services\\"):
            current = {"name": line[10:-1]}
            services.append(current)
        elif line.startswith("["):
            current = None
        elif current is not None and "=" in line:
            key, value = line.split("=", 1)
            current[key] = value
    missing = []
    for board in boards:
        tags = set(board.split(",")) | {"host"}
        for s in services:
            wanted = s.get("Boards", "*")
            path = s["ImagePath"].replace("\\SystemRoot", "\\Windows").lower()
            if (wanted == "*" or tags & set(wanted.split(","))) and path not in held:
                missing.append("%s needs %s.sys" % (board, s["name"]))
    if missing:
        sys.exit("%s: %s" % (image, "; ".join(missing)))

if __name__ == "__main__":
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2], sys.argv[3:])
