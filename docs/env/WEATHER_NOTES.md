# Environment: record layouts, runtime models, integration

Owner: Agent W. Converter `tools/oskc/env_convert.*` + `main_env.cpp`, runtime `engine/env/`,
payload [shared/include/osk/env.h](../../shared/include/osk/env.h), reference values [RIVERWOOD_WEATHER.md](RIVERWOOD_WEATHER.md).

```sh
build/host/tools/oskc/osk-env --data "$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data"
build/host/tests/env_report /Users/jwalr/OpenSK-Vita-data/env.osk docs/env/RIVERWOOD_WEATHER.md
```

Outputs next to `env.osk` (default `/Users/jwalr/OpenSK-Vita-data/`): `env_dump.txt` (readable dump) and
`env_textures_needed.txt` (13 sky textures; all present in the BSAs, not yet converted).

## 1. Sources and evidence level

- **[X]** xEdit definitions, TES5Edit repository, branch `dev-4.1.6`:
  <https://raw.githubusercontent.com/TES5Edit/TES5Edit/dev-4.1.6/Core/wbDefinitionsTES5.pas> and
  `.../Core/wbDefinitionsCommon.pas`.
- **[D]** checked against the user's Skyrim.esm / Update.esm (84 WTHR, 6 CLMT, 317 REGN, 271 IMGS,
  97 LGTM, 590 interior cells).
- **[M]** model chosen for this engine. Not verified against the PC game.
- The UESP and Creation Kit wiki pages refused the fetch (HTTP 403), so **no field here was checked
  against UESP**, although the task asked for it.

## 2. Record layouts

