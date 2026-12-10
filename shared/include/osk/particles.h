/* OSPS particle-system table v1 (T-PARTICLES, 2026-12-09). CONTRACT FILE (additive: new optional pak, no existing
 * payload changes).
 *
 * Purpose: Skyrim's NIF particle systems (NiParticleSystem + NiPSys* emitters / modifiers / controllers, the fire,
 * smoke, ember, spark, mist and snow effects) are not part of OSKM meshes (osk-mesh skips them). This table carries a
 * compact, simulation-ready description of every particle system of the meshes placed in the world, so the runtime
 * (engine/fx/particles.c) can emit and draw them.
 *
 * File: an ordinary OSKP pak (pak.h), normally `particles.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_PSYS_KEY_PATH), type = OSK_ASSET_RAW
 * Its textures (BSEffectShaderProperty source + greyscale palette) live in the texture paks as usual; the builder
 * writes the list (particles_textures_needed.txt) for `osk-tex --list` -> `particles_tex.osk`.
 * Payload (little-endian, offsets from the payload start, every section 16-byte aligned):
 *   OskPsysHeader (64 B)
 *   OskPsysSet[set_count]           @ set_offset, sorted by mesh_key ascending (binary search)
 *   OskPsysBase[base_count]         @ base_offset, sorted by form_id ascending (binary search)
 *   OskPsysEmitter[emitter_count]   @ emitter_offset (a set's emitters are contiguous)
 *   OskMaterial[material_count]     @ material_offset (osk/mesh.h, 112 B; deduplicated)
 *   f32 point[point_count][4]       @ point_offset: NiPSysMeshEmitter sample points in mesh space (xyz, w 0)
 *   u16 uv[uv_count][4]             @ uv_offset: sub-texture rectangles of NiPSysData as stored: u offset, u size, v offset, v size (unorm16)
 *
 * Built offline by `osk-particles --data <Skyrim/Data> [--plugins ...] --out particles.osk`
 * (tools/oskc/main_particles.cpp + particles_build.cpp), which opens the ESMs and BSAs read-only:
 *   - every base record with a world model (STAT, MSTT, ACTI, LIGH, FURN, ... osk::cell::type_has_world_model) whose
 *     NIF holds particle systems gets a set; the set is listed under its mesh key and under the base's form id
 *     (load-order resolved, the space of OskCellRef.base_form_id). Bases are needed because particle-only NIFs
 *     (fxsmokechimney*, fxambsnow*) convert to "no renderable geometry", so their refs carry OSK_REFF_MARKER and no
 *     mesh index.
 *   - add-on nodes: a BSValueNode (name "AddOnNode<n>", Value n) in a base NIF spawns the ADDN record with DATA == n
 *     (its MODL is a particle NIF) at the value node's transform; those emitters are appended to the base's set.
 *
 * Coordinates: mesh object space (the NIF root), Skyrim units, Z up; the runtime multiplies by the ref's world matrix
 * (OskCellRef.world). Angles in radians, times in seconds.
 *
 * Simulation rules (engine/fx/particles.c; Gamebryo semantics where documented by nif.xml, [INF] = inferred):
 *   birth     particles per second = birth_rate (or the birth keys, piecewise linear over the controller cycle)
 *             x LOD scale; the bool visibility keys switch emission off (OSK_PSYS_F_VIS_KEYS).
 *   position  random point of the emitter volume (box w x h x d centred, sphere radius, cylinder radius r / height h
 *             along local Z centred [INF], mesh = one of the sample points, point = origin), then emitter_xform.
 *   velocity  direction from declination (angle from local +Z) and planar angle (around Z from +X), each +- its
 *             variation; speed = speed + speed_var * (rand - 0.5) [INF]; rotated by emitter_xform (scale removed).
 *   life      life + life_var * (rand - 0.5) [INF].  radius (quad half size) = radius + radius_var * (2 rand - 1) [INF].
 *   colour    with OSK_PSYS_F_SIMPLE_COLOR (BSPSysSimpleColorModifier), t = age / life:
 *               rgb/a = colors[0] up to color_t[0], -> colors[1] at color_t[1], hold to color_t[2], -> colors[2] at
 *               color_t[3] (piecewise linear, monotone t; [INF] naming of nif.xml "Color 1 End / Color 1 Start /
 *               Color 2 End / Color 2 Start"); the alpha uses the fades instead: colour 1's
 *               to colour 2's until fade_in, held to fade_out, then to colour 3's [INFERRED from the shipped
 *               values]. Without it: colour = color0 (NiPSysEmitter initial colour).
 *   size      radius * scale(t): scale[] sampled uniformly over t in [0, 1] (BSPSysScaleModifier; 1 when count 0).
 *   rotation  angle = rot_angle +- rot_angle_var, speed = rot_speed +- rot_speed_var, random sign when
 *             OSK_PSYS_F_ROT_RANDOM_SIGN (NiPSysRotationModifier; drawn as a screen-plane rotation).
 *   forces    v += gravity * dt (planar NiPSysGravityModifier: axis x strength, in mesh space);
 *             spherical: v += normalize(gravity_center - p) * gravity_sph * dt; turbulence: v += random vector in
 *             [-1, 1]^3 * turbulence * dt, turbulence = sum of Turbulence x |Strength| of the gravity modifiers [INF];
 *             drag: v *= (1 - drag)^(30 dt) (NiPSysDragModifier Percentage applied per frame at a 30 Hz reference
 *             [INF]: the stored gravity strengths of 140-270 units/s^2 on smoke only give metre-scale plumes with a drag
 *             this strong; terminal speed = gravity / (-30 ln(1 - drag)), e.g. 0.08 -> 2.5 / s).
 *   flipbook  uv_count > 0: OSK_PSYS_F_SUBTEX (BSPSysSubTexModifier) plays frames subtex[0] (+ rand * subtex[1])
 *             .. subtex[2] at subtex[3] frames over the particle's life [INF], else each particle keeps a random
 *             rectangle (Gamebryo sub-texture offsets).
 *   LOD       BSPSysLODModifier: lod[0..3] = begin distance, end distance, end emit scale, end size (fractions of the
 *             runtime's emitter radius [INF]).
 *   bomb      NiPSysBombModifier: added to the spherical gravity (cylinder and plane symmetry are not kept).
 * Not converted (counted in particles_report.txt): spawn-on-death / spawn modifiers, colliders, inherit velocity,
 * strip particle systems (drawn as plain particles; in the menus with their trails), modifier active controllers (modifiers stay at their stored
 * active state), emitter speed / radius / life-span / gravity-strength controllers (rest values).
 */
