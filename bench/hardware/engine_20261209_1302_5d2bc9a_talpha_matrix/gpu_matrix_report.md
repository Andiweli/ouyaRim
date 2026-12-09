# GPU attribution matrix

Label: **HARDWARE**; build 5d2bc9a; 480 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 425.6 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 346. GPU memory: CDRAM 82001/94208 KB, main 9848/32768 KB; textures 560 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 28.29 | 0.42 | 0.00 | 100 | 36.34 | 7.86 | 851 | 539524 | 174 | 674 | 0 | 0 |
| baseline_run1 | 28.45 | 0.76 | 0.16 | 101 | 36.62 | 7.98 | 851 | 539524 | 174 | 674 | 0 | 0 |
| clear_only | 1.16 | 0.00 | -27.13 | 4 | 5.18 | 3.84 | 0 | 0 | 2 | 0 | 1183 | 0 |
| flat_frag | 19.57 | 1.06 | -8.72 | 69 | 27.26 | 7.46 | 1202 | 539524 | 37 | 0 | 0 | 0 |
| half_res_viewport | 21.18 | 0.39 | -7.10 | 75 | 29.59 | 8.19 | 851 | 539524 | 174 | 674 | 0 | 0 |
| flat_half_res | 18.87 | 1.88 | -9.41 | 67 | 26.67 | 7.62 | 1202 | 539524 | 37 | 0 | 0 | 0 |
| no_discard | 21.58 | 0.42 | -6.71 | 76 | 30.09 | 8.32 | 1026 | 539524 | 116 | 674 | 0 | 0 |
| unlit_frag | 22.64 | 0.25 | -5.65 | 80 | 30.78 | 7.99 | 1202 | 539524 | 40 | 217 | 0 | 0 |
| no_normalmap | 23.96 | 0.39 | -4.33 | 85 | 32.30 | 8.21 | 1027 | 539524 | 97 | 602 | 0 | 0 |
| no_specular | 27.45 | 0.34 | -0.84 | 97 | 35.98 | 8.27 | 914 | 539524 | 134 | 674 | 0 | 0 |
| terrain_1layer | 27.98 | 0.40 | -0.31 | 99 | 36.02 | 7.89 | 851 | 539524 | 174 | 310 | 0 | 0 |
| terrain_off | 26.41 | 0.41 | -1.88 | 93 | 33.86 | 7.30 | 653 | 438148 | 173 | 289 | 198 | 0 |
| statics_off | 21.91 | 0.10 | -6.37 | 77 | 27.87 | 5.76 | 396 | 351569 | 25 | 519 | 806 | 0 |
| occlusion_off | 28.28 | 0.38 | -0.01 | 100 | 36.31 | 7.85 | 851 | 539524 | 174 | 674 | 0 | 0 |
| actors_off | 27.41 | 1.42 | -0.88 | 97 | 35.54 | 7.97 | 806 | 510693 | 166 | 634 | 45 | 0 |
| lod_off | 23.65 | 0.46 | -4.64 | 84 | 31.77 | 7.96 | 808 | 340642 | 173 | 638 | 43 | 0 |
| treelod_off | 28.07 | 0.44 | -0.22 | 99 | 36.42 | 8.10 | 828 | 536706 | 173 | 673 | 23 | 0 |
| grass_off | 28.30 | 0.48 | 0.01 | 100 | 36.66 | 8.16 | 851 | 539524 | 174 | 674 | 0 | 0 |
| water_off | 28.09 | 0.28 | -0.20 | 99 | 36.37 | 8.08 | 830 | 533826 | 173 | 673 | 21 | 0 |
| sky_off | 27.74 | 0.26 | -0.55 | 98 | 36.17 | 8.12 | 831 | 537275 | 172 | 668 | 1 | 0 |
| blended_off | 27.56 | 0.03 | -0.72 | 97 | 35.62 | 7.90 | 787 | 523702 | 153 | 587 | 64 | 0 |
| discard_off | 20.65 | 0.08 | -7.63 | 73 | 28.00 | 7.16 | 630 | 444862 | 110 | 629 | 396 | 0 |
| tex_tiny | 27.48 | 0.43 | -0.81 | 97 | 35.57 | 7.96 | 851 | 539524 | 174 | 5 | 0 | 0 |
| tex_lod_bias | 27.98 | 0.36 | -0.31 | 99 | 36.33 | 8.16 | 851 | 539524 | 174 | 674 | 0 | 0 |
| depth_store | 28.51 | 0.49 | 0.22 | 101 | 36.90 | 8.18 | 851 | 539524 | 174 | 674 | 0 | 32640 |
| no_point_lights | 26.66 | 0.44 | -1.63 | 94 | 34.54 | 7.76 | 851 | 539524 | 171 | 663 | 0 | 0 |
| no_point_lights_unlit | 21.97 | 0.34 | -6.32 | 78 | 29.67 | 7.50 | 1202 | 539524 | 37 | 210 | 0 | 0 |
| flat_no_blend | 20.04 | 0.13 | -8.25 | 71 | 27.54 | 7.32 | 1138 | 523702 | 19 | 0 | 64 | 0 |
| pl_framewide | 36.44 | 0.14 | 8.15 | 129 | 44.27 | 7.55 | 1202 | 539524 | 36 | 659 | 0 | 0 |
| terrain_rowmajor | 28.80 | 0.37 | 0.52 | 102 | 37.26 | 8.30 | 851 | 539524 | 174 | 674 | 0 | 0 |
| mesh_lod_off | 32.35 | 0.01 | 4.06 | 114 | 40.06 | 7.53 | 893 | 658647 | 144 | 674 | 0 | 0 |
| vs_legacy | 29.82 | 0.42 | 1.53 | 105 | 37.81 | 7.83 | 1202 | 539524 | 40 | 674 | 0 | 0 |
| draw_dup | 33.60 | 0.34 | 5.31 | 119 | 43.87 | 10.05 | 2404 | 539524 | 40 | 674 | 0 | 0 |
| draw_split | 33.74 | 0.09 | 5.46 | 119 | 43.98 | 10.01 | 2402 | 539524 | 40 | 674 | 0 | 0 |
| draw_cpu_pad | 28.46 | 0.36 | 0.17 | 101 | 38.01 | 9.33 | 1202 | 539524 | 40 | 674 | 0 | 0 |
| lodblk_lod_off | 28.27 | 0.45 | -0.01 | 100 | 36.61 | 8.15 | 851 | 539524 | 174 | 674 | 0 | 0 |
| governor | 27.96 | 0.23 | -0.33 | 99 | 36.09 | 7.96 | 783 | 502075 | 156 | 666 | 0 | 0 |
| v3b_off | 28.26 | 0.04 | -0.03 | 100 | 38.06 | 9.59 | 1202 | 523626 | 40 | 674 | 0 | 0 |
| inst_off | 28.27 | 0.04 | -0.02 | 100 | 36.61 | 8.18 | 1202 | 523626 | 40 | 674 | 0 | 0 |
| at_solid_1 | 28.07 | 0.06 | -0.22 | 99 | 36.23 | 7.92 | 847 | 523626 | 178 | 675 | 0 | 0 |
| at_solid_2 | 28.12 | 0.05 | -0.16 | 99 | 36.33 | 7.97 | 847 | 523626 | 177 | 676 | 0 | 0 |
| at_prepass | 35.16 | 0.01 | 6.87 | 124 | 44.20 | 8.84 | 1066 | 613236 | 240 | 719 | 0 | 0 |
| at_prepass_early | 36.01 | 0.04 | 7.72 | 127 | 44.94 | 8.71 | 1066 | 613236 | 240 | 719 | 0 | 0 |
| at_f2b | 28.01 | 0.00 | -0.28 | 99 | 36.31 | 8.12 | 886 | 523626 | 185 | 719 | 0 | 0 |
| nm_lod_32 | 28.11 | 0.03 | -0.18 | 99 | 36.36 | 8.08 | 860 | 523626 | 185 | 676 | 0 | 0 |
| talpha_all | 28.07 | 0.08 | -0.22 | 99 | 36.53 | 8.26 | 886 | 523626 | 185 | 721 | 0 | 0 |
| talpha_off | 28.12 | 0.17 | -0.16 | 99 | 36.17 | 7.88 | 847 | 523626 | 177 | 674 | 0 | 0 |
| baseline_end | 28.07 | 0.02 | -0.21 | 99 | 36.09 | 7.85 | 847 | 523626 | 177 | 674 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.16 ms (4%)
- fragment shading (baseline - flat_frag): 8.72 ms (31%); vertex + raster + HSR floor 19.57 ms
- pixel-proportional work from the 1/4-area viewport: 9.47 ms (33%), rest 18.81 ms
- vertex-bound floor (flat_half_res - clear_only): 17.71 ms
- terrain: +1.88 ms (+7%) [terrain_off]
- full-detail statics: +6.37 ms (+23%) [statics_off]
- actors: +0.88 ms (+3%) [actors_off]
- object LOD: +4.64 ms (+16%) [lod_off]
- tree LOD cards: +0.22 ms (+1%) [treelod_off]
- grass: -0.01 ms (-0%) [grass_off]
- water: +0.20 ms (+1%) [water_off]
- sky + clouds: +0.55 ms (+2%) [sky_off]
- blended (effects): +0.72 ms (+3%) [blended_off]
- all alpha-tested draws: +7.63 ms (+27%) [discard_off]
- discard instruction (vs opaque): +6.71 ms (+24%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.65 ms (+20%) [unlit_frag]
- normal mapping: +4.33 ms (+15%) [no_normalmap]
- specular: +0.84 ms (+3%) [no_specular]
- terrain layers 2-5: +0.31 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +0.81 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.31 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.63 ms (+6%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.32 ms (+22%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.25 ms (+29%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +8.15 ms saved (+29%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.52 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +4.06 ms saved (+14%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +1.53 ms saved (+5%) [vs_legacy]
- T-D1 LOD-block levels (full-detail blocks minus levels): -0.01 ms saved (-0%) [lodblk_lod_off]
- T-ALPHA never-discarding alpha test opaque, same image: -0.22 ms vs baseline (-1%) [at_solid_1]
- T-ALPHA never-discarding alpha test opaque, material program (normal maps): -0.16 ms vs baseline (-1%) [at_solid_2]
- T-ALPHA alpha-test depth pre-pass, late (after opaque + terrain): +6.87 ms vs baseline (+24%) [at_prepass]
- T-ALPHA alpha-test depth pre-pass, early (before opaque): +7.72 ms vs baseline (+27%) [at_prepass_early]
- T-ALPHA alpha-test front-to-back bands: -0.28 ms vs baseline (-1%) [at_f2b]
- T-ALPHA normal-map program LOD < 32 px: -0.18 ms vs baseline (-1%) [nm_lod_32]
- T-ALPHA at_solid 2 + bands: -0.22 ms vs baseline (-1%) [talpha_all]
- T-ALPHA all off (pre-T-ALPHA renderer): -0.16 ms vs baseline (-1%) [talpha_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): +5312 us for 1553 extra draws = 3.42 us/draw -> 2.91 ms (10%) of this pose's 851 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): +5457 us for 1551 extra draws = 3.52 us/draw -> 2.99 ms (11%) of this pose's 851 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): +0.17 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- run-1 timing method vs clean: 28.45 vs 28.29 ms (+0.16 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.21 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 89783/94208 KB, main 9848/32768 KB; textures 614 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 23.77 | 0.00 | 0.00 | 100 | 28.30 | 4.33 | 555 | 447831 | 59 | 507 | 0 | 0 |
| baseline_run1 | 28.74 | 0.02 | 4.97 | 121 | 33.36 | 4.46 | 555 | 447831 | 59 | 507 | 0 | 0 |
| clear_only | 1.15 | 0.01 | -22.62 | 5 | 3.33 | 1.99 | 0 | 0 | 2 | 0 | 687 | 0 |
| flat_frag | 15.33 | 0.04 | -8.44 | 64 | 19.50 | 4.01 | 706 | 447831 | 22 | 0 | 0 | 0 |
| half_res_viewport | 19.59 | 0.05 | -4.18 | 82 | 24.37 | 4.55 | 555 | 447831 | 59 | 507 | 0 | 0 |
| flat_half_res | 15.46 | 1.55 | -8.31 | 65 | 19.64 | 4.03 | 706 | 447831 | 22 | 0 | 0 | 0 |
| no_discard | 18.56 | 0.08 | -5.21 | 78 | 23.31 | 4.54 | 602 | 447831 | 45 | 507 | 0 | 0 |
| unlit_frag | 19.92 | 0.09 | -3.85 | 84 | 24.40 | 4.27 | 706 | 447831 | 22 | 100 | 0 | 0 |
| no_normalmap | 23.29 | 0.21 | -0.48 | 98 | 28.07 | 4.61 | 659 | 447831 | 35 | 481 | 0 | 0 |
| no_specular | 23.89 | 0.06 | 0.12 | 100 | 28.54 | 4.49 | 555 | 447831 | 58 | 507 | 0 | 0 |
| terrain_1layer | 23.68 | 0.43 | -0.09 | 100 | 28.16 | 4.24 | 555 | 447831 | 59 | 145 | 0 | 0 |
| terrain_off | 18.46 | 0.00 | -5.31 | 78 | 22.21 | 3.60 | 345 | 340311 | 58 | 123 | 210 | 0 |
| statics_off | 17.23 | 0.08 | -6.54 | 72 | 20.93 | 3.53 | 338 | 318500 | 18 | 454 | 368 | 0 |
| occlusion_off | 23.86 | 0.15 | 0.09 | 100 | 28.35 | 4.31 | 555 | 447831 | 59 | 507 | 0 | 0 |
| actors_off | 23.35 | 0.07 | -0.42 | 98 | 27.92 | 4.41 | 532 | 432728 | 52 | 484 | 23 | 0 |
| lod_off | 21.72 | 2.87 | -2.05 | 91 | 26.32 | 4.40 | 522 | 263833 | 58 | 473 | 33 | 0 |
| treelod_off | 23.03 | 0.03 | -0.74 | 97 | 27.62 | 4.43 | 522 | 444627 | 58 | 506 | 33 | 0 |
| grass_off | 23.86 | 0.05 | 0.09 | 100 | 28.58 | 4.52 | 550 | 447441 | 58 | 505 | 5 | 0 |
| water_off | 23.85 | 0.05 | 0.08 | 100 | 28.52 | 4.48 | 543 | 441991 | 58 | 506 | 12 | 0 |
| sky_off | 23.81 | 0.00 | 0.04 | 100 | 28.55 | 4.53 | 535 | 445582 | 57 | 501 | 1 | 0 |
| blended_off | 23.80 | 0.14 | 0.03 | 100 | 28.47 | 4.48 | 546 | 446374 | 54 | 494 | 9 | 0 |
| discard_off | 17.46 | 0.10 | -6.31 | 73 | 21.64 | 4.05 | 411 | 386411 | 40 | 484 | 191 | 0 |
| tex_tiny | 23.06 | 0.01 | -0.71 | 97 | 27.59 | 4.34 | 555 | 447831 | 59 | 5 | 0 | 0 |
| tex_lod_bias | 23.54 | 0.03 | -0.23 | 99 | 28.33 | 4.57 | 555 | 447831 | 59 | 507 | 0 | 0 |
| depth_store | 24.01 | 0.05 | 0.24 | 101 | 28.74 | 4.55 | 555 | 447831 | 59 | 507 | 0 | 32640 |
| no_point_lights | 23.83 | 0.05 | 0.06 | 100 | 28.52 | 4.50 | 555 | 447831 | 59 | 507 | 0 | 0 |
| no_point_lights_unlit | 20.00 | 0.08 | -3.77 | 84 | 24.47 | 4.30 | 706 | 447831 | 22 | 100 | 0 | 0 |
| flat_no_blend | 15.33 | 0.01 | -8.44 | 64 | 19.50 | 3.98 | 697 | 446374 | 17 | 0 | 9 | 0 |
| pl_framewide | 23.77 | 0.02 | 0.01 | 100 | 28.45 | 4.47 | 555 | 447831 | 59 | 507 | 0 | 0 |
| terrain_rowmajor | 24.31 | 0.03 | 0.54 | 102 | 28.99 | 4.51 | 555 | 447831 | 59 | 507 | 0 | 0 |
| mesh_lod_off | 24.85 | 0.05 | 1.08 | 105 | 29.19 | 4.15 | 562 | 501455 | 45 | 507 | 0 | 0 |
| vs_legacy | 24.85 | 0.10 | 1.08 | 105 | 29.41 | 4.39 | 706 | 447831 | 22 | 507 | 0 | 0 |
| draw_dup | 24.49 | 0.04 | 0.72 | 103 | 30.15 | 5.47 | 1412 | 447831 | 22 | 507 | 0 | 0 |
| draw_split | 24.61 | 0.01 | 0.84 | 104 | 30.23 | 5.46 | 1412 | 447831 | 22 | 507 | 0 | 0 |
| draw_cpu_pad | 23.76 | 0.08 | -0.01 | 100 | 29.09 | 5.16 | 706 | 447831 | 22 | 507 | 0 | 0 |
| lodblk_lod_off | 23.83 | 0.03 | 0.06 | 100 | 28.54 | 4.51 | 555 | 447831 | 59 | 507 | 0 | 0 |
| governor | 23.91 | 0.01 | 0.14 | 101 | 28.62 | 4.54 | 555 | 447831 | 59 | 507 | 0 | 0 |
| v3b_off | 23.78 | 0.01 | 0.01 | 100 | 29.16 | 5.21 | 706 | 447831 | 22 | 507 | 0 | 0 |
| inst_off | 23.85 | 0.03 | 0.08 | 100 | 28.48 | 4.47 | 706 | 447831 | 22 | 507 | 0 | 0 |
| at_solid_1 | 23.92 | 0.00 | 0.15 | 101 | 28.47 | 4.38 | 555 | 447831 | 59 | 507 | 0 | 0 |
| at_solid_2 | 23.78 | 0.01 | 0.01 | 100 | 28.33 | 4.37 | 555 | 447831 | 59 | 507 | 0 | 0 |
| at_prepass | 26.01 | 0.09 | 2.24 | 109 | 30.97 | 4.80 | 699 | 509251 | 78 | 530 | 0 | 0 |
| at_prepass_early | 25.01 | 0.05 | 1.24 | 105 | 29.98 | 4.79 | 699 | 509251 | 78 | 530 | 0 | 0 |
| at_f2b | 23.80 | 0.04 | 0.03 | 100 | 28.38 | 4.39 | 561 | 447831 | 69 | 525 | 0 | 0 |
| nm_lod_32 | 23.89 | 0.03 | 0.12 | 101 | 28.45 | 4.38 | 557 | 447831 | 63 | 507 | 0 | 0 |
| talpha_all | 23.89 | 0.04 | 0.12 | 100 | 28.53 | 4.48 | 561 | 447831 | 69 | 525 | 0 | 0 |
| talpha_off | 23.88 | 0.05 | 0.11 | 100 | 28.38 | 4.32 | 555 | 447831 | 59 | 507 | 0 | 0 |
| baseline_end | 23.86 | 0.03 | 0.09 | 100 | 28.39 | 4.34 | 555 | 447831 | 59 | 507 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.15 ms (5%)
- fragment shading (baseline - flat_frag): 8.44 ms (36%); vertex + raster + HSR floor 15.33 ms
- pixel-proportional work from the 1/4-area viewport: 5.57 ms (23%), rest 18.20 ms
- vertex-bound floor (flat_half_res - clear_only): 14.31 ms
- terrain: +5.31 ms (+22%) [terrain_off]
- full-detail statics: +6.54 ms (+28%) [statics_off]
- actors: +0.42 ms (+2%) [actors_off]
- object LOD: +2.05 ms (+9%) [lod_off]
- tree LOD cards: +0.74 ms (+3%) [treelod_off]
- grass: -0.09 ms (-0%) [grass_off]
- water: -0.08 ms (-0%) [water_off]
- sky + clouds: -0.04 ms (-0%) [sky_off]
- blended (effects): -0.03 ms (-0%) [blended_off]
- all alpha-tested draws: +6.31 ms (+27%) [discard_off]
- discard instruction (vs opaque): +5.21 ms (+22%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.85 ms (+16%) [unlit_frag]
- normal mapping: +0.48 ms (+2%) [no_normalmap]
- specular: -0.12 ms (-0%) [no_specular]
- terrain layers 2-5: +0.09 ms (+0%) [terrain_1layer]
- texture fetch bandwidth: +0.71 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.23 ms (+1%) [tex_lod_bias]
- point lights (T-P3): -0.06 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.77 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.44 ms (+36%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.01 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.54 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.08 ms saved (+5%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +1.08 ms saved (+5%) [vs_legacy]
- T-D1 LOD-block levels (full-detail blocks minus levels): +0.06 ms saved (+0%) [lodblk_lod_off]
- T-ALPHA never-discarding alpha test opaque, same image: +0.15 ms vs baseline (+1%) [at_solid_1]
- T-ALPHA never-discarding alpha test opaque, material program (normal maps): +0.01 ms vs baseline (+0%) [at_solid_2]
- T-ALPHA alpha-test depth pre-pass, late (after opaque + terrain): +2.24 ms vs baseline (+9%) [at_prepass]
- T-ALPHA alpha-test depth pre-pass, early (before opaque): +1.24 ms vs baseline (+5%) [at_prepass_early]
- T-ALPHA alpha-test front-to-back bands: +0.03 ms vs baseline (+0%) [at_f2b]
- T-ALPHA normal-map program LOD < 32 px: +0.12 ms vs baseline (+1%) [nm_lod_32]
- T-ALPHA at_solid 2 + bands: +0.12 ms vs baseline (+0%) [talpha_all]
- T-ALPHA all off (pre-T-ALPHA renderer): +0.11 ms vs baseline (+0%) [talpha_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): +717 us for 857 extra draws = 0.84 us/draw -> 0.46 ms (2%) of this pose's 555 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): +841 us for 857 extra draws = 0.98 us/draw -> 0.54 ms (2%) of this pose's 555 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): -0.01 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- run-1 timing method vs clean: 28.74 vs 23.77 ms (+4.97 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.09 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 93945/94208 KB, main 12583/32768 KB; textures 742 (no mips 0, in main 33), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 23.46 | 0.05 | 0.00 | 100 | 29.68 | 6.05 | 595 | 403470 | 166 | 438 | 0 | 0 |
| baseline_run1 | 26.98 | 0.02 | 3.52 | 115 | 33.42 | 6.23 | 595 | 403470 | 166 | 438 | 0 | 0 |
| clear_only | 1.15 | 0.00 | -22.31 | 5 | 4.38 | 3.06 | 0 | 0 | 2 | 0 | 1084 | 0 |
| flat_frag | 14.91 | 0.03 | -8.55 | 64 | 21.23 | 6.15 | 1103 | 403470 | 24 | 0 | 0 | 0 |
| half_res_viewport | 18.02 | 1.06 | -5.44 | 77 | 24.77 | 6.47 | 595 | 403470 | 166 | 438 | 0 | 0 |
| flat_half_res | 13.65 | 0.06 | -9.81 | 58 | 20.06 | 6.24 | 1103 | 403470 | 24 | 0 | 0 | 0 |
| no_discard | 21.49 | 0.08 | -1.97 | 92 | 28.36 | 6.62 | 777 | 403470 | 120 | 438 | 0 | 0 |
| unlit_frag | 21.39 | 0.07 | -2.07 | 91 | 28.31 | 6.75 | 1103 | 403470 | 26 | 156 | 0 | 0 |
| no_normalmap | 22.43 | 0.03 | -1.03 | 96 | 29.23 | 6.60 | 921 | 403470 | 71 | 377 | 0 | 0 |
| no_specular | 23.24 | 0.10 | -0.22 | 99 | 30.03 | 6.61 | 817 | 403470 | 116 | 438 | 0 | 0 |
| terrain_1layer | 21.38 | 0.06 | -2.08 | 91 | 27.71 | 6.17 | 595 | 403470 | 166 | 236 | 0 | 0 |
| terrain_off | 22.38 | 0.18 | -1.08 | 95 | 28.54 | 5.91 | 474 | 341518 | 165 | 220 | 121 | 0 |
| statics_off | 17.07 | 0.03 | -6.39 | 73 | 21.51 | 4.27 | 255 | 296794 | 22 | 294 | 848 | 0 |
| occlusion_off | 23.44 | 0.03 | -0.02 | 100 | 29.68 | 6.07 | 595 | 403470 | 166 | 438 | 0 | 0 |
| actors_off | 22.78 | 0.05 | -0.68 | 97 | 29.12 | 6.17 | 570 | 384137 | 159 | 414 | 25 | 0 |
| lod_off | 22.03 | 0.02 | -1.43 | 94 | 28.52 | 6.32 | 562 | 204655 | 165 | 404 | 33 | 0 |
| treelod_off | 22.83 | 0.03 | -0.63 | 97 | 29.22 | 6.21 | 570 | 399752 | 165 | 437 | 25 | 0 |
| grass_off | 21.99 | 0.04 | -1.47 | 94 | 28.48 | 6.31 | 583 | 395084 | 165 | 435 | 12 | 0 |
| water_off | 23.34 | 0.04 | -0.12 | 99 | 29.76 | 6.27 | 581 | 401846 | 163 | 437 | 14 | 0 |
| sky_off | 21.89 | 0.45 | -1.57 | 93 | 28.38 | 6.30 | 575 | 401221 | 164 | 432 | 1 | 0 |
| blended_off | 23.34 | 0.03 | -0.12 | 99 | 29.79 | 6.27 | 583 | 401492 | 159 | 421 | 12 | 0 |
| discard_off | 17.01 | 0.04 | -6.45 | 72 | 22.73 | 5.57 | 453 | 350214 | 115 | 392 | 324 | 0 |
| tex_tiny | 22.10 | 0.00 | -1.36 | 94 | 28.38 | 6.11 | 595 | 403470 | 166 | 5 | 0 | 0 |
| tex_lod_bias | 22.84 | 0.02 | -0.62 | 97 | 29.36 | 6.31 | 595 | 403470 | 166 | 438 | 0 | 0 |
| depth_store | 23.72 | 0.10 | 0.26 | 101 | 30.23 | 6.36 | 595 | 403470 | 166 | 438 | 0 | 32640 |
| no_point_lights | 23.44 | 0.06 | -0.02 | 100 | 29.91 | 6.31 | 595 | 403470 | 166 | 438 | 0 | 0 |
| no_point_lights_unlit | 21.51 | 0.20 | -1.95 | 92 | 28.45 | 6.74 | 1103 | 403470 | 26 | 156 | 0 | 0 |
| flat_no_blend | 14.79 | 0.00 | -8.67 | 63 | 21.10 | 6.16 | 1091 | 401492 | 19 | 0 | 12 | 0 |
| pl_framewide | 23.45 | 0.04 | -0.01 | 100 | 29.91 | 6.30 | 595 | 403470 | 166 | 438 | 0 | 0 |
| terrain_rowmajor | 23.76 | 0.02 | 0.29 | 101 | 30.36 | 6.40 | 595 | 403470 | 166 | 438 | 0 | 0 |
| mesh_lod_off | 26.28 | 0.00 | 2.82 | 112 | 32.24 | 5.80 | 657 | 534161 | 129 | 439 | 0 | 0 |
| vs_legacy | 25.06 | 0.03 | 1.60 | 107 | 31.65 | 6.42 | 1103 | 403470 | 26 | 438 | 0 | 0 |
| draw_dup | 28.27 | 0.17 | 4.81 | 121 | 36.97 | 8.43 | 2206 | 403470 | 26 | 438 | 0 | 0 |
| draw_split | 28.12 | 0.66 | 4.66 | 120 | 36.73 | 8.48 | 2202 | 403470 | 26 | 438 | 0 | 0 |
| draw_cpu_pad | 23.91 | 0.10 | 0.45 | 102 | 31.87 | 7.80 | 1103 | 403470 | 26 | 438 | 0 | 0 |
| lodblk_lod_off | 23.47 | 0.02 | 0.01 | 100 | 29.98 | 6.35 | 595 | 403470 | 166 | 438 | 0 | 0 |
| governor | 23.47 | 0.03 | 0.01 | 100 | 30.20 | 6.59 | 595 | 403470 | 166 | 438 | 0 | 0 |
| v3b_off | 23.86 | 0.02 | 0.40 | 102 | 32.16 | 8.14 | 1103 | 403470 | 26 | 438 | 0 | 0 |
| inst_off | 23.86 | 0.03 | 0.40 | 102 | 30.75 | 6.72 | 1103 | 403470 | 26 | 438 | 0 | 0 |
| at_solid_1 | 23.50 | 0.01 | 0.04 | 100 | 29.77 | 6.11 | 595 | 403470 | 166 | 438 | 0 | 0 |
| at_solid_2 | 23.48 | 0.03 | 0.02 | 100 | 29.74 | 6.13 | 595 | 403470 | 166 | 438 | 0 | 0 |
| at_prepass | 25.67 | 0.06 | 2.21 | 109 | 32.53 | 6.71 | 737 | 456726 | 217 | 484 | 0 | 0 |
| at_prepass_early | 25.39 | 0.00 | 1.93 | 108 | 32.25 | 6.70 | 737 | 456726 | 217 | 484 | 0 | 0 |
| at_f2b | 23.26 | 0.01 | -0.20 | 99 | 29.65 | 6.21 | 616 | 403470 | 182 | 458 | 0 | 0 |
| nm_lod_32 | 23.01 | 0.03 | -0.45 | 98 | 29.49 | 6.29 | 598 | 403470 | 166 | 420 | 0 | 0 |
| talpha_all | 23.26 | 0.00 | -0.20 | 99 | 29.72 | 6.30 | 616 | 403470 | 182 | 458 | 0 | 0 |
| talpha_off | 23.49 | 0.06 | 0.03 | 100 | 29.74 | 6.09 | 595 | 403470 | 166 | 438 | 0 | 0 |
| baseline_end | 23.46 | 0.05 | 0.00 | 100 | 29.67 | 6.05 | 595 | 403470 | 166 | 438 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.15 ms (5%)
- fragment shading (baseline - flat_frag): 8.55 ms (36%); vertex + raster + HSR floor 14.91 ms
- pixel-proportional work from the 1/4-area viewport: 7.25 ms (31%), rest 16.21 ms
- vertex-bound floor (flat_half_res - clear_only): 12.50 ms
- terrain: +1.08 ms (+5%) [terrain_off]
- full-detail statics: +6.39 ms (+27%) [statics_off]
- actors: +0.68 ms (+3%) [actors_off]
- object LOD: +1.43 ms (+6%) [lod_off]
- tree LOD cards: +0.63 ms (+3%) [treelod_off]
- grass: +1.47 ms (+6%) [grass_off]
- water: +0.12 ms (+1%) [water_off]
- sky + clouds: +1.57 ms (+7%) [sky_off]
- blended (effects): +0.12 ms (+1%) [blended_off]
- all alpha-tested draws: +6.45 ms (+28%) [discard_off]
- discard instruction (vs opaque): +1.97 ms (+8%) [no_discard]
- lighting/fog/grade in lit fragment programs: +2.07 ms (+9%) [unlit_frag]
- normal mapping: +1.03 ms (+4%) [no_normalmap]
- specular: +0.22 ms (+1%) [no_specular]
- terrain layers 2-5: +2.08 ms (+9%) [terrain_1layer]
- texture fetch bandwidth: +1.36 ms (+6%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.62 ms (+3%) [tex_lod_bias]
- point lights (T-P3): +0.02 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +1.95 ms (+8%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.67 ms (+37%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.01 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.29 ms saved (+1%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.82 ms saved (+12%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +1.60 ms saved (+7%) [vs_legacy]
- T-D1 LOD-block levels (full-detail blocks minus levels): +0.01 ms saved (+0%) [lodblk_lod_off]
- T-ALPHA never-discarding alpha test opaque, same image: +0.04 ms vs baseline (+0%) [at_solid_1]
- T-ALPHA never-discarding alpha test opaque, material program (normal maps): +0.02 ms vs baseline (+0%) [at_solid_2]
- T-ALPHA alpha-test depth pre-pass, late (after opaque + terrain): +2.21 ms vs baseline (+9%) [at_prepass]
- T-ALPHA alpha-test depth pre-pass, early (before opaque): +1.93 ms vs baseline (+8%) [at_prepass_early]
- T-ALPHA alpha-test front-to-back bands: -0.20 ms vs baseline (-1%) [at_f2b]
- T-ALPHA normal-map program LOD < 32 px: -0.45 ms vs baseline (-2%) [nm_lod_32]
- T-ALPHA at_solid 2 + bands: -0.20 ms vs baseline (-1%) [talpha_all]
- T-ALPHA all off (pre-T-ALPHA renderer): +0.03 ms vs baseline (+0%) [talpha_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): +4812 us for 1611 extra draws = 2.99 us/draw -> 1.78 ms (8%) of this pose's 595 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): +4656 us for 1607 extra draws = 2.90 us/draw -> 1.72 ms (7%) of this pose's 595 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): +0.45 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- run-1 timing method vs clean: 26.98 vs 23.46 ms (+3.52 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.00 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 89999/94208 KB, main 15952/32768 KB; textures 755 (no mips 0, in main 33), meshes in main 20.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 25.11 | 0.02 | 0.00 | 100 | 32.27 | 6.99 | 702 | 460893 | 131 | 392 | 0 | 0 |
| baseline_run1 | 26.10 | 0.07 | 1.00 | 104 | 33.38 | 7.08 | 702 | 460893 | 131 | 392 | 0 | 0 |
| clear_only | 1.15 | 0.00 | -23.95 | 5 | 4.97 | 3.63 | 0 | 0 | 2 | 0 | 1219 | 0 |
| flat_frag | 16.67 | 0.04 | -8.43 | 66 | 24.19 | 7.32 | 1238 | 460893 | 26 | 0 | 0 | 0 |
| half_res_viewport | 20.81 | 0.50 | -4.29 | 83 | 28.58 | 7.48 | 702 | 460893 | 131 | 392 | 0 | 0 |
| flat_half_res | 16.00 | 0.01 | -9.11 | 64 | 23.41 | 7.22 | 1238 | 460893 | 26 | 0 | 0 | 0 |
| no_discard | 20.60 | 0.20 | -4.50 | 82 | 28.51 | 7.65 | 930 | 460893 | 89 | 392 | 0 | 0 |
| unlit_frag | 20.64 | 0.50 | -4.46 | 82 | 28.55 | 7.69 | 1238 | 460893 | 26 | 140 | 0 | 0 |
| no_normalmap | 23.66 | 0.00 | -1.44 | 94 | 31.40 | 7.57 | 1010 | 460893 | 67 | 345 | 0 | 0 |
| no_specular | 24.79 | 0.03 | -0.32 | 99 | 32.32 | 7.38 | 820 | 460893 | 95 | 392 | 0 | 0 |
| terrain_1layer | 22.74 | 0.02 | -2.36 | 91 | 29.98 | 7.06 | 702 | 460893 | 131 | 207 | 0 | 0 |
| terrain_off | 22.14 | 0.00 | -2.96 | 88 | 28.99 | 6.68 | 575 | 395869 | 130 | 188 | 127 | 0 |
| statics_off | 16.07 | 0.04 | -9.03 | 64 | 21.10 | 4.87 | 301 | 302501 | 22 | 279 | 937 | 0 |
| occlusion_off | 25.11 | 0.03 | 0.00 | 100 | 32.26 | 6.99 | 702 | 460893 | 131 | 392 | 0 | 0 |
| actors_off | 24.54 | 0.04 | -0.57 | 98 | 31.83 | 7.13 | 679 | 445790 | 124 | 369 | 23 | 0 |
| lod_off | 20.97 | 0.87 | -4.13 | 84 | 28.37 | 7.20 | 665 | 251326 | 130 | 356 | 37 | 0 |
| treelod_off | 23.57 | 0.01 | -1.54 | 94 | 30.79 | 7.06 | 635 | 455811 | 130 | 391 | 67 | 0 |
| grass_off | 25.10 | 0.00 | -0.00 | 100 | 32.53 | 7.28 | 700 | 460839 | 130 | 390 | 2 | 0 |
| water_off | 24.92 | 0.02 | -0.18 | 99 | 32.31 | 7.23 | 683 | 457049 | 128 | 391 | 19 | 0 |
| sky_off | 23.97 | 0.02 | -1.13 | 95 | 31.31 | 7.19 | 682 | 458644 | 129 | 386 | 1 | 0 |
| blended_off | 24.89 | 0.01 | -0.22 | 99 | 32.26 | 7.23 | 690 | 458213 | 125 | 377 | 12 | 0 |
| discard_off | 17.64 | 0.01 | -7.46 | 70 | 23.96 | 6.19 | 458 | 382312 | 83 | 350 | 472 | 0 |
| tex_tiny | 23.92 | 0.00 | -1.18 | 95 | 31.24 | 7.14 | 702 | 460893 | 131 | 5 | 0 | 0 |
| tex_lod_bias | 24.20 | 0.01 | -0.90 | 96 | 31.69 | 7.29 | 702 | 460893 | 131 | 392 | 0 | 0 |
| depth_store | 25.39 | 0.00 | 0.28 | 101 | 32.84 | 7.29 | 702 | 460893 | 131 | 392 | 0 | 32640 |
| no_point_lights | 25.12 | 0.03 | 0.02 | 100 | 32.55 | 7.27 | 702 | 460893 | 131 | 392 | 0 | 0 |
| no_point_lights_unlit | 20.51 | 0.20 | -4.59 | 82 | 28.43 | 7.70 | 1238 | 460893 | 26 | 140 | 0 | 0 |
| flat_no_blend | 16.48 | 0.01 | -8.62 | 66 | 23.82 | 7.17 | 1226 | 458213 | 20 | 0 | 12 | 0 |
| pl_framewide | 25.11 | 0.02 | 0.00 | 100 | 32.55 | 7.28 | 702 | 460893 | 131 | 392 | 0 | 0 |
| terrain_rowmajor | 25.42 | 0.02 | 0.31 | 101 | 32.86 | 7.28 | 702 | 460893 | 131 | 392 | 0 | 0 |
| mesh_lod_off | 28.99 | 0.03 | 3.88 | 115 | 35.99 | 6.82 | 848 | 629642 | 130 | 392 | 0 | 0 |
| vs_legacy | 26.91 | 0.07 | 1.81 | 107 | 34.48 | 7.38 | 1238 | 460893 | 26 | 392 | 0 | 0 |
| draw_dup | 30.03 | 0.01 | 4.92 | 120 | 39.62 | 9.52 | 2476 | 460893 | 26 | 392 | 0 | 0 |
| draw_split | 30.15 | 0.01 | 5.05 | 120 | 39.74 | 9.53 | 2476 | 460893 | 26 | 392 | 0 | 0 |
| draw_cpu_pad | 25.43 | 0.00 | 0.33 | 101 | 34.47 | 8.90 | 1238 | 460893 | 26 | 392 | 0 | 0 |
| lodblk_lod_off | 25.10 | 0.01 | -0.00 | 100 | 32.52 | 7.27 | 702 | 460893 | 131 | 392 | 0 | 0 |
| governor | 25.13 | 0.01 | 0.02 | 100 | 32.77 | 7.50 | 702 | 460893 | 131 | 392 | 0 | 0 |
| v3b_off | 25.41 | 0.02 | 0.30 | 101 | 34.99 | 9.36 | 1238 | 460893 | 26 | 392 | 0 | 0 |
| inst_off | 25.43 | 0.02 | 0.33 | 101 | 33.25 | 7.69 | 1238 | 460893 | 26 | 392 | 0 | 0 |
| at_solid_1 | 25.12 | 0.01 | 0.01 | 100 | 32.36 | 7.10 | 702 | 460893 | 133 | 393 | 0 | 0 |
| at_solid_2 | 25.22 | 0.01 | 0.12 | 100 | 32.49 | 7.08 | 702 | 460893 | 134 | 394 | 0 | 0 |
| at_prepass | 28.62 | 0.08 | 3.52 | 114 | 36.91 | 7.94 | 945 | 539315 | 178 | 433 | 0 | 0 |
| at_prepass_early | 28.58 | 0.01 | 3.47 | 114 | 36.84 | 7.94 | 945 | 539315 | 178 | 433 | 0 | 0 |
| at_f2b | 24.94 | 0.02 | -0.17 | 99 | 32.30 | 7.22 | 734 | 460893 | 155 | 412 | 0 | 0 |
| nm_lod_32 | 24.89 | 0.04 | -0.21 | 99 | 32.20 | 7.19 | 707 | 460893 | 131 | 384 | 0 | 0 |
| talpha_all | 25.12 | 0.02 | 0.02 | 100 | 32.59 | 7.33 | 733 | 460893 | 158 | 413 | 0 | 0 |
| talpha_off | 25.13 | 0.03 | 0.02 | 100 | 32.24 | 6.97 | 702 | 460893 | 131 | 392 | 0 | 0 |
| baseline_end | 25.12 | 0.05 | 0.02 | 100 | 32.23 | 6.97 | 702 | 460893 | 131 | 392 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.15 ms (5%)
- fragment shading (baseline - flat_frag): 8.43 ms (34%); vertex + raster + HSR floor 16.67 ms
- pixel-proportional work from the 1/4-area viewport: 5.72 ms (23%), rest 19.38 ms
- vertex-bound floor (flat_half_res - clear_only): 14.84 ms
- terrain: +2.96 ms (+12%) [terrain_off]
- full-detail statics: +9.03 ms (+36%) [statics_off]
- actors: +0.57 ms (+2%) [actors_off]
- object LOD: +4.13 ms (+16%) [lod_off]
- tree LOD cards: +1.54 ms (+6%) [treelod_off]
- grass: +0.00 ms (+0%) [grass_off]
- water: +0.18 ms (+1%) [water_off]
- sky + clouds: +1.13 ms (+5%) [sky_off]
- blended (effects): +0.22 ms (+1%) [blended_off]
- all alpha-tested draws: +7.46 ms (+30%) [discard_off]
- discard instruction (vs opaque): +4.50 ms (+18%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.46 ms (+18%) [unlit_frag]
- normal mapping: +1.44 ms (+6%) [no_normalmap]
- specular: +0.32 ms (+1%) [no_specular]
- terrain layers 2-5: +2.36 ms (+9%) [terrain_1layer]
- texture fetch bandwidth: +1.18 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.90 ms (+4%) [tex_lod_bias]
- point lights (T-P3): -0.02 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.59 ms (+18%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.62 ms (+34%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.00 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.31 ms saved (+1%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +3.88 ms saved (+15%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +1.81 ms saved (+7%) [vs_legacy]
- T-D1 LOD-block levels (full-detail blocks minus levels): -0.00 ms saved (-0%) [lodblk_lod_off]
- T-ALPHA never-discarding alpha test opaque, same image: +0.01 ms vs baseline (+0%) [at_solid_1]
- T-ALPHA never-discarding alpha test opaque, material program (normal maps): +0.12 ms vs baseline (+0%) [at_solid_2]
- T-ALPHA alpha-test depth pre-pass, late (after opaque + terrain): +3.52 ms vs baseline (+14%) [at_prepass]
- T-ALPHA alpha-test depth pre-pass, early (before opaque): +3.47 ms vs baseline (+14%) [at_prepass_early]
- T-ALPHA alpha-test front-to-back bands: -0.17 ms vs baseline (-1%) [at_f2b]
- T-ALPHA normal-map program LOD < 32 px: -0.21 ms vs baseline (-1%) [nm_lod_32]
- T-ALPHA at_solid 2 + bands: +0.02 ms vs baseline (+0%) [talpha_all]
- T-ALPHA all off (pre-T-ALPHA renderer): +0.02 ms vs baseline (+0%) [talpha_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): +4925 us for 1774 extra draws = 2.78 us/draw -> 1.95 ms (8%) of this pose's 702 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): +5047 us for 1774 extra draws = 2.84 us/draw -> 2.00 ms (8%) of this pose's 702 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): +0.33 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- run-1 timing method vs clean: 26.10 vs 25.11 ms (+1.00 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 89467/94208 KB, main 15611/32768 KB; textures 793 (no mips 0, in main 32), meshes in main 20.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 20.02 | 0.01 | 0.00 | 100 | 23.23 | 3.02 | 404 | 99352 | 57 | 222 | 0 | 0 |
| baseline_run1 | 30.15 | 0.10 | 10.13 | 151 | 33.38 | 3.06 | 404 | 99352 | 57 | 222 | 0 | 0 |
| clear_only | 1.08 | 0.01 | -18.94 | 5 | 2.76 | 1.47 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.83 | 0.01 | -12.19 | 39 | 10.86 | 2.85 | 438 | 99352 | 29 | 0 | 0 | 0 |
| half_res_viewport | 12.70 | 0.01 | -7.32 | 63 | 16.05 | 3.16 | 404 | 99352 | 57 | 222 | 0 | 0 |
| flat_half_res | 7.37 | 0.06 | -12.65 | 37 | 10.39 | 2.84 | 438 | 99352 | 29 | 0 | 0 | 0 |
| no_discard | 13.13 | 0.00 | -6.89 | 66 | 16.43 | 3.14 | 405 | 99352 | 55 | 222 | 0 | 0 |
| unlit_frag | 10.73 | 0.08 | -9.29 | 54 | 13.95 | 3.04 | 438 | 99352 | 32 | 126 | 0 | 0 |
| no_normalmap | 12.58 | 0.02 | -7.44 | 63 | 15.82 | 3.07 | 437 | 99352 | 33 | 131 | 0 | 0 |
| no_specular | 19.95 | 0.03 | -0.07 | 100 | 23.27 | 3.14 | 424 | 99352 | 38 | 222 | 0 | 0 |
| terrain_1layer | 20.02 | 0.08 | -0.00 | 100 | 23.37 | 3.17 | 404 | 99352 | 57 | 222 | 0 | 0 |
| terrain_off | 20.03 | 0.02 | 0.01 | 100 | 23.37 | 3.16 | 404 | 99352 | 57 | 222 | 0 | 0 |
| statics_off | 11.99 | 0.07 | -8.03 | 60 | 14.05 | 1.86 | 77 | 34344 | 24 | 66 | 361 | 0 |
| occlusion_off | 20.04 | 0.01 | 0.02 | 100 | 23.23 | 3.04 | 404 | 99352 | 57 | 222 | 0 | 0 |
| actors_off | 16.17 | 0.03 | -3.85 | 81 | 19.25 | 2.87 | 344 | 66240 | 48 | 171 | 60 | 0 |
| lod_off | 20.01 | 0.03 | -0.01 | 100 | 23.34 | 3.15 | 404 | 99352 | 57 | 222 | 0 | 0 |
| treelod_off | 20.02 | 0.01 | -0.00 | 100 | 23.36 | 3.15 | 404 | 99352 | 57 | 222 | 0 | 0 |
| grass_off | 20.03 | 0.02 | 0.01 | 100 | 23.37 | 3.16 | 404 | 99352 | 57 | 222 | 0 | 0 |
| water_off | 20.03 | 0.02 | 0.01 | 100 | 23.36 | 3.16 | 404 | 99352 | 57 | 222 | 0 | 0 |
| sky_off | 20.03 | 0.00 | 0.01 | 100 | 23.33 | 3.13 | 404 | 99352 | 57 | 222 | 0 | 0 |
| blended_off | 18.48 | 0.03 | -1.54 | 92 | 21.60 | 2.94 | 367 | 94256 | 38 | 183 | 37 | 0 |
| discard_off | 17.82 | 0.02 | -2.20 | 89 | 20.99 | 2.98 | 360 | 87380 | 50 | 205 | 45 | 0 |
| tex_tiny | 19.58 | 0.02 | -0.44 | 98 | 22.88 | 3.11 | 404 | 99352 | 57 | 2 | 0 | 0 |
| tex_lod_bias | 20.02 | 0.05 | 0.00 | 100 | 23.37 | 3.17 | 404 | 99352 | 57 | 222 | 0 | 0 |
| depth_store | 20.21 | 0.05 | 0.19 | 101 | 23.57 | 3.18 | 404 | 99352 | 57 | 222 | 0 | 32640 |
| no_point_lights | 12.86 | 0.05 | -7.16 | 64 | 15.88 | 2.85 | 258 | 99352 | 76 | 192 | 0 | 0 |
| no_point_lights_unlit | 7.92 | 1.01 | -12.10 | 40 | 11.12 | 2.97 | 438 | 99352 | 30 | 110 | 0 | 0 |
| flat_no_blend | 7.26 | 0.03 | -12.76 | 36 | 10.11 | 2.68 | 401 | 94256 | 13 | 0 | 37 | 0 |
| pl_framewide | 20.46 | 0.04 | 0.43 | 102 | 23.39 | 2.77 | 438 | 99352 | 29 | 190 | 0 | 0 |
| terrain_rowmajor | 20.03 | 0.03 | 0.01 | 100 | 23.37 | 3.16 | 404 | 99352 | 57 | 222 | 0 | 0 |
| mesh_lod_off | 21.29 | 0.01 | 1.27 | 106 | 24.30 | 2.81 | 408 | 152840 | 51 | 222 | 0 | 0 |
| vs_legacy | 20.22 | 0.02 | 0.20 | 101 | 23.51 | 3.10 | 438 | 99352 | 32 | 222 | 0 | 0 |
| draw_dup | 21.42 | 0.00 | 1.40 | 107 | 25.26 | 3.70 | 876 | 99352 | 32 | 222 | 0 | 0 |
| draw_split | 21.26 | 0.04 | 1.24 | 106 | 25.16 | 3.70 | 876 | 99352 | 32 | 222 | 0 | 0 |
| draw_cpu_pad | 20.11 | 0.01 | 0.09 | 100 | 23.59 | 3.30 | 438 | 99352 | 32 | 222 | 0 | 0 |
| lodblk_lod_off | 20.02 | 0.02 | 0.00 | 100 | 23.39 | 3.17 | 404 | 99352 | 57 | 222 | 0 | 0 |
| governor | 20.01 | 0.02 | -0.01 | 100 | 23.42 | 3.24 | 404 | 99352 | 57 | 222 | 0 | 0 |
| v3b_off | 20.11 | 0.00 | 0.09 | 100 | 23.67 | 3.38 | 438 | 99352 | 32 | 222 | 0 | 0 |
| inst_off | 20.12 | 0.00 | 0.10 | 101 | 23.33 | 3.03 | 438 | 99352 | 32 | 222 | 0 | 0 |
| at_solid_1 | 19.99 | 0.01 | -0.03 | 100 | 23.23 | 3.05 | 404 | 99352 | 58 | 222 | 0 | 0 |
| at_solid_2 | 19.97 | 0.02 | -0.05 | 100 | 23.21 | 3.06 | 404 | 99352 | 57 | 223 | 0 | 0 |
| at_prepass | 20.78 | 0.04 | 0.76 | 104 | 24.16 | 3.21 | 447 | 111274 | 63 | 238 | 0 | 0 |
| at_prepass_early | 17.03 | 0.02 | -2.99 | 85 | 20.44 | 3.23 | 447 | 111274 | 63 | 238 | 0 | 0 |
| at_f2b | 20.05 | 0.00 | 0.03 | 100 | 23.30 | 3.04 | 405 | 99352 | 59 | 231 | 0 | 0 |
| nm_lod_32 | 19.86 | 0.01 | -0.16 | 99 | 23.18 | 3.12 | 404 | 99352 | 52 | 188 | 0 | 0 |
| talpha_all | 19.96 | 0.03 | -0.06 | 100 | 23.23 | 3.09 | 405 | 99352 | 59 | 232 | 0 | 0 |
| talpha_off | 20.04 | 0.04 | 0.02 | 100 | 23.23 | 3.02 | 404 | 99352 | 57 | 222 | 0 | 0 |
| baseline_end | 20.04 | 0.01 | 0.02 | 100 | 23.24 | 3.03 | 404 | 99352 | 57 | 222 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.08 ms (5%)
- fragment shading (baseline - flat_frag): 12.19 ms (61%); vertex + raster + HSR floor 7.83 ms
- pixel-proportional work from the 1/4-area viewport: 9.76 ms (49%), rest 10.26 ms
- vertex-bound floor (flat_half_res - clear_only): 6.29 ms
- terrain: -0.01 ms (-0%) [terrain_off]
- full-detail statics: +8.03 ms (+40%) [statics_off]
- actors: +3.85 ms (+19%) [actors_off]
- object LOD: +0.01 ms (+0%) [lod_off]
- tree LOD cards: +0.00 ms (+0%) [treelod_off]
- grass: -0.01 ms (-0%) [grass_off]
- water: -0.01 ms (-0%) [water_off]
- sky + clouds: -0.01 ms (-0%) [sky_off]
- blended (effects): +1.54 ms (+8%) [blended_off]
- all alpha-tested draws: +2.20 ms (+11%) [discard_off]
- discard instruction (vs opaque): +6.89 ms (+34%) [no_discard]
- lighting/fog/grade in lit fragment programs: +9.29 ms (+46%) [unlit_frag]
- normal mapping: +7.44 ms (+37%) [no_normalmap]
- specular: +0.07 ms (+0%) [no_specular]
- terrain layers 2-5: +0.00 ms (+0%) [terrain_1layer]
- texture fetch bandwidth: +0.44 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.00 ms (+0%) [tex_lod_bias]
- point lights (T-P3): +7.16 ms (+36%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +12.10 ms (+60%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +12.76 ms (+64%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.43 ms saved (+2%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.01 ms saved (+0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.27 ms saved (+6%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +0.20 ms saved (+1%) [vs_legacy]
- T-D1 LOD-block levels (full-detail blocks minus levels): +0.00 ms saved (+0%) [lodblk_lod_off]
- T-ALPHA never-discarding alpha test opaque, same image: -0.03 ms vs baseline (-0%) [at_solid_1]
- T-ALPHA never-discarding alpha test opaque, material program (normal maps): -0.05 ms vs baseline (-0%) [at_solid_2]
- T-ALPHA alpha-test depth pre-pass, late (after opaque + terrain): +0.76 ms vs baseline (+4%) [at_prepass]
- T-ALPHA alpha-test depth pre-pass, early (before opaque): -2.99 ms vs baseline (-15%) [at_prepass_early]
- T-ALPHA alpha-test front-to-back bands: +0.03 ms vs baseline (+0%) [at_f2b]
- T-ALPHA normal-map program LOD < 32 px: -0.16 ms vs baseline (-1%) [nm_lod_32]
- T-ALPHA at_solid 2 + bands: -0.06 ms vs baseline (-0%) [talpha_all]
- T-ALPHA all off (pre-T-ALPHA renderer): +0.02 ms vs baseline (+0%) [talpha_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): +1400 us for 472 extra draws = 2.97 us/draw -> 1.20 ms (6%) of this pose's 404 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): +1242 us for 472 extra draws = 2.63 us/draw -> 1.06 ms (5%) of this pose's 404 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): +0.09 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- run-1 timing method vs clean: 30.15 vs 20.02 ms (+10.13 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 28.29 | 1.16 | 8.72 | 9.47 |
| whiterun_vista | 23.77 | 1.15 | 8.44 | 5.57 |
| meadow_grass | 23.46 | 1.15 | 8.55 | 7.25 |
| riverwood_overlook | 25.11 | 1.15 | 8.43 | 5.72 |
| riverwood_inn | 20.02 | 1.08 | 12.19 | 9.76 |
