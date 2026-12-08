# Whole-map benchmark routes (T-WORLD)

These routes need the whole-game data set (`scripts/build_data_full.sh` -> `~/OpenSK-Vita-data-full`); against the
Riverwood slice paks they would fly over unconverted cells. They live outside `bench/routes/` so the slice benchmarks
(`scripts/bench_slice.sh`, `scripts/stage_vita_hw.sh`, `scripts/vita_auto.sh`) keep their route set unless asked:
set `OSK_ROUTES_DIR=bench/routes_full` (relative to the repo root, or absolute) for those scripts.

| Route | Mode | Recorded | What it stresses |
|---|---|---|---|
| `eastmarch_gallop` | free | 33 s | Streaming at horse pace (~1100 u/s) through 9 cells outside the slice (Eastmarch, Windhelm stables) |
| `solitude_approach` | free | 31 s | Horse-pace approach to Solitude: arch + city shell LOD, sawmill/docks detail cells |
| `riften_city_flyover` | free | 24 s | A city worldspace (RiftenWorld): travel into the world, fly over the streets |

`world 0x...` (route.c, T-WORLD) plays the route in that exterior worldspace (osk_app_travel); routes without it play in
the app's start world (Tamriel) and travel back there when the previous route ended in another world.

Example (HOST): `OSK_ROUTES_DIR=bench/routes_full scripts/bench_slice.sh host --data ~/OpenSK-Vita-data-full/`
