/* Double-buffered frame allocator. Memory returned during frame N stays valid until the second
 * osk_frame_next() after it (i.e. through frame N+1, while the GPU consumes frame N).
 * osk_frame_alloc is lock free and may be called from jobs; osk_frame_next is main-thread only and
 * must not run while jobs that allocate are in flight. */
#ifndef OSK_CORE_FRAME_H
#define OSK_CORE_FRAME_H

#include <osk/types.h>

/* Splits `mem` into two halves. */
void osk_frame_init(void *mem, size_t size);
void osk_frame_shutdown(void);
/* `align` is a power of two (0 means 16). Returns NULL when the frame buffer is full. */
void *osk_frame_alloc(size_t size, size_t align);
/* Swaps buffers and resets the new current one. */
void osk_frame_next(void);

/* T-RT: a render thread may still be reading the last draw list (and what it points to) while the game thread builds the
 * next one. osk_render_sync waits for it; call it before freeing or rewriting anything a draw list refers to by pointer.
 * No-op (NULL hook) without a render thread. */
extern void (*g_osk_render_sync)(void);
static inline void osk_render_sync(void) { if (g_osk_render_sync) g_osk_render_sync(); }
/* Non-zero while the render thread is actively submitting a kicked frame (between kick and sync).
 * Always 0 without a render thread. Used to defer GPU alloc/create/destroy until the idle window. */
extern int (*g_osk_render_busy)(void);
static inline int osk_render_busy(void) { return g_osk_render_busy && g_osk_render_busy(); }

size_t osk_frame_capacity(void); /* bytes per frame */
size_t osk_frame_used(void);     /* current frame */
size_t osk_frame_peak(void);     /* high-water mark of any frame */
u32 osk_frame_failures(void);    /* allocations refused since init */

#endif
