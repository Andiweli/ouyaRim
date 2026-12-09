# T-SKILLS: app glue (engine/app/app_skills.c) behind the quest module: Papyrus skill natives and actor value
# conditions on a synthetic quest, SKIL save round trip + saves without it; real RACE / AVIF rows when converted data
# is present ($OSK_SKILLS_DATA or ~/OpenSK-Vita-data-skills, else that part is skipped). Pure logic: test_game_skills.
if(TARGET oskc_lib AND TARGET osk_quest)
  osk_add_test(test_skills_app skills_app_test.cpp ${OSK_ROOT}/engine/app/app_skills.c
    LIBS oskc_lib osk_quest osk_script osk_game osk_save osk_asset osk_platform osk_core)
  if(UNIX AND NOT APPLE)
    target_link_libraries(test_skills_app PRIVATE m)
  endif()
endif()
