#!/usr/bin/env python3
"""decode_audit.py - check our PPC decoder against llvm-mc on a real binary.

Reads the .text section of a decrypted XEX, decodes every word with
`rottr_decode_dump`, and asks llvm-mc (powerpc64) what each distinct
(opcode, extended opcode, our-name) class really is. Any class where our name
disagrees with llvm-mc is a misdecode and fails the audit.

Usage:
    python3 tools/decode_audit.py decrypted_default.xex [--dump build/host/rottr_decode_dump]
Needs llvm-mc on PATH. Never copies game bytes anywhere; prints counts only.
"""
import argparse, collections, re, shutil, struct, subprocess, sys

ALIASES = {  # llvm-mc prints simplified mnemonics; map them to the base op
    "mr": "or", "li": "addi", "lis": "addis", "nop": "ori", "not": "nor",
    # subc/subco are the swapped-operand spellings of the very same encoding.
    "subc": "subfc", "subco": "subfc", "subfco": "subfc",
    # llvm names mfspr/mtspr by the register they touch; the encoding is ours.
    "mflr": "mfspr", "mfctr": "mfspr", "mfxer": "mfspr",
    "mtlr": "mtspr", "mtctr": "mtspr", "mtxer": "mtspr",
    "slwi": "rlwinm", "srwi": "rlwinm", "clrlwi": "rlwinm", "rotlwi": "rlwinm",
    "extlwi": "rlwinm", "clrlslwi": "rlwinm", "rotrwi": "rlwinm",
    "inslwi": "rlwimi", "insrwi": "rlwimi",
    "blr": "bclr", "bctr": "bcctr", "blrl": "bclr", "bctrl": "bcctr",
}

OURS = {"li": "addi", "lis": "addis", "cmpl": "cmpli", "addo": "add", "subfo": "subf",
        "nego": "neg", "mullwo": "mullw"}

def our_base(o):
    o = re.sub(r"[.]+$", "", o)
    return OURS.get(o, o)

def mnemonic_base(m):
    m = ALIASES.get(m, m)
    m = re.sub(r"[.]+$", "", m)
    m = {"sub": "subf", "subo": "subf", "addo": "add", "nego": "neg", "mullwo": "mullw"}.get(m, m)
    if m.startswith(("cmpw", "cmpd")) and m.endswith("i"):
        return "cmpi"
    if m.startswith(("cmplw", "cmpld")) and m.endswith("i"):
        return "cmpli"
    if m.startswith("b") and m not in ("b", "bl", "bclr", "bcctr") and m[1:2] in "dnetfgls":
        return "bc"  # bt/bf/bdnz/beq/bne/blt/bgt/ble/bge...
    if m in ("bl", "ba", "bla"):
        return "b"
    return m

def text_range(d):
    pe = 0x4000
    lf = struct.unpack("<I", d[pe + 0x3c:pe + 0x40])[0]
    n = struct.unpack("<H", d[pe + lf + 6:pe + lf + 8])[0]
    opt = struct.unpack("<H", d[pe + lf + 20:pe + lf + 22])[0]
    so = pe + lf + 24 + opt
    best = None
    for i in range(n):
        vs, va = struct.unpack("<II", d[so + i * 40 + 8:so + i * 40 + 16])
        ch = struct.unpack("<I", d[so + i * 40 + 36:so + i * 40 + 40])[0]
        if ch & 0x20 and (best is None or vs > best[1]):
            best = (va, vs)
    return best

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("xex")
    ap.add_argument("--dump", default="build/host/rottr_decode_dump")
    a = ap.parse_args()
    if not shutil.which("llvm-mc"):
        sys.exit("llvm-mc not found (install llvm)")
    d = open(a.xex, "rb").read()
    va, vs = text_range(d)
    base = 0x4000 + va  # basic-format XEX: file layout == virtual layout
    words = ["%08x" % struct.unpack(">I", d[o:o + 4])[0] for o in range(base, base + vs - 3, 4)]
    ours = subprocess.run([a.dump], input="\n".join(words), capture_output=True, text=True, check=True).stdout.split()
    groups = collections.defaultdict(list)
    for w, o in zip(words, ours):
        v = int(w, 16); op = v >> 26
        key = (op, (v >> 1) & 0x3ff) if op in (4, 19, 30, 31, 59, 63) else (op, 0)
        if op in (58, 62): key = (op, v & 3)
        groups[(key, o)].append(w)
    bad = []; known = 0; unknown = 0
    for (key, o), ws in groups.items():
        if o == "UNKNOWN":
            unknown += len(ws); continue
        known += len(ws)
        h = ws[0]
        r = subprocess.run(["llvm-mc", "-disassemble", "-triple=powerpc64"],
                           input="0x%s 0x%s 0x%s 0x%s" % (h[0:2], h[2:4], h[4:6], h[6:8]),
                           capture_output=True, text=True)
        lines = [l.split()[0] for l in r.stdout.splitlines() if l.strip() and not l.strip().startswith(".")]
        m = mnemonic_base(lines[0]) if lines else "INVALID"
        if m != our_base(o):
            bad.append((len(ws), o, m, h))
    bad.sort(reverse=True)
    print("words in .text: %d   decoded: %d   still UNKNOWN: %d" % (len(words), known, unknown))
    print("misdecoded classes: %d (%d words)" % (len(bad), sum(b[0] for b in bad)))
    for b in bad[:30]:
        print("  %7d  ours=%-8s llvm=%-8s sample=%s" % b)
    sys.exit(1 if bad else 0)

if __name__ == "__main__":
    main()
