# Host tests for engine/world (owner D).
osk_add_test(test_world_cull world_cull_test.cpp LIBS osk_world osk_asset)
osk_add_test(test_world_stream world_stream_test.cpp LIBS osk_world osk_asset)
# Q3: three-state external ref enable state (world_enable.c) on a synthetic cell
osk_add_test(test_world_enable world_enable_test.c LIBS osk_world osk_asset)
