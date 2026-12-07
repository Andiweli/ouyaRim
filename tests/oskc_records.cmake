# B3 tests: interiors, door links, lighting templates, rooms/portals, records.osk (synthetic records only).
if(TARGET oskc_lib)
  osk_add_test(oskc_records_test ${CMAKE_CURRENT_SOURCE_DIR}/oskc_records_test.cpp LIBS oskc_lib)
endif()
