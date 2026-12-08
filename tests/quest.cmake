# Quest runtime tests (owner Q1): synthetic ESM + synthetic PEX, converter + VM + quest module.
if(TARGET oskc_lib AND TARGET osk_quest)
  osk_add_test(test_quest quest_test.cpp LIBS oskc_lib osk_quest)
endif()
