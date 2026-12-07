# Integration executable (owner: lead). Vita: VPK. Host: headless simulation driver for tests.
if(VITA)
  file(GLOB app_srcs CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.c ${CMAKE_CURRENT_SOURCE_DIR}/vita/*.c)
  if(app_srcs)
    add_executable(osk ${app_srcs})
    target_link_libraries(osk PRIVATE osk_game osk_world osk_asset osk_gfx osk_platform osk_core m)
    set(VITA_APP_NAME "OpenSK Vita")
    set(VITA_TITLEID "OSKV00001")
    set(VITA_VERSION "00.01")
    vita_create_self(eboot.bin osk UNSAFE)
    vita_create_vpk(OpenSKVita.vpk ${VITA_TITLEID} eboot.bin
      VERSION ${VITA_VERSION} NAME ${VITA_APP_NAME})
  endif()
endif()
