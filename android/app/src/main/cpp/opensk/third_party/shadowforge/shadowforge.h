/*
 * ShadowForge — tile-resident proxy shadow volumes for tile-based GPUs.
 *
 * Public C API (C99, no allocation after sf_create, no global state, thread-compatible).
 *
 * Integration in one sentence: register shadow-casting proxies (capsules, spheres, convex point
 * sets), give the library lights, receivers and the camera each frame, call sf_build(), and draw
 * the returned stencil-only volume batches plus one resolve quad *inside your main render pass*,
 * after opaque geometry, with your main fragment shader writing the direct-light fraction to alpha.
 *
 * The library itself never touches a GPU API. Backends (Source/backends/gxm, Source/backends/gles2)
 * translate sf_drawlist into API calls; an engine may also consume sf_drawlist directly.
 */
#ifndef SHADOWFORGE_H
#define SHADOWFORGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SF_VERSION_MAJOR 0
#define SF_VERSION_MINOR 3

typedef struct sf_context sf_context;
typedef int32_t sf_caster;   /* handle; < 0 = invalid */

/* ------------------------------------------------------------------ quality / configuration */

typedef enum sf_quality_preset {
    SF_QUALITY_VITA_LOW = 0,   /* hard, nseg 3 capsule loops, 1 sample, aggressive clamping */
    SF_QUALITY_VITA     = 1,   /* hard, nseg 4, 1 sample (default for PS Vita) */
    SF_QUALITY_MOBILE   = 2,   /* nseg 6, 1 sample + penumbra bracket (2 volume sets) */
    SF_QUALITY_HIGH     = 3    /* nseg 8, 4 nested penumbra layers (5-level soft), modern TBDR */
} sf_quality_preset;

typedef struct sf_config {
    int max_casters;           /* capacity of the caster table */
    int max_proxies;           /* total proxies over all casters */
    int max_hull_points;       /* total SF_PROXY_HULL points over all proxies (0 = 26 * max_proxies) */
    int max_lights;            /* lights that cast proxy shadows */
    int max_vertices;          /* draw-list vertex capacity per frame (uint16 indices => <= 65535 per batch) */
    int max_indices;           /* draw-list index capacity per frame */
    int max_batches;
    /* quality knobs (filled by sf_config_preset, may be edited) */
    int capsule_segments;      /* loop vertices per capsule half-circle (>= 2) */
    int hull_max_loop;         /* max silhouette loop vertices for convex point-set proxies */
    int light_samples;         /* 1 = hard; >1 = jittered area-light samples (soft, K x cost) */
    int penumbra_bracket;      /* nested penumbra layers (hard light sample, K = 1): 0 = off, 1 = 2 layers,
                                  N >= 2 = N layers (N + 1 levels; layers do not ghost like jitter) */
    float default_max_extrusion; /* metres, used when no receiver clamps the volume */
    float clamp_margin;        /* metres beyond the receiver bound */
    float near_margin;         /* metres; z-fail is used when the near-plane rectangle is this close to a prism */
    float min_screen_size;     /* proxies whose shadow is smaller than this (pixels) are culled */
    /* Multi-core build (optional). Prism stencil counting is order-independent, so casters are split
     * into `workers` contiguous ranges built concurrently and concatenated. parallel_for must run
     * fn(arg, 0..count-1) (in any order, on any threads) and return when all calls have finished. */
    int workers;
    void (*parallel_for)(void *user, int count, void (*fn)(void *arg, int index), void *arg);
    void *parallel_user;
    int skip_hidden_caps;      /* z-pass: omit near caps of SF_PROXY_INSIDE proxies and far caps lying under receiver planes */
    int static_resident;       /* 1 = prisms of SF_CASTER_STATIC casters are built once into a resident
                                  static draw list and rebuilt only when the light moves more than
                                  static_cache_angle or a static caster / receiver changes */
    int max_static_vertices, max_static_indices;   /* 0 = sized from max_proxies, sets and loop size */
    int static_cache_entries;  /* deprecated, ignored (superseded by static_resident) */
    float static_cache_angle;  /* radians the light may move before the resident static prisms are rebuilt */
} sf_config;

void sf_config_preset(sf_config *cfg, sf_quality_preset preset);

/* ------------------------------------------------------------------ casters & proxies */

