# engine/inventory host tests (Agent I1): synthetic OSKR tables + optional real-data section (skips without data).
if(TARGET osk_inventory)
  osk_add_test(test_inventory inventory_test.cpp LIBS osk_ui osk_inventory osk_game)
  if(UNIX AND NOT APPLE)
    target_link_libraries(test_inventory PRIVATE m)
  endif()
endif()
