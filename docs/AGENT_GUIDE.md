# Agent guide: what to do next, and what is really true today

For the coding agent working in this repo. Read all of it before changing code.
Setup is already done. The game files are on the user's phone, outside the repo.

## 1. Game files (never in the repo)

- The user will give you the folder path. Export it once per session:
  `export ROTTR_GAME_DIR=/path/to/game`
- Track the files: `python3 tools/game_files.py scan` (first time), then
  `python3 tools/game_files.py check` before each work session. It stores sizes
  and SHA-256 hashes in `analysis/local/` (git-ignored). If a file changed,
  re-run the analysis steps instead of trusting old results.
- The decrypted executable is `decrypted_default.xex`; TU3 is the title update
  folder `tu00000003_00000000` (data archives only, no executable).
- Never `git add` game files, keys or TU data. Run `git status` before every
  commit. Never paste game bytes into issues or logs; counts and addresses only.

## 2. Verified facts about the real decrypted file (measured, not assumed)

- Valid decrypted XEX: header `XEX2`, PE image at file offset `0x4000`, `MZ` there.
  The PE section table is **packed**: sections are contiguous in the file at
  their raw pointers, which are smaller than their RVAs (`.text` RVA `0x170000`,
  raw pointer `0x160600`). So a guest address maps to
  `0x4000 + raw_pointer + (rva - section_rva)`; `0x4000 + rva` is **wrong** and
  points 0xfa00 further into `.text`.
- Entry `0x82b00790` (absolute VA in the optional header; the loader normalises
  it to RVA `0x00b00790`), image base `0x82000000`. `.text` is RVA `0x170000`,
  size `0xb9db4c` = 3,045,075 instruction words; the entry is at file `0xaf4d90`.
  Its first word is `xor`, the second `twi` (opcode 3, not decoded yet), so a
  block started at the entry currently holds one instruction. `docs/TODO.md` A2
  and `test_real_entry_block` (run with `XEX=...`) cover this.
- Sections: `.rdata .pdata .shader .text .data .XBMOVIE .tls .XEXID .idata .XBLD .reloc`.
  `.pdata` (`0xab000`, `0x3d968` bytes) should list function start addresses and sizes (verify the
  entry format on the real file first): try it for function discovery before Ghidra.

## 3. What was wrong and is now fixed (decoder)

The previous decoder had invented opcode numbers and swapped registers. On the
real `.text` about 559,000 words (18%) decoded as the wrong instruction, for
example `lbz` as `lha`, `lhz` as `sth`, `lwzx` as `sraw`, `bcctr` as `bclr`.
The old tests passed because they encoded the same mistakes.

Now fixed, and proved by `tools/decode_audit.py` (0 misdecoded classes against
`llvm-mc` over the whole `.text`):

- Convention: `PpcInsn.rd` is always the destination, `ra` the first source,
  `rb` the second. Logical, shift, rotate and extend instructions swap the
  manual's rS/rA fields to match.
- Logical immediates are zero-extended. `bc` displacement is signed bytes.
- Guest `r31` no longer maps to arm `x31` (the zero register); it maps to `x17`.

Run the audit after ANY decoder change:
```
cmake --build build/host --target rottr_decode_dump
python3 tools/decode_audit.py $ROTTR_GAME_DIR/../decrypted_default.xex --dump build/host/rottr_decode_dump
```
(use the real path of your decrypted file). It must print `misdecoded classes: 0`.
It checks instruction names, not register fields: still add a test per new
instruction with fields checked against `llvm-mc`.

## 4. What is still NOT real (do not claim otherwise)

The IR, interpreter and emitter are a toy and cannot run the game yet:

