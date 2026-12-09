# TODO for the code agent

Read `docs/AGENT_GUIDE.md` first (facts, rules, patch policy). Work top to bottom.
Tick a box only when its **Done when** line is proven by output you pasted into
the commit message or report. One task per commit, message ends with `[skip ci]`.

> **2026-12-07: the project switched to ReXGlue for the recompiler and runtime.
> Follow `docs/REXGLUE_PLAN.md` (R1-R5) first. Sections B-E below are kept for
> reference and are no longer on the critical path.**
>
> **2026-12-08: R3 (codegen) and R4 (desktop link) are done; R5 (Android) is in
> progress and stopped mid-cross-build. See `docs/REX_LOG.md` for the evidence,
> the SDK patch in `patches/`, and the exact stopping point.**

## Where to run things

- **Use the proot Ubuntu for everything** (start it with the `linux` alias; it opens
  in the Download directory). Termux native lacks the tools; do not fight it.
- One-time install inside it:
  `apt update && apt install -y git cmake g++ clang llvm make python3 ninja-build default-jre-headless`
  (`llvm` provides `llvm-mc`, which the decode audit needs.)
- Keep the repo clone and the build folder in the proot home (`~`), NOT under
  Download/shared storage: executables cannot run from there. Build with
  `cmake -S . -B ~/build && cmake --build ~/build -j2 && ctest --test-dir ~/build`
  (`-j2` or lower to avoid out-of-memory kills).
- It is arm64 Ubuntu, so the arm64 tests run natively. No Vulkan there; the
  graphics proof (E1) must come from the phone app log.
- Game folder: `export ROTTR_GAME_DIR=<path the user gave you>`; decrypted file:
  `export XEX=<path>/decrypted_default.xex`. Reading game files from Download is fine.
- Never commit game files, keys or TU data. Run `git status` before each commit.

## A. Foundation (nothing boots until this is right)

- [x] **A1. Track game files.** `python3 tools/game_files.py scan`.
  Done when: it prints the file count and `analysis/local/game_manifest.json` exists
  (it must stay untracked).
  Done: `scanned 84 files -> analysis/local/game_manifest.json` (git-ignored).
- [x] **A2. Baseline audit.** Build `rottr_decode_dump`; run
  `python3 tools/decode_audit.py $XEX --dump <build>/rottr_decode_dump`.
  Done when: `misdecoded classes: 0` (needs `llvm-mc`: use proot if Termux lacks it).
  Done: `words in .text: 3045075   decoded: 2583924   still UNKNOWN: 461151`,
  `misdecoded classes: 0 (0 words)`.
- [x] **A3. CPU context.** Add `PpcContext` (r0-r31, f0-f31, v0-v127, CR 8x4 bits,
  LR, CTR, XER with carry, FPSCR). Done when: a unit test sets/reads every field.
  Done: `runtime/src/cpu_ppc64/ppc_context.h`, `ppc_context: 624 checks, 0 failures`.
- [x] **A4. Big-endian guest memory.** Load/store helpers for 1/2/4/8 bytes with
  byte swap; no native-endian access anywhere in the interpreter.
  Done when: test stores `0x11223344` and the 4 bytes read back are 11 22 33 44.
  Done: `runtime/src/cpu_ppc64/ppc_memory.h`, `ppc_memory: 33 checks, 0 failures`.
- [x] **A5. Re-lift existing instructions correctly** on that model: `lwz` 4 bytes
  zero-extended, `lha` sign-extended, update forms write back the base register,
  record bit (`.`) sets CR0, `addic`/`subfc` carry, `cmpw/cmplw/cmpwi/cmplwi` set CR.
  Done when: each has a test with the expected value computed by hand, and the
  decode audit is still 0.
  Done: `ppc64_interp: 74 checks, 0 failures` (hand-computed `lwz`/`lha`/`lwzu`/
  `stwu`/`addic`/`subfc`/`cmpw`/`cmplw`/`cmpwi`/`cmplwi`/`andi.` cases);
  audit `decoded: 2634192  still UNKNOWN: 410883  misdecoded classes: 0`.
  Also fixed: 16-bit immediate sign extension in the decoder (`-1` decoded as
  4294967295); `lwz`/`lwa`/`stw`/`lha` widths.
- [x] **A6. Branches.** `b`, `bl` (sets LR), `bc` with BO/BI and CTR decrement, `bclr`,
  `bcctr`, `mflr`, `mtlr`, `mtctr`.
  Done when: tests for a counted loop and a call/return pair pass in the interpreter.
  Done: `ppc64_interp: 98 checks, 0 failures` — `bdnz` loop over 5 iterations
  (`r3=5, ctr=0, steps=14`), `bl` -> callee -> `blr` (`r3=47, lr=0 after mtlr,
  8 steps`), `beq` taken / `bne` not taken on CR0.EQ, `bctr` through CTR, and
  `mflr`/`mtctr`. New `interp_run_mem` runs block after block from guest memory.
  Audit: `decoded: 2709756  still UNKNOWN: 335319  misdecoded classes: 0`.
- [x] **A7. Replace the one-to-one register mapping** (guest r30 clobbers arm x30).
  Emitter works from `PpcContext` in memory (x0 = ctx, x1 = guest memory base,
  blocks end in `ret`, ctx->pc = next guest pc; see `arm64_emit.h`).
  Host-verified: 5008 random+directed blocks run in the Unicorn arm64 test harness
  (`tools/arm64_unicorn_check.py build/rottr_emit_vectors 5000`) give a context
  and memory identical to the interpreter. **Still to do on the phone (arm64):**
  run `ctest` in proot; `arm64_exec` then runs the same 3000 blocks natively and
  must print `identical to the interpreter`. Emitted code has no bounds check on
  guest memory and FP IR is not emitted yet (B-section work).

