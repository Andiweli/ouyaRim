# Host tests (owner: test infra). osk_add_test(name sources... LIBS ...) registers a ctest.
function(osk_add_test name)
  cmake_parse_arguments(T "" "" "LIBS" ${ARGN})
  add_executable(${name} ${T_UNPARSED_ARGUMENTS})
  target_include_directories(${name} PRIVATE ${OSK_SHARED_INCLUDE} ${OSK_ROOT}/engine ${OSK_ROOT}/tools ${CMAKE_CURRENT_SOURCE_DIR})
  if(WIN32)
    target_sources(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/win_crash.c)
  endif()
  if(T_LIBS)
    target_link_libraries(${name} PRIVATE ${T_LIBS})
  endif()
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES LABELS "fast")
endfunction()

osk_add_test(test_contracts test_contracts.cpp)
# Papyrus VM, natives, conditions, story manager and speech against TESV.exe's tables (synthetic data).
if(TARGET osk_quest AND TARGET osk_dialogue)
  osk_add_test(test_papyrus_quest_parity test_papyrus_quest_parity.c LIBS osk_dialogue osk_audio osk_quest osk_script osk_platform osk_core)
endif()

# Per-module test lists (each owned by the module's agent) are included if present.
file(GLOB test_lists CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cmake)
foreach(t ${test_lists})
  include(${t})
endforeach()

# Skyrim LE data parity: record tables v1.7, actor values, perk entry points, item extra data, merchants. Runs the
# converter (osk-records) when it is built; its output goes to a directory of its own.
if(TARGET osk_inventory)
  osk_add_test(test_rpg_data_parity test_rpg_data_parity.c LIBS osk_ui osk_inventory osk_game)
  set(parity_dir ${CMAKE_CURRENT_BINARY_DIR}/rpg_data_parity)
  file(MAKE_DIRECTORY ${parity_dir})
  target_compile_definitions(test_rpg_data_parity PRIVATE OSK_PARITY_DIR="${parity_dir}")
  if(TARGET osk-records)
    target_compile_definitions(test_rpg_data_parity PRIVATE OSK_RECORDS_EXE="$<TARGET_FILE:osk-records>")
    add_dependencies(test_rpg_data_parity osk-records)
  endif()
  if(UNIX AND NOT APPLE)
    target_link_libraries(test_rpg_data_parity PRIVATE m)
  endif()
endif()

# Skyrim LE parity of magic, combat, archery, diseases and the beast forms
osk_add_test(test_magic_combat_parity test_magic_combat_parity.c ${OSK_ROOT}/engine/app/arrows.c
  LIBS osk_magic osk_game osk_combat osk_anim osk_save osk_world osk_asset osk_platform osk_core)
if(UNIX AND NOT APPLE)
  target_link_libraries(test_magic_combat_parity PRIVATE m)
endif()

osk_add_test(test_audio_ui_save_parity test_audio_ui_save_parity.c
  LIBS osk_audio osk_ui osk_swf osk_chargen osk_game osk_save osk_inventory osk_quest osk_script osk_hud osk_asset osk_platform osk_core)
if(UNIX AND NOT APPLE)
  target_link_libraries(test_audio_ui_save_parity PRIVATE m)
endif()

osk_add_test(ui_swf_retry_test ui_swf_retry_test.c
  LIBS osk_audio osk_ui osk_swf osk_chargen osk_game osk_save osk_inventory osk_quest osk_script osk_hud osk_asset osk_platform osk_core)
if(UNIX AND NOT APPLE)
  target_link_libraries(ui_swf_retry_test PRIVATE m)
endif()

if(TARGET osk_actor AND TARGET osk_quest AND TARGET osk_game AND TARGET osk_world)
  osk_add_test(test_ai_physics_stealth_crime_parity test_ai_physics_stealth_crime_parity.c
    LIBS osk_actor osk_quest osk_game osk_world osk_anim osk_asset osk_platform osk_core)
  target_compile_options(test_ai_physics_stealth_crime_parity PRIVATE -O2)
  if(UNIX AND NOT APPLE)
    target_link_libraries(test_ai_physics_stealth_crime_parity PRIVATE m)
  endif()
endif()
