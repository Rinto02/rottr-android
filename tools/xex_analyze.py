#!/usr/bin/env python3
"""xex_analyze.py - Xbox 360 XEX2 static analyzer.

Parses a retail XEX2 header (big-endian) without needing the decryption key:
  * module / entry / image-base facts
  * the real import libraries and their function counts (when the import
    table is readable; the retail header stores it outside the plaintext
    optional headers)
  * encryption / compression detection (entropy of the body)

An XEX has two different tables that are easy to confuse:
  * XEX_HEADER_IMPORT_LIBRARIES (0x000103FF) - the OS modules whose functions
    the executable calls. These are the only APIs the runtime must provide.
  * XEX_HEADER_STATIC_LIBRARIES (0x000200FF) - libraries that were linked
    into the executable. They are not imports and must not be reported as
    such.

Usage:
    python3 tools/xex_analyze.py default.xex
    python3 tools/xex_analyze.py decrypted_default.xex --decrypted \
        --json analysis/decrypted.report.json
"""
import argparse
import collections
import json
import math
import struct

# Optional-header keys (XEX2 big-endian keys).
OPT = {
    0x000002FF: "resource_info",
    0x000003FF: "file_format_info",
    0x000005FF: "delta_patch_descriptor",
    0x00000405: "base_reference",
    0x000080FF: "bounding_path",
    0x00008105: "device_id",
    0x00010001: "original_base_address",
    0x00010100: "entry_point",
    0x00010201: "image_base_address",
    0x000103FF: "import_libraries",
    0x00018002: "checksum_timestamp",
    0x00018102: "enabled_for_callcap",
    0x00018200: "enabled_for_fastcap",
    0x000183FF: "original_pe_name",
    0x000200FF: "static_libraries",
    0x00020104: "tls_info",
    0x00020200: "default_stack_size",
    0x00020301: "default_filesystem_cache_size",
    0x00020401: "default_heap_size",
    0x00028002: "page_heap_size_and_flags",
    0x00030000: "system_flags",
    0x00040006: "execution_info",
    0x00040201: "title_workspace_size",
    0x00040310: "game_ratings",
    0x00040404: "lan_key",
    0x000405FF: "xbox360_logo",
    0x000406FF: "multidisc_media_ids",
    0x000407FF: "alternate_title_ids",
    0x00040801: "additional_title_memory",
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
    if e < 0:
        e = len(d)
    return d[off:e].decode("latin1")


def _string_table(d, off):
    """Parse the XEX import string table.

    Layout at `off`:
        u32 size
        u32 count
        char data[size]
    Strings are NUL-terminated and each one is padded to 4 bytes.
    """
    size = be32(d, off)
    count = be32(d, off + 4)
    base = off + 8
    end = min(base + size, len(d))
    strings = []
    o = base
    for _ in range(count):
        if o >= end:
            break
        e = d.find(b"\x00", o, end)
        if e < 0:
            break
        strings.append(d[o:e].decode("latin1", "replace"))
        o = e + 1
        pad = (o - base) % 4
        if pad:
            o += 4 - pad
    return strings


def parse_import_libraries(d, off):
    """Parse XEX_HEADER_IMPORT_LIBRARIES.

    Layout:
        u32 size
        import string table (u32 size, u32 count, data)
        repeated xex2_import_library entries:
            u32 size
            u8  next_import_digest[0x14]
            u32 id
            u32 version
            u32 version_min
            u16 name_index
            u16 count
            u32 import_table[count]

    `size` is the size of the whole import block. Entries start immediately
    after the string table and each one advances by its own `size`.
    """
    libraries = []
    if off <= 0 or off + 12 > len(d):
        return libraries
    total_size = be32(d, off)
    if total_size == 0 or off + total_size > len(d):
        return libraries
    st_size = be32(d, off + 4)
    strings = _string_table(d, off + 4)
    entry = off + 12 + st_size
    block_end = off + total_size
    while entry + 0x28 <= block_end:
        entry_size = be32(d, entry)
        if entry_size < 0x28 or entry + entry_size > block_end:
            break
        name_index = be16(d, entry + 0x24) & 0xFF
        count = be16(d, entry + 0x26)
        name = strings[name_index] if name_index < len(strings) else "?"
        libraries.append({"name": name, "function_count": count})
        entry += entry_size
    return libraries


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
    if 0x000183FF in opts:
        # xex2_opt_original_pe_name: u32 size, then the NUL-terminated name.
        r["original_pe_name"] = cstr(d, opts[0x000183FF] + 4)

    # Security header (size, image size).
    sec = r["security_info_offset"]
    if 0 < sec < len(d) - 8:
        r["security_size"] = "0x%x" % be32(d, sec)
        r["image_size"] = "0x%x" % be32(d, sec + 4)

    # Only XEX_HEADER_IMPORT_LIBRARIES are imports. The 0x000200FF table is
    # static-link metadata and must never be reported as an import set.
    libs = parse_import_libraries(d, opts.get(0x000103FF, 0))
    r["imported_libraries"] = libs
    r["import_library_count"] = len(libs)
    r["imports_resolved"] = bool(libs)
    if libs:
        r["imports_note"] = (
            "Import table parsed directly (no deobfuscation needed): %d "
            "library/libraries, %d imported function slots."
            % (len(libs), sum(lib["function_count"] for lib in libs))
        )
    elif decrypted:
        r["imports_note"] = (
            "No XEX_HEADER_IMPORT_LIBRARIES optional header found. The "
            "0x000200FF table is static-link metadata, not imports."
        )
    else:
        r["imports_note"] = (
            "Retail XEX: the import table is not in the plaintext optional "
            "headers. Analyze the decrypted image with --decrypted."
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
                    help="the input is already decrypted (kept for CLI "
                         "compatibility; the import table is parsed the same "
                         "way when the optional header is present)")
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
