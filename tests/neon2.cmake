# T-NEON2 unit tests
osk_add_test(test_neon2_cpu neon2_cpu_test.c LIBS osk_anim osk_quest osk_script osk_platform osk_core m)
osk_add_test(test_occ_neon occ_neon_test.c LIBS osk_world osk_asset osk_platform)
