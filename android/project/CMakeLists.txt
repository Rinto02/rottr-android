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
  add_library(main SHARED main.cpp)
  rexglue_setup_target(main)
  # MAIN_CPU_V1: libmain holds the recompiled PPC code, so bind its own function
  # references locally instead of through the PLT. Only this library: the SDK
  # libraries already use hidden visibility, and exports stay exported.
  target_link_options(main PRIVATE -Wl,-Bsymbolic-functions)
  # libadrenotools loads custom Adreno Vulkan drivers (hook libs are packaged as lib*.so).
  if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libadrenotools/CMakeLists.txt")
    add_subdirectory(third_party/libadrenotools adrenotools)
    target_link_libraries(main PRIVATE adrenotools)
    target_compile_definitions(main PRIVATE ROTTR_HAVE_ADRENOTOOLS=1)
    foreach (hook hook_impl main_hook file_redirect_hook gsl_alloc_hook)
      set_target_properties(${hook} PROPERTIES LIBRARY_OUTPUT_DIRECTORY "$<TARGET_FILE_DIR:main>")
    endforeach ()
  endif ()
  # ReXGlue's Android WSI creates the surface from SDL's ANativeWindow.
  target_link_libraries(main PRIVATE SDL3::SDL3-shared vulkan log)
else ()
  if (WIN32)
    add_executable(rottr WIN32 main.cpp)
  else ()
    add_executable(rottr main.cpp)
  endif ()
  rexglue_setup_target(rottr)
endif ()
