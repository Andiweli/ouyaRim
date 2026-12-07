# Technical handoff

## State (2026-12-08, session 1)
- Repo skeleton, format contracts (shared/include/osk), runtime contracts (engine/common), CMake host+vita
  presets, no-GL guard, contract test: DONE and building (`ctest --preset host` passes, Vita configure/build OK).
- Wave 1 agents launched on branches `wave1/*` (see TASK_GRAPH.md).

## Environment facts
- VitaSDK: `~/vitasdk` (gcc 15.2.0, built 2026-05-24). `VITASDK` is not exported by default; the root
  CMake falls back to `~/vitasdk`.
- Offline shader compiler: `scripts/psp2cgc.sh` → `~/vita-shader-compiler/psp2cgc.exe` under Whisky Wine
  (~1.4 s per shader). Verified compiling a trivial vertex program.
- Vita3K: `~/vita3k/Vita3K.app`; its ux0 is `~/Library/Application Support/Vita3K/Vita3K/fs/ux0`.
- Skyrim LE data: `~/Library/Application Support/Steam/steamapps/common/Skyrim/Data` (read-only).
  SE data also present (`.../Skyrim Special Edition/Data`), not targeted yet.
- Reference clones: `~/OpenSK-Vita-refs/{opensky,vitaGL}`. Prior native GXM work by the user:
  `~/vita-pbr-demo` (GXM renderer + Cg shaders), `~/MoreMem-Vita`.
- Real Vita hardware: not reachable from this session. All perf numbers so far are none / emulator only.

## Next tasks
See TASK_GRAPH.md.
