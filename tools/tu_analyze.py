#!/usr/bin/env python3
"""tu_analyze.py - Xbox 360 Title Update (LIVE container) analyzer.

A title update (e.g. tu00000003_00000000) is a `LIVE`-magic package holding
game *data* archives (bigfile.update*.tiger + .nfo manifests), NOT a
replacement executable. This tool confirms the container and lists the
embedded archive names so the runtime knows what to mount at runtime.

Usage:
    python3 tools/tu_analyze.py tu00000003_00000000
"""
import argparse
import re
import sys


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tu")
    args = ap.parse_args()
    with open(args.tu, "rb") as f:
        head = f.read(0x2000)
        f.seek(0)
        # scan a generous prefix for embedded archive names
        sample = f.read(0x400000)
    if head[:4] != b"LIVE":
        print("not a LIVE title-update container (magic=%r)" % head[:4],
              file=sys.stderr)
        raise SystemExit(1)
    names = sorted(set(re.findall(rb"bigfile[0-9A-Za-z_.]*\.(?:tiger|nfo)", sample)))
    print("container: LIVE (Xbox 360 title update)")
    print("embedded data archives: %d" % len(names))
    for n in names:
        print("  -", n.decode())
    print("note: title updates carry game DATA, not a replacement .xex")


if __name__ == "__main__":
    main()