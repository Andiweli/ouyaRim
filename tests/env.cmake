# Environment (Agent W): converter parsing + engine/env runtime. Synthetic records only.
# engine/env is compiled directly until the lead registers the module in engine/CMakeLists.txt.
if(TARGET oskc_lib)
  file(GLOB env_srcs CONFIGURE_DEPENDS ${OSK_ROOT}/engine/env/*.c)
  osk_add_test(env_test ${CMAKE_CURRENT_SOURCE_DIR}/env_test.cpp ${env_srcs} LIBS oskc_lib)
endif()
# Report generator (needs the user's converted env.osk, so it is not registered as a test).
if(TARGET oskc_lib)
  add_executable(env_report ${CMAKE_CURRENT_SOURCE_DIR}/env_report.cpp ${env_srcs})
  target_include_directories(env_report PRIVATE ${OSK_SHARED_INCLUDE} ${OSK_ROOT}/engine)
endif()
