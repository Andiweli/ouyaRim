# Host tests for engine/asset (owner D).
osk_add_test(test_asset_pak_stream asset_pak_stream_test.cpp LIBS osk_asset)
osk_add_test(test_asset_resource asset_resource_test.cpp LIBS osk_asset)
osk_add_test(test_asset_lowk asset_lowk_test.cpp LIBS osk_asset)
# T-S1: texture mip-tail sidecar builder (oskc) + residency runtime + draw gate
if(TARGET oskc_lib)
  osk_add_test(test_asset_textail asset_textail_test.cpp LIBS osk_asset oskc_lib)
endif()