#ifndef OSK_PARTICLES_H
#define OSK_PARTICLES_H

#include <osk/types.h>

#define OSK_PSYS_KEY_PATH "fx/particles.bin"
#define OSK_PSYS_MENU_KEY_PATH "fx/menu_particles.bin" /* the models the menus show (osk-particles --menu): no bases */
#define OSK_PSYS_MAGIC OSK_FOURCC('O', 'S', 'P', 'S')
#define OSK_PSYS_VERSION 1u
#define OSK_PSYS_MAX_SCALES 8u
#define OSK_PSYS_MAX_BIRTH_KEYS 8u

enum {
    OSK_PSYS_SHAPE_POINT = 0,
    OSK_PSYS_SHAPE_BOX = 1,
    OSK_PSYS_SHAPE_SPHERE = 2,
    OSK_PSYS_SHAPE_CYLINDER = 3,
    OSK_PSYS_SHAPE_MESH = 4
};

enum {
    OSK_PSYS_F_WORLD_SPACE = 1u << 0,    /* NiParticleSystem World Space (static refs: no difference) */
    OSK_PSYS_F_SIMPLE_COLOR = 1u << 1,   /* BSPSysSimpleColorModifier present */
    OSK_PSYS_F_ROTATION = 1u << 2,       /* NiPSysRotationModifier present */
    OSK_PSYS_F_ROT_RANDOM_SIGN = 1u << 3,
    OSK_PSYS_F_SUBTEX = 1u << 4,         /* BSPSysSubTexModifier present (flipbook over life) */
    OSK_PSYS_F_VIS_KEYS = 1u << 5,       /* vis_keys valid: emission on/off over the cycle */
    OSK_PSYS_F_LOD = 1u << 6,            /* BSPSysLODModifier present */
    OSK_PSYS_F_SPHERICAL_GRAVITY = 1u << 7,
    OSK_PSYS_F_ADDON = 1u << 8,          /* came from an ADDN add-on node */
    OSK_PSYS_F_STRIP = 1u << 9,          /* BSStripParticleSystem (drawn as plain particles) */
    OSK_PSYS_F_BURST = 1u << 10,         /* birth keys clamp (one-shot): plays once from activation */
    OSK_PSYS_F_NORMALS = 1u << 12,       /* mesh emitter: the points carry normals (w = 3 x s8), particles leave along them */
    OSK_PSYS_F_GRAVITY_WORLD = 1u << 11  /* gravity / gravity_center are WORLD space (NiPSysGravityModifier World
                                            Aligned): not rotated by the ref's world matrix */
};

