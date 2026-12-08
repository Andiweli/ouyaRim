# E4 — terrain/material state batching (2026-12-08)

Numbers and decisions: BENCHMARK_RESULTS.md, entry "E4". Renderer notes: engine/gfx/README.md "State sort, material
blocks, diagnostics (E4)". Captures (not committed) in OpenSK-Vita-data/captures/:

| file | what |
|---|---|
| vita3k_e4_before_40s.png / vita3k_e4_after_40s.png / vita3k_e4_diff_40s.png | Vita3K window, bridge idle route at 40 s, main c1e416d vs E4; diff = clouds, HUD, NPCs only |
| oskview_e4_h3_{bridge,vista}_splat.png | osk-view, splat terrain to radius 4, refs radius 2 (engine-like) |
| oskview_e4_h3_{bridge,vista}_lodtex.png | same view, splat to radius 2, Skyrim LOD terrain (tamriel.L.x.y.dds) beyond |
| oskview_e4_h3_{bridge,vista}_diff.png | img-diff heatmaps (PSNR 30.6 / 27.0 dB) |

Reproduce H3: `osk-view --x 17500 --y -50500 --z 2600 --yaw 20 --pitch -10 --radius 2 --terrain-radius 4|2`.

Terrain uv/dequantisation after E4: the material block keeps `POS_SCALE` and the uv rows (EXTRA0/EXTRA1, from q);
`POS_BIAS.xyz` is 0 and the cell origin + z bias are added to uModel's translation on the CPU (bias - cam_pos), so
`terrain_v.cg` is unchanged and world positions are more precise (no ~1e5 offset added in the shader).
