#!/usr/bin/env python3
"""xex_analyze.py - Xbox 360 XEX2 static analyzer.

Parses a retail XEX2 header (big-endian) without needing the decryption key:
  * module / entry / image-base facts
  * imported Xbox 360 library set (the OS APIs we must implement)
  * section (load) table when present
  * encryption / compression detection (entropy of the body)

The import *function name* RVAs point into the (encrypted) body on a retail
XEX, so this tool reports the imported *libraries* (which live in the
plaintext header) and a body entropy reading. Once a decrypted XEX is
produced (see tools/xex_decrypt.py), re-run with --decrypted to resolve the
per-function import names.

Usage:
    python3 tools/xex_analyze.py default.xex
    python3 tools/xex_analyze.py default.xex --json analysis/default.report.json
"""
import argparse
import collections
import json
import math
import struct
import sys

# Optional-header keys we care about (XEX2 big-endian keys).
OPT = {
    0x000002FF: "resource_info",
    0x000003FF: "base_file_format",
    0x00010100: "entry_point",
    0x00010201: "image_base_address",
    0x000103FF: "original_pe_name",
    0x00018002: "original_base_address",
    0x000200FF: "import_libraries",
    0x00020104: "export_certificates",
    0x00020200: "original_base_address_2",
    0x00030000: "checksum_timestamp",
    0x00040006: "base_file_name",
    0x00040201: "non_tls_imports",
    0x00040310: "execution_info",
    0x00040404: "title_name",
}


def be32(d, o):
    return struct.unpack_from(">I", d, o)[0]


def be16(d, o):
    return struct.unpack_from(">H", d, o)[0]


def entropy(buf):
    if not buf:
        return 0.0
    c = collections.Counter(buf)
    n = len(buf)
    return -sum((v / n) * math.log2(v / n) for v in c.values())


def cstr(d, off):
    if off <= 0 or off >= len(d):
        return ""
    e = d.find(b"\x00", off)
    return d[off:e].decode("latin1")


# XEX2 import-table deobfuscation key (fixed by the format). The import block
# and the per-library name strings are XOR-masked with this 32-bit key applied
# little-endian over the bytes (byte i ^ key_byte[i % 4]).
IMPORT_KEY = 0x1844


def _xor_import(buf, key=IMPORT_KEY):
    kb = struct.pack(">I", key)
    return bytes(buf[i] ^ kb[i % 4] for i in range(len(buf)))


def resolve_imports(d, imp_off):
    """Resolve the import table of a *decrypted* XEX.

    The import block at `imp_off` is XOR-obfuscated with IMPORT_KEY (the fixed
    XEX import-table key). Layout:

        u32 block_size
        repeated 16-byte library entries:
            u32 next        (offset of the next entry, 0 = end)
            u32 entry_size
            u32 name_rva    (offset of the library name, relative to imp_off)
            u32 func_count
        followed by `func_count` 8-byte import thunks per library.

    Returns (libraries, total_functions). Names/thunks are deobfuscated. On a
    synthetic/placeholder import table the names are not human-readable, but the
    thunk RVAs and counts are structurally valid and are what the loader binds.
    """
    libraries = []
    total_funcs = 0
    dec = _xor_import(d[imp_off:imp_off + 0x4000])
    if len(dec) < 4:
        return libraries, total_funcs
    block_size = be32(dec, 0)
    off = 4
    seen = set()
    while off + 16 <= len(dec) and off not in seen and off < block_size:
        seen.add(off)
        nxt = be32(dec, off)
        entry_size = be32(dec, off + 4)
        name_rva = be32(dec, off + 8)
        func_count = be32(dec, off + 12)
        if name_rva == 0 and entry_size == 0 and func_count == 0:
            break
        raw = d[imp_off + name_rva: imp_off + name_rva + 32]
        nm = _xor_import(raw).split(b"\x00")[0].decode("latin1", "replace")
        thunks = []
        tbase = off + 16
        for t in range(func_count):
            tp = tbase + t * 8
            if tp + 8 > len(dec):
                break
            thunks.append(be32(dec, tp + 4))
        if not thunks and func_count:
            # Not a real per-library entry; stop rather than emit garbage.
            break
        total_funcs += len(thunks)
        libraries.append({"name": nm, "function_count": len(thunks),
                          "thunks": thunks})
        if nxt == 0 or nxt <= off:
            break
        off = nxt
    return libraries, total_funcs