### WTHR
| subrecord | layout | evidence |
|---|---|---|
| `NAM0` | rows x {sunrise, day, sunset, night} x RGBX. Rows: sky upper, fog near, unused, ambient, sunlight, sun, stars, sky lower, horizon, effect lighting, cloud LOD diffuse, cloud LOD ambient, fog far, sky statics, water multiplier, sun glare, moon glare. 272 B (17 rows); older records 224 / 208 B | X, D (night columns dark, stars white at night) |
| `NAM2`, `NAM3` | 4 x RGBX sun / moon glare, used when NAM0 is short | X |
| `FNAM` | f32 day near, day far, night near, night far, day power, night power, day max, night max | X, D |
| `DATA` (19 B) | u8 wind speed, 2 unused, trans delta, sun glare, sun damage, precip begin, precip end, thunder begin, thunder end, thunder frequency, flags (1 pleasant, 2 cloudy, 4 rainy, 8 snow), lightning RGB, vfx begin, vfx end, wind direction, wind direction range | X, D |
| `DALC` x4 | one per time of day: 6 x RGBX (X+, X-, Y+, Y-, Z+, Z-), specular RGBX, f32 fresnel (32 B; a few are 24 B) | X (axes), D (specular + fresnel; xEdit marks them Starfield-only but LE data has them) |
| `IMSP` | 4 x IMGS form id | X, D |
| `MNAM`, `NNAM` | precipitation (SPGD), visual effect (RFCT) | X |
| `?0TX` | cloud texture of layer `first char - '0'` (`00TX`..`L0TX` = 0..28), relative to `textures/` | D |
| `NAM1` | u32 disabled layer bits | X, D (SkyrimClear's mask enables exactly its textured layers) |
| `QNAM`, `RNAM` | 32 x u8 X / Y cloud speed, value = (b - 127) / 1270 | X |
| `PNAM` | 32 layers x 4 ToD x RGBX | X, D |
| `JNAM` | 32 layers x 4 ToD x f32 alpha | X, D |

| `TNAM` | the sky statics (STAT) this weather shows, one form id each: the cloud banks placed around the mountains. Table `env/clouds.bin` (osk/env.h) | X, D (TESV.exe 0x592e20, 0x592c40) |

**Cloud banks**: Skyrim hands every placed sky static to its Sky object, which keeps it loaded at any distance, shows it while the
current weather lists it, fades it with the weather's transition and colours it with the `NAM0` row "sky statics"; lamps do not light it
(seen in the running game's memory). 775 stand in Tamriel. `engine/world/world_clouds.c` draws them (switched off, see HANDOFF.md "Known cuts"); those with an enable parent
(Sovngarde, Skuldafn) stay with their cells and take the same colour.

Not converted: `SNAM` sounds, `MODL` aurora, `LNAM`.

### CLMT
`WLST` {weather, s32 chance, global} · `FNAM` sun texture · `GNAM` glare texture · `MODL` stars ·
`TNAM` u8 sunrise begin, sunrise end, sunset begin, sunset end (10 minute units), volatility,
moons/phase (bits 0-5 days per phase, bit 6 Secunda, bit 7 Masser). [X, D]

CLMT holds **no moon textures**. They are engine/INI settings, so the payload carries none.

### REGN
`WNAM` worldspace · `RPLI`/`RPLD` polygons (f32 x, y pairs) · `RDAT` {u32 type (3 = weather), u8
override, u8 priority, 2 unused} · `RDWT` {weather, u32 chance, global}. [X, D] Only the 53 regions
with weather data are kept.

### IMGS
`HNAM` f32 x9: eye adapt speed, bloom blur radius, bloom threshold, bloom scale, receive bloom
threshold, white, sunlight scale, sky scale, eye adapt strength · `CNAM` saturation, brightness,
contrast · `TNAM` amount, r, g, b. [X, D] `DNAM` depth of field is ignored. Two default records
(`DefaultImageSpaceInterior/Exterior`) only have the older `ENAM` and get neutral values.

**IMAD is not converted.** Its animated modifiers are triggered by gameplay, and no LE weather field
above references one.

### CELL XCLL (92 B) and LGTM DATA
ambient, directional, fog near colour (RGBX) · f32 fog near, far · s32 rotation XY, Z · f32
directional fade, clip distance, fog power · 6 x RGBX directional ambient, specular, f32 fresnel ·
fog far colour · f32 fog max, light fade begin, end · u32 inherit mask (XCLL only). [X, D]

Inherit bits: 0x1 ambient, 0x2 directional, 0x4 fog colour, 0x8 fog near, 0x10 fog far, 0x20
rotation, 0x40 fade, 0x80 clip, 0x100 power, 0x200 max, 0x400 light fade. A set bit takes the LTMP
value; the converter applies this offline. 0x1 also takes the template's `DALC` [M].
`XCIM` = imagespace, `XCCM` = **region** supplying sky/weather [X], `DATA` bit 7 show sky, bit 8 sky
lighting.

### Worlds and globals [D]
- Tamriel (`0000003C`) `CNAM` = SkyrimClimate (`00000812`), whose only entry is SkyrimCloudy.
  Region weather overrides it nearly everywhere in the playable area.
- WhiterunWorld has a parent (`WNAM` Tamriel) and `PNAM` bit 4 "use parent climate". Only regions of the very world the
  player is in count (TESV.exe 0x7537e0, called by the region update 0x753990): the walled towns, Blackreach, Skuldafn and
  others have a weather region of their own, the rest (Sovngarde, the Labyrinthian, caves) take their climate's weathers, never Tamriel's
  at the same coordinates.
- Time scale is the global `TimeScale` = 20 (not a GMST). `GameHour` = 8, `GameDaysPassed` = 1.
- GMST: `fSunXExtreme` 400, `fSunYExtreme` 40, `fSunZExtreme` -150, `fSunDirXExtreme` 200,
  `fWeatherTransAccel` 16.

## 3. Runtime models

### Time-of-day interpolation [M]
With `mid = (begin + end) / 2` for each window from CLMT (5:30-10:00 and 16:00-20:30):

| hours | blend |
|---|---|
| sunset end .. sunrise begin | night |
| sunrise begin .. sunrise mid | night → sunrise |
| sunrise mid .. sunrise end | sunrise → day |
| sunrise end .. sunset begin | day |
| sunset begin .. sunset mid | day → sunset |
| sunset mid .. sunset end | sunset → night |

Linear, continuous. Applies to colours, directional ambient, imagespaces and cloud colour/alpha.
Fog distance, power and max only have day/night values: they ramp over the whole window. This is the
usual community description of the Bethesda behaviour; **Skyrim's exact key offsets are unverified**.

### Sun, night light, moons [M]
The sun's way is the original's (TESV.exe 5971ee) [D]: its day goes from the middle of the climate's sunrise window less half
of `fSunAlphaTransTime` to the middle of the sunset window and half of it more (7:30 to 18:30). X goes straight from
`fSunXExtreme` to minus that, `Z = fSunXExtreme - |X|`, `Y = fSunYExtreme`: the disc leans north. It fades in and out over
`fSunAlphaTransTime` at the horizon. The light goes the same way, `(X fSunDirXExtreme / fSunXExtreme, 20, 150)`, and back over
the night, so it never drops under 37 degrees: measured in the real game at 14 hours of the day.
The disc and the glare are the climate's own two pictures (CLMT FNAM, GNAM), half sizes `fSunBaseSize` 425 and
`fSunGlareSize` 600 at that distance.
Moons: plain night arcs; phase = `(days / phase_days) % 8`, 0 = full. Drawn as additive quads (`stars.osk`,
`stars_tex.osk`); their colour is the `moon glare` row: the real game's BlendColor at 21:00 in SkyrimClear is (1, .647,
.490) = that row's 255, 165, 125 [D, X]. Size 12.8 / 5.7 degrees, the fade over the lowest 6 degrees and phase 0 = full are
assumptions [M].

### Under water
While the eye is under a surface (`osk_env_set_water`) the water type's own fog and imagespace hold: WATR near, far and amount,
power 1, the shallow colour times the weather's water multiplier. What is over the water shines through it half as bright and
greenish (water_v.cg `up`, measured in the real game). The imagespace's sunlight scale (0.45) is not taken: the original does not
dim the sun there [M]. Its depth of field (DNAM: from 500 units, radius 18) is missing.

### Stars
`meshes/sky/stars.nif`, additive, colour = the `stars` row + sky scale. The dome's rotation at 21:00 is measured (45.85
degrees about an axis pointing north and up); one turn in 24 h about that fixed axis is inferred from that one frame
(`TESV.exe` has settings named `fStarsRotateDays`, `fStarsRotateXAxis`...). The stars row alone does not hide them by day:
24 `SkyrimCloudy*` / `SkyrimOvercastRain*` class weathers are white in day columns, so the app also caps it at the night
time-of-day weight [M].

