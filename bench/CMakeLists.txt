# Benchmarks. Each subdirectory with a CMakeLists.txt is added (bench/gxm = Vita GXM microbenchmarks,
# bench/platform = Vita platform probes, bench/host = host tooling).
file(GLOB bench_dirs LIST_DIRECTORIES true ${CMAKE_CURRENT_SOURCE_DIR}/*)
foreach(d ${bench_dirs})
  if(IS_DIRECTORY ${d} AND EXISTS ${d}/CMakeLists.txt)
    add_subdirectory(${d})
  endif()
endforeach()
