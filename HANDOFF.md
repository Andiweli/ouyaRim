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

## Wave 1 delegated agents (T3 delegate_task, worktree isolation, base 744a188)
| Agent | Model | Task |
|---|---|---|
| A gfx | Opus | T-A1..A3 native GXM renderer + shader pipeline + microbenchmarks |
| B1 assets | Opus | T-B1 BSA/NIF/DDS -> meshes.osk/textures.osk |
| B2 world | Opus | T-B2 ESM/cells/LAND -> world_tamriel.osk + needed-lists |
| C core | Sonnet | T-C1/C2 core + platform + memory probe |
| D world | Opus | T-D1/D2 streaming, residency, visibility |
| E visual | Opus | T-E1 Skyrim rendering study + Cg shaders + validation method |
| F game | Sonnet | T-F1 entities, player, camera, collision |
| G research | Sonnet | T-G1/G2 audits + Vita3K/CI/bench tooling |
If the session dies: each agent's worktree branch holds its commits (`git worktree list`, `git branch -a`).

## Progress log
- B2 merged: world_tamriel.osk (168 cells x0..11,y-13..0; 9955 refs; 168 terrain tiles; 668 LOD entries) in ~1 s.
- F merged: entities/collision/player/camera, host-tested.
- First reference renders with tools/oskview (host software rasteriser) from real converted data:
  `build/host/tools/osk-view --x 17500 --y -50500 --z 1400 --yaw 45 --pitch -9 --radius 3 --out riverwood_wide.png`
  → Riverwood recognisable with original meshes/textures/terrain layers (captures in OpenSK-Vita-data/captures/).
  Confirms: B1 swizzle/BC decode, quantisation, REFR matrices, terrain decode, winding (CCW) are consistent.
- B1 merged (6980 meshes/5286 textures, 0 failures; whole LE Meshes/Textures BSA parse clean). Full region
  conversion: `scripts/build_data.sh` (~3 s warm).
- C merged (core/platform/jobs/profiler, Vita probe; 2049 on-device checks pass in Vita3K). App SFO ATTRIBUTE2=12.
- Integration note: game settings `stick_y_down_positive` must be 0 (platform input +y = up).
- Wave 2 agents: F2 animation (HKX), B3 interiors/doors/records, B4 Havok collision + skinned meshes, H audio.
- Side project (user request 2026-12-08): Agent V builds a hardware-calibrated Vita3K fork at
  /Users/jwalr/Vita3K-hwsim (branch `hwsim`, handoff HWSIM_HANDOFF.md) + an auto-run calibration VPK
  (hwsim/calibration/, results to ux0:data/hwcal/*.json). Not an engine dependency. Engine perf tooling may
  later call its `hwsim-run` CLI; results follow bench/host/README.md JSON schema.
- Concurrency: 9 agents running (one over AGENT_CONFIG max 8, by explicit user instruction); no new engine
  agents until back under 8.
