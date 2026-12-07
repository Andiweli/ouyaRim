/* Real-content check: renders converted Skyrim meshes/textures (Agent B1's meshes.osk / textures.osk) through
 * the same OskGpuApi path. Enabled when ux0:data/opensk/bench_gxm/meshes.osk and textures.osk exist (the
 * runner symlinks them from the converted-data directory; nothing Bethesda-derived is ever bundled). */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/io/fcntl.h>

#include <osk/hash.h>
#include <osk/pak.h>

#include "real.h"

typedef struct Pak {
    SceUID fd;
    OskPakHeader h;
    OskPakEntry *toc;
} Pak;

static int pak_open2(Pak *p, const char *path) {
    memset(p, 0, sizeof *p);
    p->fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (p->fd < 0) return -1;
    if (sceIoRead(p->fd, &p->h, sizeof p->h) != sizeof p->h || p->h.magic != OSK_PAK_MAGIC) return -1;
    p->toc = (OskPakEntry *)malloc(p->h.entry_count * sizeof(OskPakEntry));
    if (!p->toc) return -1;
    sceIoLseek(p->fd, (SceOff)p->h.toc_offset, SCE_SEEK_SET);
    u32 bytes = p->h.entry_count * sizeof(OskPakEntry);
    return sceIoRead(p->fd, p->toc, bytes) == (int)bytes ? 0 : -1;
}

static const OskPakEntry *pak_find2(const Pak *p, u64 key) {
    u32 lo = 0, hi = p->h.entry_count;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (p->toc[mid].key < key) lo = mid + 1;
        else hi = mid;
    }
    return (lo < p->h.entry_count && p->toc[lo].key == key) ? &p->toc[lo] : NULL;
}

static int pak_read2(const Pak *p, const OskPakEntry *e, void *dst) {
    sceIoLseek(p->fd, (SceOff)e->offset, SCE_SEEK_SET);
    return sceIoRead(p->fd, dst, e->size) == (int)e->size ? 0 : -1;
}

#define MAX_TEX 128
static struct { u64 key; OskGpuTexture h; } s_tex[MAX_TEX];
static u32 s_ntex, s_tex_fail, s_tex_bytes;

static OskGpuTexture get_texture(const OskGpuApi *api, const Pak *tp, u64 key, BenchLog log) {
    if (!key) return 0;
    for (u32 i = 0; i < s_ntex; i++) if (s_tex[i].key == key) return s_tex[i].h;
    const OskPakEntry *e = pak_find2(tp, key);
    OskGpuTexture h = 0;
    if (e) {
        void *cookie;
        void *dst = api->texture_alloc(api->user, e->size, &cookie);
        if (dst && pak_read2(tp, e, dst) == 0) {
            h = api->texture_create(api->user, cookie, 0);
            if (!h) api->texture_alloc_cancel(api->user, cookie);
            else s_tex_bytes += e->size;
        }
    }
    if (!h) s_tex_fail++;
    if (s_ntex < MAX_TEX) { s_tex[s_ntex].key = key; s_tex[s_ntex++].h = h; }
    return h;
}

int bench_real_load(const OskGpuApi *api, const char *dir, const char *const *mesh_paths, u32 count, RealMesh *out,
                    BenchLog log) {
    char path[160];
    Pak mp, tp;
    snprintf(path, sizeof path, "%s/meshes.osk", dir);
    if (pak_open2(&mp, path) < 0) return 0;
    snprintf(path, sizeof path, "%s/textures.osk", dir);
    if (pak_open2(&tp, path) < 0) { log("real: textures.osk missing\n"); return 0; }
    log("real: meshes.osk %u entries, textures.osk %u entries\n", mp.h.entry_count, tp.h.entry_count);
    u32 loaded = 0;
    for (u32 i = 0; i < count; i++) {
        const OskPakEntry *e = pak_find2(&mp, osk_path_key(mesh_paths[i]));
        if (!e) { log("real: %s not in pak\n", mesh_paths[i]); continue; }
        void *cookie;
        u8 *dst = (u8 *)api->mesh_alloc(api->user, e->size, &cookie);
        if (!dst || pak_read2(&mp, e, dst) < 0) { log("real: alloc/read failed %s\n", mesh_paths[i]); continue; }
        const OskMeshHeader *h = (const OskMeshHeader *)dst;
        OskMaterialTextures mt[64];
        memset(mt, 0, sizeof mt);
        const OskMaterial *mat = (const OskMaterial *)(dst + h->material_offset);
        for (u32 m = 0; m < h->material_count && m < 64; m++) mt[m].diffuse = get_texture(api, &tp, mat[m].diffuse_key, log);
        RealMesh *r = &out[loaded];
        for (int k = 0; k < 3; k++) { r->bmin[k] = h->bounds_min[k]; r->bmax[k] = h->bounds_max[k]; }
        r->submeshes = h->submesh_count;
        u32 v = h->vertex_count, t = h->index_count / 3, fmt = h->vertex_format;
        r->mesh = api->mesh_create(api->user, cookie, mt);
        if (!r->mesh) { api->mesh_alloc_cancel(api->user, cookie); log("real: mesh_create failed %s\n", mesh_paths[i]); continue; }
        log("real: %s fmt %u, %u verts, %u tris, %u submeshes, %u B\n", mesh_paths[i], fmt, v, t, r->submeshes, e->size);
        loaded++;
    }
    log("real: %u/%u meshes, %u textures (%u failed/missing, %u KB)\n", loaded, count, s_ntex, s_tex_fail, s_tex_bytes >> 10);
    sceIoClose(mp.fd);
    sceIoClose(tp.fd);
    free(mp.toc);
    free(tp.toc);
    return (int)loaded;
}
