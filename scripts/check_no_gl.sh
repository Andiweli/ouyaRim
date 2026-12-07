#!/bin/sh
# Fails if any engine/shared source or build file references vitaGL/OpenGL/GLES/SDL graphics.
root="${1:-$(dirname "$0")/..}"
pattern='vitaGL|vitagl|libGL[^a-z]|(^|[^A-Za-z0-9_])GLES|<GL/|gl[A-Z][a-zA-Z]+\(|SDL_GL|SDL_Renderer|-lSDL2|lvitaGL|vitashark|vitaShaRK|-lmathneon_gl'
hits=$(grep -rEn "$pattern" "$root/engine" "$root/shared" "$root/CMakeLists.txt" "$root/cmake" 2>/dev/null \
       | grep -v 'check_no_gl' | grep -v 'no_gl_check' | grep -v 'NO_GL_ALLOW')
if [ -n "$hits" ]; then
  echo "FORBIDDEN graphics dependency detected (SceGxm only):" >&2
  echo "$hits" >&2
  exit 1
fi
echo "check_no_gl: OK"
