#!/bin/sh
# Runs Sony's psp2cgc (from the user's own Vita SDK, never committed) under Wine.
#   PSP2CGC     path to psp2cgc.exe          (default ~/vita-shader-compiler/psp2cgc.exe)
#   WINE64      wine binary                  (default: Whisky's bundled Wine on macOS,
#                                             wine64 or wine from PATH elsewhere)
#   WINEPREFIX  prefix to run in             (default ~/vita-shader-compiler/wineprefix)
# Arguments are passed straight to psp2cgc, e.g. `psp2cgc.sh -profile sce_fp_psp2 in.cg -o out.gxp`.
: "${PSP2CGC:=$HOME/vita-shader-compiler/psp2cgc.exe}"
if [ -z "$WINE64" ]; then
    if [ "$(uname -s)" = "Darwin" ]; then
        WINE64="$HOME/Library/Application Support/com.isaacmarovitz.Whisky/Libraries/Wine/bin/wine64"
    elif command -v wine64 >/dev/null 2>&1; then
        WINE64=wine64
    else
        WINE64=wine            # recent Wine ships one binary that runs both
    fi
fi
: "${WINEPREFIX:=$HOME/vita-shader-compiler/wineprefix}"
export WINEPREFIX WINEDEBUG=-all
exec "$WINE64" "$PSP2CGC" "$@"
