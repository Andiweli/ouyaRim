# Vita audio test (title OSKH00001): plays converted Skyrim music, ambience, 3D loop, voice and UI
# sounds, then a 32-voice stress phase, and writes mixer timings to ux0:data/opensk/audio_bench_log.txt.
# Needs sounds.osk, music.osk and voices.osk in ux0:data/opensk/ (not part of the VPK).
if(VITA)
  if(NOT TARGET osk_audio)
    file(GLOB audio_srcs CONFIGURE_DEPENDS ${OSK_ROOT}/engine/audio/*.c ${OSK_ROOT}/engine/audio/vita/*.c)
    add_library(osk_audio STATIC ${audio_srcs})
    target_include_directories(osk_audio PUBLIC ${OSK_ROOT}/engine ${OSK_SHARED_INCLUDE})
    target_link_libraries(osk_audio PUBLIC osk_platform osk_core SceAudio_stub m)
  endif()
  set(VITA_MKSFOEX_FLAGS "" CACHE STRING "vita-mksfoex flags")
  add_executable(osk_audio_test audio_app.c)
  target_link_libraries(osk_audio_test PRIVATE osk_audio osk_platform osk_core
    SceAudiodec_stub SceSysmodule_stub)
  vita_create_self(osk_audio_test.self osk_audio_test UNSAFE)
  vita_create_vpk(osk_audio_test.vpk OSKH00001 osk_audio_test.self VERSION 00.01 NAME "OSK Audio Test")
endif()
