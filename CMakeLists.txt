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
  add_compile_options(${OSK_ARCH_FLAGS} -O2 -g -ffunction-sections -fdata-sections -fno-strict-aliasing)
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
# Build id recorded in benchmark summaries (P0). Evaluated at configure time.
execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                OUTPUT_VARIABLE OSK_GIT_HASH OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(OSK_GIT_HASH)
  add_compile_definitions(OSK_BUILD_ID="${OSK_GIT_HASH}")
endif()

# Engine modules (portable ones build on host too, for tests).
add_subdirectory(engine)

if(NOT VITA)
  add_subdirectory(tools)
  add_subdirectory(tests)
endif()
add_subdirectory(bench)