typedef enum sf_proxy_type {
    SF_PROXY_SPHERE  = 0,      /* a = centre, radius */
    SF_PROXY_CAPSULE = 1,      /* segment a-b, radius */
    SF_PROXY_HULL    = 2,      /* convex point set (object space), e.g. k-DOP extremes */
    SF_PROXY_BOX     = 3       /* oriented box: a = centre, b = half extents (object axes); fastest path */
} sf_proxy_type;

typedef struct sf_proxy_desc {
    sf_proxy_type type;
    float a[3], b[3];
    float radius;
    const float *points;       /* SF_PROXY_HULL: xyz triples (copied at creation) */
    int num_points;            /* <= 64 */
    uint32_t flags;            /* SF_PROXY_INSIDE: the proxy lies inside the visible caster surface
                                  (inscribed capsule, hull of a convex mesh) => z-pass may skip its near cap */
} sf_proxy_desc;

enum { SF_PROXY_INSIDE = 1u << 0 };

enum {
    SF_CASTER_STATIC  = 1u << 0,   /* transform never changes: loops are cached per light direction */
    SF_CASTER_HIDDEN  = 1u << 1    /* temporarily disabled */
};

sf_caster sf_caster_create(sf_context *ctx, const sf_proxy_desc *proxies, int num_proxies, uint32_t flags);
void sf_caster_destroy(sf_context *ctx, sf_caster c);
/* object -> world, column-major 4x4 (OpenGL / GXM convention). Uniform scale only. */
void sf_caster_set_transform(sf_context *ctx, sf_caster c, const float m[16]);
/* Directly set a proxy in WORLD space (e.g. capsules driven by skeleton bones; avoids skinning). */
void sf_caster_set_world_capsule(sf_context *ctx, sf_caster c, int proxy, const float a[3], const float b[3], float radius);
void sf_caster_set_flags(sf_context *ctx, sf_caster c, uint32_t flags);
/* Force a rebuild of the resident static prisms (e.g. after changing receivers). */
void sf_invalidate_static(sf_context *ctx);

/* Proxy fitting helpers (offline or at load time). */
/* Fit one capsule to a point cloud. inscribed=1 keeps the capsule inside the points' convex hull
 * (thin shadows, no self-shadow artefacts); inscribed=0 bounds all points (conservative). */
void sf_fit_capsule(const float *xyz, int n, int inscribed, sf_proxy_desc *out);
/* Reduce a point cloud to <= max_out extreme points (26-direction k-DOP support points). */
int sf_fit_hull_points(const float *xyz, int n, float *out_xyz, int max_out);

/* ------------------------------------------------------------------ lights */

typedef enum sf_light_type { SF_LIGHT_DIRECTIONAL = 0, SF_LIGHT_POINT = 1, SF_LIGHT_SPOT = 2 } sf_light_type;

typedef struct sf_light {
    sf_light_type type;
    float direction[3];        /* directional/spot: direction the light travels (normalised by the library) */
    float position[3];         /* point/spot */
    float size;                /* directional: angular radius (rad); point/spot: emitter radius (m) */
    float range;               /* point/spot: influence radius (m) */
    float spot_cos_outer;      /* spot: cosine of the outer cone half-angle */
    int stencil_bits;          /* resolve uses (1 << stencil_bits) - 1 as the stencil mask; default 4 */
} sf_light;

/* ------------------------------------------------------------------ receivers (extrusion clamping) */

/* A receiver plane: points x with dot(n, x) + d < 0 are "below / behind" every receiver; volumes
 * are clamped just past the first such plane along their extrusion direction. */
typedef struct sf_plane { float n[3]; float d; } sf_plane;

/* Coarse minimum-height grid of static receivers (terrain): cell (i,j) covers
 * [origin_x + i*cell, +cell) x [origin_z + j*cell, +cell); value = minimum receiver height. */
typedef struct sf_heightgrid {
    const float *min_height;   /* nx * nz floats, row-major in z */
    int nx, nz;
    float origin_x, origin_z, cell;
} sf_heightgrid;

void sf_set_receiver_planes(sf_context *ctx, const sf_plane *planes, int n);   /* invalidates static prisms */
void sf_set_receiver_heightgrid(sf_context *ctx, const sf_heightgrid *grid); /* NULL clears; data not copied */

/* ------------------------------------------------------------------ view & output */

