# engine/game host tests
foreach(t entity collision player camera stealth)
  osk_add_test(test_game_${t} game_${t}.c LIBS osk_game)
  if(UNIX AND NOT APPLE)
    target_link_libraries(test_game_${t} PRIVATE m)
  endif()
endforeach()
# T-CHARGEN: character creation on the real converted data (skipped without ~/OpenSK-Vita-data-chargen)
osk_add_test(test_chargen chargen_test.cpp LIBS osk_ui osk_chargen osk_hud osk_asset)
