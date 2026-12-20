# Quests a player can finish, played by the host replay on the converted game data (skipped, 77, without it):
# tests/test_quest_50.py. quest_50: single quests and the first ones of each questline; quest_50_full: whole questlines.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(TARGET osk_quest AND Python3_Interpreter_FOUND) # (bench/script, added after the tests, makes osk-quest-replay then)
  add_test(NAME quest_50 COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/test_quest_50.py $<TARGET_FILE:osk-quest-replay>)
  set_tests_properties(quest_50 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900 PROCESSORS 8 LABELS "real_data")
  add_test(NAME quest_50_full COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/test_quest_50.py $<TARGET_FILE:osk-quest-replay> --full)
  set_tests_properties(quest_50_full PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 3600 PROCESSORS 8 LABELS "slow;real_data")
endif()
