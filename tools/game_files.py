#!/usr/bin/env python3
"""game_files.py - track the game files that live OUTSIDE this repo.

Records size + SHA-256 of every file under the game folder in a local manifest
(analysis/local/game_manifest.json, git-ignored) and reports what changed since
the last scan. Game files are never copied, uploaded or committed.

Usage:
    python3 tools/game_files.py scan  /path/to/game      # write/refresh manifest
    python3 tools/game_files.py check /path/to/game      # compare, exit 1 on change
    ROTTR_GAME_DIR=/path/to/game python3 tools/game_files.py check
"""
import argparse, hashlib, json, os, sys

MANIFEST = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..",
                        "analysis", "local", "game_manifest.json")

def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()

def scan(root):
    out = {}
    for dp, _, fns in os.walk(root):
        for fn in sorted(fns):
            p = os.path.join(dp, fn)
            rel = os.path.relpath(p, root).replace(os.sep, "/")
            out[rel] = {"size": os.path.getsize(p), "sha256": sha256(p)}
    return out

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["scan", "check"])
    ap.add_argument("root", nargs="?", default=os.environ.get("ROTTR_GAME_DIR"))
    a = ap.parse_args()
    if not a.root or not os.path.isdir(a.root):
        sys.exit("give the game folder, or set ROTTR_GAME_DIR")
    cur = scan(a.root)
    if a.cmd == "scan":
        os.makedirs(os.path.dirname(MANIFEST), exist_ok=True)
        with open(MANIFEST, "w") as f:
            json.dump(cur, f, indent=1, sort_keys=True)
        print("scanned %d files -> %s" % (len(cur), os.path.normpath(MANIFEST)))
        return
    if not os.path.exists(MANIFEST):
        sys.exit("no manifest yet: run 'scan' first")
    old = json.load(open(MANIFEST))
    added = sorted(set(cur) - set(old)); gone = sorted(set(old) - set(cur))
    changed = sorted(k for k in set(cur) & set(old) if cur[k] != old[k])
    for k in added: print("ADDED   ", k)
    for k in gone: print("REMOVED ", k)
    for k in changed: print("CHANGED ", k)
    print("%d files, %d added, %d removed, %d changed" % (len(cur), len(added), len(gone), len(changed)))
    sys.exit(1 if (added or gone or changed) else 0)

if __name__ == "__main__":
    main()
