cmake_minimum_required(VERSION 3.22)
project(offroadjeep LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# bgfx at -O0 is far too slow for a game, optimise every build type
set(CMAKE_C_FLAGS_DEBUG   "-O2 -g")
set(CMAKE_CXX_FLAGS_DEBUG "-O2 -g")

# ---------------------------------------------------------------- bgfx
set(JEEP_BGFX_CMAKE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/bgfx.cmake")
if(NOT EXISTS "${JEEP_BGFX_CMAKE_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "bgfx.cmake not found. Run scripts/setup_local.sh (the GitHub workflow does this for you).")
endif()
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled/vs_lit_essl.bin.h")
  message(FATAL_ERROR "Compiled shaders missing. Run scripts/setup_local.sh (the GitHub workflow does this for you).")
endif()

set(BGFX_BUILD_TOOLS        OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_EXAMPLES     OFF CACHE BOOL "" FORCE)
set(BGFX_INSTALL            OFF CACHE BOOL "" FORCE)
set(BGFX_CUSTOM_TARGETS     OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_TESTS        OFF CACHE BOOL "" FORCE)
add_subdirectory(${JEEP_BGFX_CMAKE_DIR} bgfx EXCLUDE_FROM_ALL)

# ------------------------------------------------- native_app_glue
set(APP_GLUE_DIR ${ANDROID_NDK}/sources/android/native_app_glue)
add_library(native_app_glue STATIC ${APP_GLUE_DIR}/android_native_app_glue.c)
target_include_directories(native_app_glue PUBLIC ${APP_GLUE_DIR})

# ------------------------------------------------------------ game
add_library(offroadjeep SHARED
  main.cpp
  game.cpp
  renderer.cpp
  terrain.cpp
  vehicle.cpp
  meshbuilder.cpp
  models.cpp
  hud.cpp
  audio.cpp)

target_include_directories(offroadjeep PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/shaders/compiled)

target_compile_options(offroadjeep PRIVATE -Wall -Wextra -Wno-unused-parameter -ffast-math)

# keep ANativeActivity_onCreate from being stripped by the linker
set_target_properties(offroadjeep PROPERTIES LINK_FLAGS "-u ANativeActivity_onCreate")

target_link_libraries(offroadjeep PRIVATE
  native_app_glue
  bgfx bimg bx
  android log EGL GLESv3 aaudio)
