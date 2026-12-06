#!/usr/bin/env python3
"""census.py - opcode census of a decrypted XEX body.

Decodes every 4-byte big-endian word in the executable region and tallies the
primary opcode + extended opcode, so we know exactly which instructions the
game uses and which our decoder/lifter must cover.

Usage:
    python3 tools/census.py decrypted_default.xex [--base 0x82000000] [--entry 0x82b00790]
"""
import argparse
import collections
import struct

# Primary opcode names (subset we care about).
OP6 = {
    10: "cmpl", 11: "cmpi", 12: "cmpli", 13: "cmplwi",
    14: "addi", 15: "addis", 16: "bc", 17: "sc", 18: "b", 19: "bclr/bcctr",
    20: "rlwimi", 21: "rlwinm", 23: "rlwnm", 24: "ori", 25: "xori",
    26: "clears", 27: "xoris", 28: "andi", 29: "andis",
    31: "X-form/XO", 32: "lwz", 33: "lbz", 34: "lha", 35: "lhz",
    36: "stw", 37: "stwu", 38: "stb", 39: "stbu", 40: "sth", 41: "sthu",
    42: "lwa", 43: "lhau", 44: "ld", 46: "std", 47: "stdu",
    48: "fXX", 59: "fXX.A", 63: "fXX.B",
}

def be32(b, o):
    return struct.unpack_from(">I", b, o)[0]

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("xex")
    ap.add_argument("--base", type=lambda x: int(x, 0), default=0x82000000)
    ap.add_argument("--entry", type=lambda x: int(x, 0), default=None)
    args = ap.parse_args()
    d = open(args.xex, "rb").read()
    pe = be32(d, 0x08)
    body = d[pe:]
    prim = collections.Counter()
    xo = collections.Counter()
    n = len(body) // 4
    for i in range(n):
        w = be32(body, i * 4)
        op = w >> 26
        prim[op] += 1
        if op == 31 or op == 19:
            xo[(w >> 1) & 0x3FF] += 1
    print("words:", n)
    print("== primary opcodes ==")
    for op, c in prim.most_common():
        print("  %2d %-12s %d" % (op, OP6.get(op, "?"), c))
    print("== extended (op31/19) top ==")
    for k, c in xo.most_common(20):
        print("  xo=%d %d" % (k, c))

if __name__ == "__main__":
    main()