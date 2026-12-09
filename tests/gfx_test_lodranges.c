/* Exhaustive visibility masks, empty cells and contiguous-run expansion (the HOST/Vita implementation). */
#include <osk/mesh_cells.h>
#include <assert.h>
#include <stdio.h>

int main(void) {
    for (u32 pattern = 0; pattern < 3; pattern++) {
        OskMeshCellRange cells;
        cells.offsets[0] = 33;
        for (u32 c = 0; c < 16; c++)
            cells.offsets[c + 1] = cells.offsets[c] + (pattern == 0 ? 3u : pattern == 1 ? (c % 3u) * 3u : 0u);
        for (u32 mask = 0; mask < 65536; mask++) {
            OskMeshLodRange runs[16];
            u32 skipped, n = osk_mesh_cell_runs(&cells, mask, runs, &skipped), expected = 0, got = 0;
            assert(n <= 8);
            for (u32 c = 0; c < 16; c++) {
                u32 count = cells.offsets[c + 1] - cells.offsets[c];
                if (mask & (1u << c)) expected += count / 3u;
                for (u32 i = cells.offsets[c]; i < cells.offsets[c + 1]; i++) {
                    u32 hits = 0;
                    for (u32 r = 0; r < n; r++) hits += i >= runs[r].index_first && i < runs[r].index_first + runs[r].index_count;
                    assert(hits == ((mask & (1u << c)) ? 0u : 1u));
                }
            }
            for (u32 r = 0; r < n; r++) {
                assert(runs[r].index_count && !(runs[r].index_count % 3u));
                if (r) assert(runs[r - 1].index_first + runs[r - 1].index_count < runs[r].index_first);
                got += runs[r].index_count / 3u;
            }
            assert(skipped == expected);
            assert(got + skipped == (cells.offsets[16] - cells.offsets[0]) / 3u);
        }
    }
    puts("test_gfx_lodranges OK: 196608 masks; covered triangles absent, all others exactly once");
    return 0;
}
