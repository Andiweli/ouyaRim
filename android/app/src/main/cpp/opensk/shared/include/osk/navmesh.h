/* Navigation meshes + furniture markers per cell (navmesh.osk), contract proposal v1 (owner Agent F5, 2026-12-08).
 * C11 + C++17 compatible, little-endian, used in place after one read (offsets from the payload start, no pointers).
 *
 * One payload per cell that has a navmesh (NAVM) or furniture (FURN refs with markers), pak entry type
 * OSK_ASSET_RECORDS:
 *   key = osk_nav_cell_key(world, cell):  exterior  world = WRLD form id, cell = osk_rec_grid_key(gx, gy)
 *                                         interior  world = 0,            cell = CELL form id
 * Every NAVM of the cell is merged into one triangle soup. Triangle neighbours inside the payload (same NAVM, or two
 * NAVMs of the same cell joined by an edge link) are plain indices; edges that lead into another cell are external
 * links (OskNavLink) whose target is already resolved offline to (target cell payload, payload-local triangle).
 *
 * Payload:
 *   OskNavHeader (128 B)
 *   OskNavMeshInfo[mesh_count]   source NAVM form ids and their triangle / vertex ranges
 *   f32 verts[vert_count][3]     world space (exteriors and interiors alike)
 *   OskNavTri[tri_count]         20 B
 *   OskNavLink[link_count]       external edges (other cells)
 *   OskNavDoor[door_count]       door triangles (NVNM door list: triangle in front of a teleport door)
 *   OskNavFurn[furn_count]       furniture references of the cell
 *   OskNavMarker[marker_count]   their markers (world position + heading), grouped per furniture
 *   u32 grid_cells[grid_w*grid_h + 1]   triangle buckets: start index into grid_tris (prefix sums)
 *   u32 grid_tris[grid_tri_count]       triangles overlapping each bucket (XY bounds)
 *
 * Headings use the actor convention: facing = (sin h, cos h) (world +Y at h = 0), same as REFR rot z.
 * Cross-cell connectivity comes from NVNM edge links (they name the neighbouring NAVM + triangle); NAVI (navmesh
 * info map) is read by the converter only to report islands / doors (it carries no geometry). Teleport doors between
 * locations are the 'ADOR' links of osk/packages.h; OskNavDoor ties them to the triangle in front of each door.
 */
#ifndef OSK_NAVMESH_FORMAT_H
#define OSK_NAVMESH_FORMAT_H

#include <osk/types.h>
#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/le_begin.h>

#define OSK_NAV_MAGIC OSK_FOURCC('O', 'S', 'K', 'N')
#define OSK_NAV_VERSION 1
#define OSK_NAV_KIND_CELL OSK_FOURCC('N', 'A', 'V', 'C')
#define OSK_NAV_NONE 0xFFFFFFFFu

static inline u64 osk_nav_cell_key(u32 world, u32 cell) {
    return osk_synth_key(OSK_ASSET_RECORDS, OSK_NAV_KIND_CELL, world, cell);
}

/* Triangle flags: Skyrim NVNM triangle flags as stored (low bits) */
enum {
    OSK_NAVT_EDGE_LINK0 = 1u << 0,   /* (source data) edge 0-1 was an edge link */
    OSK_NAVT_EDGE_LINK1 = 1u << 1,
    OSK_NAVT_EDGE_LINK2 = 1u << 2,
    OSK_NAVT_PREFERRED = 1u << 6,    /* preferred pathing (roads, floors): A* cost x0.8 */
    OSK_NAVT_WATER = 1u << 9,        /* water: A* cost x3 */
    OSK_NAVT_DOOR = 1u << 10         /* in front of a door */
};

