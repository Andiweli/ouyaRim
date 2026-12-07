# B1 asset compiler tests (synthetic inputs only; never Bethesda bytes).
if(TARGET oskc_lib)
  osk_add_test(test_oskc_assets oskc_assets_test.cpp LIBS oskc_lib)
  target_include_directories(test_oskc_assets PRIVATE ${OSK_ROOT}/tools/oskc)
endif()
