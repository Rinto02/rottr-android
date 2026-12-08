# Cross toolchain for building Android arm64 (bionic) libraries INSIDE the arm64
# proot Ubuntu, using the proot's own clang (>= 20) and only the NDK's sysroot
# (headers + libs). No x86 NDK program is run.
#
# Why a wrapper: the NDK's own CMake toolchain lives under `toolchains/` and
# expects `<ndk>/toolchains/llvm/prebuilt/linux-x86_64/bin/clang`, which is an
# x86_64 binary that cannot run here. We unzip only the NDK's headers, libs,
# `build/cmake` and `meta`, then point that `bin` directory at the proot's LLVM
# (see docs/REXGLUE_PLAN.md, R5a step 1). The result is a real Android target
# (`CMAKE_SYSTEM_NAME Android`, set by the NDK toolchain itself), so SDL3 picks
# its Android backends and nothing links against glibc.
#
# One-time setup (see docs/REXGLUE_PLAN.md, R5a):
#   mkdir -p ~/ndk && cd ~/ndk
#   unzip ~/downloads/android-ndk-r29-linux.zip 'android-ndk-r29/build/*' \
#     'android-ndk-r29/source.properties' 'android-ndk-r29/meta/*'
#   # the previous session already unzipped toolchains/llvm/prebuilt/*/{lib,sysroot}
#   B=~/ndk/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin
#   for t in clang clang++ llvm-ar llvm-ranlib llvm-strip llvm-nm llvm-objdump \
#            llvm-objcopy llvm-readelf ld.lld lld; do
#     ln -sfn /usr/bin/$t-20 $B/$t
#   done
#   # compiler-rt builtins for the Android triple must sit in clang's resource dir
#   RES=$(clang-20 -print-resource-dir); mkdir -p $RES/lib/linux
#   cp ~/ndk/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/lib/clang/*/lib/linux/libclang_rt.builtins-aarch64-android.a $RES/lib/linux/
#
# Use:
#   cmake -S ~/rottr-rex -B ~/rottr-rex/out/build/android-arm64 -G Ninja \
#     -DCMAKE_TOOLCHAIN_FILE=$PWD/android/proot-android-arm64.toolchain.cmake \
#     -DCMAKE_BUILD_TYPE=Release -DREXSDK_DIR=$HOME/rexglue-sdk
#   cmake --build ~/rottr-rex/out/build/android-arm64 -j3

set(NDK_ROOT "$ENV{HOME}/ndk/android-ndk-r29" CACHE PATH "unzipped NDK folder")
set(NDK_LLVM "${NDK_ROOT}/toolchains/llvm/prebuilt/linux-x86_64")

# The NDK toolchain reads ANDROID_NDK / CMAKE_ANDROID_NDK; give it both.
set(ANDROID_NDK "${NDK_ROOT}" CACHE PATH "Android NDK root")
set(CMAKE_ANDROID_NDK "${NDK_ROOT}" CACHE PATH "Android NDK root")

# Target selection (also exported to try_compile projects by the NDK file).
set(ANDROID_ABI "arm64-v8a" CACHE STRING "Android ABI")
set(ANDROID_PLATFORM "android-28" CACHE STRING "Android API level")
set(ANDROID_STL "c++_static" CACHE STRING "Android STL")

# Let the NDK toolchain set CMAKE_SYSTEM_NAME=Android, the target triple,
# --sysroot, the bionic link line and the API-specific include paths.
include("${NDK_ROOT}/build/cmake/android.toolchain.cmake")

# --- Overrides: run the proot's clang/LLVM, never the NDK's x86_64 binaries. ---
# The NDK file above points these at <ndk>/.../bin/*, which are symlinks created
# by the setup above; spelling out /usr/bin/*-20 keeps it explicit.
find_program(CLANG_C   NAMES clang-20   REQUIRED)
find_program(CLANG_CXX NAMES clang++-20 REQUIRED)
set(CMAKE_C_COMPILER   "${CLANG_C}")
set(CMAKE_CXX_COMPILER "${CLANG_CXX}")
foreach(_tool ar ranlib strip nm objdump objcopy readelf)
  string(TOUPPER "${_tool}" _upper)
  find_program(LLVM_${_upper} NAMES llvm-${_tool}-20 REQUIRED)
  set(CMAKE_${_upper} "${LLVM_${_upper}}")
endforeach()
unset(_tool)
unset(_upper)

# lld is the only linker that understands bionic stubs. clang resolves
# `-fuse-ld=lld` by name, so /usr/local/bin/ld.lld must exist
# (ln -s /usr/bin/ld.lld-20 /usr/local/bin/ld.lld).
set(CMAKE_LINKER "/usr/bin/ld.lld-20")

# `-latomic`/`-lunwind` shipped by the NDK live in the compiler-rt runtime dir:
#   <ndk>/toolchains/llvm/prebuilt/<host>/lib/clang/<ver>/lib/linux/aarch64
# Our clang looks for them in its own resource dir instead, so add that path.
file(GLOB _NDK_RT_DIRS "${NDK_LLVM}/lib/clang/*/lib/linux/aarch64")
if(NOT _NDK_RT_DIRS)
  message(FATAL_ERROR "NDK compiler-rt aarch64 runtime dir not found under ${NDK_LLVM}")
endif()
list(GET _NDK_RT_DIRS 0 NDK_RT_DIR)

# The proot's own libc++ headers use a different __config_site/namespace than
# bionic's, so hide them and use the NDK sysroot's copy. CMake evaluates the
# toolchain file twice on the first configure, hence the guard.
if(NOT CMAKE_CXX_FLAGS MATCHES "-nostdinc\\+\\+")
  set(CMAKE_CXX_FLAGS
    "${CMAKE_CXX_FLAGS} -nostdinc++ -isystem ${NDK_LLVM}/sysroot/usr/include/c++/v1")
endif()
# --unwindlib=libunwind makes clang itself place `-lunwind` after libc++abi;
# without it libc++abi's _Unwind_* references stay undefined against bionic.
if(NOT CMAKE_EXE_LINKER_FLAGS MATCHES "--unwindlib")  # guard: file runs twice
  foreach(_kind EXE SHARED MODULE)
    string(APPEND CMAKE_${_kind}_LINKER_FLAGS
      " -fuse-ld=lld -rtlib=compiler-rt --unwindlib=libunwind -L${NDK_RT_DIR}")
  endforeach()
  unset(_kind)
endif()

# Never let CMake resolve host (glibc) libraries or headers by accident.
set(CMAKE_FIND_ROOT_PATH "${NDK_LLVM}/sysroot")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
