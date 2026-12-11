# OpenSK-Vita root build.
#   Host  (converter, tests, host builds of portable engine modules):  cmake --preset host
#   Vita  (engine VPK, uses $VITASDK toolchain):                         cmake --preset vita
cmake_minimum_required(VERSION 3.20)

if(OSK_TARGET_VITA AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(NOT DEFINED ENV{VITASDK})
    set(ENV{VITASDK} "$ENV{HOME}/vitasdk")
  endif()
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain")
endif()

project(OpenSKVita C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(OSK_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(OSK_SHARED_INCLUDE ${OSK_ROOT}/shared/include)
include(cmake/osk_module.cmake)
include(cmake/no_gl_check.cmake)

if(VITA)
  include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
  set(OSK_PLATFORM vita)
  add_compile_definitions(OSK_VITA=1)
  # Cortex-A9: ARMv7-A, NEON, hard float. -O2 baseline; hot modules may raise locally.
  set(OSK_ARCH_FLAGS -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb)
  add_compile_options(${OSK_ARCH_FLAGS} -O2 -g -ffunction-sections -fdata-sections -fno-strict-aliasing -fno-math-errno)
  add_link_options(-Wl,--gc-sections)
else()
  set(OSK_PLATFORM host)
  add_compile_definitions(OSK_HOST=1)
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
  endif()
  enable_testing()
endif()

add_compile_options(-Wall -Wextra -Wno-unused-parameter)
# Build id recorded in benchmark summaries and the GPU matrix (P0). Generated on every build (cmake/build_id.cmake):
# a configure-time id went stale between re-configures and mislabelled HARDWARE run 3.
set(OSK_BUILD_ID_H ${CMAKE_BINARY_DIR}/generated/osk_build_id.h)
add_custom_target(osk_build_id ALL
  COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR} -DOUT=${OSK_BUILD_ID_H} -P ${CMAKE_SOURCE_DIR}/cmake/build_id.cmake
  BYPRODUCTS ${OSK_BUILD_ID_H} VERBATIM)
include_directories(${CMAKE_BINARY_DIR}/generated)

# Test build (dense-light stress test, never shipped): 29 world lights in view instead of 13, 8 per draw instead of 4.
option(OSK_MANY_LIGHTS "T-LIGHTSETS test build: 32 view lights, 8 point lights per draw" OFF)
if(OSK_MANY_LIGHTS)
  add_compile_definitions(OSK_MANY_LIGHTS=1)
endif()

# Engine modules (portable ones build on host too, for tests).
add_subdirectory(engine)

if(NOT VITA)
  add_subdirectory(tools)
  add_subdirectory(tests)
else()
  add_subdirectory(tools/usblink)
endif()
add_subdirectory(bench)
