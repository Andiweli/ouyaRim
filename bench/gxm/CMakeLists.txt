# GXM bring-up + microbenchmarks (owner: Agent A).
#   host : gen_test_pak (writes the synthetic OSKP used by the bench and by host tests)
#   vita : OSKA00001 bench VPK = osk_bench_gxm + app0:bench/test.osk (generated on the host at build time)
set(_gen_src ${CMAKE_CURRENT_SOURCE_DIR}/gen_test_pak.cpp)
set(_gen_inc -I${OSK_SHARED_INCLUDE} -I${OSK_ROOT}/tools -I${OSK_ROOT}/engine)

if(NOT VITA)
  add_executable(gen_test_pak ${_gen_src})
  target_include_directories(gen_test_pak PRIVATE ${OSK_SHARED_INCLUDE} ${OSK_ROOT}/tools ${OSK_ROOT}/engine)
  return()
endif()

if(NOT TARGET osk_shaders)
  message(STATUS "bench/gxm: skipped (OSK_BUILD_SHADERS=OFF)")
  return()
endif()

# engine/CMakeLists.txt links osk_gfx against SceSharedFb_stub, which this VitaSDK does not ship (and gfx does
# not use). Until the lead drops it, provide an empty archive under that name so executables link.
if(NOT TARGET SceSharedFb_stub AND NOT EXISTS "$ENV{VITASDK}/arm-vita-eabi/lib/libSceSharedFb_stub.a")
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/sharedfb_shim.c "/* empty: see bench/gxm/CMakeLists.txt */\n")
  add_library(SceSharedFb_stub STATIC ${CMAKE_CURRENT_BINARY_DIR}/sharedfb_shim.c)
endif()

# The Vita toolchain is a cross compiler: build the generator with the host C++ compiler directly.
find_program(OSK_HOST_CXX NAMES c++ clang++ g++ PATHS /usr/bin NO_DEFAULT_PATH)
if(NOT OSK_HOST_CXX)
  find_program(OSK_HOST_CXX NAMES c++ clang++ g++)
endif()
set(_gen_exe ${CMAKE_CURRENT_BINARY_DIR}/gen_test_pak_host)
set(_pak ${CMAKE_CURRENT_BINARY_DIR}/test.osk)
add_custom_command(
  OUTPUT ${_pak}
  COMMAND ${OSK_HOST_CXX} -std=c++17 -O2 ${_gen_inc} -o ${_gen_exe} ${_gen_src}
  COMMAND ${_gen_exe} ${_pak}
  DEPENDS ${_gen_src} ${OSK_ROOT}/engine/gfx/gfx_texlayout.h ${OSK_ROOT}/tools/common/pak_writer.h
          ${OSK_SHARED_INCLUDE}/osk/mesh.h ${OSK_SHARED_INCLUDE}/osk/texture.h ${OSK_SHARED_INCLUDE}/osk/world.h
          ${OSK_SHARED_INCLUDE}/osk/pak.h
  COMMENT "Generating GXM bench test pak on the host"
  VERBATIM)
add_custom_target(bench_gxm_pak DEPENDS ${_pak})

add_executable(osk_bench_gxm ${CMAKE_CURRENT_SOURCE_DIR}/main.c ${CMAKE_CURRENT_SOURCE_DIR}/real.c)
add_dependencies(osk_bench_gxm bench_gxm_pak)
target_include_directories(osk_bench_gxm PRIVATE ${OSK_ROOT}/engine ${OSK_SHARED_INCLUDE})
target_link_libraries(osk_bench_gxm PRIVATE osk_gfx osk_shaders
  SceGxm_stub SceDisplay_stub SceSysmem_stub SceKernelThreadMgr_stub SceProcessmgr_stub SceIofilemgr_stub
  ScePower_stub SceLibKernel_stub m)
vita_create_self(osk_bench_gxm.self osk_bench_gxm UNSAFE)
vita_create_vpk(OSKBenchGxm.vpk OSKA00001 osk_bench_gxm.self
  VERSION 00.01
  NAME "OpenSK GXM Bench"
  FILE ${_pak} bench/test.osk)
