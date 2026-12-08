# Host integration test for the app layer on synthetic paks (R1: static collision, OSKX, doors, lights, rooms).
osk_add_test(test_app_world app_world_test.cpp ${OSK_ROOT}/engine/app/app.c ${OSK_ROOT}/engine/app/app_magic.c
  LIBS osk_ui osk_inventory osk_save osk_actor osk_anim osk_dialogue osk_quest osk_script osk_magic osk_game osk_combat osk_hud osk_env osk_audio osk_grass osk_world osk_asset osk_platform osk_core)
if(UNIX AND NOT APPLE)
  target_link_libraries(test_app_world PRIVATE m)
endif()
