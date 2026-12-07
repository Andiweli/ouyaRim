# Engine modules. Each module owns its directory; dependency order matters.
osk_add_module(core     HOST_LIBS pthread m  VITA_LIBS SceKernelThreadMgr_stub SceKernelDmacMgr_stub m)
osk_add_module(platform DEPS osk_core
  VITA_LIBS SceCtrl_stub SceTouch_stub SceDisplay_stub SceSysmodule_stub SceAppUtil_stub ScePower_stub SceRtc_stub SceIofilemgr_stub SceLibKernel_stub)
osk_add_module(asset    DEPS osk_core osk_platform)
osk_add_module(world    DEPS osk_core osk_asset)
osk_add_module(game     DEPS osk_core osk_world)
osk_add_module(gfx      VITA_ONLY DEPS osk_core osk_platform osk_asset
  VITA_LIBS SceGxm_stub SceDisplay_stub SceSharedFb_stub)
add_subdirectory(shaders)
add_subdirectory(app)
