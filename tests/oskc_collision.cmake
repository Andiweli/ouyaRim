# B4 collision/skin converter tests (synthetic NIF bytes only, never Bethesda data).
# INTERIM (interface change request): tools/oskc's collision stage embeds engine/game's OskColShape built by
# the runtime's own osk_colshape_build(), so oskc_lib links osk_game. The lead should move this line into
# tools/oskc/CMakeLists.txt; it lives here only because B4 does not own that file.
if(TARGET oskc_lib AND TARGET osk_game)
  target_link_libraries(oskc_lib PUBLIC osk_game)
  osk_add_test(test_oskc_collision oskc_collision_test.cpp LIBS oskc_lib)
  target_include_directories(test_oskc_collision PRIVATE ${OSK_ROOT}/tools/oskc)
endif()
