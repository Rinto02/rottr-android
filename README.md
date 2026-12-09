# ROTTR Recompiled

**Project name:** ROTTR Recompiled. This is an Android-native recompilation of *Rise of the Tomb Raider* (2015, `default.xex`, original PE `IntermediateTR2.exe`), targeting **Android arm64**.

The project name and Android app display name are **ROTTR Recompiled**. Use this exact name in new documentation, user-facing labels, logs, and project references. The original game title, *Rise of the Tomb Raider*, is used only when referring to the game itself. Do not use “Rise Recompiled” as the project name.

This is **not** an emulator and **not** a dynamic binary translator. The goal
is to *statically recompile* the PowerPC64 (big-endian) Xbox 360 executable
into arm64 machine code ahead of time, link it against a from-scratch Xbox 360
OS compatibility layer, and present the game's **Xenos GPU command stream**
through **ReXGlue's command processor → Vulkan** on the phone. There is no
host graphics-API translation layer and no CPU/GPU emulator in the runtime.

See [docs/MASTER_PLAN.md](docs/MASTER_PLAN.md) for the full plan and
[analysis/default.report.json](analysis/default.report.json) for the facts
extracted from the bundled `default.xex`.

## Target facts (from `default.xex`)

| Fact | Value |
|---|---|
| Format | XEX2, PowerPC **big-endian** |
| Image base | `0x82000000` |
| Entry point RVA | `0x82b00790` |
| Original PE | `IntermediateTR2.exe` |
| Graphics | guest Xenos command stream; host **Vulkan** |
| Body | **AES-encrypted** (retail XEX, entropy 7.997) |
| Imports | `xboxkrnl.exe` (311), `xam.xex` (230): 541 function slots |
| Game libraries | linked into the guest image, not imported at runtime |

## Pipeline

```
default.xex (retail, encrypted)
   |  tools/xex_decrypt.py   (needs the title's RC4 key - see docs/MASTER_PLAN.md section 2)
   v
decrypted.xex
   |  rexglue codegen (207 generated C++ translation units)
   v
generated C++  --NDK arm64-->  libmain.so (exports SDL_main)
                                   |
                     ReXGlue runtime: xboxkrnl / xam / xbdm
                        Xenos command processor -> Vulkan
                        SDL3 Android window + audio + input
                                   |
                              ROTTR Recompiled APK
```

The legacy host recompiler under `runtime/src/cpu_ppc64` is kept for tests and
tools; it is not the Android runtime.

## Build (host analysis)

```bash
python3 tools/xex_analyze.py default.xex
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host --parallel 2
ctest --test-dir build/host --output-on-failure
```

## Build (Android APK, via GitHub Actions)

The ReXGlue Android build is in `.github/workflows/rexglue-android.yml`.
It runs manually from **Actions -> ReXGlue Android APK -> Run workflow** on
an ARM64 GitHub-hosted runner, using the Android project in this public repo
and the generated C++/XEX checkout from the private `Rinto02/ROTTR-PPC` repo.

Before the first run, add a fine-grained personal access token as the public
repository secret `ROTTR_PPC_TOKEN`. Grant it **Contents: read and write**
access to `Rinto02/ROTTR-PPC` only. The workflow reads the private generated
sources and XEX, builds the arm64-v8a libraries and APK, then uploads the APK
as a prerelease asset in the private repo. The game-derived binary is not
published as an artifact or release in this public repository.

The APK is experimental. It packages the ReXGlue runtime and generated game
code, but device installation, Vulkan presentation and game boot still require
verification. The app expects the owned game image at
`/storage/emulated/0/ROTTR/rottr.iso`; no game data is bundled in the APK.

### Termux note (local host build, optional)

On this device the `clang` symlink resolves its install prefix to `/bin`, which
breaks resource-dir/sysroot detection, and the sdcardfs-backed repo cannot hold
executable scripts. Build with the wrapper copied into a real exec-capable dir:

```bash
cp tools/termux-clang.sh ~/clang && cp tools/termux-clang.sh ~/clang++ 
chmod +x ~/clang ~/clang++
cmake -S . -B ~/rottr-build/host -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_C_COMPILER=~/clang -DCMAKE_CXX_COMPILER=~/clang++
cmake --build ~/rottr-build/host --parallel 2
ctest --test-dir ~/rottr-build/host --output-on-failure
```

## Legal

No game files, keys, or copyrighted assets are committed. You must supply your
own `default.xex` and, for a retail XEX, the decryption key. This project only
contains original code.
