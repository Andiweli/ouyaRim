// Validates the bench test pak (bench/gxm/gen_test_pak.cpp) against the v1 contracts the renderer checks.
#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/pak.h>
#include <osk/texture.h>
#include <osk/world.h>

#include <cstdio>
#include <cstring>
#include <vector>

#include "gfx/gfx_texlayout.h"

static int fails;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    FILE *f = std::fopen(argv[1], "rb");
    if (!f) { std::printf("cannot open %s\n", argv[1]); return 1; }
    std::fseek(f, 0, SEEK_END);
    std::vector<u8> d((size_t)std::ftell(f));
    std::fseek(f, 0, SEEK_SET);
    if (std::fread(d.data(), 1, d.size(), f) != d.size()) return 1;
    std::fclose(f);
    OskPakHeader h;
    std::memcpy(&h, d.data(), sizeof h);
    CHECK(h.magic == OSK_PAK_MAGIC && h.version == OSK_PAK_VERSION && h.entry_count > 0);
    const OskPakEntry *e = (const OskPakEntry *)(d.data() + h.toc_offset);
    u32 meshes = 0, textures = 0, terrains = 0;
    for (u32 i = 0; i < h.entry_count; i++) {
        if (i) CHECK(e[i - 1].key < e[i].key);
        CHECK(e[i].offset % OSK_PAK_DATA_ALIGN == 0 && e[i].offset + e[i].size <= d.size());
        const u8 *p = d.data() + e[i].offset;
        if (e[i].type == OSK_ASSET_MESH) {
            meshes++;
            const OskMeshHeader *m = (const OskMeshHeader *)p;
            CHECK(m->magic == OSK_MESH_MAGIC && m->vertex_stride == osk_vertex_stride(m->vertex_format));
            CHECK(m->vertex_offset % 16 == 0 && m->index_offset % 16 == 0 && m->submesh_offset % 16 == 0);
            CHECK(m->index_offset + m->index_count * 2 <= e[i].size);
            const u16 *idx = (const u16 *)(p + m->index_offset);
            const OskSubmesh *sm = (const OskSubmesh *)(p + m->submesh_offset);
            for (u32 s = 0; s < m->submesh_count; s++)
                for (u32 k = 0; k < sm[s].index_count; k++) CHECK(idx[sm[s].index_first + k] < sm[s].vertex_count);
        } else if (e[i].type == OSK_ASSET_TEXTURE) {
            textures++;
            const OskTextureHeader *t = (const OskTextureHeader *)p;
            CHECK(t->magic == OSK_TEXTURE_MAGIC && t->data_offset % 128 == 0);
            CHECK(t->mip_count <= gfx_tl_max_mips(t->width, t->height));
            CHECK(t->data_size == gfx_tl_chain_size(t->format, t->width, t->height, t->mip_count));
            CHECK(t->data_offset + t->data_size <= e[i].size);
            for (u32 l = 0; l < t->mip_count; l++) CHECK(t->mip_offset[l] == gfx_tl_level_offset(t->format, t->width, t->height, l));
        } else if (e[i].type == OSK_ASSET_TERRAIN) {
            terrains++;
            const OskTerrainHeader *t = (const OskTerrainHeader *)p;
            CHECK(t->magic == OSK_TERRAIN_MAGIC && t->vertex_format == OSK_VF_TERRAIN);
            for (int q = 0; q < 4; q++) CHECK(t->quad[q].vertex_offset + 289 * 16 <= e[i].size);
        }
    }
    CHECK(meshes >= 10 && textures >= 7 && terrains == 1);
    if (fails) { std::printf("%d failures\n", fails); return 1; }
    std::printf("test_gfx_testpak: OK (%u meshes, %u textures, %u terrain)\n", meshes, textures, terrains);
    return 0;
}
