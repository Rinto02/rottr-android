# ROTTR Recompiled — ReXGlue Android project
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

if (ANDROID)
  # SDLActivity loads libmain.so and calls its exported SDL_main().
  add_library(main SHARED src/main.cpp)
  rexglue_setup_target(main)
  # ReXGlue's Android WSI creates the surface from SDL's ANativeWindow.
  target_link_libraries(main PRIVATE SDL3::SDL3-shared vulkan log)
else ()
  if (WIN32)
    add_executable(rottr WIN32 src/main.cpp)
  else ()
    add_executable(rottr src/main.cpp)
  endif ()
  rexglue_setup_target(rottr)
endif ()
