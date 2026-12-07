# Visual validation methodology

Goal: matched screenshot pairs, PC Skyrim LE (reference) vs OpenSK-Vita (Vita3K for correctness,
real Vita for final), same position, view angles, FOV, game hour and weather, so differences
come from our renderer and not from the setup. Captures and logs live outside the repo in
`/Users/jwalr/OpenSK-Vita-data/captures/<location>/<date>/` (never commit game-derived images).

## 1. Reference capture (PC Skyrim LE)

Settings: 960×544 window (or 16:9 at 1920×1088 then downscale 2:1), no ENB/mods, `Skyrim.ini`
untouched except `bShowCompass=0` if needed. Detail preset: record which (High/Ultra) in the
capture log; Vita targets are compared against **High** (closest LOD distances).

Console sequence per shot (`~` opens the console):

```
tm                       ; hide HUD/menus (toggle again after the shot)
tcl                      ; no-clip, so setpos is not fought by collision
cow Tamriel <gx> <gy>    ; load the exterior cell grid (or: coc <CellEditorID> for interiors)
set timescale to 0       ; freeze time (restore 20 afterwards)
set gamehour to <h>      ; 6, 12, 18, 23 are the standard hours
fw <weather form id>     ; force weather instantly (sw = set weather with transition; use fw)
setpos x <x>  / setpos y <y> / setpos z <z>
setangle x <pitch_deg>   ; 0 = level
setangle z <yaw_deg>     ; 0 = north (+Y), 90 = east (+X)
fov 75                   ; record the FOV used; our camera uses the same value
tfc                      ; free camera off for player-eye shots; leave OFF so the eye height is the
                         ; player's (first person). Use `tfc 1` only for frozen-time sky/cloud shots
fw <id> again, wait ~5 s (texture/LOD settle), F12/PrintScreen
getpos x / getpos y / getpos z / getangle x / getangle z   ; log the exact values
```

Weather form ids (from Skyrim.esm WTHR records, parsed this session):

| EDID | form id | use |
|---|---|---|
| SkyrimClearTU | 0010A240 | tundra clear (Whiterun plains) |
| SkyrimCloudyTU | 0010A243 | tundra cloudy |
| SkyrimOvercastRainTU | 0010A242 | rain / heavy fog test |
| SkyrimClearFF | 0010A23B | Falkreath forest clear (Riverwood, Helgen) |
| SkyrimFogFF | 0010A23E | forest fog (fog curve test) |
| SkyrimClearSN | 0010A244 | snow region clear (mountain) |
| SkyrimClear_A | 0010E1F2 | generic clear |

## 2. Our engine capture

Same position/angles/hour/weather via the debug camera (`OSK_DEBUG_CAM=x,y,z,pitch,yaw`,
`OSK_DEBUG_TOD=h`, `OSK_DEBUG_WEATHER=<form id>` — to be implemented by Agents F/A; names
proposed here). Vita3K screenshot (or on-device `sceDisplayGetFrameBuf` dump) at 960×544; record
build hash, shader ABI version and the frame's `OskShFrame` (dump the 1 KiB block) next to the
image, so a mismatch can be traced to a constant.

Eye height: Skyrim's first-person camera is the player's eye; measure it once with `getpos z` at a
flat spot vs the terrain height under the player (do not assume a value).

## 2b. CPU reference (osk-view) and diffing (E2)

`scripts/visual_capture.sh [--hour H] [--weather EDID]` renders the in-region benchmark views with osk-view (a CPU
mirror of the Vita programs, docs/visual/E2_REPORT.md) at 960x544 into `captures/reference/<date>/` (PNG + exact
command log). Compare any pair with
`build/host/tools/img-diff A.png B.png [--resize] [--heatmap d.png] [--regions regions.txt]`: PSNR, SSIM-lite,
MAE, and per-region mean colour + CIE76 dE (regions.txt lines: `name x0 y0 x1 y1`). This covers step 2 of section 4.
Use `osk-view --pick X Y` to name the mesh/material behind any suspicious pixel.

## 3. Benchmark locations

Cell grids and form ids parsed from Skyrim.esm this session (exterior cells of Tamriel
`0000003C`, Whiterun city worldspace `0001A26F`). World position of a cell centre =
`(gx*4096 + 2048, gy*4096 + 2048)`. **Z, exact x/y and yaw are recorded on the first reference
capture** (fill the table; never estimate them).