typedef struct OskNavHeader {
    u32 magic;              /* OSK_NAV_MAGIC */
    u16 version;            /* OSK_NAV_VERSION */
    u16 flags;              /* reserved, 0 */
    u32 world;              /* WRLD form id, 0 = interior */
    u32 cell;               /* interior CELL form id, exterior osk_rec_grid_key(gx, gy) */
    s16 grid_x, grid_y;     /* exterior grid (0 for interiors) */
    u32 mesh_count, vert_count, tri_count, link_count, door_count, furn_count, marker_count;
    u32 meshes_offset, verts_offset, tris_offset, links_offset, doors_offset, furn_offset, markers_offset;
    u32 grid_offset;        /* u32[grid_w * grid_h + 1] */
    u32 grid_tris_offset;   /* u32[grid_tri_count] */
    u32 grid_tri_count;
    u16 grid_w, grid_h;
    f32 grid_cell;          /* bucket size (units) */
    f32 bmin[3], bmax[3];   /* bounds of the vertices (grid origin = bmin xy) */
    u32 reserved[2];
} OskNavHeader;             /* 128 B */

typedef struct OskNavMeshInfo {
    u32 navm_form;          /* NAVM form id */
    u32 first_tri, tri_count;
    u32 first_vert, vert_count;
    u32 flags;              /* reserved */
} OskNavMeshInfo;           /* 24 B */

typedef struct OskNavTri {
    u16 v[3];               /* payload-local vertex indices (counter-clockwise seen from +Z) */
    u16 flags;              /* OSK_NAVT_* */
    s32 n[3];               /* neighbour across edge i (v[i] -> v[(i+1)%3]): >= 0 payload triangle, -1 none,
                               <= -2 external link index (-2 - n) */
} OskNavTri;                /* 20 B */

typedef struct OskNavLink {
    u32 target_world;       /* key of the target cell payload (osk_nav_cell_key(target_world, target_cell)) */
    u32 target_cell;
    u32 target_tri;         /* triangle index in the target payload (OSK_NAV_NONE: target NAVM not converted) */
    u32 target_navm;        /* NAVM form id of the target (diagnostics) */
    u32 src_tri;
    u8 src_edge;            /* 0..2 */
    u8 type;                /* NVNM edge link type as stored */
    u16 pad;
} OskNavLink;               /* 24 B */

typedef struct OskNavDoor {
    u32 door_ref;           /* teleport door REFR form id (the 'ADOR' key) */
    u32 tri;                /* payload triangle in front of the door */
} OskNavDoor;               /* 8 B */

/* Furniture kinds (classified offline from the FURN editor id, model path, keywords and marker types). */
enum {
    OSK_FURN_OTHER = 0,
    OSK_FURN_CHAIR = 1,     /* chairs, stools, thrones: sit */
    OSK_FURN_BENCH = 2,     /* benches: sit (several markers) */
    OSK_FURN_BED = 3,       /* beds: sleep (side entry) */
    OSK_FURN_BEDROLL = 4,   /* bedrolls / hay piles: sleep (front entry) */
    OSK_FURN_LEAN = 5,      /* lean on a wall / rail / table */
    OSK_FURN_FORGE = 6,
    OSK_FURN_ANVIL = 7,
    OSK_FURN_GRINDSTONE = 8,
    OSK_FURN_CHOP = 9,      /* woodchopping block */
    OSK_FURN_TANNING = 10,
    OSK_FURN_COOK = 11,     /* cooking pot / spit */
    OSK_FURN_ALCHEMY = 12,
    OSK_FURN_ENCHANT = 13,
    OSK_FURN_WORKBENCH = 14,/* smithing workbench / smelter: stand-work */
    OSK_FURN_MARKER = 15,   /* no furniture: an idle marker (IDLM), where people sweep, warm their hands, look about ... */
    OSK_FURN_KIND_COUNT
};

/* Marker animation types (BSFurnitureMarkerNode) and entry point bits. */
enum { OSK_FURN_MARK_SIT = 1, OSK_FURN_MARK_SLEEP = 2, OSK_FURN_MARK_LEAN = 4 };
enum { OSK_FURN_ENTRY_FRONT = 1, OSK_FURN_ENTRY_BEHIND = 2, OSK_FURN_ENTRY_RIGHT = 4, OSK_FURN_ENTRY_LEFT = 8,
       OSK_FURN_ENTRY_UP = 16 };