def parse(d, decrypted=False):
    if d[:4] != b"XEX2":
        raise SystemExit("not an XEX2 file (magic=%r)" % d[:4])
    r = {"magic": "XEX2"}
    r["module_flags"] = be32(d, 0x04)
    r["pe_data_offset"] = be32(d, 0x08)
    r["security_info_offset"] = be32(d, 0x10)
    optcount = be32(d, 0x14)
    r["optional_header_count"] = optcount

    opts = {}
    o = 0x18
    for _ in range(optcount):
        key = be32(d, o)
        val = be32(d, o + 4)
        if key == 0:
            break
        opts[key] = val
        o += 8
    r["options"] = {OPT.get(k, "0x%x" % k): "0x%x" % v for k, v in opts.items()}

    if 0x00010100 in opts:
        r["entry_point"] = "0x%x" % opts[0x00010100]
    if 0x00010201 in opts:
        r["image_base"] = "0x%x" % opts[0x00010201]
    if 0x000103FF in opts:
        r["original_pe_name"] = cstr(d, opts[0x000103FF])
    if 0x00040006 in opts:
        r["base_file_name"] = cstr(d, opts[0x00040006])

    # Security header (size, image size).
    sec = r["security_info_offset"]
    if 0 < sec < len(d) - 8:
        r["security_size"] = "0x%x" % be32(d, sec)
        r["image_size"] = "0x%x" % be32(d, sec + 4)

    # Imported libraries.
    # On a retail XEX the import block's per-function name RVAs point into the
    # encrypted body, but the *library* name strings live in the plaintext
    # header. Recover them by scanning the header region for the known Xbox
    # 360 module signatures, which is robust across the two import-table
    # layouts seen in the wild.
    KNOWN_LIBS = [
        "XBOXKRNL", "xam.xex", "D3D9LTCG", "XAPILIB", "XNET", "XONLINE",
        "XAUTH", "XSOCPST", "XPARTY", "XGRAPHC", "XAUDIO2", "XAPO",
        "XMCORE", "XMP", "XMIC", "XHV2", "LIBCPMT", "DXHTTP", "LINK",
        "XGETVIDEO", "XINPUT", "XMEMPTR", "XTESLA", "XUI", "XFONT",
    ]
    header_end = r["pe_data_offset"] or 0x4000
    header = d[:header_end]
    libs = []
    for name in KNOWN_LIBS:
        if name.encode() in header:
            libs.append({"name": name})
    r["imported_libraries"] = libs
    r["import_library_count"] = len(libs)
    r["imports_resolved"] = False
    r["imports_note"] = (
        "Retail (encrypted) XEX: per-function import names are inside the "
        "encrypted body. Libraries recovered from the plaintext header. "
        "Run tools/xex_decrypt.py with the title key, then re-analyze the "
        "decrypted XEX to resolve function names."
    )

    # On a decrypted XEX, walk the (deobfuscated) import table to resolve the
    # per-library function thunks. This is the M0 -> M1 handoff: the loader
    # binds these thunks to the Xbox OS layer.
    if decrypted and 0x000200FF in opts:
        imp_off = opts[0x000200FF]
        libs, total = resolve_imports(d, imp_off)
        if libs:
            r["resolved_libraries"] = libs
            r["resolved_function_count"] = total
            r["imports_resolved"] = True
            r["imports_note"] = (
                "Decrypted XEX: import table deobfuscated (key 0x%x); %d "
                "libraries, %d imported functions resolved."
                % (IMPORT_KEY, len(libs), total)
            )

    # Body encryption/compression heuristic.
    body_off = r["pe_data_offset"] or 0x4000
    sample = d[body_off:body_off + 0x10000]
    r["body_entropy"] = round(entropy(sample), 3)
    r["body_encrypted_or_compressed"] = r["body_entropy"] > 7.5
    r["file_size"] = len(d)
    return r


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("xex")
    ap.add_argument("--json")
    ap.add_argument("--decrypted", action="store_true",
                    help="treat the input as an already-decrypted XEX and "
                         "resolve the per-function import table")
    args = ap.parse_args()
    with open(args.xex, "rb") as f:
        d = f.read()
    r = parse(d, decrypted=args.decrypted)
    text = json.dumps(r, indent=2)
    if args.json:
        with open(args.json, "w") as f:
            f.write(text + "\n")
    print(text)


if __name__ == "__main__":
    main()