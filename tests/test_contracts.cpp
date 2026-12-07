// Contract sanity: format sizes, key normalisation, pak round trip.
#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/pak.h>
#include <osk/texture.h>
#include <osk/world.h>
#include "common/pak_writer.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

int main() {
    CHECK(osk_path_key("Data\\Meshes\\Foo\\Bar.NIF") == osk_path_key("meshes/foo/bar.nif"));
    CHECK(osk_path_key("\\meshes\\a.nif") == osk_path_key("meshes/a.nif"));
    CHECK(osk_path_key("meshes/a.nif") != osk_path_key("meshes/a.dds"));
    CHECK((osk_path_key("x") >> 63) == 0);
    CHECK((osk_synth_key(OSK_ASSET_CELL, 60, 1, 2) >> 63) == 1);
    CHECK(osk_synth_key(OSK_ASSET_CELL, 60, 1, 2) != osk_synth_key(OSK_ASSET_TERRAIN, 60, 1, 2));

    const char *path = "test_contracts.osk";
    {
        osk::PakWriter w;
        CHECK(w.open(path, 7));
        const char a[] = "hello", b[] = "world!";
        CHECK(w.add(osk_path_key("b"), OSK_ASSET_RAW, b, sizeof b, "b"));
        CHECK(w.add(osk_path_key("a"), OSK_ASSET_RAW, a, sizeof a, "a"));
        CHECK(!w.add(osk_path_key("a"), OSK_ASSET_RAW, a, sizeof a, "a"));
        CHECK(w.finish());
    }
    FILE *f = std::fopen(path, "rb");
    CHECK(f);
    OskPakHeader h;
    CHECK(std::fread(&h, sizeof h, 1, f) == 1);
    CHECK(h.magic == OSK_PAK_MAGIC && h.entry_count == 2 && h.build_id == 7);
    std::vector<OskPakEntry> e(h.entry_count);
    std::fseek(f, (long)h.toc_offset, SEEK_SET);
    CHECK(std::fread(e.data(), sizeof(OskPakEntry), e.size(), f) == e.size());
    CHECK(e[0].key < e[1].key);
    for (auto &x : e) CHECK(x.offset % OSK_PAK_DATA_ALIGN == 0);
    std::fclose(f);
    std::remove(path);
    std::puts("test_contracts: OK");
    return 0;
}
