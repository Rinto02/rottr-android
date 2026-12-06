# ghidra_lift.py - Ghidra headless post-script: dump discovered PPC64 functions.
#
# Run headlessly in CI on a *decrypted* XEX loaded as a raw PPC64 image:
#   analyzeHeadless <proj> ghidra.gpr -import decrypted.xex \
#       -postScript ghidra_lift.py <out_dir> -scriptPath tools/ghidra
#
# For every function Ghidra identifies, write a .ppc file of big-endian words
# (the function bytes) plus a manifest. rottr_ppc2arm then lifts each .ppc to
# AArch64. This keeps heavy analysis in Ghidra and lifting in our toolchain.
#
# @category ROTTR
# @runtime Jython
import os

from ghidra.program.model.listing import FunctionManager
from ghidra.util.task import ConsoleTaskMonitor

out_dir = getScriptArgs()[0] if len(getScriptArgs()) > 0 else "."
if not os.path.isdir(out_dir):
    os.makedirs(out_dir)

prog = getCurrentProgram()
fm = prog.getFunctionManager()
monitor = ConsoleTaskMonitor()
names = []
for fn in fm.getFunctions(True):
    body = fn.getBody()
    addr = fn.getEntryPoint()
    size = int(body.getNumAddresses())
    words = []
    a = addr
    for _ in range(size):
        try:
            v = int(prog.getMemory().getShort(a) & 0xFFFF)
        except Exception:
            break
        # big-endian 16-bit read; combine two halves into 32-bit words below
        words.append(v)
        a = a.add(2)
    # pack 16-bit halves into 32-bit big-endian words
    be = bytearray()
    for h in words:
        be.append((h >> 8) & 0xFF)
        be.append(h & 0xFF)
    safe = str(addr).replace(":", "_")
    with open(os.path.join(out_dir, safe + ".ppc"), "wb") as f:
        f.write(bytes(be))
    names.append("%s %d %s" % (addr, size, fn.getName()))

with open(os.path.join(out_dir, "manifest.txt"), "w") as f:
    f.write("\n".join(names) + "\n")
print("ghidra_lift: wrote %d functions to %s" % (len(names), out_dir))