# Host integration test for the app layer on synthetic paks (R1: static collision, OSKX, doors, lights, rooms).
osk_add_test(test_app_world app_world_test.cpp ${OSK_ROOT}/engine/app/app.c ${OSK_ROOT}/engine/app/app_magic.c
  LIBS osk_ui osk_inventory osk_save osk_actor osk_anim osk_dialogue osk_quest osk_script osk_magic osk_game osk_combat osk_hud osk_env osk_audio osk_grass osk_world osk_asset osk_platform osk_core)
if(UNIX AND NOT APPLE)
  target_link_libraries(test_app_world PRIVATE m)
endif()
# T-S1: real-slice streaming readiness (HOST, simulated memory card): zero white-fallback draws flying into Riverwood,
# reports time to scene complete. ~25 s (paced to 30 Hz). Skipped (77) without the converted paks.
find_package(Python3 COMPONENTS Interpreter)
if(TARGET osk-sim AND Python3_Interpreter_FOUND)
  add_test(NAME stream_readiness_real
    COMMAND ${Python3_EXECUTABLE} ${OSK_ROOT}/tests/stream_readiness_test.py $<TARGET_FILE:osk-sim>
            ${OSK_ROOT}/bench/routes/riverwood_approach.route ${CMAKE_BINARY_DIR}/stream_readiness_tmp)
  set_tests_properties(stream_readiness_real PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endif()
