# Cross toolchain for building Android arm64 (bionic) libraries INSIDE the arm64
# proot Ubuntu, using the proot's own clang (>= 20) and only the NDK's sysroot
# (headers + libs). No x86 NDK program is run. UNTESTED: expect small fixes.
#
# Setup (once):
#   unzip the NDK files into ~/ndk (see docs/REXGLUE_PLAN.md, R5 in proot)
# Use:
#   cmake -S ~/rottr-rex -B ~/rottr-rex/out/build/android-arm64 -G Ninja \
#     -DCMAKE_TOOLCHAIN_FILE=$PWD/android/proot-android-arm64.toolchain.cmake \
#     -DCMAKE_BUILD_TYPE=Release -DREXSDK_DIR=$HOME/rexglue-sdk
#   cmake --build ~/rottr-rex/out/build/android-arm64 -j3

set(NDK_ROOT "$ENV{HOME}/ndk/android-ndk-r29" CACHE PATH "unzipped NDK folder")
set(NDK_LLVM "${NDK_ROOT}/toolchains/llvm/prebuilt/linux-x86_64")
set(ANDROID_API 28)
set(TRIPLE "aarch64-linux-android${ANDROID_API}")

set(CMAKE_SYSTEM_NAME Linux)          # cross compile, bionic via --sysroot
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(ANDROID TRUE)                     # the patched SDK CMake tests ANDROID
set(CMAKE_CROSSCOMPILING TRUE)

find_program(CLANG_C   NAMES clang-20 clang   REQUIRED)
find_program(CLANG_CXX NAMES clang++-20 clang++ REQUIRED)
set(CMAKE_C_COMPILER   "${CLANG_C}")
set(CMAKE_CXX_COMPILER "${CLANG_CXX}")
set(CMAKE_C_COMPILER_TARGET   "${TRIPLE}")
set(CMAKE_CXX_COMPILER_TARGET "${TRIPLE}")
set(CMAKE_SYSROOT "${NDK_LLVM}/sysroot")

# libc++ from the NDK sysroot, compiler-rt builtins from the NDK, lld as linker.
# The proot clang looks for compiler-rt in ITS resource dir. One-time setup (see
# docs/REXGLUE_PLAN.md): copy the NDK builtins there, named as the driver expects:
#   RES=$(clang-20 -print-resource-dir); mkdir -p $RES/lib/linux
#   cp ~/ndk/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/lib/clang/*/lib/linux/libclang_rt.builtins-aarch64-android.a $RES/lib/linux/
file(GLOB _UNWIND "${NDK_LLVM}/lib/clang/*/lib/linux/aarch64/libunwind.a")
file(GLOB _ATOMIC "${NDK_LLVM}/lib/clang/*/lib/linux/aarch64/libatomic.a")
set(_extra "")
if (_UNWIND)
  list(GET _UNWIND 0 _u)
  string(APPEND _extra " ${_u}")
endif ()
if (_ATOMIC)
  list(GET _ATOMIC 0 _a)
  string(APPEND _extra " ${_a}")
endif ()
set(_common "-stdlib=libc++ -D__ANDROID_API__=${ANDROID_API} -fPIC")
set(CMAKE_C_FLAGS_INIT   "${_common}")
set(CMAKE_CXX_FLAGS_INIT "${_common} -nostdinc++ -isystem ${NDK_LLVM}/sysroot/usr/include/c++/v1")
set(_ld "-fuse-ld=lld -rtlib=compiler-rt --unwindlib=none -Wl,--build-id=sha1 -Wl,--no-rosegment -Wl,-z,max-page-size=16384")
set(CMAKE_EXE_LINKER_FLAGS_INIT    "${_ld}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_ld}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_ld}")
set(CMAKE_C_STANDARD_LIBRARIES_INIT "${_extra}")
set(CMAKE_CXX_STANDARD_LIBRARIES_INIT "-l:libc++_static.a -l:libc++abi.a${_extra} -lm")

set(CMAKE_FIND_ROOT_PATH "${NDK_LLVM}/sysroot")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
