# Architectural guard: the Vita runtime must use SceGxm directly. vitaGL / OpenGL / GLES /
# SDL graphics are forbidden. Runs at configure time and as the `check_no_gl` target.
add_custom_target(check_no_gl ALL
  COMMAND sh ${OSK_ROOT}/scripts/check_no_gl.sh ${OSK_ROOT}
  COMMENT "Checking for forbidden GL/vitaGL dependencies"
  VERBATIM)
