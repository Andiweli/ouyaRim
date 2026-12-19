/* Collision world: terrain heightfields (one per exterior cell) + instanced static triangle shapes.
 * Everything lives in caller memory; queries allocate nothing, take a const world and are
 * re-entrant. Skyrim units, Z up. Triangles are two-sided. */
#ifndef OSK_GAME_COLLISION_H
#define OSK_GAME_COLLISION_H

#include <osk/types.h>
#include <osk/world.h>

#define OSK_TERRAIN_CELL_VERTS 33
#define OSK_TERRAIN_SPACING 128.0f
#define OSK_COL_OWNER_NONE 0xFFFFFFFFu
#define OSK_COL_TRI_NONE 0xFFFFFFFFu

/* ---- Static shapes: self-contained, offset-based blob (usable in place from a pak). ---- */
#define OSK_COLSHAPE_MAGIC OSK_FOURCC('O', 'S', 'K', 'H')

typedef struct OskColNode {
    f32 min[3], max[3];
    u32 first;  /* leaf: first triangle; inner: index of right child (left child = this + 1) */
    u32 count;  /* leaf: triangle count; inner: 0 */
} OskColNode;   /* 32 B */

typedef struct OskColShape {
    u32 magic;
    u32 vert_count, tri_count, node_count;
    f32 min[3], max[3];
    u32 node_offset;  /* OskColNode[] */
    u32 vert_offset;  /* f32[vert_count*3] */
    u32 index_offset; /* u16[tri_count*3], in BVH leaf order */
    u32 ext_offset;   /* 0, or offset of an OskColShapeExt (osk/collision.h): per-triangle havok materials,
                         multi-part chaining. Ignored by queries. */
} OskColShape;
OSK_STATIC_ASSERT(sizeof(OskColShape) == 56, "OskColShape is an on-disk format (OSKH payloads)");
OSK_STATIC_ASSERT(sizeof(OskColNode) == 32, "OskColNode is an on-disk format (OSKH payloads)");

/* Worst-case blob size, and build scratch (bytes). */
size_t osk_colshape_size(u32 vert_count, u32 tri_count);
size_t osk_colshape_scratch_size(u32 tri_count);
/* Builds a shape in `mem`. NULL on bad input (index out of range, > 65535 verts, no triangles). */
const OskColShape *osk_colshape_build(void *mem, size_t mem_size, const f32 *verts, u32 vert_count,
                                      const u16 *indices, u32 tri_count, void *scratch, size_t scratch_size);

/* ---- World ---- */
typedef struct OskCollisionWorld OskCollisionWorld;

typedef struct OskCollisionConfig {
    u32 max_cells;        /* terrain/water cells resident at once */
    u32 max_instances;
    u32 max_bucket_nodes; /* broadphase links; ~4 per instance */
} OskCollisionConfig;

size_t osk_collision_world_size(const OskCollisionConfig *cfg);
OskCollisionWorld *osk_collision_world_init(void *mem, size_t mem_size, const OskCollisionConfig *cfg);
void osk_collision_world_clear(OskCollisionWorld *w);
/* Changes whenever terrain or instances are added or removed (lets callers cache query results). */
u32 osk_collision_revision(const OskCollisionWorld *w);

/* Exterior worlds require terrain under the player: movement stops at unloaded cells. */
void osk_collision_set_exterior(OskCollisionWorld *w, int exterior);
/* 1 when the world is exterior and the terrain under (x,y) is not resident. */
int osk_collision_is_blocked_unloaded(const OskCollisionWorld *w, f32 x, f32 y);

/* Terrain payload (OskTerrainHeader). The triangle diagonals are taken from its index buffer so
 * heights match the rendered mesh. The payload is not referenced after the call. */
int osk_collision_add_terrain(OskCollisionWorld *w, const void *payload, size_t size); /* OskResult */
/* heights: 33x33, row-major (y rows, x columns). diag_bits: NULL or 256 bits indexed by
 * quadrant-local quad (j*16+i); 0 = SW-NE diagonal, 1 = SE-NW. */
int osk_collision_add_terrain_heights(OskCollisionWorld *w, s32 grid_x, s32 grid_y, const f32 *heights,
                                      const u32 *diag_bits);
void osk_collision_remove_cell(OskCollisionWorld *w, s32 grid_x, s32 grid_y);
/* The land texture that shows most there (path key; 0: none known). */
u64 osk_collision_terrain_texture(const OskCollisionWorld *w, f32 x, f32 y);
int osk_collision_terrain_height(const OskCollisionWorld *w, f32 x, f32 y, f32 *z, f32 normal[3]);
/* Land the game does not draw (landhide.osk quadrants under the walled cities, cave mouths cut into hills): the
 * heightfield there is not the floor, so nothing may be snapped up onto it. fn(user, x, y) = 1 inside such land (e.g.
 * osk_world_land_hole); NULL (default) = no holes. osk_collision_terrain_hole asks it. */
typedef int (*OskCollisionHoleFn)(void *user, f32 x, f32 y);
void osk_collision_set_hole_fn(OskCollisionWorld *w, OskCollisionHoleFn fn, void *user);
int osk_collision_terrain_hole(const OskCollisionWorld *w, f32 x, f32 y);

