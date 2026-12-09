# Script/quest bench (owner Q1).
#   Host: osk-quest-replay (MQ101 stage replay over real data, HOST numbers).
#   Vita: osk_script_bench.vpk (title OSKQ00001): same replay on device / in Vita3K (EMULATOR = correctness only).
#   Needs records.osk + scripts.osk in the data root (ux0:data/opensk/ on Vita).
if(NOT TARGET osk_quest)
  return()
endif()
if(VITA)
  set(VITA_MKSFOEX_FLAGS "" CACHE STRING "vita-mksfoex flags")
  add_executable(osk_script_bench main_vita.c replay.c setters.c navpath.c) # T-QUEST2 helpers: HOST only at runtime
  target_include_directories(osk_script_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(osk_script_bench PRIVATE osk_dialogue osk_audio osk_quest osk_script osk_asset osk_platform osk_core m)
  vita_create_self(osk_script_bench.self osk_script_bench UNSAFE)
  vita_create_vpk(osk_script_bench.vpk OSKQ00001 osk_script_bench.self VERSION 00.01 NAME "OSK Script Bench")
else()
  add_executable(osk-quest-replay main_host.c replay.c setters.c navpath.c)
  target_include_directories(osk-quest-replay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(osk-quest-replay PRIVATE osk_dialogue osk_audio osk_quest osk_script osk_asset osk_platform osk_core m)
endif()
