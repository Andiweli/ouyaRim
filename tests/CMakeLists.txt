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
# Papyrus VM, natives, conditions, story manager and speech against TESV.exe's tables (synthetic data).
if(TARGET osk_quest AND TARGET osk_dialogue)
  osk_add_test(test_papyrus_quest_parity test_papyrus_quest_parity.c LIBS osk_dialogue osk_audio osk_quest osk_script osk_platform osk_core)
endif()

# Per-module test lists (each owned by the module's agent) are included if present.
file(GLOB test_lists CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cmake)
foreach(t ${test_lists})
  include(${t})
endforeach()
