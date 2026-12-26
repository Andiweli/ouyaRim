/* Tagged memory budgets and counters. Thread safe (atomics). This is bookkeeping only: allocators
 * report here; nothing is allocated by this module. A budget of 0 means "no limit". */
#ifndef OSK_CORE_MEM_H
#define OSK_CORE_MEM_H

#include <osk/types.h>

typedef enum OskMemTag {
    OSK_MEM_CORE = 0,
    OSK_MEM_RENDER,
    OSK_MEM_GEOMETRY,
    OSK_MEM_TEXTURE,
    OSK_MEM_ANIM,
    OSK_MEM_AUDIO,
    OSK_MEM_WORLD,
    OSK_MEM_ACTORS,
    OSK_MEM_PHYSICS,
    OSK_MEM_SCRIPT,
    OSK_MEM_STREAM,
    OSK_MEM_TEMP,
    OSK_MEM_COUNT
} OskMemTag;

void osk_mem_set_budget(OskMemTag tag, size_t bytes);
/* Adds `delta` bytes (negative on free). Always records it; returns OSK_ERR_NOMEM (and logs once
 * per tag) if the tag is now over budget. */
OskResult osk_mem_track(OskMemTag tag, ptrdiff_t delta);
/* Records `bytes` only if the tag stays within budget; otherwise records nothing. */
OskResult osk_mem_try_reserve(OskMemTag tag, size_t bytes);
size_t osk_mem_used(OskMemTag tag);
size_t osk_mem_peak(OskMemTag tag);
size_t osk_mem_budget(OskMemTag tag);
size_t osk_mem_total_used(void);
const char *osk_mem_tag_name(OskMemTag tag);
/* Logs one line per tag with used / peak / budget. */
void osk_mem_report(void);
/* Zeroes counters, peaks and budgets (tests). */
void osk_mem_reset(void);

#endif
