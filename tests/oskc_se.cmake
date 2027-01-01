# Skyrim Special Edition: its archives, pictures, models and Havok files through the converters' readers; the scripts' side of it
if(TARGET oskc_lib)
  osk_add_test(oskc_se_test ${CMAKE_CURRENT_SOURCE_DIR}/oskc_se_test.cpp LIBS oskc_lib)
endif()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME special_edition_test COMMAND ${Python3_EXECUTABLE} ${OSK_ROOT}/tests/special_edition_test.py)
  set_tests_properties(special_edition_test PROPERTIES LABELS "fast")
endif()