typedef struct sf_view {
    float view_proj[16];       /* column-major, maps world -> clip (GL conventions, z in [-w, w]) */
    float eye[3];
    float near_corners[4][3];  /* world-space near-plane rectangle (used for z-pass/z-fail choice) */
    int viewport_w, viewport_h;
} sf_view;

typedef enum sf_stencil_mode {
    SF_ZPASS = 0,              /* two-sided: front INCR_WRAP / back DECR_WRAP on depth PASS */
    SF_ZFAIL = 1               /* two-sided: back INCR_WRAP / front DECR_WRAP on depth FAIL */
} sf_stencil_mode;

typedef struct sf_batch {
    uint32_t first_index;      /* into sf_drawlist.indices */
    uint32_t index_count;      /* triangle list */
    uint32_t base_vertex;      /* indices are relative to this vertex */
    sf_stencil_mode mode;
    int light;                 /* light slot */
    int sample;                /* light sample (0..K-1), or K for the penumbra-bracket set */
} sf_batch;

typedef struct sf_resolve {
    int light;
    int levels;                /* 1 = binary (stencil != 0); >1 = count levels 1..levels */
    uint8_t stencil_mask;
    int rect[4];               /* x0, y0, x1, y1 (pixels, inclusive-exclusive) bounding every volume of the light */
} sf_resolve;

typedef struct sf_stats {
    int casters, proxies_drawn, proxies_culled, proxies_zfail;
    int vertices, triangles, batches;
    int cache_hits, cache_misses;  /* static_resident: 1 hit / 1 miss (rebuild) per frame */
    int static_triangles;
    int static_overflow;           /* 1 = static list did not fit: static casters were emitted dynamically */
    int capacity_overflow;         /* 1 = some prisms were dropped (raise max_vertices / max_indices) */
} sf_stats;

typedef struct sf_drawlist {
    const float *vertices;     /* xyz world-space, 3 floats per vertex */
    const uint16_t *indices;
    const sf_batch *batches;
    int num_vertices, num_indices, num_batches;
    const sf_resolve *resolves;
    int num_resolves;
    /* Resident static prisms (cfg.static_resident). static_vertices/indices change only when
     * static_generation changes: re-upload them to a persistent GPU buffer then. static_batches are
     * per-frame draw RANGES over those buffers (SF_ZPASS); static prisms that come close to the
     * camera are excluded from the ranges and re-emitted closed into the dynamic z-fail batches. */
    const float *static_vertices;
    const uint16_t *static_indices;
    const sf_batch *static_batches;
    int num_static_vertices, num_static_indices, num_static_batches;
    uint32_t static_generation;
    sf_stats stats;
} sf_drawlist;

/* ------------------------------------------------------------------ context */

typedef struct sf_allocator {
    void *(*alloc)(void *user, size_t size, size_t align);
    void (*free)(void *user, void *ptr);
    void *user;
} sf_allocator;

sf_context *sf_create(const sf_config *cfg, const sf_allocator *alloc /* NULL = malloc */);
void sf_destroy(sf_context *ctx);

int sf_set_light(sf_context *ctx, int slot, const sf_light *light); /* slot < max_lights */
void sf_clear_light(sf_context *ctx, int slot);

/* Build this frame's volumes. Pointers in the returned list stay valid until the next sf_build. */
const sf_drawlist *sf_build(sf_context *ctx, const sf_view *view);

/* Helper: fill sf_view from view-projection matrix, eye and the inverse view-projection. */
void sf_view_from_matrices(sf_view *v, const float view_proj[16], const float inv_view_proj[16], int w, int h);

/* ------------------------------------------------------------------ shading contract
 *
 * Main-pass fragment shaders write, for the light whose shadows are resolved:
 *     alpha = shadowed_part / total     (luminance of the light's direct contribution / final colour)
 * The binary resolve blends   dst.rgb = dst.rgb * (1 - dst.alpha)   on pixels with stencil != 0
 * (fixed-function: src factor ZERO, dst factor ONE_MINUS_DST_ALPHA). Multi-level resolves use
 * programmable blending (Vita FRAGCOLOR, GLES EXT_shader_framebuffer_fetch) or the fallback:
 * dst * (1 - alpha * level / levels) with a constant-colour blend per level.
 * See Documentation/INTEGRATION.md.
 */

#ifdef __cplusplus
}
#endif
#endif /* SHADOWFORGE_H */
