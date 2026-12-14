#!/usr/bin/env bash
# Rebuilds everything for Android arm64-v8a from an x86_64 or arm64 Linux host
# with clang-20, cmake, ninja, unzip, a JDK and the Android SDK:
#
# The Docker image supplies the pinned SDK, NDK, LLVM toolchain, Android patch,
# and prebuilt host rexglue codegen executable. This script only initializes
# the private game project, applies the Android overlay, cross-builds arm64-v8a,
# and packages android/build/rottr-debug.apk.
#
# Inputs can be overridden: REXSDK_DIR, ROTTR_PROJECT, ROTTR_XEX, ROTTR_NATIVE_BUILD,
# NDK_ROOT, ANDROID_SDK_ROOT, JOBS. The game files and every *.so stay outside
# git; only the sources in this repo are read.
set -euo pipefail

repo=$(cd "$(dirname "$0")/.." && pwd)
sdk=${REXSDK_DIR:-$HOME/rexglue-sdk}
proj=${ROTTR_PROJECT:-$repo/android/project}
xex=${ROTTR_XEX:-$repo/decrypted_default.xex}
ndk=${NDK_ROOT:-$HOME/ndk/android-ndk-r29}
jobs=${JOBS:-$(nproc)}
build=${ROTTR_NATIVE_BUILD:-$proj/out/build/android-arm64}
case "$(uname -m)" in
  x86_64|amd64) host_preset=linux-amd64 ;;
  aarch64|arm64) host_preset=linux-arm64 ;;
  *) echo "unsupported host architecture: $(uname -m)" >&2; exit 1 ;;
esac
host_tool=$sdk/out/$host_preset/RelWithDebInfo/rexgluerd
log=${ROTTR_BUILD_LOG:-$HOME/rottr-build.log}
llvm_bin=$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin

step() { printf '\n== %s ==\n' "$*"; }

exec > >(tee -a "$log") 2>&1

step "prerequisites"
for tool in clang-20 clang++-20 ld.lld-20 llvm-ar-20 llvm-ranlib-20 llvm-strip-20 \
            cmake ninja git unzip java keytool ccache; do
  command -v "$tool" > /dev/null || { echo "missing $tool" >&2; exit 1; }
done
# clang resolves -fuse-ld=lld by name; Ubuntu only ships ld.lld-20.
[ -x /usr/local/bin/ld.lld ] || { echo "missing preconfigured /usr/local/bin/ld.lld in build image" >&2; exit 1; }
[ -f "$xex" ] || { echo "missing $xex (set ROTTR_XEX)" >&2; exit 1; }

step "preloaded ReXGlue SDK + Android patch"
[ -d "$sdk/.git" ] || { echo "missing preloaded ReXGlue SDK at $sdk" >&2; exit 1; }
git -C "$sdk" describe --tags --exact-match | grep -Fx v0.13.1 > /dev/null || {
  echo "ReXGlue SDK must be pinned at v0.13.1" >&2
  exit 1
}
if ! git -C "$sdk" apply --check -R "$repo/patches/rexglue-sdk-android.patch" > /dev/null 2>&1; then
  echo "Android compatibility patch is not pre-applied in the Docker image" >&2
  exit 1
fi

# Android Vulkan surface support (VK_KHR_android_surface) is applied on top, so the
# Docker image does not need rebuilding when this patch changes.
surface_patch="$repo/patches/rexglue-sdk-android-surface.patch"
if git -C "$sdk" apply --check -R "$surface_patch" > /dev/null 2>&1; then
  echo "Android surface patch already applied"
else
  git -C "$sdk" apply "$surface_patch" || { echo "failed to apply $surface_patch" >&2; exit 1; }
  echo "Applied Android surface patch"
fi

# Android fiber backend: publish the host thread state before the thread starts, so a
# fiber never loses the race against ThreadTrampoline's first lookup.
fiber_patch="$repo/patches/rexglue-sdk-android-fiber.patch"
if git -C "$sdk" apply --check -R "$fiber_patch" > /dev/null 2>&1; then
  echo "Android fiber patch already applied"
else
  git -C "$sdk" apply "$fiber_patch" || { echo "failed to apply $fiber_patch" >&2; exit 1; }
  echo "Applied Android fiber patch"
fi

# Custom GPU driver support: lets the app hand a libvulkan opened by libadrenotools to the SDK.
driver_patch="$repo/patches/rexglue-sdk-android-driver.patch"
if git -C "$sdk" apply --check -R "$driver_patch" > /dev/null 2>&1; then
  echo "Android custom-driver patch already applied"
else
  git -C "$sdk" apply "$driver_patch" || { echo "failed to apply $driver_patch" >&2; exit 1; }
  echo "Applied Android custom-driver patch"
fi

# App HUD feed (guest FPS) and gamma-ramp diagnostics; hides the SDK overlay text.
hud_patch="$repo/patches/rexglue-sdk-android-hud.patch"
if git -C "$sdk" apply --check -R "$hud_patch" > /dev/null 2>&1; then
  echo "Android HUD patch already applied"
else
  git -C "$sdk" apply "$hud_patch" || { echo "failed to apply $hud_patch" >&2; exit 1; }
  echo "Applied Android HUD patch"
fi

# Rise of the Tomb Raider colour fixes (colour grading volume, signed HDR resolve).
color_patch="$repo/patches/rexglue-sdk-android-color.patch"
if git -C "$sdk" apply --check -R "$color_patch" > /dev/null 2>&1; then
  echo "Android colour patch already applied"
