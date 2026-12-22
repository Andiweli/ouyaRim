# Animation pipeline (Agent F2)

Skyrim LE's original Havok animations → `osk-anim` (desktop) → OSKS skeletons + OSKA clips in `anims.osk`
→ `engine/anim` (Vita runtime, C11, no allocation).

## Pieces
| File | Role |
|---|---|
| `tools/oskc/hkx_bsa.*` | Small private BSA v103/v104 reader (zlib) so this branch doesn't depend on B1's unmerged one |
| `tools/oskc/hkx.*` | Havok 2010 binary packfile reader: header, sections, local/global/virtual fixups, class names; hkaSkeleton, hkaSplineCompressedAnimation (B-spline blocks, POLAR32/THREECOMP40/THREECOMP48/raw quaternions, 8/16-bit vectors), hkaAnimationBinding, annotation tracks. Field offsets depend on pointer size (32-bit LE tested on real data; 64-bit SE offsets cross-checked against public layouts but not run) |
| `tools/oskc/anim_motion.*` | `meshes/animationdatasinglefile.txt` parser (clip triggers, root motion per clip id) plus the hkbClipGenerator name → .hkx mapping taken from the behaviour graphs |
| `tools/oskc/anim_build.*` | OSKS/OSKA builders, channel classification, quantisation, adaptive key rate, error measurement, `convert` driver and report |
| `tools/oskc/main_anim.cpp` | `osk-anim list / dump / check / motion / convert` |
| `docs/anim/anim_format.h` | Proposed contract (OSKS + OSKA), intended to become `shared/include/osk/anim.h` |
| `engine/anim/anim.{h,c}` | Runtime: bind payloads in place, sample, blend, model/skin matrices, events, root motion |
| `tests/anim_*` | Host tests (synthetic packfile, codecs, runtime) and the HOST benchmark `anim_bench_host` |

**Tails of Khajiit and Argonians** (`osk-anim tails`, `osk/tails.h`, `tails.osk`, `engine/game/tails.h`): the tail's five bones come from
clips of their own (`meshes/auxbones/tail`), mostly under the names of the body's. Wherever a body clip is sampled into a pose of a
skeleton with a tail, its tail clip goes into the same pose, so blends and fades need nothing extra. A clip is read when it is first
played. Which one stands in where the game has none under that name is `tail_clip_for` (ours, not the game's).

## Running it
```
cmake --build --preset host --target osk-anim
osk-anim convert "<Skyrim>/Data/Skyrim - Animations.bsa" ~/OpenSK-Vita-data/anims.osk ~/OpenSK-Vita-data/anims_report.md
build/host/tests/anim_bench_host        # validates every payload in anims.osk, then HOST timings
```
With no list file, `convert` converts the male and female human skeletons, wolf, draugr and dragon, every
.hkx in each set's animations folder, and their behaviour projects (DefaultMale/DefaultFemale/WolfProject/
DraugrProject/DragonProject). A list file holds lines of the form
`skeleton <hkx>`, `project <skeleton hkx> <Project.txt> <project dir>` and `anim <skeleton hkx> <path | prefix*>`.

## Source facts verified on Skyrim LE data
- The packfiles are `hk_2010.2.0-r1`, 4-byte pointers, little-endian, file version 8, with 3 sections (`__classnames__`, `__types__` (empty), `__data__`).
- `character assets/skeleton.hkx` holds two skeletons: `NPC Root [Root]` (99 bones) and `Ragdoll_NPC COM [COM ]` (18 bones). osk-anim uses the largest skeleton that isn't a ragdoll.
- Every clip converted is an hkaSplineCompressedAnimation. Rotations are all THREECOMP40 and positions 16-bit in the clips inspected (histograms are printed by `osk-anim dump`). Bindings are identity (empty track→bone array). Human clips have 99 transform tracks + 4 float tracks; the float tracks are ignored.
- Clips run at 30 Hz with `duration == (frames-1)/30`, and loops repeat the first pose on the last frame. Blocks are ≤ 256 frames.
- The .hkx annotation tracks hold FootLeft/FootRight-style events only. HitFrame, weaponSwing, SoundPlay.* etc. are behaviour clip triggers in `animationdatasinglefile.txt`.
- Clips are in place: the root bone barely moves (≤ 0.12 units in 1hm_attackright). Displacement lives in `animationdatasinglefile.txt`: male `mt_walkforward` moves 93.45 units in 1.133 s (82.5 u/s) and `mt_runforward` 222.2 units in 0.633 s (351 u/s).
- Source artefacts: 570 keys with absurd values (|t| up to 1e17, e.g. `2hm_runrightattackleft` track 41, frames 0–2) are replaced by the nearest sane key. Weapon / AnimObject bones snap between frames (attachment switches), which is where the 180° "errors" come from.
- `animationdatasinglefile.txt` has denormals such as `-2.52234e-044` that make `istream >>` fail, so the parser uses `strtod`.
- DefaultFemale's behaviours name the male files. The female clip takes the male clip generator's data, matching the engine-side `female/` substitution.
- Paired kill-move clips have 201 tracks for a `PairedRoot` skeleton that isn't shipped (it looks like root + 2×100 tracks). They're not converted (34 failures in the report).

