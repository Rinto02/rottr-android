cmake_minimum_required(VERSION 3.20)
project(rottr_android LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(ROTTR_BUILD_HOST_TESTS "Build host-side tests" ON)

# ---- host-testable core (no Android, no real game files) -------------------
add_library(rottr_core STATIC
    runtime/src/loader/xex_image.cpp
    runtime/src/xbox/xbox_abi.cpp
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
endif()

# ---- Android arm64 runtime (built by CI / NDK toolchain) -------------------
# librottr.so, PPC64 recompiler, DXVK d3d9, and the JNI/WSI layer are added
# here as the corresponding sources land. They are Android-only and are not
# compiled by the host test build.