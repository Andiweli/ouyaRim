/* Fidelity ledger and event trace: where the engine does something other than what Skyrim does.
 *
 * Ledger: every stub, missing hook, fallback and registered approximation calls osk_fid_note(category, name).
 * Counts are kept per (category, name) with the simulation time of the first and last hit; osk_fid_report() writes
 * them to the log as `fidelity: <category> <name> x<count> first <t> last <t>` lines (sorted by category). The app
 * reports at shutdown and when the stats block is written. A run that should be faithful (the MQ101 slice) can be
 * gated on the ledger: `osk_fid_count(cat, NULL)` is the total for a category.
 *
 * Categories in use:
 *   native.unbound     a script native with no binding (the VM's default ran)
 *   native.stub        bound to a generic no-op (p_ui and friends)
 *   native.nohook      a presentation native whose app hook is not installed
 *   fallback           a code path that stands in for missing data or a missing mechanism
 *   approx             a registered approximation (invented constant / heuristic), see OSK_APPROX
 *   budget             something not drawn / not run because a budget was full
 *
 * Trace: osk_trace() writes `TRACE <t> <kind> <text>` lines with the simulation time (seconds since the app
 * started stepping), for event-level comparison against a reference run (scripts/trace_diff.py). Trace lines are for
 * rare events only (stage changes, scene phases, lines, presentation calls); never per frame.
 *
 * Thread safety: the game thread only (quest, dialogue, app). Other threads must not call these. */
#ifndef OSK_CORE_FIDELITY_H
#define OSK_CORE_FIDELITY_H

#include <osk/types.h>
#include "core/log.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The app sets the simulation clock once per frame (seconds). */
void osk_fid_set_time(double seconds);
double osk_fid_time(void);

/* Counts one hit. Strings are copied (truncated at 63 chars). Cheap after the first hit of a key. */
void osk_fid_note(const char *category, const char *name);

/* Total hits: of one (category, name), or of a whole category when name is NULL. */
u32 osk_fid_count(const char *category, const char *name);

/* Number of distinct (category, name) keys. */
u32 osk_fid_keys(void);

/* Writes the ledger to the log. */
void osk_fid_report(void);

/* Clears the ledger (tests, new game). */
void osk_fid_reset(void);

/* Event trace (off with osk_trace_enable(0); on by default). */
void osk_trace_enable(int on);
void osk_trace(const char *kind, const char *fmt, ...) OSK_PRINTF_FMT(2, 3);

/* Registered approximation: a place where the engine uses an invented constant or heuristic instead of the game's
 * mechanism. Counted once per hit under "approx". Use a stable, greppable name ("headtrack.nearest_speaker"). */
#define OSK_APPROX(name) osk_fid_note("approx", (name))

#ifdef __cplusplus
}
#endif
#endif
