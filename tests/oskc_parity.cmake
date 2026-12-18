# Offline-compiler parity tests (records contract v1.6 tables, issue #9 REFL refs, HKX THREECOMP24 / STRAIGHT16,
# checkerboard terrain occluders, --plugins expansion). Synthetic data only.
if(TARGET oskc_lib)
  osk_add_test(oskc_parity_test ${CMAKE_CURRENT_SOURCE_DIR}/oskc_parity_test.cpp LIBS oskc_lib)
  target_include_directories(oskc_parity_test PRIVATE ${OSK_ROOT}/tools/oskc)
endif()
