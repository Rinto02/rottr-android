#!/usr/bin/env python3
"""xex_decrypt.py - Decrypt / repack an Xbox 360 XEX2 for static recompilation.

A *retail* XEX stores its code/data body RC4-encrypted. Static recompilation
needs a decrypted body. This tool:

  * detects whether the input is already decrypted (low body entropy) and, if
    so, copies it through unchanged (dev/QA "unsealed" XEX path);
  * otherwise RC4-decrypts the load regions using the title key.

The title key is 16 bytes and is NEVER stored in this repo. Supply it with
--key as 32 hex chars, or place it in a file given by --key-file. Without a
key the tool refuses to run on an encrypted XEX and tells you how to dump one
(see docs/MASTER_PLAN.md section 2).

Usage:
    python3 tools/xex_decrypt.py default.xex decrypted.xex --key 00112233445566778899aabbccddeeff
    python3 tools/xex_decrypt.py default.xex decrypted.xex --key-file key.bin
"""
import argparse
import collections
import math
import struct
import sys


def be32(d, o):
    return struct.unpack_from(">I", d, o)[0]


def entropy(buf):
    if not buf:
        return 0.0
    c = collections.Counter(buf)
    n = len(buf)
    return -sum((v / n) * math.log2(v / n) for v in c.values())


def rc4(key, data):
    S = list(range(256))
    j = 0
    for i in range(256):
        j = (j + S[i] + key[i % len(key)]) & 0xFF
        S[i], S[j] = S[j], S[i]
    out = bytearray(len(data))
    i = j = 0
    for k, b in enumerate(data):
        i = (i + 1) & 0xFF
        j = (j + S[i]) & 0xFF
        S[i], S[j] = S[j], S[i]
        out[k] = b ^ S[(S[i] + S[j]) & 0xFF]
    return bytes(out)


def load_key(args):
    if args.key:
        k = bytes.fromhex(args.key)
    elif args.key_file:
        with open(args.key_file, "rb") as f:
            k = f.read()
    else:
        k = None
    if k is not None and len(k) != 16:
        raise SystemExit("key must be 16 bytes (32 hex chars), got %d" % len(k))
    return k


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("output")
    ap.add_argument("--key")
    ap.add_argument("--key-file")
    args = ap.parse_args()

    with open(args.input, "rb") as f:
        d = bytearray(f.read())
    if d[:4] != b"XEX2":
        raise SystemExit("not an XEX2 file")

    pe = be32(d, 0x08)
    body = bytes(d[pe:pe + 0x10000])
    ent = entropy(body)

    if ent < 7.5:
        print("body already decrypted (entropy %.3f); copying through" % ent)
        with open(args.output, "wb") as f:
            f.write(d)
        return

    key = load_key(args)
    if key is None:
        print(
            "ERROR: encrypted retail XEX (entropy %.3f) and no key supplied.\n"
            "Dump the title key from your own console, then re-run with\n"
            "  --key <32 hex chars>   or   --key-file <16-byte file>.\n"
            "See docs/MASTER_PLAN.md section 2." % ent,
            file=sys.stderr,
        )
        raise SystemExit(2)

    # Decrypt everything from the first load region to end of file. Real XEX
    # decryption walks the load table; for a single-region title this is the
    # whole body. Multi-region titles are handled by xex_analyze + per-region
    # keys in a follow-up.
    d[pe:] = rc4(key, bytes(d[pe:]))
    with open(args.output, "wb") as f:
        f.write(d)
    print("decrypted body -> %s" % args.output)


if __name__ == "__main__":
    main()