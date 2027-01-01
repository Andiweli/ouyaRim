# engine/anim + osk-anim (HKX reader / OSKA builder) host tests. Owner: F2.
# engine/anim is compiled straight into the test executables until engine/CMakeLists.txt gets
#   osk_add_module(anim)
# (lead), after which these can link osk_anim instead.
find_package(ZLIB REQUIRED)
file(GLOB osk_anim_rt_srcs CONFIGURE_DEPENDS ${OSK_ROOT}/engine/anim/*.c)
set(osk_anim_tool_srcs ${OSK_ROOT}/tools/oskc/hkx.cpp ${OSK_ROOT}/tools/oskc/hkx_bsa.cpp ${OSK_ROOT}/tools/oskc/anim_build.cpp
    ${OSK_ROOT}/tools/oskc/anim_motion.cpp ${OSK_ROOT}/tools/oskc/bsa.cpp ${OSK_ROOT}/tools/oskc/dds_se.cpp ${OSK_ROOT}/tools/oskc/lz4_frame.cpp ${OSK_ROOT}/tools/oskc/nif_se.cpp ${OSK_ROOT}/tools/oskc/nif.cpp ${OSK_ROOT}/tools/oskc/pak_read.cpp ${OSK_ROOT}/tools/oskc/util.cpp
    ${OSK_ROOT}/tools/oskc/plugin_list.cpp ${OSK_ROOT}/tools/oskc/esm_reader.cpp ${OSK_ROOT}/tools/oskc/esm_se.cpp ${OSK_ROOT}/tools/oskc/strings_table.cpp)

foreach(t hkx runtime chars4) # chars4: T-CHARS4 extended (beast) skeletons + creature anim-set table
  osk_add_test(test_anim_${t} anim_${t}_test.cpp ${osk_anim_tool_srcs} ${osk_anim_rt_srcs} LIBS ZLIB::ZLIB)
  target_include_directories(test_anim_${t} PRIVATE ${OSK_ROOT}/tools/oskc)
endforeach()

# HOST timing / real-data validation (not a ctest: needs converted data).
#   anim_bench_host [anims.osk]   (default: $OSK_DATA/anims.osk or /Users/<you>/OpenSK-Vita-data/anims.osk)
add_executable(anim_bench_host anim_bench.cpp ${osk_anim_rt_srcs})
target_include_directories(anim_bench_host PRIVATE ${OSK_SHARED_INCLUDE} ${OSK_ROOT}/engine)
target_compile_options(anim_bench_host PRIVATE -O2)

# Same runtime test with the scalar reference path forced (the default build uses NEON on ARM hosts).
osk_add_test(test_anim_runtime_scalar anim_runtime_test.cpp ${osk_anim_tool_srcs} ${osk_anim_rt_srcs} LIBS ZLIB::ZLIB)
target_include_directories(test_anim_runtime_scalar PRIVATE ${OSK_ROOT}/tools/oskc)
target_compile_definitions(test_anim_runtime_scalar PRIVATE OSK_ANIM_SCALAR=1)
add_executable(anim_bench_host_scalar anim_bench.cpp ${osk_anim_rt_srcs})
target_include_directories(anim_bench_host_scalar PRIVATE ${OSK_SHARED_INCLUDE} ${OSK_ROOT}/engine)
target_compile_options(anim_bench_host_scalar PRIVATE -O2)
target_compile_definitions(anim_bench_host_scalar PRIVATE OSK_ANIM_SCALAR=1)
