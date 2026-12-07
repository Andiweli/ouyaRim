# Vita platform probe (title OSKC00001). Two VPKs with the same title id:
#   osk_probe.vpk      extended memory budget (param.sfo ATTRIBUTE2=12), as the main app should use
#   osk_probe_std.vpk  standard budget, for comparison on real hardware
if(VITA)
  # vita_create_vpk caches VITA_MKSFOEX_FLAGS on first use with whatever the caller's value is; create
  # the cache entry empty first so per-target flags cannot leak into other VPKs.
  set(VITA_MKSFOEX_FLAGS "" CACHE STRING "vita-mksfoex flags")
  function(osk_add_probe target vpk mode)
    add_executable(${target} probe.c)
    target_compile_definitions(${target} PRIVATE PROBE_MODE="${mode}")
    target_link_libraries(${target} PRIVATE osk_platform osk_core SceKernelDmacMgr_stub m)
    if(mode STREQUAL "ext")
      set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")
    endif()
    vita_create_self(${target}.self ${target} UNSAFE)
    vita_create_vpk(${vpk} OSKC00001 ${target}.self VERSION 00.01 NAME "OSK Probe ${mode}")
  endfunction()
  osk_add_probe(osk_probe osk_probe.vpk ext)
  osk_add_probe(osk_probe_std osk_probe_std.vpk std)
endif()
