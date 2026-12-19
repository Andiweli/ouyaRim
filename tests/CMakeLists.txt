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

if(TARGET osk_actor AND TARGET osk_quest AND TARGET osk_game AND TARGET osk_world)
  osk_add_test(test_ai_physics_stealth_crime_parity test_ai_physics_stealth_crime_parity.c
    LIBS osk_actor osk_quest osk_game osk_world osk_anim osk_asset osk_platform osk_core)
  target_compile_options(test_ai_physics_stealth_crime_parity PRIVATE -O2)
  if(UNIX AND NOT APPLE)
    target_link_libraries(test_ai_physics_stealth_crime_parity PRIVATE m)
  endif()
endif()
