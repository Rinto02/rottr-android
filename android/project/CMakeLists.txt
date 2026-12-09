# rottr - ReXGlue Recompiled Project
#
# The SDK package provides rexglue_project and the rexglue_setup_* functions.

cmake_minimum_required(VERSION 3.25)
project(rottr LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (REXSDK_DIR)
  add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
else ()
  find_package(rexglue 0.13.1 REQUIRED CONFIG)
endif ()
rexglue_project(rottr OUTPUT_DIR generated/decrypted_default)

# Host sources. src/main.cpp stays on the program entry point.
set(ROTTR_HOST_SOURCES src/rottr_hooks.cpp)

# OBJECT and never STATIC, an archive drops the REX_EXPORT symbols.
add_library(rottr_common OBJECT ${ROTTR_HOST_SOURCES})
rexglue_setup_host_library(rottr_common)

if (ANDROID)
  # rottr_hooks.cpp uses SDL3 Vulkan surface APIs; link SDL3 here so its
  # include directories and compile requirements are available to the object.
  target_link_libraries(rottr_common PRIVATE SDL3::SDL3-shared)

  # SDLActivity.java loads libmain.so and calls its exported SDL_main().
  add_library(main SHARED src/main.cpp)
  rexglue_setup_target(main)
  # log: __android_log_print for the logcat mirror in src/main.cpp.
  # Vulkan entry points used by ReXGlue are provided by the Android Vulkan loader.
  target_link_libraries(main PRIVATE rottr_common SDL3::SDL3-shared vulkan log)
else ()
  if (WIN32)
    add_executable(rottr WIN32 src/main.cpp)
  else ()
    add_executable(rottr src/main.cpp)
  endif ()
  rexglue_setup_target(rottr)
  target_link_libraries(rottr PRIVATE rottr_common)
endif ()
