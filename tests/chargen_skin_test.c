/* Issue #16, the player's skin (engine/chargen/chargen.c, included here for build_skin; the test does not link
 * osk_chargen): the race's body texture goes on the bare skin of the mesh and leaves the underwear's own alone. It used to
 * go on both: the black ground of the Khajiit body texture was the "black spots". Synthetic mesh. */
#include "asset/pak.h"

const OskPakEntry *t_find(u64 key, OskPak **pak);
s64 t_read(const OskPak *pak, const OskPakEntry *e, u32 offset, void *dst, u32 size);
#define osk_assets_find t_find
#define osk_pak_read_sync t_read
#include "../engine/chargen/chargen.c"

#include "core_check.h"

static struct {
    OskMeshHeader h;
    OskMaterial mat[3];
    u8 vtx[2][3 * 32];
} s_mesh;
static OskPakEntry s_entry;

const OskPakEntry *t_find(u64 key, OskPak **pak) {
    (void)pak;
    return key == osk_path_key("meshes/body_1.nif") ? &s_entry : NULL;
}
s64 t_read(const OskPak *pak, const OskPakEntry *e, u32 offset, void *dst, u32 size) {
    (void)pak, (void)e;
    CHECK(offset == 0 && size == sizeof s_mesh);
    memcpy(dst, &s_mesh, size);
    return size;
}

int main(void) {
    s_entry.size = sizeof s_mesh;
    s_mesh.h.magic = OSK_MESH_MAGIC;
    s_mesh.h.vertex_format = OSK_VF_SKINNED;
    s_mesh.h.vertex_stride = 32;
    s_mesh.h.vertex_count = 3;
    s_mesh.h.material_count = 3;
    s_mesh.h.material_offset = (u32)offsetof(__typeof__(s_mesh), mat);
    s_mesh.h.vertex_offset = (u32)offsetof(__typeof__(s_mesh), vtx);
    const u64 human = osk_path_key("textures/malebody_1.dds"), human_n = osk_path_key("textures/malebody_1_msn.dds");
    const u64 cloth = osk_path_key("textures/maleunderwear_1.dds"), cloth_n = osk_path_key("textures/maleunderwear_1_n.dds");
    s_mesh.mat[0] = (OskMaterial){.diffuse_key = human, .normal_key = human_n, .env_mask_key = 5, .shader_class = OSK_SHADER_SKIN,
                                  .flags = OSK_MAT_MODEL_SPACE_NORMALS | OSK_MAT_SUBSURFACE};
    s_mesh.mat[1] = (OskMaterial){.diffuse_key = cloth, .normal_key = cloth_n, .env_mask_key = 6, .shader_class = OSK_SHADER_LIT_NM,
                                  .flags = OSK_MAT_MODEL_SPACE_NORMALS | OSK_MAT_SUBSURFACE};
    s_mesh.mat[2] = s_mesh.mat[0];
    s_mesh.mat[2].flags = 0; /* skin without the races' normal map: the colour alone */

    OskCgLook look;
    memset(&look, 0, sizeof look);
    look.v[OSK_CG_S_WEIGHT] = 100.f;
    SkinEnt e = {.slots = 4, .tex = {0xCA7D1FFull, 0xCA7A035ull, 0xCA75355ull}};
    u32 size = 0;
    u64 src = 0;
    u8 *m = (u8 *)build_skin(&look, "meshes/body_1.nif", &e, &size, &src);
    CHECK(m && size == sizeof s_mesh && src == osk_path_key("meshes/body_1.nif"));
    const OskMaterial *mat = (const OskMaterial *)(m + s_mesh.h.material_offset);
    CHECK(mat[0].diffuse_key == e.tex[0] && mat[0].normal_key == e.tex[1] && mat[0].env_mask_key == e.tex[2]);
    CHECK(!memcmp(&mat[1], &s_mesh.mat[1], sizeof mat[1])); /* the underwear keeps what it came with */
    CHECK(mat[2].diffuse_key == e.tex[0] && mat[2].normal_key == human_n && mat[2].env_mask_key == 5);
    free(m);
    CHECK(!build_skin(&look, "meshes/none_1.nif", &e, &size, &src) && size == 0);
    puts("chargen_skin_test: ok");
    return 0;
}
