#!/usr/bin/env python3
"""Run emitted AArch64 blocks in the Unicorn test harness and compare with the interpreter.

Needs `pip install unicorn`. Usage:
    tools/arm64_unicorn_check.py <path-to-rottr_emit_vectors> [cases] [seed]
It runs the vector dumper, executes every block (x0 = context, x1 = memory base)
and compares the final context and guest memory byte for byte against the
reference interpreter. Exit code 1 if anything differs.
"""
import subprocess
import sys

from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UcError
from unicorn.arm64_const import UC_ARM64_REG_X0, UC_ARM64_REG_X1, UC_ARM64_REG_X30

CODE, CTX, MEM, SENT = 0x10000, 0x20000, 0x100000, 0x30000


def parse(text):
    cur = None
    size = None
    for line in text.splitlines():
        k, _, v = line.partition(" ")
        if k == "sizeof_ctx":
            size = int(v)
        elif k == "case":
            cur = {"name": v}
        elif k == "code":
            cur["code"] = b"".join(int(w, 16).to_bytes(4, "little") for w in v.split())
        elif k in ("ctx", "mem", "xctx", "xmem"):
            cur[k] = bytes.fromhex(v)
        elif k == "end":
            yield size, cur


def run(code, ctx, mem):
    uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
    uc.mem_map(CODE, 0x10000)
    uc.mem_map(CTX, 0x4000)
    uc.mem_map(MEM, 0x2000)
    uc.mem_map(SENT, 0x1000)
    uc.mem_write(CODE, code)
    uc.mem_write(CTX, ctx)
    uc.mem_write(MEM, mem)
    uc.reg_write(UC_ARM64_REG_X0, CTX)
    uc.reg_write(UC_ARM64_REG_X1, MEM)
    uc.reg_write(UC_ARM64_REG_X30, SENT)
    uc.emu_start(CODE, SENT, count=100000)
    return bytes(uc.mem_read(CTX, len(ctx))), bytes(uc.mem_read(MEM, len(mem)))


def main():
    exe = sys.argv[1]
    args = [exe] + sys.argv[2:]
    text = subprocess.run(args, capture_output=True, text=True, check=True).stdout
    total = bad = 0
    for size, c in parse(text):
        total += 1
        try:
            ctx, mem = run(c["code"], c["ctx"], c["mem"])
        except UcError as e:
            bad += 1
            print(f"FAULT {c['name']}: {e}")
            continue
        if ctx != c["xctx"] or mem != c["xmem"]:
            bad += 1
            if bad <= 10:
                diffs = [i for i in range(len(ctx)) if ctx[i] != c["xctx"][i]]
                print(f"MISMATCH {c['name']}: ctx bytes differ at {diffs[:8]}"
                      f"{' memory differs' if mem != c['xmem'] else ''}")
    print(f"{total} blocks run in Unicorn, {bad} differ from the interpreter")
    return 1 if bad or total == 0 else 0


if __name__ == "__main__":
    sys.exit(main())
