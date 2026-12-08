# T-FXANIM: shader controllers -> OSKM v1.6 material animation tracks -> gfx/gfx_matanim.h evaluation (synthetic NIFs).
if(TARGET oskc_lib)
  osk_add_test(test_oskc_matanim oskc_matanim_test.cpp LIBS oskc_lib)
  target_include_directories(test_oskc_matanim PRIVATE ${OSK_ROOT}/tools/oskc)
endif()
