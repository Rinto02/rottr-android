# Termux guide: build, test and push-forward the Xbox 360 port

This guide takes you from a fresh Termux to the point where you can run the real
tests, decode your own `default.xex`, and keep fixing the next blocker until the
game boots. Every command below exists in this repo and was checked, unless it
is marked **(untested)**.

## 0. Read this first (honest expectations)

- **The game does not boot today.** Per [CHECKLIST.md](CHECKLIST.md) the project
  is at M1/M2: the PowerPC decoder, lifter, arm64 emitter and XEX loader exist
  and pass host tests. The Xbox kernel/XAM layer, VMX128 vector instructions,
  floating-point emission and the D3D9 path are not done.
- There is no shortcut that boots it in one session. "Boot" means five proofs
  (M1 load, M2 entry runs, M3 DXVK device, M4 first frame, M5 menu), each one
  found by running and fixing the next blocker.
- **Termux can do:** build the C++ code, run all host tests, decrypt and analyze
  your XEX, count which instructions the game uses, and run the recompiler on
  code blocks. **Termux should not do:** Ghidra analysis (Java, heavy; the CI
  job does it) and the final APK (CI builds it).
- Legal: use only your own copy of the game. Never commit `default.xex`, the
  decrypted file, keys or the title update. `.gitignore` already blocks them.

## 1. Install Termux and tools

1. Install Termux from **F-Droid** or its GitHub releases, not the Play Store.
2. Open it and run:

```bash
pkg update -y && pkg upgrade -y
pkg install -y git cmake clang make python ninja
termux-setup-storage        # allow storage access, then tap Allow
```

3. Check the compiler version:

```bash
clang --version
ls $PREFIX/bin | grep clang
```

`tools/termux-clang.sh` pins `clang-21` and `lib/clang/21`. If your Termux has a
different major version (for example 20), edit those two numbers in the wrapper
before building. **(untested on other versions)**

## 2. Get the code (inside Termux's home, not /sdcard)

The shared-storage folder cannot hold executable files, so keep the repo and
build directory under `$HOME`:

```bash
cd ~
git clone https://github.com/Rinto02/rottr-android
cd rottr-android
```

## 3. Build and run the host tests

```bash
REPO=$HOME/rottr-android bash tools/build_host.sh
```

This copies the clang wrapper into `$HOME`, builds into `~/rottr-build/host`
with 2 jobs and runs `ctest`. Success ends with `OK: .../rottr-build/host`.

On a phone with little RAM, if the compiler is killed, change `--parallel 2` to
`--parallel 1` in `tools/build_host.sh`.

All tests should pass. On a non-aarch64 computer the `arm64_exec` test prints
`SKIP` (it needs a phone CPU); on your phone it really runs the emitted arm64
code.

## 4. Put your game files in place

Make a private folder that is **not** inside the repo:

```bash
mkdir -p ~/game
cp /sdcard/Download/default.xex ~/game/      # adjust to where yours is
ls -l ~/game
```

If your file is a retail XEX its body is encrypted. Decrypting needs the title
key from your own console (see MASTER_PLAN section 2). Do not paste the key into
chat, issues or commits.

```bash
python3 tools/xex_decrypt.py ~/game/default.xex ~/game/decrypted_default.xex \
        --key-file ~/game/key.bin
python3 tools/xex_analyze.py ~/game/decrypted_default.xex
python3 tools/census.py ~/game/decrypted_default.xex
```

- `--key-file` takes a raw 16-byte file. To pass the key on the command line
  instead, use `--key` with 32 hex characters (it stays in your shell history,
  so prefer the file).
- `xex_analyze.py` prints headers, sections and imports.
- `census.py` counts every PowerPC instruction the game uses. This is your
  to-do list: implement the most frequent missing instructions first.
- A successful decrypt makes the body entropy drop (about 7.997 to about 6.6 for
  this game, as recorded in the checklist).

## 5. Work loop that leads to a boot

Repeat until the milestone box in [CHECKLIST.md](CHECKLIST.md) is proven:

1. Pick the first unchecked item (top to bottom).
2. Reproduce it. Write or extend a host test first, using synthetic bytes.
3. Implement the fix in `runtime/`.
4. Run the tests (section 3). They must all pass.
5. Commit one blocker per commit:

```bash
git add -A
git commit -m "M2: add <what you added> [skip ci]"
git push
```

`[skip ci]` avoids wasting GitHub Actions minutes. Leave it out only when you
want the analysis or APK job to run.

Which proof to look for at each step:

| Milestone | What proves it |
|---|---|
| M1 Load | image mapped at `0x82000000`, imports bound for all 19 libraries |
| M2 Entry | the recompiled entry `0x82b00790` runs with no unsupported-instruction stop |
| M3 Device | phone log shows a DXVK d3d9 device created (hr=0) |
| M4 Frame | the game presents its own frame, not a diagnostic clear |
| M5 Menu | main menu visible and responds to touch |

Unimplemented Xbox functions must return a documented failure and log
`UNIMPL module!function`. Never return fake success.

## 6. Recompile a block yourself

`rottr_ppc2arm` turns raw big-endian PowerPC words into AArch64:

```bash
~/rottr-build/host/rottr_ppc2arm block.bin block.arm64
```

The test `test_real_entry_block` already does this for the real entry block
when the decrypted file is present.

## 7. Heavy jobs go to GitHub Actions

Run Ghidra function discovery and the cached arm64 compile from the repo's
**Actions** tab: choose the `build` workflow, then **Run workflow**. Ghidra
needs far more RAM and time than a phone has. One run at a time.

## 8. Troubleshooting

| Symptom | Fix |
|---|---|
| `clang: error: unable to find ...` or wrong include paths | use the wrapper: run `tools/build_host.sh`, do not call plain `clang` |
| `Permission denied` running the wrapper | the repo is on `/sdcard`; clone under `$HOME` |
| compiler `Killed` | use `--parallel 1`, close other apps, plug in the charger |
| `std::memcpy` not found | pull the latest main; it adds `<cstring>` to the test |
| `xex_decrypt.py` says wrong key | the key must be exactly 16 bytes (a raw file for `--key-file`, 32 hex characters for `--key`) |
| tests pass but the game still does not run | expected; the tests prove only the pieces, see section 0 |

## 9. If you want a faster route to try later

ReXGlue (https://github.com/rexglue/rexglue-sdk) turns Xbox 360 code into C++
and already covers more of the Xbox OS and VMX128 than this repo. Its docs say
it needs Clang 18+ and supports Windows x64 and Linux x64 only, so it cannot
run in Termux on arm64. Test it on a Linux x64 computer first, and treat the
result as a reference or a source of ideas, not as a drop-in. **(untested for
this game)**
