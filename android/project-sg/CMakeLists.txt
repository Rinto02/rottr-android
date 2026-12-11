# ROTTR Recompiled — ShiftGlue Android project (branch shiftglue)
# Modeled on Rinto02/fm4-static-recomp-android (cmake/Fm4RexGlue.cmake), which
# builds against the same pinned ShiftGlue SDK on Android. The ReXGlue 0.13.1
# project in ../project is untouched and remains the main-branch fallback.
cmake_minimum_required(VERSION 3.25)
project(rottr_sg LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(REXSDK_DIR "" CACHE PATH "Path to the ShiftGlue SDK source tree")
set(ROTTR_SG_GENERATED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/generated/default"
    CACHE PATH "ShiftGlue-generated ROTTR sources (private, staged by CI)")
if(NOT REXSDK_DIR)
  message(FATAL_ERROR "Set REXSDK_DIR to the ShiftGlue SDK source tree")
endif()
if(NOT EXISTS "${ROTTR_SG_GENERATED_DIR}/sources.cmake")
  message(FATAL_ERROR
    "Generated sources missing at ${ROTTR_SG_GENERATED_DIR}; CI stages them "
    "from the private ROTTR-PPC shiftglue-codegen branch")
endif()
if(NOT EXISTS "${ROTTR_SG_GENERATED_DIR}/rottr_init.h")
  message(FATAL_ERROR "Generated rottr_init.h missing in ${ROTTR_SG_GENERATED_DIR}")
endif()

set(REXGLUE_ENABLE_TRACY OFF CACHE BOOL "Disable Tracy networking" FORCE)
set(REXGLUE_BUILD_TESTS OFF CACHE BOOL "No SDK tests in the APK build" FORCE)
set(REXGLUE_USE_VULKAN ON CACHE BOOL "Vulkan graphics backend" FORCE)
set(SDL_HIDAPI_LIBUSB OFF CACHE BOOL "Disable optional libusb HID backend" FORCE)

if(ANDROID)
  add_compile_options(-march=armv8.2-a)
  # Clang records header mtimes in each PCH by default. CI checkouts are
  # fresh every run, so the PCH bytes differ every run and ccache misses
  # every PCH-using TU (runs #3/#4: ~30% hits, cache growing each run).
  # -fno-pch-timestamp makes PCHs reproducible so ccache can hit; it must
  # be set before add_subdirectory() so the SDK targets inherit it too.
  add_compile_options(
    "$<$<COMPILE_LANGUAGE:CXX>:-Xclang>"
    "$<$<COMPILE_LANGUAGE:CXX>:-fno-pch-timestamp>")
  set(REXGLUE_ARM64_MARCH armv8.2-a)
  add_compile_definitions(REXGLUE_ENABLE_PERF_COUNTERS REX_PHYSICAL_HEAP_4K_PAGES=1 REXGLUE_TRACE_IMPORTS=1)
endif()

# Keep SDK artifacts inside this build tree.
set(REXGLUE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/rexglue-artifacts"
    CACHE PATH "ShiftGlue artifacts for the ROTTR host build" FORCE)
add_subdirectory("${REXSDK_DIR}" rexglue-sdk EXCLUDE_FROM_ALL)
if(ANDROID)
  foreach(_lib IN ITEMS rexruntime rexgpu-fh1)
    if(TARGET ${_lib})
      target_link_options(${_lib} PRIVATE -Wl,-Bsymbolic-functions)
    endif()
  endforeach()
endif()

# Generated guest code. Runtime::Setup registers the entrypoint image through
# PPCFuncMappings, so the separate registration TU is excluded (as in FM4).
include("${ROTTR_SG_GENERATED_DIR}/sources.cmake")
set(ROTTR_SG_GENERATED_SOURCES ${GENERATED_SOURCES})
list(FILTER ROTTR_SG_GENERATED_SOURCES EXCLUDE REGEX "/rottr_register\\.cpp$")
if(NOT ROTTR_SG_GENERATED_SOURCES)
  message(FATAL_ERROR "sources.cmake listed no generated sources")
endif()
set_source_files_properties(${ROTTR_SG_GENERATED_SOURCES}
    PROPERTIES COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:Clang,AppleClang>:-gline-tables-only>")

add_library(rottr_recomp OBJECT ${ROTTR_SG_GENERATED_SOURCES})
target_include_directories(rottr_recomp PRIVATE "${ROTTR_SG_GENERATED_DIR}")
target_link_libraries(rottr_recomp PRIVATE rex::runtime)
rexglue_apply_target_settings(rottr_recomp)
if(EXISTS "${ROTTR_SG_GENERATED_DIR}/rottr_pch.h")
  target_precompile_headers(rottr_recomp PRIVATE "${ROTTR_SG_GENERATED_DIR}/rottr_pch.h")
endif()

# SDLActivity loads libmain.so and calls its exported SDL_main(), which the
# SDK injects via rexglue_configure_target (windowed_app_main_sdl.cpp).
add_library(rottr_sg_host SHARED main.cpp)
set_target_properties(rottr_sg_host PROPERTIES OUTPUT_NAME main)
if(ANDROID)
  target_link_options(rottr_sg_host PRIVATE -Wl,-Bsymbolic-functions)
endif()
target_include_directories(rottr_sg_host PRIVATE "${ROTTR_SG_GENERATED_DIR}")
target_link_libraries(rottr_sg_host PRIVATE rottr_recomp rex::runtime rex::gpu-fh1)
if(ANDROID)
  find_package(Threads REQUIRED)
  target_link_libraries(rottr_sg_host PRIVATE Threads::Threads ${CMAKE_DL_LIBS} log android)
endif()
rexglue_configure_target(rottr_sg_host GPU_PLUGINS fh1)
# The injected rex_app.cpp needs imgui headers (private SDK dependency) and
# the configured rex/version.h from the SDK sub-build, as in FM4.
target_include_directories(rottr_sg_host PRIVATE "${REXSDK_DIR}/thirdparty/imgui")
set_property(SOURCE "${REXGLUE_SHARE_DIR}/rex_app.cpp" APPEND PROPERTY
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}/rexglue-sdk/include")
