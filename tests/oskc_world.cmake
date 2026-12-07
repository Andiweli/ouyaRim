# B2 world converter tests (synthetic ESM/BSA/STRINGS buffers only, never Bethesda data).
if(TARGET oskc_lib)
  osk_add_test(oskc_world_test ${CMAKE_CURRENT_SOURCE_DIR}/oskc_world_test.cpp LIBS oskc_lib)
  set_tests_properties(oskc_world_test PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()
