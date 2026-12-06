# ghidra_lift.py - Ghidra headless post-script: dump discovered PPC64 functions.
#
# Runs under Ghidra's Jython (Python 2). For every function Ghidra identifies,
# write raw big-endian instruction bytes to <out>/<name>.ppc and a manifest.
# rottr_ppc2arm then lifts each .ppc to AArch64. Heavy analysis stays in Ghidra;
# lifting stays in our toolchain.
#
# Usage (headless):
#   analyzeHeadless <proj> rottr.gpr -import decrypted.xex \
#       -postScript ghidra_lift.py <out_dir> -scriptPath tools/ghidra
#
# @category ROTTR
# @runtime Jython

import os

args = getScriptArgs()
out_dir = args[0] if len(args) > 0 else "."
if not os.path.isdir(out_dir):
    os.makedirs(out_dir)

prog = getCurrentProgram()
fm = prog.getFunctionManager()
mem = prog.getMemory()

def safe_name(addr, fn):
    s = str(addr).replace(":", "_").replace(" ", "_")
    return "%s_%s" % (s, fn.getName())

count = 0
manifest = []
for fn in fm.getFunctions(True):
    body = fn.getBody()
    addr = fn.getEntryPoint()
    nbytes = int(body.getNumAddresses())
    if nbytes <= 0:
        continue
    # Read raw bytes (memory is big-endian; getByte gives the stored byte).
    buf = bytearray()
    a = addr
    ok = True
    for _ in range(nbytes):
        try:
            buf.append(int(mem.getByte(a)) & 0xFF)
        except Exception:
            ok = False
            break
        a = a.add(1)
    if not ok or len(buf) == 0:
        continue
    # Pad to a 4-byte boundary so rottr_ppc2arm sees whole words.
    while len(buf) % 4 != 0:
        buf.append(0)
    name = safe_name(addr, fn)
    path = os.path.join(out_dir, name + ".ppc")
    f = open(path, "wb")
    f.write(bytes(buf))
    f.close()
    manifest.append("%s %d %s" % (addr, nbytes, fn.getName()))
    count += 1

mf = open(os.path.join(out_dir, "manifest.txt"), "w")
mf.write("\n".join(manifest) + "\n")
mf.close()
print("ghidra_lift: wrote %d functions to %s" % (count, out_dir))