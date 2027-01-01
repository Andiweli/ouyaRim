# engine/core tests. core_jobs needs osk_platform (jobs are implemented there).
osk_add_test(test_core_alloc core_alloc_test.c LIBS osk_core)
osk_add_test(test_core_handle core_handle_test.c LIBS osk_core)
osk_add_test(test_core_jobs core_jobs_test.c LIBS osk_platform osk_core)
osk_add_test(test_core_profile core_profile_test.c LIBS osk_core)
osk_add_test(test_core_math core_math_test.c LIBS osk_core)
osk_add_test(test_file_list file_list_test.c LIBS osk_platform osk_core)
