# Shader statistics (psp2cgc output)

Source of every number: the SceGxmProgram headers of the GXPs compiled from `engine/shaders/*.cg`
at commit-time of this file, read with `docs/visual/tools/gxpstat.py` (psp2cgc has no `-showinfo`;
header field offsets are documented in the tool). Compiler: `psp2cgc SDK 3.5.0 build 13284`,
flags `-W4 -Wperf` (default `-O3`), via `scripts/psp2cgc.sh`. **Zero warnings** at `-W4 -Wperf`.

These are static counts, not timings. No number here has been measured on a Vita; GPU cost must be
confirmed with on-device timings (Vita3K does not model GPU cost).

Columns: *USSE instr* = primary program (runs per vertex / per fragment); *secondary* = per-draw
secondary program (uniform loads, runs when uniforms change); *temps* = temporary registers (low
temp counts let the USSE keep more threads in flight); *PA* = primary attribute registers
(vertex inputs / fragment varyings); *SA* = secondary attribute registers (uniforms resident in
registers); *tex non-dep / dep* = texture units read non-dependently (coordinates straight from a
varying, prefetched before the fragment program starts) / dependently. Fetch counts per fragment
are from the source (one tex unit can be fetched more than once, e.g. water).

Rebuild: `sh docs/visual/tools/build_stats.sh` (compiles every program into a scratch dir and
prints this table).

## Fragment programs

| program | USSE instr (primary) | secondary instr | temps | PA | SA | tex non-dep | tex dep | default-buffer uniforms | fetches/pixel (source) |
|---|---|---|---|---|---|---|---|---|---|
| blob_f | 13 | 2 | 0 | 6 | 7 | 0 | 0 | - | 0 |
| effect_add_f | 7 | 5 | 0 | 6 | 14 | 1 | 0 | - | 1 |
| effect_f | 7 | 5 | 0 | 8 | 14 | 1 | 0 | - | 1 |
| lit_at_f | 11 | 8 | 0 | 8 | 24 | 1 | 0 | - | 1 |
| lit_f | 7 | 5 | 2 | 6 | 14 | 1 | 0 | - | 1 |
| litnm_f | 17 | 8 | 2 | 12 | 24 | 2 | 0 | - | 2 |
| litnm_pl2_f | 37 | 14 | 4 | 16 | 30 | 2 | 0 | - | 2 |
| litnm_spec_f | 23 | 13 | 4 | 14 | 28 | 2 | 0 | - | 2 |
| lodmsn_f | 13 | 5 | 0 | 12 | 16 | 2 | 0 | - | 2 |
| sky_f | 23 | 18 | 1 | 4 | 32 | 0 | 0 | - | 0 |
| skycloud_f | 29 | 22 | 2 | 8 | 40 | 2 | 0 | - | 2 |
| terrain_f | 17 | 5 | 1 | 16 | 14 | 5 | 0 | - | 5 |
| ui_f | 2 | 0 | 0 | 4 | 0 | 1 | 0 | - | 1 |
| water_f | 42 | 29 | 1 | 8 | 48 | 1 | 0 | - | 2 |

## Vertex programs

| program | USSE instr (primary) | secondary instr | temps | PA | SA | tex non-dep | tex dep | default-buffer uniforms |
|---|---|---|---|---|---|---|---|---|
| effect_v | 26 | 14 | 0 | 12 | 62 | 0 | 0 | uModel[3] |
| foliage_pl4_v | 131 | 44 | 12 | 16 | 108 | 0 | 0 | uModel[3] |
| foliage_v | 67 | 23 | 0 | 16 | 87 | 0 | 0 | uModel[3] |
| lit_pl4_v | 96 | 42 | 7 | 16 | 111 | 0 | 0 | uModel[3] |
| lit_v | 37 | 18 | 0 | 16 | 77 | 0 | 0 | uModel[3] |
| litnm_pl2_v | 93 | 39 | 3 | 20 | 105 | 0 | 0 | uModel[3] |
| litnm_spec_v | 69 | 17 | 0 | 20 | 77 | 0 | 0 | uModel[3] |
| litnm_v | 51 | 17 | 0 | 20 | 77 | 0 | 0 | uModel[3] |
| lod_v | 37 | 14 | 0 | 16 | 79 | 0 | 0 | uModel[3] |
| lodmsn_v | 38 | 28 | 0 | 16 | 82 | 0 | 0 | uModel[3] |
| sky_v | 20 | 11 | 0 | 8 | 39 | 0 | 0 | uModel[3] |
| skycloud_v | 26 | 13 | 0 | 8 | 50 | 0 | 0 | uModel[3] |
| terrain_v | 39 | 14 | 0 | 16 | 83 | 0 | 0 | uModel[3] |
| ui_v | 7 | 3 | 0 | 12 | 6 | 0 | 0 | - |
| water_v | 30 | 13 | 0 | 4 | 60 | 0 | 0 | uModel[3] |

The only default-buffer (per-draw copied) uniform in any program is `uModel[3]` (48 B, vertex);
everything else comes from the frame block (BUFFER[0]) and material block (BUFFER[1]), see
`engine/shaders/shader_abi.h`.

## Experiments (same compiler, same sources)

| change | effect (primary USSE instr) | decision |
|---|---|---|
| colour grade off (`-DOSK_GRADE=0`) | lit_f 7→5, litnm_f 17→14, litnm_spec_f 23→20, terrain_f 17→14, sky_f 23→20, water_f 42→40 | keep grade on: 2–3 instr/pixel replaces a full-screen grading pass (a 960×544 read+write) |
| `-fastprecision` | fragment programs unchanged; lit_v 37→42, litnm_spec_v 69→67, foliage_v 67→68 | not used |
| uniforms in BUFFER[0] vs default buffer (trivial test VS) | primary 8 = 8; secondary 3→6; per-draw copied bytes 128→48 | frame/material data in uniform buffers |

## Reference: Skyrim LE's own pixel shaders (D3D9 instruction counts, for scale)

From `Skyrim - Shaders.bsa` (`shadersfx/lighting/059/p<technique>.fxp`, 40 light/shadow variants
each), disassembled with `~/Skyrim-Vita/build/dev/tools/shaderinfo --dis` (D3D9 slots, not USSE):
default technique 0x1: 31 instructions with 0 point lights, 55/77/99 with point-light variants,
65–115 with shadow-mask variants; specular 0x401: 40; MTLand (6-layer terrain) 0x1000001: 69;
LODLand 0x1200005: 25; LODObj 0x1A00001: 30; TreeAnim 0x1800001: 30. The Vita near-tier
`litnm_spec_f` (23 USSE instr, 2 fetches) covers the 0x401 feature set minus per-pixel point lights
and shadows; the far tier `lit_f` is 7 instructions with 1 fetch.
