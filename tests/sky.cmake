# T-SKY: clouds.nif -> OSKY converter + payload contract (synthetic NIF geometry only; never Bethesda bytes).
if(TARGET oskc_lib)
  osk_add_test(test_sky sky_test.cpp LIBS oskc_lib)
  target_include_directories(test_sky PRIVATE ${OSK_ROOT}/tools/oskc)
endif()
