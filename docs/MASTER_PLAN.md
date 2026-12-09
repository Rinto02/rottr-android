# ROTTR Recompiled — Master Plan

**Project name:** ROTTR Recompiled

Static Xbox 360 recompilation of *Rise of the Tomb Raider* to Android arm64.
This is the historical plan. The current implementation and completion order
are maintained in [ANDROID_COMPLETION_ROADMAP.md](ANDROID_COMPLETION_ROADMAP.md)
and [REXGLUE_PLAN.md](REXGLUE_PLAN.md). Where this older plan conflicts with
the active ReXGlue implementation, follow the ReXGlue documentation.

The project name is **ROTTR Recompiled**. Use that exact name for project
references and user-facing branding. *Rise of the Tomb Raider* refers only to
the original game. Do not use “Rise Recompiled” as a project name.

## 1. Goal

Recompile `default.xex` (PowerPC64 big-endian) into arm64 ahead of time and run
it natively on an Android phone, with graphics through ReXGlue's Xenos command
processor and Vulkan. "Boots" means: reaches the original entry point, then the
engine/menu, then gameplay. Each boot attempt reveals the next real blocker.

The old host graphics-translation plan is removed. This is a static
Android-native port, not an emulator and not a host API shim.

### Current status (2026-12-07)

**Done and proven on the host:** M0 decrypt, M1 load + import binding, and the
CPU spine: decoder (audited against `llvm-mc` over the whole real `.text`: 0
misdecoded), lifter, reference interpreter, and an arm64 emitter that keeps all
guest state in `PpcContext` memory (A7). The emitter matches the interpreter on
5008 blocks in the Unicorn arm64 test harness (`tools/arm64_unicorn_check.py`).

```
PPC64 words -> ppc64_decode -> ppc64_lift (IR) -> arm64_emit -> AArch64
                    |                              |
                    +-> ppc64_interp (reference) <-+-> arm64_exec (aarch64 only)
```

Emitted block ABI: `void block(PpcContext *x0, uint8_t *membase x1)`, ends in
`ret`, `ctx->pc` = next guest pc. No bounds check on guest memory yet.

**Not done (the game cannot boot yet):**
- 260,357 of 3,045,075 `.text` words still decode as UNKNOWN: ~150k VMX128
  vector words, ~33k data/zero words, ~110k scalar words (FP `lfd stfd fsubs
  fmadds frsp fcfid fsel lfsx stfsx fctiwz`, `clrldi dcbt andc mtmsrd mulld divw`...).
- No function discovery (`.pdata`), no boot runner, no run of real game code.
- Xbox OS layer: import binding only; kernel functions are not implemented.
- Graphics (Xenos command stream → Vulkan), file system/TU3 mount, audio, input: skeletons only.
- There is no VMX128 decoder (an earlier placeholder matched no real word; removed).
- arm64 execution of the emitter has been verified in a test harness, not yet on the phone.

See [TODO.md](TODO.md) for the ordered list.

Milestones (proof required):

| Level | Proof |
|---|---|
| M0 Decrypt | a decrypted XEX whose body entropy < 7.5 and whose imports resolve |
| M1 Load | PPC64 loader maps the image at 0x82000000, imports bound |
| M2 Entry | recompiled entry point `0x82b00790` executes on arm64 |
| M3 Device | the Xenos command processor initializes and Vulkan presents |
| M4 Frame | the game presents its own frame (not a diagnostic clear) |
| M5 Menu | the main menu is visible and responds to input |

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
- **ReXGlue `rexgpu`** for the Xenos command stream → Vulkan. The game's linked
  graphics runtime is part of the recompiled guest, so there is no host
  graphics-API shim to write or maintain.
- The proven **Android JNI + WSI + boot-report** scaffold and CI from the prior
  `ROTTR` project.

## 4. Graphics backend choice

The recompiled guest code writes a **Xenos GPU command stream**. Backend:
**ReXGlue `rexgpu`** → Vulkan. There is no host D3D shim, no DXBC translator,
and no emulator; shaders are translated from the Xenos microcode by ReXGlue's
GPU backend.

## 5. CI (GitHub Actions)

The APK build and host tests run in CI (the repository uses the normal SHA-1
object format). Heavy analysis runs on the phone in proot or in CI. Cache the
Ghidra project, the decrypted XEX, lifted IR, and compiled objects between runs
keyed by the XEX hash. One build at a time.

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