int osk_collision_set_water(OskCollisionWorld *w, s32 grid_x, s32 grid_y, f32 height); /* OskResult */
void osk_collision_set_default_water(OskCollisionWorld *w, int enabled, f32 height); /* interiors */
int osk_collision_water_height(const OskCollisionWorld *w, f32 x, f32 y, f32 *z);

/* Instances reference `shape`, which must outlive them. world = 3x4 object->world or NULL.
 * group: bulk-removal key (e.g. cell form id). owner: reported by queries (e.g. OskEntity).
 * Returns an id > 0, or 0 when out of capacity. */
u32 osk_collision_add_instance(OskCollisionWorld *w, const OskColShape *shape, const f32 *world,
                               u32 group, u32 owner);
/* An invisible wall: it stops a capsule; rays (sight, picking, the camera) pass. */
void osk_collision_set_unseen(OskCollisionWorld *w, u32 id);
void osk_collision_remove_instance(OskCollisionWorld *w, u32 id);
u32 osk_collision_remove_group(OskCollisionWorld *w, u32 group);
u32 osk_collision_remove_owner(OskCollisionWorld *w, u32 group, u32 owner);

/* ---- Queries ---- */
typedef struct OskRayHit {
    f32 distance;
    f32 point[3];
    f32 normal[3]; /* faces the ray origin */
    u32 owner;     /* OSK_COL_OWNER_NONE for terrain */
    u8 terrain;
    /* Hit triangle (static instances): the instance's shape = OSKH part start (osk/collision.h) and the
     * triangle index in its BVH leaf order (= OskColShapeExt tri_material order). NULL / OSK_COL_TRI_NONE
     * for terrain. E.g. footstep material: osk_soundscape_colshape_material(shape, part_size, tri). */
    const OskColShape *shape;
    u32 tri;
} OskRayHit;

/* dir need not be normalised; distance is in world units. Returns 1 on hit. */
int osk_collision_raycast(const OskCollisionWorld *w, const f32 origin[3], const f32 dir[3], f32 max_dist,
                          OskRayHit *hit);

/* Physics: every solid triangle (terrain and static instances, two-sided, world space) touching the box [mn, mx].
 * Writes up to `max`; returns how many it wrote (== max: there may be more). */
typedef struct OskColTri {
    f32 v[3][3];
    u32 owner;          /* OSK_COL_OWNER_NONE for terrain */
    const OskColShape *shape; /* NULL for terrain */
    u32 tri;            /* OSK_COL_TRI_NONE for terrain */
} OskColTri;
u32 osk_collision_gather(const OskCollisionWorld *w, const f32 mn[3], const f32 mx[3], OskColTri *out, u32 max);

/* Vertical capsule positioned by its lowest point ("feet"). height >= 2*radius. */
typedef struct OskCapsule {
    f32 radius, height;
} OskCapsule;

typedef struct OskSweepHit {
    f32 t;             /* fraction of motion travelled before contact, 0..1 */
    f32 normal[3];     /* contact normal, from the surface to the capsule */
    f32 face_normal[3];/* triangle normal, same side as normal */
    f32 point[3];      /* contact point on the triangle */
    u32 owner;
    u8 terrain;
    const OskColShape *shape; /* as OskRayHit: hit part + triangle (NULL / OSK_COL_TRI_NONE for terrain) */
    u32 tri;
} OskSweepHit;

/* Continuous sweep (conservative advancement): cannot tunnel at any speed. Stops `skin` short. */
int osk_collision_sweep_capsule(const OskCollisionWorld *w, const OskCapsule *cap, const f32 feet[3],
                                const f32 motion[3], f32 skin, OskSweepHit *hit);
/* Downward sweep from `feet`. */
int osk_collision_ground_probe(const OskCollisionWorld *w, const OskCapsule *cap, const f32 feet[3],
                               f32 max_dist, f32 skin, OskSweepHit *hit);
/* Push an overlapping capsule out. Returns number of corrections applied. */
int osk_collision_depenetrate(const OskCollisionWorld *w, const OskCapsule *cap, f32 feet[3], f32 skin);

typedef struct OskSlideResult {
    u8 hit_wall;    /* contact with a non-walkable, non-ceiling surface */
    u8 hit_ground;  /* contact with a walkable surface */
    u8 hit_ceiling;
    f32 ground_normal[3];
} OskSlideResult;

/* Move with sliding. walk_cos = cos(max slope). If steep_as_wall, non-walkable contacts only
 * deflect horizontally, so horizontal motion can never climb them. */
void osk_collision_move_slide(const OskCollisionWorld *w, const OskCapsule *cap, f32 feet[3],
                              const f32 motion[3], f32 skin, f32 walk_cos, int steep_as_wall,
                              OskSlideResult *out);

/* Lightweight AABB overlap test for bhkTrapListener trigger volumes (tripwires, pressure plates, swinging traps). */
int osk_collision_capsule_overlaps_aabb(const f32 feet[3], f32 radius, f32 height,
                                        const f32 box_center[3], const f32 box_half[3]);

#endif
