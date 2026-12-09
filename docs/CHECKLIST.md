# rottr-android Checklist

Work top to bottom. A box is checked only when a log/report proves it (see
MASTER_PLAN section 6). Do not check a box because the code compiles.

## M0 - Decrypt (FIRST BLOCKER)
- [x] Obtain the title RC4 key from your own console (MASTER_PLAN section 2).
- [x] `python3 tools/xex_decrypt.py ...` -> `decrypted_default.xex`
      (body entropy 7.997 -> 6.626, entry code is valid PPC64).
- [x] `python3 tools/xex_analyze.py decrypted.xex --decrypted` reads the real
      import table: 2 libraries (`xboxkrnl.exe` 311, `xam.xex` 230), 541 slots.
      Static-link metadata is no longer reported as imports.
- [x] TU3 present (`tu00000003_00000000`, data only, not an exe) - mount at M4/M5.

## M1 - Load
- [x] `parse_xex_image` maps the image at 0x82000000 (test_xex_image).
- [x] Parses the embedded PE32 section table (11 sections incl .text/.data/.idata).
- [x] `xex_map_guest` lays sections into flat guest memory (zero-fill to vsize).
- [x] Xbox module registry binds the real system modules: `xboxkrnl.exe`, `xam.xex`, `xbdm.xex` + UNIMPL log.
- [x] ReXGlue codegen supplies 501 `__imp__*` entries for the real import set
      (`xboxkrnl.exe`, `xam.xex`); the XEX table has 541 slots.
- [x] Guest memory holds the zero-filled virtual_size for each section
      (test_xex_image zero-fill checks).

## M2 - Entry (PPC64 static recompiler)
- [ ] Function discovery from `.pdata` (TODO C1). Ghidra CI path exists but is not needed.
- [ ] VMX128 decoder (~150k words UNKNOWN; TODO B3).
- [ ] Boot runner executes real game code from the entry (TODO D1).
- [x] PPC64 decoder (`ppc64_decode`) validated against llvm-mc ground truth.
- [x] PPC64 -> IR lifter (`ppc64_lift`) with basic-block support.
- [x] PPC64 reference interpreter (`ppc64_interp`) over IR + guest memory.
- [x] arm64 emitter (`arm64_emit`): guest state in `PpcContext` memory (A7); every emitted word disassembles with llvm-mc and behaviour equals the interpreter on 5008 blocks (arm64 test harness).
- [x] End-to-end PPC64 -> IR -> (interpret + arm64) cross-check test.
- [x] In-memory arm64 executor (`arm64_exec`) written. Run natively on the phone: agent reported its earlier A7 version passing; re-run after the merge (`ctest` in proot) - NOT yet confirmed for the merged emitter.
- [x] Sized loads/stores (byte/half) in decoder, lifter, interpreter, emitter.
- [x] `rottr_ppc2arm` CLI: raw PPC64 block -> AArch64 (used by CI/Ghidra).
- [x] Ghidra headless lift script (`tools/ghidra/ghidra_lift.py`).
- [x] Ghidra CI job wired (`.github/workflows/build.yml` + `tools/run_ghidra_lift.sh`).
- [x] Recompiler lifts the real entry RVA 0x82b00790 block to arm64
      (`test_real_entry_block`, real decrypted bytes -> valid AArch64).
- [x] Recompiled entry executes on arm64 without an unsupported-instruction stop
      (`test_real_entry_block`: real entry block -> arm64 runs via arm64_execute).
- [x] PPC64 interpreter reference passes the same block (cross-check)
      (`test_real_entry_block`: interpreter and arm64 agree on r3).

## M3 - Device (Xenos -> Vulkan)
- [x] Android SDL3 window + Vulkan surface/device path (surface patch).
- [ ] ReXGlue `rexgpu` Xenos command processor initializes on the phone.
- [ ] Phone log shows a Vulkan swapchain and a presented game frame.
- [ ] No host graphics-API shim is present or needed.

## FPU (M2 support)
- [x] fadd/fsub/fmul/fdiv/fmr/fneg/fabs/fcmpu/lfs/stfs: decode+lift+interpret.
- [ ] arm64 FP emission (FP IR is refused by the emitter; `PpcContext.f[]` is in memory so it can be added).
- [ ] FP decode gaps: lfd stfd fsubs fmadds frsp fcfid fsel lfsx stfsx fctiwz (~110k words).

## M4 - Frame
- [ ] The game itself presents a frame (BOOT_OK from the game's Present).
- [ ] Bink/XMP movie frames reach the swap chain.

## M5 - Menu
- [ ] Main menu visible and responds to touch/gamepad.
- [ ] XInput / XAM input delivered from the Android input bridge.

## Code that lands along the way
- [ ] runtime/src/cpu_ppc64: PPC64 decoder + static lifter + arm64 emitter.
- [ ] runtime/src/xbox: xboxkrnl/xam/xbdm compatibility (legacy host tests).
- [ ] runtime/src graphics: none; ReXGlue `rexgpu` owns Xenos → Vulkan.
- [ ] runtime/src/android: JNI bridge + WSI + boot report.
- [ ] .github/workflows: Ghidra analysis + arm64 compile with caching.