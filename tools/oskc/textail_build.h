// OSTT texture mip-tail sidecar builder (T-S1, osk/textail.h). Consumes already-converted OSKT texture paks.
#pragma once

#include <osk/textail.h>

#include <string>
#include <vector>

namespace oska {

struct TexTailReport {
    u32 textures = 0;      // OSKT entries seen (after duplicate removal)
    u32 tails = 0;         // entries written
    u32 complete = 0;      // tails that are the whole texture (first_mip == 0)
    u32 skipped_cube = 0;  // cube maps (not supported)
    u32 skipped_lod = 0;   // OSK_TEXCLASS_LOD (atlases: tails would show wrong colours / no cutouts)
    u32 skipped_big = 0;   // no level fits max_dim (e.g. NPOT linear single level)
    u32 skipped_bad = 0;   // malformed payloads
    u32 duplicates = 0;    // keys already taken from an earlier pak
    u32 chain_ok = 0;      // entries allowing progressive (partial chain) reads
    u64 tail_bytes = 0;
};

// Builds the OSTT payload. `paks` in priority order: on duplicate keys the first pak wins (pass them newest-mounted
// first, matching the runtime's osk_assets_find order). Returns false on IO errors (err set).
bool build_tex_tails(const std::vector<std::string> &paks, u32 max_dim, std::vector<u8> &out, TexTailReport *rep,
                     std::string *err);

}  // namespace oska