### Directional ambient [D for the axis flip, M for the fit]
The colour stored under axis `Z-` lights surfaces facing **+Z**: `Z-` is brighter than `Z+` in 71 of
84 weathers by day (equal in the other 13, never darker) and in 560 of 589 XCLL blocks (2 darker).
Applied to all three axes. Per channel the runtime builds `amb(n) = mean(6) + n · (half differences)`,
the 3x4 form the shaders use (SKYRIM_RENDERING.md §1). `OskFrameView.ambient_color` gets the mean.

### Weather selection [M]
- List: highest priority weather region containing the position, else the climate.
- One roll per 6 game hours (`env.slot_hours`), `splitmix64(seed, slot, list id)`, so a seed replays
  the same weather. Entries gated by a global are never picked.
- Entering a region that does not list the current weather re-rolls with a transition.
- A running transition finishes before the next automatic roll. `force_weather(.., 0)` during a
  transition restarts from the previous target and can pop.
- Skyrim's own change timing and CLMT volatility are not modelled.

### Transitions [M]
Blend fraction per game hour = `trans_delta / 255 * 2` (the usual 125 gives about 1 game hour, 3 real
minutes). xEdit only notes the field as "scaled 0..0.25"; **its unit is unknown**. Every colour, fog
value and imagespace parameter is linear in the fraction. Precipitation of the incoming weather starts
at `precip begin / 255` (0.6 in the shipped rain), the outgoing one has stopped by `precip end / 255`
(0.4); if both have it, it continues. Lightning needs a non-black colour and a frequency byte below
255; smaller bytes mean more frequent (magic storm 15, rain storm 246, none 255).

