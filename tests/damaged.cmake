# Damaged and cut off files: refused, never a crash (damage.h). Scripts: script_vm_test.cpp.
osk_add_test(test_damaged_files damaged_files_test.cpp LIBS osk_save osk_game osk_asset osk_platform osk_core)
