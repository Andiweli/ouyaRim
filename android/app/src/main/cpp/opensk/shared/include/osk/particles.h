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
 *   position  random point of the emitter volume (box w x h x d centred; sphere: its distance and both angles even, so
 *             denser in the middle and at the poles; cylinder: distance and angle even, height h along local Z centred;
 *             mesh = one of the sample points, point = origin), then emitter_xform.
 *   velocity  direction from declination (angle from local +Z) and planar angle (around Z from +X), each +- its
 *             variation; speed = speed + speed_var * (rand - 0.5); rotated by emitter_xform (scale removed).
 *   life      life + life_var * (rand - 0.5).  radius (quad half size) = radius + radius_var * (2 rand - 1).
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
 *             turbulence: v += random vector in [-1, 1]^3 * turbulence * dt each frame at 60 fps; drag: v *= 1 - drag
 *             each 1/30 s. As the program has it (read in its code; OSK_PSYS_HF_EXACT): gravity = 1.6 x Strength,
 *             turbulence = 500 x Turbulence x Turbulence Scale, and a drag works along its axis only: `drag` when the
 *             axes together slow every way alike. Everything else is an OskPsysForce. Files of 1.0 have the bare
 *             strengths, turbulence x strength, the last drag for all ways, and gravity_sph for point gravity and bombs.
 *   flipbook  uv_count > 0: OSK_PSYS_F_SUBTEX (BSPSysSubTexModifier) plays frames subtex[0] (+ rand * subtex[1])
 *             .. subtex[2] at subtex[3] frames over the particle's life [INF], else each particle keeps a random
 *             rectangle (Gamebryo sub-texture offsets).
 *   LOD       BSPSysLODModifier: lod[0..3] = begin distance, end distance, end emit scale, end size (fractions of the
 *             runtime's emitter radius [INF]).
 *   trail     a strip's particle draws the way it came instead of a quad: two crossed bands, radius wide (half the quad's),
 *             each point as wide and coloured as the particle was there, the texture's left end at the oldest. It outlives
 *             the particle until its last point is too old.
 *   clips     OskPsysClip: what the model's named sequences do to an emitter. One that they start (rate 0 at rest) is silent
 *             until then.
 *   drives    OskPsysDrive: what else a clip does to it: how fast and how large its particles start, how long they live, how
 *             strongly a force pulls, where it stands. In place of the record's own while the clip runs, on the clip's time.
 * Not converted (counted in particles_report.txt): spawn-on-death / spawn modifiers, colliders, inherit velocity,
 * modifier active controllers (modifiers stay at their stored active state).
 */
#ifndef OSK_PARTICLES_H
#define OSK_PARTICLES_H

#include <osk/types.h>
#include <osk/le_begin.h>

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
    OSK_PSYS_F_STRIP = 1u << 9,          /* BSStripParticleSystem: trails */
    OSK_PSYS_F_BURST = 1u << 10,         /* birth keys clamp (one-shot): plays once from activation */
    OSK_PSYS_F_HOLD_LAST = 1u << 13,     /* the flipbook stays at its last frame (else it goes round) */
    OSK_PSYS_F_NORMALS = 1u << 12,       /* mesh emitter: the points carry normals (w = 3 x s8), particles leave along them */
    OSK_PSYS_F_GRAVITY_WORLD = 1u << 11  /* gravity / gravity_center are WORLD space (NiPSysGravityModifier World
                                            Aligned): not rotated by the ref's world matrix */
};

typedef struct OskPsysHeader {
    u32 magic;            /* OSK_PSYS_MAGIC */
    u16 version;          /* OSK_PSYS_VERSION */
    u16 flags;            /* OSK_PSYS_HF_* */
    u32 set_count, set_offset;
    u32 base_count, base_offset;
    u32 emitter_count, emitter_offset;
    u32 material_count, material_offset;
    u32 point_count, point_offset;
    u32 uv_count, uv_offset;
    u32 more_offset;      /* OskPsysMore, 0 = none (files of 1.0) */
    u32 reserved;
} OskPsysHeader;          /* 64 B */
OSK_STATIC_ASSERT(sizeof(OskPsysHeader) == 64, "OskPsysHeader size");

