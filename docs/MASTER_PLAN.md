# rottr-android Master Plan

Static Xbox 360 recompilation of *Rise of the Tomb Raider* to Android arm64.
This is the single source of truth for the project. The coding checklist lives
in [CHECKLIST.md](CHECKLIST.md).

## 1. Goal

Recompile `default.xex` (PowerPC64 big-endian) into arm64 ahead of time and run
it natively on an Android phone, with graphics through DXVK. "Boots" means:
reaches the original entry point, then the engine/menu, then gameplay. Each
boot attempt reveals the next real blocker.

### Current status (M0 + M1 complete)

M0 (decrypt) and M1 (load + import binding) are done: `decrypted_default.xex`
exists (body entropy 7.997 -> 6.626), its import table deobfuscates to 2045
functions (`tools/xex_analyze.py decrypted_default.xex --decrypted`), and the
loader maps the image and binds imports with an UNIMPL log. The full
PPC64 static-recompilation spine is built and host-tested (11/11), independent
of further game code:

```
PPC64 words -> ppc64_decode -> ppc64_lift (IR) -> arm64_emit -> AArch64
                    |                              |
                    +-> ppc64_interp (reference) <-+-> arm64_exec (runs on-device)
```

- `ppc64_decode`: integer subset, validated against `llvm-mc` ground truth.
- `ppc64_lift`: PPC64 -> IR, basic blocks, rlwinm/extsw/srawi/sized mem.
- `ppc64_interp`: reference interpreter over IR + guest memory.
- `arm64_emit`: byte-exact AArch64, every encoding checked vs `llvm-mc`.
- `arm64_exec`: runs emitted code in an mmap'd page on this aarch64 phone and
  matches the interpreter.
- `rottr_ppc2arm`: CLI (raw PPC64 block -> AArch64) for CI/Ghidra.
- `tools/ghidra/ghidra_lift.py`: Ghidra headless function dump.

M0 (decrypt) is the only blocker to real game code.

Milestones (proof required):

| Level | Proof |
|---|---|
| M0 Decrypt | a decrypted XEX whose body entropy < 7.5 and whose imports resolve |
| M1 Load  | PPC64 loader maps the image at 0x82000000, imports bound |
| M2 Entry | recompiled entry point `0x82b00790` executes on arm64 |
| M3 Device| D3D9 device creation succeeds through DXVK |
| M4 Frame | the game presents its own frame (not a diagnostic clear) |
| M5 Menu  | the main menu is visible and responds to input |

## 2. The retail-encryption blocker (do this first)

The bundled `default.xex` is a **retail** XEX: its body is AES/RC4 encrypted
(entropy 7.997). Static recompilation needs a **decrypted** XEX. Decryption
requires the title's 1024-bit RC4 key, which is **not** in the file — it is
derived from the console's per-title key stored in the CPU kernel. Options, in
order:

1. Dump the key from your own console (XeLL / J-Runner / a homebrew key dumper)
   and pass it to `tools/xex_decrypt.py`.
2. Use a **dev/QA** (unsealed) XEX if you have one — those are not encrypted
   and `xex_decrypt.py` just repacks them.

Without a key, M0 cannot be reached and no later milestone is meaningful. The
tool and the loader are built and tested against synthetic decrypted fixtures
so that all host tests pass without the real key.

### Title update (TU3)

`tu00000003_00000000` (LIVE container) is the game's **data** update: 33
`bigfile.update*.tiger` archives + `.nfo` manifests (entropy 4.68). It contains
**no replacement executable** — it does not satisfy M0. Use
`python3 tools/tu_analyze.py tu00000003_00000000` to list its archives. The
runtime mounts these at M4/M5 from the game data folder.

## 3. Reuse, don't rebuild

Reuse from successful projects rather than writing everything from scratch:

- **XenonRecomp / Rosetta** concepts for the PPC64 → arm64 static lifting
  strategy (block-at-a-time, in-memory recompiler, no external toolchain at
  runtime).
- **Ghidra** (headless, in CI) for function discovery and the PPC64 lifting
  reference on the *decrypted* XEX.
- **recomp-kit** style static x86 lifting is *not* the target here (that path is
  x86); we keep its *Windows-compat* layering idea but implement the **Xbox 360**
  kernel surface instead.
- **DXVK** for D3D9 → Vulkan (the game is `D3D9LTCG`, so DXVK's d3d9 is used,
  not d3d11).
- The proven **Android JNI + WSI + boot-report** scaffold and CI from the prior
  `ROTTR` project.

## 4. Graphics backend choice

The game imports `D3D9LTCG` → **DirectX 9**. Backend: **DXVK `d3d9`** →
Vulkan. (LTCG shaders are still DXBC; DXVK handles them. No D3D11 path.)

## 5. CI (GitHub Actions)

Heavy analysis, Ghidra headless lifting, and the arm64 compile run in CI, not
on the phone. Cache the Ghidra project, the decrypted XEX, lifted IR, and
compiled objects between runs keyed by the XEX hash. One build at a time.

## 6. Working loop

1. Take the first unfinished item in [CHECKLIST.md](CHECKLIST.md).
2. Reproduce it; add/extend a host test with synthetic fixtures.
3. Fix the cause. Run the host checks (README).
4. One blocker per commit, `[skip ci]` unless an APK/analysis run is needed.
5. Report: written / host-tested / CI-built / phone-tested separately.

## 7. Rules

- Never commit game files, keys, or tokens. CI never receives the real XEX key.
- No fake success: unimplemented 360 APIs return a documented failure and log
  `UNIMPL module!function`.
- A step is not "done" until a log/report proves it.