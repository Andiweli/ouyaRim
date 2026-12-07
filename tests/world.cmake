# Host tests for engine/world (owner D).
osk_add_test(test_world_cull world_cull_test.cpp LIBS osk_world osk_asset)
osk_add_test(test_world_stream world_stream_test.cpp LIBS osk_world osk_asset)
