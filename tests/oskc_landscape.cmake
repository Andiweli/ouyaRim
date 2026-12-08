# B6 landscape converter tests (tree LOD, XESP, water, grass; synthetic data only).
if(TARGET oskc_lib)
  osk_add_test(oskc_landscape_test ${CMAKE_CURRENT_SOURCE_DIR}/oskc_landscape_test.cpp LIBS oskc_lib)
endif()
