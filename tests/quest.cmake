# Quest runtime tests (owner Q1): synthetic ESM + synthetic PEX, converter + VM + quest module.
if(TARGET oskc_lib AND TARGET osk_quest)
  osk_add_test(test_quest quest_test.cpp LIBS oskc_lib osk_quest)
  # Issue #16: the companion and the bear, the cave bridge's lever, the hallway that falls in
  osk_add_test(test_quest_helgen quest_helgen_test.cpp LIBS oskc_lib osk_quest)
  # Issue #21: the way to a quest's target over the doors; on the converted game too (skipped, 77, without it)
  osk_add_test(test_quest_route quest_route_test.cpp LIBS oskc_lib osk_quest)
  add_test(NAME quest_route_real COMMAND test_quest_route --real)
  set_tests_properties(quest_route_real PROPERTIES SKIP_RETURN_CODE 77)
endif()