## Runtime representation: what was decided and why (measured)
- **Keys, not splines.** Evaluating a degree-3 de Boor spline per channel per sample costs more than two key reads plus an nlerp. OSKA stores keys at a fixed rate in frame-major blocks, so a sample touches two adjacent blocks.
- **Channel classification** (per track: rotation / translation / scale). A channel is static if every key is within 0.01°, 0.002 units or 1e-4 of key 0. A static channel equal to the bind pose is omitted. On Skyrim humans this leaves about 70 dynamic rotations and 3–5 dynamic translations out of 99 tracks, and scale is never dynamic.
- **Rotations: s16×4 normalised quaternions**, with consecutive keys made hemisphere-continuous offline so sampling needs no sign test. Measured round-trip error is 0.0032° max (test). The source itself is THREECOMP40 (12-bit, ±0.057° round trip in our codec test), so 16 bits loses nothing.
  Rotations are 90% of OSKA bytes. A 48-bit smallest-three layout would cut about 23% (projected ~55 MB instead of 69 MB, computed from the measured byte breakdown, not built) at the cost of two square roots per channel per sample. Deferred until memory pressure says so.
- **Translations: u16×3 per channel**, with per-channel bias/scale (SoA, NEON-ready).
- **Adaptive key rate.** Each clip tries 10, 15 and 20 Hz and keeps the lowest rate whose body-bone error stays within max(0.5°, 1.1 × the 30 Hz error) and max(0.25 units, 1.1 × the 30 Hz model error). 298 of 1935 clips end up below 30 Hz (8 of them are 2-frame source clips) (e.g. male `mt_idle`, 9.1 s: 177 KB → 60 KB). Overall 13.5 → 12.0 KB/s.
- **AoSoA4 groups**: rotations as `x[4] y[4] z[4] w[4]` s16, translations as `x[4] y[4] z[4]` u16. Padding lanes write into a sink slot in the pose, so the loop has no branch. A NEON path (`vld1q_s16` → `vmovl`/`vcvt` → `vmla` → `vrsqrte` + 2 Newton steps) is compiled when `__ARM_NEON` is defined, and the scalar path is kept as reference (`OSK_ANIM_SCALAR`). Both are tested.

