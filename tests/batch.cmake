# O1 static batching: osk-batch cell batching + engine/world batch draws (synthetic data only).
if(TARGET oskc_lib)
  osk_add_test(test_batch batch_test.cpp LIBS oskc_lib osk_world osk_asset)
  target_include_directories(test_batch PRIVATE ${OSK_ROOT}/tools/oskc)
endif()
