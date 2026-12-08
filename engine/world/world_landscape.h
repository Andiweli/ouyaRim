/* engine/world internals for contract v1.4 landscape data (W2): tree LOD billboards (OSKB), cell water planes
 * (OSKQ water types) and XESP enable parents. Kept out of world.c so the cell/draw code there stays small; world.c
 * calls these hooks. Main thread only. */
#ifndef OSK_WORLD_LANDSCAPE_H
#define OSK_WORLD_LANDSCAPE_H

#include "world/cull.h"
#include "world/world.h"

/* ---- tree LOD + water (world_landscape.c) ---- */
OskResult wl_init(const OskWorldConfig *cfg);
void wl_shutdown(void);
/* hdr = the world index (NULL for interiors), lod_world = world whose LOD keys the entries use. */
void wl_open(const OskWorldHeader *hdr, const OskWorldLodEntry *lods, u32 world_form, int interior);
void wl_close(void);
void wl_update(const f32 cam[3], u32 frame);
/* Appends tree LOD and water draws (tree cells with ready full-detail refs are skipped). */
void wl_build_draws(const OskFrameView *v, const OskFrustum *fr, OskDrawList *out, OskWorldStats *st);

/* ---- enable parents + external ref state (world_enable.c) ---- */
OskResult we_init(u32 max_cells);
void we_shutdown(void);
void we_cell_event(u32 cell_id, const OskWorldCell *c, int ready, u32 payload_size);
void we_update(u32 frame);
/* Per cell id: hidden flag per OskCellRef index, NULL when nothing in the cell is hidden. */
const u8 *we_mask(u32 cell_id);
u32 we_hidden_count(void);
int we_has_state_fn(void); /* Q3: an external ref state source is installed (persistent disabled refs may appear) */

#endif