| # | name | load | cell (grid) | x, y (cell centre) | z / pitch / yaw | what it tests |
|---|---|---|---|---|---|---|
| 1 | Helgen exterior | `cow Tamriel 4 -19` | HelgenExterior 0000980B (4,-19) | 18432, -75776 | record | stone buildings, fog, pines, mountains LOD |
| 2 | Riverwood centre | `cow Tamriel 4 -12` | Riverwood 00009732 (4,-12) | 18432, -47104 | record | wood architecture, vertex colour AO, river water, trees |
| 3 | Riverwood bridge/river | `cow Tamriel 5 -10` | RiverwoodBridge 000096F3 (5,-10) | 22528, -38912 | record | water fresnel/alpha, rocks, foliage sway |
| 4 | Whiterun approach (plains) | `cow Tamriel 4 -3` | WhiterunExterior01 0000961B (4,-3) | 18432, -10240 | record | tundra terrain splat, grass, long-distance LOD + fog, sky |
| 5 | Whiterun walls | `cow Tamriel 8 -5` | Whiterun 00009655 (8,-5) | 34816, -18432 | record | large statics, LOD objects, Dragonsreach silhouette |
| 6 | Whiterun market | `cow WhiterunWorld 5 -3` (worldspace 0001A26F) | WhiterunPlainsDistrict01 0001A278 (5,-3) | 22528, -10240 | record | dense statics, effects (smoke), shading near tier |
| 7 | Pine forest | `cow Tamriel 2 -19` | POIPineForest34 0000980D (2,-19) | 10240, -75776 | record | alpha-tested foliage overdraw, tree sway, fog |
| 8 | Bleak Falls Barrow exterior (mountain) | `cow Tamriel -1 -11` | BleakFallsBarrowExterior 00009B0E (-1,-11) | -2048, -43008 | record | snow, cliffs, LOD terrain normal map, clouds |
| 9 | High Hrothgar / Throat of the World | `cow Tamriel 13 -13` | ThroatoftheWorldExterior 00009748 (13,-13) | 55296, -51200 | record | extreme distance LOD, sky, snow weather |
| 10 | Draugr dungeon | `coc BleakFallsBarrow01` | BleakFallsBarrow01 000371DE (interior) | record | record | interior XCLL ambient/fog, point lights (torches/braziers) |
| 11 | Inn interior | `coc RiverwoodSleepingGiantInn` | 000133C6 (interior) | record | record | warm point lights, fire effects, vertex-lit wood |
| 12 | Embershard mine | `coc EmbershardMine01` | 000B6BE6 (interior) | record | record | dark interior, few lights, fog |

Standard shot set per location: hours {6, 12, 18, 23} × location weather (clear) + one fog/rain
weather at 12:00 for 1, 4, 7. Interiors: one shot per camera (weather/hour irrelevant).

## 4. Comparison procedure

1. Align: overlay the pair at 50 % opacity; geometry edges must coincide (else fix camera/FOV/eye
   height first — no shading judgement on misaligned pairs).
2. Measure, don't eyeball: sample mean colour in fixed regions (sky zenith, horizon, a sunlit wall,
   a shadowed wall, near terrain, far mountain, water) with a small script over both images
   (`docs/visual/tools/` — to add); record ΔE (CIE76) per region in the capture log.
3. Fill the discrepancy checklist below; each item gets PASS / MINOR / FAIL + the region numbers.
4. Feed fixes back: constants (converter/gfx) before shader changes; shader changes must keep the
   SHADER_STATS budget or justify the cost.

## 5. Discrepancy checklist

Lighting
- [ ] Overall exposure (sunlit grey stone, sky) — exposure/eye adaptation folding
- [ ] Sun direction & colour (shadow-side vs lit-side ratio on buildings)
- [ ] Ambient colour on shadowed faces (directional ambient: top vs side vs bottom faces differ)
- [ ] Vertex-colour AO present (corners, under eaves, tree trunks)
- [ ] Normal-map detail inside the near radius; transition to per-vertex tier not visible as a pop
- [ ] Specular highlights on wet/metal surfaces (intensity, size ≈ glossiness)
- [ ] Interior point lights: falloff radius, colour, no per-vertex blotches on large floors/walls
- [ ] Missing shadows: judge how much readability is lost (blob shadows under actors)

Fog / atmosphere
- [ ] Fog start/end distance (compare a row of distant objects), fog colour near vs far
- [ ] Fog power curve (mid-distance haze density), fog max (distant mountains never fully fogged)
- [ ] Interior fog (dungeon depth falloff)

Sky
- [ ] Zenith / horizon / below-horizon colours per hour; transition band height
- [ ] Sun disc size/brightness/glow; moons, stars at 23:00
- [ ] Cloud layers: coverage, colour by hour, scroll speed
- [ ] Sky/terrain horizon seam (no gap at LOD edge)

Terrain & LOD
- [ ] Terrain texture tiling scale (count repeats across a known feature) — **measure, sets the
      EXTRA0/1 uv rows**
- [ ] Layer blend sharpness, dropped-layer artefacts (converter's `dropped_layers` > 0 cells)
- [ ] Near/LOD terrain seam and colour match; LOD normal-map shading of distant mountains
- [ ] LOD object pop-in distance; LOD tree billboards alpha

Foliage
- [ ] Alpha-test threshold (leaf fullness), two-sided leaves
- [ ] Sway amplitude/frequency (compare a 5 s video at matched wind)
- [ ] Soft-lit leaves against the sun

Water
- [ ] Colour shallow/deep, fresnel at grazing angles, sun glint, scroll speed
- [ ] Riverbed visibility (alpha stand-in for refraction)

Effects & grade
- [ ] Smoke/fire/magic effects brightness, additive fading in fog
- [ ] Colour grade: saturation, tint, contrast per location (Whiterun vs Riverwood imagespaces)
- [ ] Missing bloom (bright sky edges, sun) — judge severity

Technical
- [ ] Banding (8-bit target, half precision): sky gradient, fog
- [ ] Z-fighting / precision at distance (camera-relative transforms)
- [ ] Texture LOD bias / mip sharpness vs reference