- The **arm64 emitter** now works on `PpcContext` in memory (A7): a block is
  entered with `x0 = PpcContext*`, keeps that pointer in x28, and loads/stores
  guest registers through memory. Guest r30/r31 are ordinary registers again.
  Memory operands are big-endian (`rev`/`rev16` after the load, before the
  store) and the effective address is computed in a register, so negative
  offsets work. Still missing on the memory side: no bounds check (the
  interpreter's `BigEndianMem` has one), no indexed (`lwzx`) or update forms.
- The interpreter now has the right widths (`lwz` = 4 bytes zero-extended, `lwa`
  and `lha` sign-extended, `stw` = 4 bytes), writes the base register back for
  update forms (`lwzu`, `stwu`, `lhau`, `ldu`, ...), sets `XER.CA` for `addic`
  and `subfc`, and sets CR fields for `cmpw/cmplw/cmpwi/cmplwi` and for every
  instruction with the record bit (`.`). The emitter models none of that (CR,
  carry, update): `arm64_emit_ir` returns false for such instructions.
- The interpreter models LR and CTR (`bl` links, `bclr`/`bcctr` return through
  them, `bc` evaluates BO/BI and decrements CTR, `mflr`/`mtlr`/`mtctr` work), and
  `interp_run_mem` runs block after block from a guest image. The **emitter**
  reads/writes LR and CTR in `PpcContext` too (`mflr`/`mtlr`/`mtctr` emit) and a
  plain `blr` becomes the block's `ret`. It still refuses link (`bl`),
  conditional (`bc`) and CTR-indirect branches, and it does not write CR, so
  `cmp*` is emitted but its flags are unused. 32-bit results of logical
  instructions are not zero-extended to 64 bits in the interpreter.
- A branch to address 0 ends a `interp_run_mem` run (so a return with an unset
  LR stops instead of looping) — a placeholder until the loader maps the real
  guest addresses and the Xbox kernel provides a real stack.
- Floating point and all vector instructions are not emitted. Primary opcode 59
  (single precision) is not decoded.
- 260,357 words (8.5%) still decode as UNKNOWN (measured on the retail image
  with `tools/decode_audit.py`: `decoded: 2784718  still UNKNOWN: 260357`,
  `misdecoded classes: 0`). Biggest classes: indexed loads/stores (`lwzx`,
  `stwx`), floating point (`lfd`, `stfd`, `fmuls`, `fadds`, `fsubs`, `fmadds`),
  plus VMX128 vector words and data inside `.text` (llvm-mc cannot decode
  VMX128 correctly).

## 5. Steps to complete, in order

Each step ends with a test that fails before the change and passes after, plus a
real-binary check. One blocker per commit, `[skip ci]`.

1. **Redesign the CPU model.** One `PpcContext` struct (r0-r31 as 64-bit, f0-f31,
   v0-v127, CR as 8 fields, LR, CTR, XER with carry, FPSCR). Guest memory access
   goes through big-endian load/store helpers. The interpreter is the reference.
2. **Re-lift and re-test the existing instructions** on that model: widths,
   sign extension, update forms, record bits (`.`), carry, branches with LR/CTR.
   Cross-check interpreter against `llvm-mc` encodings and hand-computed results.
3. **Cover the UNKNOWN list in section 4 by frequency.** Run `tools/census.py`
   and `tools/decode_audit.py` after each batch.
4. **Function discovery** from `.pdata` entries plus the entry point; write a
   function table (address, size). Check it against Ghidra output in CI.
5. **XEX imports.** Extend `tools/xex_analyze.py` with `--decrypted` to read the
   import table and resolve ordinals to names per library (`imports_resolved=true`).
6. **Loader + Xbox OS layer.** Map sections at `0x82000000`; implement the
   kernel functions in the order the boot calls them. Unimplemented functions log
   `UNIMPL module!function` and return a documented failure.
7. **Run the entry point** and fix each stop until it reaches the engine.
8. **Graphics** (ReXGlue Xenos command processor → Vulkan), then data (TU3
   archives), audio/video, input, menu. See `docs/CHECKLIST.md` for the proof
   each milestone needs.

## 6. Runtime patches (to reach boot sooner, honestly)

Allowed, because the original files stay untouched:

- A patch table in the repo (for example `patches/*.toml`) that the recompiler
  or loader applies at run time: replace one guest function with a host
  implementation, or skip a call whose subsystem is not needed yet (telemetry,
  crash reporting, network sign-in screens).
- Every patch has: a name, the guest address, the reason, and a removal
  condition. When applied it logs `PATCH <name> applied at <addr>`.
- A patch may implement a function for real, or fail it in the documented way.
  It must never make a check look successful.

Not allowed:

- Editing, repacking or redistributing the user's game files or the TU data.
- Forging licence, signature, profile or online checks, or returning fake
  success so a milestone box can be ticked.
- Hiding an unimplemented function. Patched boots must be reported as
  "booted with patches: <list>".

## 7. Reporting format

After each task, report four separate lines: written / host-tested / audit result
(`decode_audit` numbers) / phone-tested. Say "not tested" when it is not.
