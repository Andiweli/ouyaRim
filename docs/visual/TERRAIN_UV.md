# Terrain texture tiling scale (E2, 2026-12-08)

**Result:** landscape layer textures repeat **24 times per cell side (12 per quadrant, i.e. one repeat per
170.7 units ≈ 2.4 m)**. Confidence: medium. Two independent clues agree; there's no direct read of the engine's
land vertex UVs. The osk-view default is `--terrain-uv 24`. The Vita terrain material rows should be
`EXTRA0 = (24/4096 · pos_scale.x, 0, 0, 24/4096 · (pos_bias.x − cell_x0))` and
`EXTRA1 = (0, −24/4096 · pos_scale.y, 0, −24/4096 · (pos_bias.y − cell_y0))` (u east, v south; any integer offset is
fine because 12 repeats per quadrant is an integer).

## Evidence

1. **Skyrim's MTLandLODBlend vertex shader** (`~/Skyrim-Vita/local/shaders/vs_8ea743449cdf4b6d.bin`, disassembled
   with `shaderinfo --dis`):
   ```
   mad r0.xy, v1, c5.zwzw, c5          // uv = texcoord * TexcoordOffset.zw + TexcoordOffset.xy (diffuse uv, o1.xy)
   mad r0.zw, r0.xyxy, 1/96, c4.xyxy   // lod = uv / 96 + LandBlendParams.xy
   mad o1.zw, r0, (1,-1), (0,1)        // LOD texture uv, v flipped
   ```
   Community Shaders' `Lighting.hlsl` has the same line:
   `vsout.TexCoord0.zw = (uv * 0.010416667.xx + LandBlendParams.xy) * float2(1, -1) + float2(0, 1);`.
   So the diffuse uv and the LOD-texture uv differ by a factor of 96. The LOD texture blended over near terrain is
   the 4×4-cell (level 4) block texture: the level-4 textures are 256² and cover the 4-cell blend region at a
   sensible density, and level 16 would give 16 texels per cell. One cell is then 1/4 of the LOD texture, so
   `uv_per_cell = 96 / 4 = 24`. With level 8 or 16 the result would be 48 or 96 per cell, which does not fit
   evidence 3. *Assumption:* which LOD level is bound to the blend sampler. Neither shader states it.
2. **Orientation check** (`osk-view --measure-tiling GX GY`): a top-down composite of the converted near terrain
   lines up with the LOD texture `tamriel.4.GX.GY.dds` when row 0 is north (normalised cross-correlation of luma
   0.90–0.98, against about 0.00 when flipped). This confirms the v flip in (1) and the block mapping.
   The same experiment did **not** resolve the repeat count. At 64 units per LOD texel, the landscape textures'
   pattern correlates with the LOD texture at about 0.02 for every R from 1 to 24. The CK's LOD bake does not
   keep the pattern phase, so the experiment is inconclusive on R, and that is recorded as such.
3. **Visual scale at eye height** (captures/e2/uv_{6,12,24}.png; camera 128 units above forest floor at
   19500,−44500, pitch −20). At R = 6, twigs and roots in `landscape/forestfloor` are about 100 units (1.4 m) long
   and pebbles about 30 units. At R = 24, twigs are 25–40 units and pebbles about 8 units (≈ 11 cm). Only R = 24
   gives real-world scale. This is a judgement, but it agrees with (1).

## To confirm (VALIDATION.md)
On a PC capture at a terrain-only spot, count the repeats of a distinctive layer (for example
`landscape/dirtcliffs` or the snow layer) across a known distance. 24 per cell means 12 across one 2048-unit
quadrant. If a matched pair disagrees, change `--terrain-uv` and the converter/gfx rows above together.