else
  git -C "$sdk" apply "$color_patch" || { echo "failed to apply $color_patch" >&2; exit 1; }
  echo "Applied Android colour patch"
fi

# MAIN_CPU_V1: CPU perf fixes (async pipeline drain guard, armv8.2-a floor,
# sub-ms guest waits, spinlock backoff) plus frame rate, GPU wait and 5 s CPU
# counters in rottr_log.txt.
perf_patch="$repo/patches/rexglue-sdk-android-perf.patch"
if git -C "$sdk" apply --check -R "$perf_patch" > /dev/null 2>&1; then
  echo "Android performance-log patch already applied"
else
  git -C "$sdk" apply "$perf_patch" || { echo "failed to apply $perf_patch" >&2; exit 1; }
  echo "Applied Android performance-log patch"
fi

# libadrenotools (custom Adreno driver loader), pinned.
adrenotools_rev=8fae8ce
adrenotools_dir="$proj/third_party/libadrenotools"
if [ ! -f "$adrenotools_dir/CMakeLists.txt" ]; then
  mkdir -p "$proj/third_party"
  rm -rf "$adrenotools_dir"
  git clone -q --recursive https://github.com/bylaws/libadrenotools "$adrenotools_dir"
  git -C "$adrenotools_dir" checkout -q "$adrenotools_rev"
  git -C "$adrenotools_dir" submodule update -q --init --recursive
fi

step "preloaded Android NDK toolchain"
[ -f "$ndk/build/cmake/android.toolchain.cmake" ] || { echo "missing Android NDK at $ndk" >&2; exit 1; }
[ -d "$ndk/toolchains/llvm/prebuilt/linux-x86_64/sysroot" ] || { echo "missing NDK sysroot" >&2; exit 1; }
for tool in clang clang++ llvm-ar llvm-ranlib llvm-strip llvm-nm llvm-objdump llvm-objcopy llvm-readelf ld.lld lld; do
  [ -x "$llvm_bin/$tool" ] || { echo "missing preconfigured NDK tool $llvm_bin/$tool" >&2; exit 1; }
done
res=$(clang-20 -print-resource-dir)
builtins=$(echo "$ndk"/toolchains/llvm/prebuilt/linux-x86_64/lib/clang/*/lib/linux/libclang_rt.builtins-aarch64-android.a)
[ -f "$res/lib/linux/$(basename "$builtins")" ] || {
  echo "missing Android compiler-rt builtins in host Clang resource directory" >&2
  exit 1
}

step "prebuilt host rexglue tool"
[ -x "$host_tool" ] || { echo "missing prebuilt host tool $host_tool in Docker image" >&2; exit 1; }

step "ReXGlue Android project + private generated sources"
[ -f "$proj/CMakeLists.txt" ] || { echo "missing ReXGlue project CMakeLists.txt at $proj" >&2; exit 1; }
[ -f "$proj/rottr_manifest.toml" ] || { echo "missing $proj/rottr_manifest.toml" >&2; exit 1; }
[ -f "$proj/main.cpp" ] || { echo "missing Android SDL_main source at $proj/main.cpp" >&2; exit 1; }
[ -f "$proj/generated/decrypted_default/sources.cmake" ] || {
  echo "missing staged ReXGlue sources.cmake; check private generated source checkout" >&2
  exit 1
}
[ -f "$proj/generated/decrypted_default/rottr_init.h" ] || {
  echo "missing generated rottr_init.h; private codegen output is incomplete" >&2
  exit 1
}
[ -f "$xex" ] || { echo "missing private XEX at $xex" >&2; exit 1; }

step "arm64-v8a cross-build (this is the long one)"
cmake -S "$proj" -B "$build" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$repo/android/proot-android-arm64.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DREXSDK_DIR="$sdk" \
  -DREXGLUE_HOST_TOOL="$host_tool" \
  -DCMAKE_C_COMPILER_LAUNCHER=ccache \
  -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
  -DREXGLUE_RECOMP_OPTIMIZATION:STRING=O3
# MAIN_CPU_V1 proof, loud on failure: the armv8.2-a floor and the pinned PPC
# -O3 must be in the real compile commands, and no compile line may end on the
# old armv8-a floor after it (clang takes the last -march; a thirdparty ASM
# line with only armv8-a is counted and shown, not hidden).
echo "MAIN_CPU_V1 build.ninja: -march=armv8.2-a x$(grep -o -- '-march=armv8.2-a' "$build/build.ninja" | wc -l), -march=armv8-a x$(grep -o -- '-march=armv8-a' "$build/build.ninja" | wc -l), REXGLUE_RECOMP_OPTIMIZATION=$(grep -m1 '^REXGLUE_RECOMP_OPTIMIZATION' "$build/CMakeCache.txt")"
grep -q -- '-march=armv8.2-a' "$build/build.ninja" || {
  echo "MAIN_CPU_V1 FAILED: -march=armv8.2-a is not in any compile command" >&2
  exit 1
}
if grep -qE -- '-march=armv8\.2-a.*-march=armv8-a' "$build/build.ninja"; then
  echo "MAIN_CPU_V1 FAILED: -march=armv8-a comes after armv8.2-a on a compile line" >&2
  exit 1
fi
grep -q '^REXGLUE_RECOMP_OPTIMIZATION:STRING=O3$' "$build/CMakeCache.txt" || {
  echo "MAIN_CPU_V1 FAILED: REXGLUE_RECOMP_OPTIMIZATION is not O3 in CMakeCache" >&2
  exit 1
}
cmake --build "$build" -j "$jobs"
ccache --show-stats

step "debug APK"
bash "$repo/android/build-apk.sh"
