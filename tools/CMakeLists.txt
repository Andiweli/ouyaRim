# Desktop asset compiler (owners: B1 = bsa/dds/nif/mesh/texture, B2 = esm/world/terrain).
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/oskc/CMakeLists.txt)
  add_subdirectory(oskc)
endif()

# Host-side reference viewer (owner: lead).
find_package(ZLIB REQUIRED)
add_executable(osk-view oskview/main_view.cpp)
target_include_directories(osk-view PRIVATE ${OSK_SHARED_INCLUDE} ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(osk-view PRIVATE ZLIB::ZLIB)
target_compile_options(osk-view PRIVATE -O2)
