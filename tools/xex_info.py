#!/usr/bin/env python3
"""Print the identity of XEX/XEXP files: title id, media id, version, base version.

Usage: tools/xex_info.py FILE [FILE...]
Reads only the header; never modifies a file.
"""
import struct
import sys


def ver(v):
    return "%d.%d.%d.%d" % (v >> 28, (v >> 24) & 15, (v >> 8) & 0xFFFF, v & 255)


def info(path):
    with open(path, "rb") as f:
        head = f.read(0x10000)
    magic = head[:4]
    if magic not in (b"XEX2", b"XEX1", b"XEXP"):
        return f"{path}: not an XEX header (magic {magic!r})"
    flags, pe_off, _res, sec_off, count = struct.unpack(">5I", head[4:24])
    opts = {}
    for i in range(count):
        key, val = struct.unpack(">II", head[24 + 8 * i : 32 + 8 * i])
        opts[key] = val
    out = [f"{path}: magic={magic.decode()} module_flags=0x{flags:08x} "
           f"pe_offset=0x{pe_off:x} optional_headers={count}"]
    ex = opts.get(0x40006)
    if ex is not None and ex + 20 <= len(head):
        media, version, base, title, *_ = struct.unpack(">4I", head[ex : ex + 16])
        out.append(f"   title_id={title:08X} media_id={media:08X} "
                   f"version={ver(version)} base_version={ver(base)}")
    else:
        out.append("   (no execution-info header)")
    out.append(f"   optional header keys: {', '.join(hex(k) for k in sorted(opts))}")
    return "\n".join(out)


if __name__ == "__main__":
    for p in sys.argv[1:]:
        print(info(p))
