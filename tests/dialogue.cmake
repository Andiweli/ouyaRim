# Q2: conditions, dialogue, scenes, story manager (synthetic ESM -> converter -> quest runtime -> engine/dialogue).
if(TARGET oskc_lib AND TARGET osk_dialogue)
  osk_add_test(test_dialogue dialogue_test.cpp LIBS oskc_lib osk_dialogue osk_audio osk_quest osk_script osk_platform osk_core)
endif()
