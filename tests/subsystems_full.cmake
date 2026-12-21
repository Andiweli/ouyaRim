# Every gameplay subsystem in one program: formulas, hostile input, save round trips and a long soak.
if(TARGET osk_magic AND TARGET osk_game AND TARGET osk_inventory AND TARGET osk_save)
  osk_add_test(test_subsystems_full_parity test_subsystems_full_parity.cpp ${OSK_ROOT}/engine/app/arrows.c
    LIBS osk_magic osk_ui osk_inventory osk_game osk_combat osk_anim osk_save osk_world osk_asset osk_platform osk_core)
  if(UNIX AND NOT APPLE)
    target_link_libraries(test_subsystems_full_parity PRIVATE m)
  endif()
endif()