enum {
    OSK_FURNF_DISABLED = 1u << 0,   /* initially disabled ref */
    OSK_FURNF_OWNED = 1u << 1,      /* XOWN / cell owner set (beds: NPC sleep there by ownership in the game) */
    OSK_FURNF_NIF_MARKERS = 1u << 2, /* markers read from the NIF (else synthesised from the ref position) */
    OSK_FURNF_NO_SANDBOX = 1u << 3  /* FURN FNAM / IDLM IDLF "ignored by sandbox", or the reference's XIS2: only who is sent there uses it */
};

typedef struct OskNavFurn {
    u32 ref;                /* REFR form id */
    u32 base;               /* FURN (OSK_FURN_MARKER: IDLM) form id */
    f32 pos[3];
    f32 heading;            /* REFR rot z (actor convention) */
    u16 marker_first;       /* index into the marker array */
    u8 marker_count;
    u8 kind;                /* OSK_FURN_* */
    u32 owner;              /* XOWN form (NPC_ or FACT), 0 = none */
    u16 flags;              /* OSK_FURNF_* */
    u16 pad;
} OskNavFurn;               /* 36 B */

typedef struct OskNavMarker {
    f32 pos[3];             /* world position of the sitting / lying root */
    f32 heading;            /* world heading of the actor using the marker */
    u16 type;               /* OSK_FURN_MARK_* (0 = work / stand marker) */
    u16 entry;              /* OSK_FURN_ENTRY_* bits allowed */
    u32 tri;                /* nearest payload triangle (OSK_NAV_NONE) */
} OskNavMarker;             /* 24 B */

/* The way between cells, one payload per exterior worldspace (navroute.osk, key osk_nav_route_key(world)): a node per
 * walkable piece of a cell, on its road when it has one, linked to the pieces next to it.
 *   OskNavRouteHeader, OskNavRouteNode[node_count], OskNavRouteLink[link_count] (grouped per node) */
#define OSK_NAV_ROUTE_MAGIC OSK_FOURCC('O', 'S', 'K', 'W')
#define OSK_NAV_KIND_ROUTE OSK_FOURCC('N', 'A', 'V', 'R')
static inline u64 osk_nav_route_key(u32 world) { return osk_synth_key(OSK_ASSET_RECORDS, OSK_NAV_KIND_ROUTE, world, 0); }
typedef struct OskNavRouteHeader { u32 magic, world, node_count, link_count; } OskNavRouteHeader;
typedef struct OskNavRouteNode {
    f32 pos[3];             /* on the navmesh */
    u32 link_first;
    u16 link_count, pad;
} OskNavRouteNode;          /* 20 B */
typedef struct OskNavRouteLink {
    u16 node;
    u16 cost;               /* A* cost, units of 8 */
} OskNavRouteLink;          /* 4 B */

#if defined(__cplusplus)
static_assert(sizeof(OskNavHeader) == 128, "OskNavHeader");
static_assert(sizeof(OskNavMeshInfo) == 24, "OskNavMeshInfo");
static_assert(sizeof(OskNavTri) == 20, "OskNavTri");
static_assert(sizeof(OskNavLink) == 24, "OskNavLink");
static_assert(sizeof(OskNavDoor) == 8, "OskNavDoor");
static_assert(sizeof(OskNavFurn) == 36, "OskNavFurn");
static_assert(sizeof(OskNavMarker) == 24, "OskNavMarker");
#else
OSK_STATIC_ASSERT(sizeof(OskNavHeader) == 128, "OskNavHeader");
OSK_STATIC_ASSERT(sizeof(OskNavMeshInfo) == 24, "OskNavMeshInfo");
OSK_STATIC_ASSERT(sizeof(OskNavTri) == 20, "OskNavTri");
OSK_STATIC_ASSERT(sizeof(OskNavLink) == 24, "OskNavLink");
OSK_STATIC_ASSERT(sizeof(OskNavDoor) == 8, "OskNavDoor");
OSK_STATIC_ASSERT(sizeof(OskNavFurn) == 36, "OskNavFurn");
OSK_STATIC_ASSERT(sizeof(OskNavMarker) == 24, "OskNavMarker");
#endif

#include <osk/le_end.h>

#endif