typedef struct OskPsysHeader {
    u32 magic;            /* OSK_PSYS_MAGIC */
    u16 version;          /* OSK_PSYS_VERSION */
    u16 flags;            /* 0 */
    u32 set_count, set_offset;
    u32 base_count, base_offset;
    u32 emitter_count, emitter_offset;
    u32 material_count, material_offset;
    u32 point_count, point_offset;
    u32 uv_count, uv_offset;
    u32 reserved[2];
} OskPsysHeader;          /* 64 B */
OSK_STATIC_ASSERT(sizeof(OskPsysHeader) == 64, "OskPsysHeader size");

typedef struct OskPsysSet {
    u64 mesh_key;         /* osk_path_key of the base NIF (meshes/...) */
    u32 emitter_first;
    u16 emitter_count;
    u16 flags;            /* bit 0: some emitter came from an add-on node */
    f32 sphere[4];        /* mesh-space bounds of every emitter's particles (culling, activation radius) */
} OskPsysSet;             /* 32 B */
OSK_STATIC_ASSERT(sizeof(OskPsysSet) == 32, "OskPsysSet size");

typedef struct OskPsysBase {
    u32 form_id;          /* base record (STAT/MSTT/ACTI/LIGH/...), load-order resolved */
    u32 set_index;
} OskPsysBase;            /* 8 B */
OSK_STATIC_ASSERT(sizeof(OskPsysBase) == 8, "OskPsysBase size");

typedef struct OskPsysEmitter {
    f32 xform[12];        /* emitter volume frame -> mesh space, row-major 3x4 (scale included) */
    f32 dims[4];          /* box: width x, height y, depth z; sphere: r; cylinder: r, h */
    u8 shape;             /* OSK_PSYS_SHAPE_* */
    u8 birth_key_count;   /* 0 = constant birth_rate */
    u8 birth_cycle;       /* NiTimeController cycle: 0 loop, 1 reverse, 2 clamp */
    u8 vis_key_count;
    u16 flags;            /* OSK_PSYS_F_* */
    u16 material;         /* index into the material table */
    u16 max_particles;    /* NiPSysData BS Max Vertices */
    u16 uv_count;
    u32 uv_first;
    u32 point_first, point_count;
    f32 speed, speed_var, decl, decl_var, planar, planar_var;
    f32 radius, radius_var, life, life_var;
    f32 birth_rate;       /* particles / s: the constant or the largest key */
    f32 birth_freq, birth_start, birth_stop; /* controller timing of the keys */
    f32 birth_keys[OSK_PSYS_MAX_BIRTH_KEYS][2]; /* time, rate (piecewise linear) */
    f32 vis_keys[4][2];   /* time, 0/1 (step) */
    f32 color0[4];        /* NiPSysEmitter initial colour */
    f32 fade_in, fade_out;
    f32 color_t[4];
    f32 colors[3][4];
    f32 scale[OSK_PSYS_MAX_SCALES];
    u32 scale_count;
    f32 rot_angle, rot_angle_var, rot_speed, rot_speed_var;
    f32 gravity[3];       /* planar acceleration (units / s^2), mesh space */
    f32 gravity_sph;      /* spherical strength (units / s^2) */
    f32 gravity_center[3];
    f32 turbulence;
    f32 drag;             /* NiPSysDragModifier percentage */
    f32 subtex[4];        /* start frame, start variation, end frame, frames over life */
    f32 lod[4];           /* BSPSysLODModifier begin, end, end emit scale, end size */
    f32 sphere[4];        /* mesh-space bounds of this emitter's particles */
} OskPsysEmitter;         /* 464 B */
OSK_STATIC_ASSERT(sizeof(OskPsysEmitter) == 464, "OskPsysEmitter size");

#endif