### Imagespace grade and HDR (T-LIGHT, details in [LIGHTING.md](LIGHTING.md))
`state.grade` is the affine cinematic matrix of SKYRIM_RENDERING.md ("Colour grade matrix"):
saturation, tint, brightness, contrast, plus Skyrim's tonemap ratio at the pivot (white). Skyrim pivots
contrast around the adapted scene luminance [DIS]; the runtime estimates it on the CPU (exteriors
`0.26 · luma(ambient) + 0.33 · luma(fog far)`, a HOST fit; interiors `0.35 · (luma(ambient) + 0.35 ·
luma(sun_color))`). The HDR sunlight scale **is applied** to the directional light (`state.sun_color`,
2.70 at a clear noon). The HDR sky scale is reported, not applied. `light_off` / `OSK_LIGHT_OFF=1` restores
the pre-T-LIGHT model.

### Interiors
XCLL/LTMP replace weather lighting and fog; imagespace from `XCIM`. With "show sky", sky, clouds and
precipitation come from the weather of the cell's `XCCM` region (rolled from its chances when the cell is
entered; the last exterior's weather when the cell has none), and the renderer draws the sky pass behind the
interior (`OskFrameView.sky_mode` OSK_SKY_INDOORS: the Hall of Valor's windows, Sky Haven Temple, the Tower of
Mzark). The directional light's rotation convention (XY as compass azimuth, Z as elevation) is [M] and
unverified. "Use sky lighting" is stored but not applied.

### Worldspaces without a sky
`WRLD DATA` 0x20 (Blackreach, AlftandWorld, LabyrinthianWorld, BrinewaterGrottoWorld) has no sky: the renderer
draws no sky pass there and clears to the far fog colour, as indoors (`OskWorldHeader.flags`, `osk_world_flags`,
`sky_mode` OSK_SKY_NONE). Weather, fog, lighting and precipitation still come from the climate.

### Effect lighting outdoors
Effect_Lighting effects are lit by the `effect lighting` row times the imagespace sunlight scale, with the sun's
HDR knee (`finish_light`), as the sun is. [M] Skyrim, Sovngarde (SovngardeDark): `shp ... sun 1` takes the
MQSovngardeFog mist from 125,149,205 to 75,94,100 while lit statues barely change. Indoors (no show sky) the row
is the cell's directional colour (C6). [M] Skyrim, Skuldafn temple mist 81,74,63: with 1 it drew 129,120,105, with
the directional colour (BleakFallsBarrowMedium 68,79,81) 80,74,62, with the ambient 79,68,50 (too yellow).

### Sky models (WTHR MODL, C6)
A weather's `MODL` is drawn in the sky: the auroras of the 16 "_A" weathers (`meshes/sky/skyrimaurora*.nif`) and
Sovngarde's sky (`sovngardesky.nif`: its stars and aurora). `skyfx.osk` (env stage v2: `osk-sky --statics`, then
`osk-mesh` on the list it writes, merged with the textures) holds the table (`osk/sky.h`, `sky/statics.bin`) and the
models. A weather flagged "always show" (DATA 0x10, Sovngarde) draws its model day and night; the others at night
only: none at 19:00 and 19:30, full from 20:00 to 04:30, ramps 19.5..20.0 and 4.5..5.0 [M, Skyrim LE at those hours].
Drawn after the clouds at the far plane, unfogged, untinted. [M] Skyrim, aurora night (45,41,28), Vita (41,34,22).

