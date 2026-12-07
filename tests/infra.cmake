# Test-infrastructure self-tests (owner: G).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME infra_bench_compare
    COMMAND ${Python3_EXECUTABLE} ${OSK_ROOT}/bench/host/bench_compare.py --self-test)
  set_tests_properties(infra_bench_compare PROPERTIES TIMEOUT 60)
endif()