### Conversion results (`anims_report.md`, full per-clip tables there)
| set | clips | anim seconds | HKX bytes | OSKA bytes | OSKA B/s | body rot err max | body model err max |
|---|---|---|---|---|---|---|---|
| character/animations/* | 1267 | 3925.4 | 24.1 MB | 48.1 MB | 12252 | 3.54° | 2.95 u |
| character/animations/male/* | 104 | 487.6 | 1.95 MB | 5.12 MB | 10495 | 0.97° | 0.99 u |
| character/animations/female/* | 104 | 492.9 | 1.88 MB | 5.41 MB | 10966 | 4.64° | 1.26 u |
| canine (wolf skeleton) | 75 | 143.9 | 0.58 MB | 0.94 MB | 6553 | 2.28° | 1.26 u |
| draugr | 213 | 322.8 | 2.86 MB | 3.19 MB | 9875 | 1.44° | 0.56 u |
| dragon | 172 | 406.3 | 2.72 MB | 6.35 MB | 15626 | 4.65° | 22.9 u (dragon scale) |

- Totals: 1935 clips, 5778.9 s of animation, conversion takes about 20 s.
- Bytes per second of animation: HKX 5895 B/s → OSKA 11956 B/s. That's 2.03× the Havok spline data but 0.11× raw float keys (113114 B/s).
- Errors are measured as runtime-equivalent sampling against Havok spline evaluation, 4 points per source frame. Body bones exclude weapon, anim-object, camera and `x_` helpers.
- Distribution of the worst body rotation error per clip: < 0.25°: 720 clips, < 1°: 972, < 3°: 234, ≥ 3°: 9. Fast attacks and dragon flight are the worst, since that's where the cubic spline curves most between 30 Hz keys.
- Male `mt_walkforward`: 0.067° body rotation error, 0.008 units model error, 21952 bytes.
- Behaviour data: 1591 clips matched a clip generator, 790 carry root-motion keys, and 2747 trigger events were added.

### HOST timings (Apple M4 Pro, `anim_bench_host`, male `mt_walkforward` / `mt_runforward`, 99 bones)
| work per character | NEON path | scalar path |
|---|---|---|
| pose reset + sample 1 clip | 135 ns | 227 ns |
| model matrices (99 bones) | 470 ns | 474 ns |
| 1 clip: reset + sample + matrices | 590 ns | 693 ns |
| 2-clip blend: 2×(reset + sample) + blend + matrices | 969 ns | 1160 ns |
| event dispatch, 1/30 s step | 9 ns | 10 ns |

These are HOST numbers only; nothing has been measured on a Vita (real or Vita3K). The runtime compiles cleanly
with `arm-vita-eabi-gcc -mcpu=cortex-a9 -mfpu=neon` (6.7 KB text before NEON).

## Runtime conventions
- Local transform = hkQsTransform: `v_parent = T + R·(S·v)`, uniform scale. Model matrices are 3×4 row-major acting on column vectors (D-006), and the scale is folded into the rotation columns.
- Poses are SoA (`OskAnimPose`, about 8.3 KB). `osk_anim_sample` only writes the channels the clip animates, so reset with `osk_anim_pose_bind` first (or sample on top of another pose to layer).
- Blending is nlerp on the shortest arc, with lerp for translation and scale. `out` may alias an input.
- Events fire over the half-open interval `[t0, t0+dt)`. In a loop the interval wraps at `duration`, and an event at exactly `duration` fires as the loop wraps. Without a loop, the end event fires exactly once.
- Root motion: with `OSK_ANIM_F_ROOT_MOTION` the clip's root keys are used; otherwise the root bone's own translation and yaw. The result is a model-space delta (+Y is actor forward) plus a yaw delta about +Z.
  - "NPC Root [Root]" is the actor origin. "NPC COM [COM ]" is the body centre and carries the bob/sway; leave it in the pose.
  - The caller moves the actor by `dpos` rotated by the actor's heading. Clip `speed`/crop from the behaviour are not applied.
- Skinning: `osk_anim_skin_matrices(model, palette_bone, inv_bind)`. A NIF skin bone name hashes with `osk_anim_name_hash` to the same value as the skeleton's (lowercased FNV-1a 32). `osk_anim_skeleton_find` binary-searches it.
  - Recommended: the mesh converter maps palette → skeleton index offline when the actor's skeleton is known. Inverse bind matrices come from NiSkinData, not from the skeleton.

## Not done / next
- Behaviour graphs: hkbBehaviorGraph state machines, blend trees, transitions and variables are not interpreted. Only the clip generator → file mapping and clip triggers are used.
- Facial animation: `.lip` and FaceFX are not handled, and the 4 float tracks (morph weights) are ignored.
- Additive clips: the flag is wired from blendHint, but no Skyrim LE clip uses it and there's no additive blend function yet.
- Paired kill moves: needs the paired track layout (see above).
- 1st-person (`_1stperson`) set and more creatures: add `skeleton` / `project` / `anim` lines to the list. The code needs no change.
- Model-matrix NEON (now the largest cost), 48-bit rotations if memory requires, and real-Vita timings.
