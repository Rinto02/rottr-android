cmake_minimum_required(VERSION 3.20)
project(rottr_android LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The APK build is selected explicitly by android/build.gradle: CMake's own
# ANDROID variable is not a reliable signal (a native build on Termux reports
# ANDROID=1 as well).
option(ROTTR_BUILD_ANDROID "Build librottr_android.so for the APK (NDK only)" OFF)

if(ROTTR_BUILD_ANDROID)
  set(_rottr_tests_default OFF)
else()
  set(_rottr_tests_default ON)
endif()
option(ROTTR_BUILD_HOST_TESTS "Build host-side tests" ${_rottr_tests_default})

# ---- host-testable core (no Android, no real game files) -------------------
add_library(rottr_core STATIC
    runtime/src/loader/xex_image.cpp
    runtime/src/xbox/xbox_abi.cpp
    runtime/src/xbox/xbox_modules.cpp
    runtime/src/xbox/xbox_imports.cpp
    runtime/src/xbox/xbox_import_resolver.cpp
    runtime/src/cpu_ppc64/ppc64_decode.cpp
    runtime/src/cpu_ppc64/ppc64_lift.cpp
    runtime/src/cpu_ppc64/ppc64_interp.cpp
    runtime/src/cpu_ppc64/arm64_emit.cpp
    runtime/src/cpu_ppc64/arm64_exec.cpp
)
target_include_directories(rottr_core PUBLIC runtime/src)

if(ROTTR_BUILD_HOST_TESTS)
  enable_testing()
  add_executable(test_xex_image tests/test_xex_image.cpp)
  target_link_libraries(test_xex_image PRIVATE rottr_core)
  add_test(NAME xex_image COMMAND test_xex_image)

  add_executable(test_xbox_abi tests/test_xbox_abi.cpp)
  target_link_libraries(test_xbox_abi PRIVATE rottr_core)
  add_test(NAME xbox_abi COMMAND test_xbox_abi)

  add_executable(test_ppc64_decode tests/test_ppc64_decode.cpp)
  target_link_libraries(test_ppc64_decode PRIVATE rottr_core)
  add_test(NAME ppc64_decode COMMAND test_ppc64_decode)

  add_executable(test_ppc64_lift tests/test_ppc64_lift.cpp)
  target_link_libraries(test_ppc64_lift PRIVATE rottr_core)
  add_test(NAME ppc64_lift COMMAND test_ppc64_lift)

  add_executable(test_ppc64_interp tests/test_ppc64_interp.cpp)
  target_link_libraries(test_ppc64_interp PRIVATE rottr_core)
  add_test(NAME ppc64_interp COMMAND test_ppc64_interp)

  add_executable(test_arm64_emit tests/test_arm64_emit.cpp)
  target_link_libraries(test_arm64_emit PRIVATE rottr_core)
  add_test(NAME arm64_emit COMMAND test_arm64_emit)

  add_executable(test_e2e_ppc64_to_arm64 tests/test_e2e_ppc64_to_arm64.cpp)
  target_link_libraries(test_e2e_ppc64_to_arm64 PRIVATE rottr_core)
  add_test(NAME e2e_ppc64_to_arm64 COMMAND test_e2e_ppc64_to_arm64)

  add_executable(test_arm64_exec tests/test_arm64_exec.cpp)
  target_link_libraries(test_arm64_exec PRIVATE rottr_core)
  add_test(NAME arm64_exec COMMAND test_arm64_exec)

  add_executable(test_real_entry_block tests/test_real_entry_block.cpp)
  target_link_libraries(test_real_entry_block PRIVATE rottr_core)
  add_test(NAME real_entry_block COMMAND test_real_entry_block)

  add_executable(test_xbox_modules tests/test_xbox_modules.cpp)
  target_link_libraries(test_xbox_modules PRIVATE rottr_core)
  add_test(NAME xbox_modules COMMAND test_xbox_modules)

  add_executable(test_xbox_imports tests/test_xbox_imports.cpp)
  target_link_libraries(test_xbox_imports PRIVATE rottr_core)
  add_test(NAME xbox_imports COMMAND test_xbox_imports)

  add_executable(test_xbox_import_resolver tests/test_xbox_import_resolver.cpp)
  target_link_libraries(test_xbox_import_resolver PRIVATE rottr_core)
  add_test(NAME xbox_import_resolver COMMAND test_xbox_import_resolver)

  add_executable(test_ppc_context tests/test_ppc_context.cpp)
  target_link_libraries(test_ppc_context PRIVATE rottr_core)
  add_test(NAME ppc_context COMMAND test_ppc_context)

  add_executable(test_ppc_memory tests/test_ppc_memory.cpp)
  target_link_libraries(test_ppc_memory PRIVATE rottr_core)
  add_test(NAME ppc_memory COMMAND test_ppc_memory)
endif()

# ---- standalone CLI (host builds only) -------------------------------------
if(NOT ROTTR_BUILD_ANDROID)
  add_executable(rottr_ppc2arm runtime/src/cpu_ppc64/rottr_ppc2arm.cpp)
  target_link_libraries(rottr_ppc2arm PRIVATE rottr_core)

  add_executable(rottr_decode_dump tools/decode_dump.cpp)
  target_link_libraries(rottr_decode_dump PRIVATE rottr_core)

  add_executable(rottr_emit_vectors tools/emit_vectors.cpp)
  target_link_libraries(rottr_emit_vectors PRIVATE rottr_core)

  add_executable(rottr_coverage runtime/src/cpu_ppc64/coverage.cpp)
  target_link_libraries(rottr_coverage PRIVATE rottr_core)
endif()

# ---- Android arm64 runtime (built by CI / NDK toolchain) -------------------
# librottr_android.so is the recompiler front-end (XEX loader, guest CPU model,
# PPC64 decoder/lifter/interpreter, arm64 emitter) behind the JNI bridge the APK
# calls. DXVK d3d9 and the window system layer get added here as those sources
# land. Only built when android/build.gradle asks for it with
# -DROTTR_BUILD_ANDROID=ON.
if(ROTTR_BUILD_ANDROID)
  # rottr_core is a static library, so it must be position-independent before
  # it can be linked into the shared object.
  set_target_properties(rottr_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

  add_library(rottr_android SHARED
      runtime/src/android/jni_bridge.cpp
  )
  target_link_libraries(rottr_android PRIVATE rottr_core log)
endif()