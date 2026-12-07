#!/bin/sh
# Runs Sony's psp2cgc (from the user's own Vita SDK, never committed) under Wine on macOS.
#   PSP2CGC     path to psp2cgc.exe          (default ~/vita-shader-compiler/psp2cgc.exe)
#   WINE64      wine64 binary                (default: Whisky's bundled Wine)
#   WINEPREFIX  prefix to run in             (default ~/vita-shader-compiler/wineprefix)
# Arguments are passed straight to psp2cgc, e.g. `psp2cgc.sh -profile sce_fp_psp2 in.cg -o out.gxp`.
: "${PSP2CGC:=$HOME/vita-shader-compiler/psp2cgc.exe}"
: "${WINE64:=$HOME/Library/Application Support/com.isaacmarovitz.Whisky/Libraries/Wine/bin/wine64}"
: "${WINEPREFIX:=$HOME/vita-shader-compiler/wineprefix}"
export WINEPREFIX WINEDEBUG=-all
exec "$WINE64" "$PSP2CGC" "$@"
