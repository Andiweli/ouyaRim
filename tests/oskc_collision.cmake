# B4 collision/skin converter tests (synthetic NIF bytes only, never Bethesda data).
# oskc_lib links osk_game (tools/oskc/CMakeLists.txt) for osk_colshape_build.
if(TARGET oskc_lib AND TARGET osk_game)
  osk_add_test(test_oskc_collision oskc_collision_test.cpp LIBS oskc_lib)
  target_include_directories(test_oskc_collision PRIVATE ${OSK_ROOT}/tools/oskc)
endif()