## B. Cover the instructions the game really uses

Use `tools/decode_audit.py` output (UNKNOWN list) as the work list, most frequent first.
Audit now (verified 2026-12-07): `decoded: 2784718  still UNKNOWN: 260357  misdecoded classes: 0`.
UNKNOWN breakdown: VMX128 (primary 4/5/6) ~149.7k; zero/data words ~32k;
scalar ~110k (lfd 13.4k, fsubs 11k, stfd 8.5k, fmadds 6.8k, frsp 6.4k, fcfid 5.3k,
fsel 3.5k, lfsx 1.8k, fctiwz 1.5k, clrldi 1.4k, dcbt 1.3k, stfsx 1.1k, andc 0.9k,
mtmsrd 0.9k, fctidz 0.8k, lhzx 0.8k, mulld 0.7k, divw 0.7k, fsqrts, rldicr, stfsu, addze).

- [x] **B1.** Integer: done by the agent (lwzx stwx lbzx stbx mulli subfic twi cntlzw
  slw srw extsb extsh divwu subfe in decode/lift/interp; audit 0 misdecoded).
  Remaining integer gaps from the list above: `clrldi/rldicr` (64-bit rotates),
  `andc`, `mulld`, `divw`, `lhzx`, `addze`, `dcbt`, `mtmsrd`.
  Done when each is decoded, lifted, interpreted, hand-value tested, audit 0.
- [ ] **B2.** Floating point. Partly done (fmuls fadds fcmpu fmr lfs stfs decode).
  Still UNKNOWN: `lfd stfd fsubs fmadds fmsubs fnmsubs frsp fcfid fctiwz fctidz fsel
  fsqrts lfsx stfsx stfsu`. Done when tests compare against values computed in C
  with the same rounding.
- [ ] **B3.** VMX128: write a decoder from the Xenon VMX128 encoding (llvm-mc cannot
  decode them). The earlier placeholder matched no real word and was removed. Done when the opcode histogram of `.text` has no VMX128 word
  left as UNKNOWN. This is the biggest block (~150k words).
- [ ] **B4.** Re-run the audit. Done when: UNKNOWN words in `.text` are only data.
- [ ] **B5. Emit more from the arm64 emitter:** FP ops (`PpcContext.f[]` is in
  memory), 64-bit rotates, divides, and vector ops once decoded. Every change must
  keep `arm64_unicorn_check.py` at 0 differences. Add a bounds/guard-page strategy
  for guest memory (reserve 4 GiB, `membase + addr`).

## C. Function discovery and loading

- [ ] **C1. Function table** from `.pdata` plus the entry point; write
  `analysis/local/functions.json` (local only). First verify the `.pdata` entry
  format on the real file. Done when: count of functions printed and every
  function start decodes as valid code.
- [x] **C2.** `tools/xex_analyze.py --decrypted`: read the real import table.
  Done: JSON lists 2 libraries (`xboxkrnl.exe` 311, `xam.xex` 230) and 541
  function slots; the 0x000200FF static-link table is not treated as imports.
- [ ] **C3. Loader.** Map every section at `0x82000000` with full virtual size,
  zero-fill, apply `.reloc` if present. Done when: test reads entry words from
  guest memory and they equal the file.
- [ ] **C4. Import binding.** Every import points to an Xbox OS function; missing
  ones log `UNIMPL module!function` and return the documented failure.
  Done when: a run prints the UNIMPL list and no fake success.

## D. Run the game

- [ ] **D1. Boot runner** that loads the decrypted file and runs from `0x82b00790`
  through the interpreter with a call log (last 50 calls, last 32 RIPs, registers
  on stop), like `rottr_host_boot` in the old project. Done when: it prints the
  first real stop reason.
- [ ] **D2.** Implement the kernel functions the boot calls first (memory,
  threads, critical sections, events, time, file I/O). Done when: each new
  function has a test and the next stop moves forward. Repeat; list every stop in
  `docs/BOOT_LOG.md` with the function that fixed it.
- [ ] **D3. Runtime patches** only per the patch policy in the guide.
  Done when: each applied patch logs `PATCH <name> applied`.
- [ ] **D4. arm64 execution** of recompiled blocks replaces the interpreter
  where results match it. Done when: same boot output from both.

## E. Graphics, data, menu (needs the phone)

- [ ] **E1.** ReXGlue `rexgpu` Xenos command processor on Android arm64; Vulkan
  device and swapchain. Done when: phone log shows the command processor and a
  presented frame.
- [ ] **E2.** Mount TU3 `bigfile.update*.tiger` and the base game archives.
  Done when: the engine opens its first data file through the virtual file system.
- [ ] **E3.** Audio (XAudio2), video (Bink/XMP), input (XInput) bridges.
  Done when: each has a phone log line proving first use.
- [ ] **E4.** First frame drawn by the game, then main menu, then touch input.
  Done when: screenshot or log proof for each; report which patches were active.

## What is left, in order (honest summary)

1. Phone check of A7: `ctest` in proot must show `arm64_exec ... identical to the interpreter`.
2. B2/B3/B4: finish decoding (FP, VMX128).
3. C1-C4: function table, imports, loader, import binding with UNIMPL log.
4. D1-D2: boot runner on the interpreter; implement kernel functions as the boot hits them.
5. D4: run recompiled arm64 blocks instead of interpreting.
6. E1-E4: Xenos/Vulkan device, TU3 files, audio/input, first frame, menu.

## Report format (every task)

`written: yes/no | host-tested: <what ran> | audit: <decode_audit numbers> |
phone-tested: yes/no/not run`
