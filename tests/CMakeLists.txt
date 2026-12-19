# Host tests (owner: test infra). osk_add_test(name sources... LIBS ...) registers a ctest.
function(osk_add_test name)
  cmake_parse_arguments(T "" "" "LIBS" ${ARGN})
  add_executable(${name} ${T_UNPARSED_ARGUMENTS})
  target_include_directories(${name} PRIVATE ${OSK_SHARED_INCLUDE} ${OSK_ROOT}/engine ${OSK_ROOT}/tools ${CMAKE_CURRENT_SOURCE_DIR})
  if(T_LIBS)
    target_link_libraries(${name} PRIVATE ${T_LIBS})
  endif()
  add_test(NAME ${name} COMMAND ${name})
endfunction()

osk_add_test(test_contracts test_contracts.cpp)

# Per-module test lists (each owned by the module's agent) are included if present.
file(GLOB test_lists CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cmake)
foreach(t ${test_lists})
  include(${t})
endforeach()

# Skyrim LE parity of magic, combat, archery, diseases and the beast forms
osk_add_test(test_magic_combat_parity test_magic_combat_parity.c ${OSK_ROOT}/engine/app/arrows.c
  LIBS osk_magic osk_game osk_combat osk_anim osk_save osk_world osk_asset osk_platform osk_core)
if(UNIX AND NOT APPLE)
  target_link_libraries(test_magic_combat_parity PRIVATE m)
endif()
