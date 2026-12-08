#!/usr/bin/env bash
# Rebuilds everything for Android arm64-v8a from an x86_64 or arm64 Linux host
# with clang-20, cmake, ninja, unzip, a JDK and the Android SDK:
#
#   1. ReXGlue SDK v0.13.1 checkout + patches/rexglue-sdk-android.patch
#   2. the NDK pieces the wrapper toolchain needs (headers, sysroot, libs)
#   3. the host `rexglue` tool that codegen runs
#   4. the rottr project (init + the Android overlay in android/project/)
#   5. the arm64-v8a cross-build: libmain.so, libSDL3.so and the rex modules
#   6. android/build/rottr-debug.apk
#
# Inputs can be overridden: REXSDK_DIR, ROTTR_PROJECT, ROTTR_XEX, ROTTR_NATIVE_BUILD,
# NDK_ZIP, NDK_ROOT, ANDROID_SDK_ROOT, JOBS. The game files and every *.so stay outside
# git; only the sources in this repo are read.
set -euo pipefail

repo=$(cd "$(dirname "$0")/.." && pwd)
sdk=${REXSDK_DIR:-$HOME/rexglue-sdk}
proj=${ROTTR_PROJECT:-$HOME/rottr-rex}
xex=${ROTTR_XEX:-$repo/decrypted_default.xex}
ndk=${NDK_ROOT:-$HOME/ndk/android-ndk-r29}
ndk_zip=${NDK_ZIP:-$HOME/downloads/android-ndk-r29-linux.zip}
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
            cmake ninja git unzip java keytool; do
  command -v "$tool" > /dev/null || { echo "missing $tool" >&2; exit 1; }
done
# clang resolves -fuse-ld=lld by name; Ubuntu only ships ld.lld-20.
if [ ! -e /usr/local/bin/ld.lld ]; then
  ln -s "$(command -v ld.lld-20)" /usr/local/bin/ld.lld
fi
[ -f "$xex" ] || { echo "missing $xex (set ROTTR_XEX)" >&2; exit 1; }

step "ReXGlue SDK v0.13.1 + android patch"
if [ ! -d "$sdk/.git" ]; then
  git clone --recursive https://github.com/rexglue/rexglue-sdk.git "$sdk"
  git -C "$sdk" checkout v0.13.1
  git -C "$sdk" submodule update --init --recursive
fi
if git -C "$sdk" apply --check -R "$repo/patches/rexglue-sdk-android.patch" > /dev/null 2>&1; then
  echo "patch already applied"
else
  git -C "$sdk" apply "$repo/patches/rexglue-sdk-android.patch"
fi

step "NDK headers, sysroot and runtime libs"
if [ ! -f "$ndk/build/cmake/android.toolchain.cmake" ] || \
   [ ! -d "$ndk/toolchains/llvm/prebuilt/linux-x86_64/sysroot" ]; then
  [ -f "$ndk_zip" ] || { echo "missing $ndk_zip (set NDK_ZIP)"; exit 1; }
  mkdir -p "$HOME/ndk"
  (cd "$HOME/ndk" && unzip -q -o "$ndk_zip" \
     'android-ndk-r29/build/*' 'android-ndk-r29/meta/*' \
     'android-ndk-r29/source.properties' \
     'android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/sysroot/*' \
     'android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/lib/*')
fi
# Point the NDK compiler bin directory at the host's clang-20 toolchain.
mkdir -p "$llvm_bin"
for t in clang clang++ llvm-ar llvm-ranlib llvm-strip llvm-nm llvm-objdump \
         llvm-objcopy llvm-readelf ld.lld lld; do
  ln -sfn "/usr/bin/$t-20" "$llvm_bin/$t"
done
# compiler-rt builtins for the Android triple must sit in clang's resource dir.
res=$(clang-20 -print-resource-dir)
mkdir -p "$res/lib/linux"
builtins=$(echo "$ndk"/toolchains/llvm/prebuilt/linux-x86_64/lib/clang/*/lib/linux/libclang_rt.builtins-aarch64-android.a)
[ -f "$builtins" ] && sudo cp -f "$builtins" "$res/lib/linux/"

step "host rexglue tool"
if [ ! -x "$host_tool" ]; then
  (cd "$sdk" && cmake --preset "$host_preset")
  (cd "$sdk" && cmake --build "out/build/$host_preset" --config RelWithDebInfo \
                    --target rexglue -j "$jobs")
fi
[ -x "$host_tool" ] || { echo "host tool $host_tool was not built"; exit 1; }

step "rottr project + Android overlay"
if [ ! -f "$proj/rottr_manifest.toml" ]; then
  "$host_tool" init --project-name rottr --xex-path "$xex" --project-root "$proj"
fi
# main.cpp defines SDL_main on Android; CMakeLists makes it libmain.so.
cp "$repo/android/project/main.cpp" "$proj/src/main.cpp"
cp "$repo/android/project/CMakeLists.txt" "$proj/CMakeLists.txt"

step "arm64-v8a cross-build (this is the long one)"
cmake -S "$proj" -B "$build" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$repo/android/proot-android-arm64.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DREXSDK_DIR="$sdk" \
  -DREXGLUE_HOST_TOOL="$host_tool"
cmake --build "$build" -j "$jobs"

step "debug APK"
bash "$repo/android/build-apk.sh"
