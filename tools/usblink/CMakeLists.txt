# OSK link (docs/VITA_AUTOMATION.md): test runs on a Vita over the USB cable. Needs taiHEN's headers and stubs in VITASDK
# (`vdpm taihen`, MIT); without them the game is built without it.
if(NOT EXISTS $ENV{VITASDK}/arm-vita-eabi/include/taihen.h)
  return()
endif()

set(link_flags -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -Os)
add_executable(osk_link_k link_k.c)
target_compile_options(osk_link_k PRIVATE ${link_flags})
target_link_libraries(osk_link_k taihenForKernel_stub taihenModuleUtils_stub SceSysrootForDriver_stub)
target_link_options(osk_link_k PRIVATE -nostdlib -Wl,--no-gc-sections)
vita_create_self(osk_link_k.skprx osk_link_k CONFIG link_k.yml UNSAFE)

# stubs of its syscalls (vita_create_stubs needs make)
set(stubs ${CMAKE_CURRENT_BINARY_DIR}/stubs)
set(stub_src)
foreach(f oskLinkUsbTake oskLinkUsbGiveBack oskLinkShellPid)
  list(APPEND stub_src ${stubs}/osk_link_k_OskLinkK_${f}.S)
endforeach()
add_custom_command(OUTPUT ${stub_src}
  COMMAND ${VITA_ELF_EXPORT} kernel $<TARGET_FILE:osk_link_k> ${CMAKE_CURRENT_SOURCE_DIR}/link_k.yml ${CMAKE_CURRENT_BINARY_DIR}/stubs.yml
  COMMAND ${VITA_LIBS_GEN} -c ${CMAKE_CURRENT_BINARY_DIR}/stubs.yml ${stubs}
  DEPENDS osk_link_k link_k.yml)
set_source_files_properties(${stub_src} PROPERTIES COMPILE_DEFINITIONS GEN_WEAK_EXPORTS=0)
add_library(osk_link_k_stubs STATIC ${stub_src})

# A safe module: the system shell loads no other kind.
add_executable(osk_link link.c)
target_compile_options(osk_link PRIVATE ${link_flags})
target_link_libraries(osk_link osk_link_k_stubs SceUsbSerial_stub SceLibKernel_stub SceKernelThreadMgr_stub SceProcessmgr_stub
  SceIofilemgr_stub SceAppMgr_stub gcc)
target_link_options(osk_link PRIVATE -nostdlib -Wl,--no-gc-sections)
vita_create_self(osk_link.suprx osk_link CONFIG link.yml)
