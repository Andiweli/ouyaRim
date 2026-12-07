# Fails the build if psp2cgc did not produce its output (Wine can swallow exit codes).
if(NOT EXISTS "${FILE}")
  message(FATAL_ERROR "psp2cgc failed: ${FILE} was not produced (see compiler output above)")
endif()
file(SIZE "${FILE}" _sz)
if(_sz LESS 32)
  message(FATAL_ERROR "psp2cgc produced a truncated GXP: ${FILE} (${_sz} bytes)")
endif()