#define OSK_PSYS_SET_LASTS_SHIFT 6 /* above it: tenths of a second its sequence SpecialIdle_AreaEffect takes, 0 = none (v15) */
#define OSK_PSYS_SETF_EVENT 2u /* where it is placed, only the clips of the model start it */
typedef struct OskPsysSet {
    u64 mesh_key;         /* osk_path_key of the base NIF (meshes/...) */
    u32 emitter_first;
    u16 emitter_count;
    u16 flags;            /* bit 0: some emitter came from an add-on node; OSK_PSYS_SETF_EVENT; OSK_PSYS_SET_LASTS_SHIFT */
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

/* Additive (1.1): what an emitter's record has no room for. Both tables go by emitter, ascending. */
enum { OSK_PSYS_HF_EXACT = 1u << 0 /* gravity, turbulence and drag are the program's numbers (see "forces") */ };
typedef struct OskPsysMore {
    u32 force_count, force_offset; /* OskPsysForce */
    u32 clip_count, clip_offset;   /* OskPsysClip */
    u32 key_count, key_offset;     /* f32[2]: time, value (piecewise linear) */
    u32 drive_count, drive_offset; /* OskPsysDrive (0 before effects v8) */
} OskPsysMore;            /* 32 B */
OSK_STATIC_ASSERT(sizeof(OskPsysMore) == 32, "OskPsysMore size");

enum { /* OskPsysForce.kind; d = the way from `center` to the particle, all in mesh space */
    OSK_PSYS_GRAVITY = 1, /* along axis, x exp(-decay |d . axis|) */
    OSK_PSYS_GRAVITY_POINT, /* towards center, x exp(-decay |d|) */
    OSK_PSYS_BOMB_POINT,  /* away from center */
    OSK_PSYS_BOMB_AXIS,   /* away from the axis through center */
    OSK_PSYS_BOMB_PLANE,  /* away from the plane through center, both ways */
    OSK_PSYS_DRAG,        /* slows what goes along the axis: the part strength of it each 1/30 s, in full up to |d| = decay, none from falloff on */
    OSK_PSYS_TRAIL,       /* a strip particle system's trail: `points` points, one each 1/60 s */
    OSK_PSYS_UPRIGHT,     /* no force: it all hangs in a frame about center whose axis stays up however the model is held (a torch);
                           * (strength, decay, falloff) looks at the camera */
    OSK_PSYS_BALL         /* no force: the emitter rides on a loose ball of its model's (Fire Storm's flames), which the explosion's
                           * force throws away: number `fade` of them, middle center, radius strength, mass decay (kg), restitution
                           * falloff; axis: friction, linear and angular damping (1/s) */
};
typedef struct OskPsysForce {
    u32 emitter;
    u8 kind;
    u8 fade;              /* of a bomb, over its distance x: 0 none, 1 1 - x / decay, 2 exp(-x / decay); 1 and 2 end at |d| = decay */
    u16 points;
    f32 center[3], axis[3];
    f32 strength;         /* units / s^2 */
    f32 decay, falloff;
    u32 reserved;
} OskPsysForce;           /* 48 B */
OSK_STATIC_ASSERT(sizeof(OskPsysForce) == 48, "OskPsysForce size");

#define OSK_PSYS_CLIP_REST 0u /* the model as the file has it: before any clip, for a channel no clip has touched yet */
#define OSK_PSYS_CLIP_OWN 1u  /* on the emitter's own clock, where nothing plays the model's clips (spell art) */
typedef struct OskPsysClip {
    u32 emitter;
    u32 name;             /* low word of osk_path_key(clip), or OSK_PSYS_CLIP_* */
    u32 key_first;        /* alpha keys, then rate keys */
    u8 alpha_count;       /* strength of the material (whose own alpha is 1 then); 0 = the clip leaves it */
    u8 rate_count;        /* particles / s in place of the birth rate; 0 = the clip leaves it */
    u8 cycle;             /* as birth_cycle */
    u8 reserved0;
    f32 frequency, start, stop;
    u32 reserved;
} OskPsysClip;            /* 32 B */
OSK_STATIC_ASSERT(sizeof(OskPsysClip) == 32, "OskPsysClip size");

enum { /* OskPsysDrive.what */
    OSK_PSYS_DRIVE_SPEED = 0, OSK_PSYS_DRIVE_RADIUS, OSK_PSYS_DRIVE_LIFE, /* as OskPsysEmitter's */
    OSK_PSYS_DRIVE_X, OSK_PSYS_DRIVE_Y, OSK_PSYS_DRIVE_Z,                  /* how its place moves (mesh space): p' = TURN p + XYZ, */
    OSK_PSYS_DRIVE_TURN,                                                   /* nine, by row: turned and grown; not driven: not at all */
    OSK_PSYS_DRIVE_FORCE = OSK_PSYS_DRIVE_TURN + 9                                                   /* strength of its force number what - this */
};
typedef struct OskPsysDrive { /* ascending emitter; every (emitter, name) has a clip, whose time it is on */
    u32 emitter, name;
    u32 key_first;        /* as the clip's keys */
    u8 key_count, what;
    u8 reserved[2];
} OskPsysDrive;           /* 16 B */
OSK_STATIC_ASSERT(sizeof(OskPsysDrive) == 16, "OskPsysDrive size");

#include <osk/le_end.h>

#endif