### Precipitation
Particles follow the weather's `MNAM` SPGD record (records.osk `records:SPGD`): type (rain / snow), gravity,
size, box and density, scaled from the overcast records the renderer's constants were drawn for (RainParticles
675 / 0.35 x 2 / 1300 / 1, SnowParticlesMed 100 / 1 / 740 / 3); never more than 480 rain quads or 960 flakes.
Any weather with an SPGD has particles, flags or not (SovngardeClear's stardust, flagged pleasant). C6: flakes use
the SPGD's texture (`skyfx.osk`: FXSnowSoftSub, IceShards01, FXPineDroppingsSM), one cell of its sub-texture grid,
turning; their box is Skyrim's (740 for SnowParticlesMed, was 1400) centred 0.35 boxes ahead of the eye; they are
lit by the effect lighting row. Rain keeps the plain streak: FXRaindrops' one-texel streaks in 8-texel cells would
cost about 14 times the fill. [M] Riverwood, SkyrimOvercastSnow: still about a third as many flakes as Skyrim.

### Clouds
Up to 8 layers, most opaque first, with `[0]`/`[1]` on different textures when possible (a 2 layer sky
takes those). Scroll accumulates the record speed in uv/s (`env.cloud_speed_scale` = 1); **the real
unit is unverified**.

## 4. Integration

Module line for `engine/CMakeLists.txt`:

```cmake
osk_add_module(env DEPS osk_core HOST_LIBS m VITA_LIBS m)
```

`tests/env.cmake` compiles `engine/env/*.c` directly; once registered it can link `osk_env`.

```c
OskEnv env;                    /* 384 B on host */
OskEnvState st;                /* 960 B */
osk_env_init(&env, payload, size);            /* env.osk entry osk_path_key("env/env.bin"), 8-aligned */
osk_env_set_time(&env, 12.0f, 1);             /* before set_exterior, which makes the first roll */
osk_env_set_position(&env, cam_x, cam_y);
osk_env_set_exterior(&env, 0x3C);             /* or osk_env_set_interior(&env, cell_form_id) */

/* every frame */
osk_env_set_position(&env, cam_x, cam_y);
osk_env_update(&env, dt, &st);
osk_env_apply_frame_view(&st, &view);
```

Mapping to Agent E's `OskShFrame` (branch `t3/vita-skyrim-shaders`):

| ABI slot | from `OskEnvState` |
|---|---|
| `SUN_DIR` / `SUN_COLOR` | `light_dir` / `sun_color` (= `sunlight` x imagespace HDR sunlight scale, T-LIGHT) |
| `AMBIENT` 3 rows | `ambient_matrix` |
| `FOG_NEAR` / `FOG_FAR` / `FOG_PARAMS` | `fog_near_color` / `fog_far_color` / `fog_params` |
| `SKY_COLOR` 3 rows | `colors[OSK_WC_SKY_UPPER]`, `[OSK_WC_HORIZON]`, `[OSK_WC_SKY_LOWER]` (which dome vertex colour channel takes which is E's open question) |
| `SUN_DISC` | `colors[OSK_WC_SUN]`: the glints on water |
| `CLOUD0/1`, `CLOUD_UV` | `clouds[0..1]` colour, alpha, scroll |
| `GRADE` 3 rows | `grade` |

The sun is a sky quad of its own (gfx_sky.c), at `sun_dir`; `SUN_DIR` is the light alone.

## 5. Interface change requests (lead)
1. Move `env_format.h` to `shared/include/osk/env.h`; optionally add `OSK_ASSET_ENV` (now `OSK_ASSET_RAW`).
2. `OskFrameView` (agrees with E's requests): `fog_far_color`, `fog_power`, `fog_max`,
   `ambient_matrix[3][4]`, `sun_disc_dir`, `grade[3][4]`, sky colours and 2 cloud layers, or simply a
   `const OskEnvState *`.
3. Register the `env` module (above) and add `osk-env` + the sky textures to `scripts/build_data.sh`.

## 6. Open items
- Matched PC captures (VALIDATION.md) to settle every [M] item above.
- Convert the 13 sky textures and `meshes/sky/atmosphere.nif` / `stars.nif` / cloud domes.
- Weather sounds. Rain texture (above). Snow about a third as dense as Skyrim's near the camera.
- Per-frame CPU cost has not been measured, on host or Vita.
