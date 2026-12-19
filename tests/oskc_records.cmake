# B3 tests: interiors, door links, lighting templates, rooms/portals, records.osk (synthetic records only).
if(TARGET oskc_lib)
  osk_add_test(oskc_records_test ${CMAKE_CURRENT_SOURCE_DIR}/oskc_records_test.cpp LIBS oskc_lib)
endif()
# Issue #16: AnimObjects out of the behaviour graphs ('AOBJ'), read back by the runtime
if(TARGET oskc_lib)
  osk_add_test(test_oskc_anim_props ${CMAKE_CURRENT_SOURCE_DIR}/oskc_anim_props_test.cpp ${OSK_ROOT}/engine/actor/anim_props.c LIBS oskc_lib)
  target_include_directories(test_oskc_anim_props PRIVATE ${OSK_ROOT}/tools/oskc)
endif()
