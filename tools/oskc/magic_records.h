// Magic records (SPEL, MGEF, ENCH, SHOU, WOOP, PROJ, LIGH, ARTO, EXPL) -> OSKR tables (shared/include/osk/records_magic.h).
// Owner: M1. Called from rec::convert_records, which owns the string pools and the validation counters (QuestSink).
#pragma once

#include "quest_records.h"

namespace osk {
namespace rec {

struct MagicStats {
    int spel = 0, mgef = 0, ench = 0, shou = 0, woop = 0, proj = 0, ligh = 0, arto = 0, expl = 0, ipds = 0;
    int cost_checked = 0, cost_match = 0;   // auto-calculated spells whose stored SPIT cost the formula reproduces (+-1)
};

// Spell base cost from its effects (docs/magic/README.md): sum over effects of
//   MGEF base cost * max(magnitude, 1)^1.1 * max(duration / 10, 1)^1.1  (concentration: duration ignored = per second)
// The same formula lives in engine/magic (osk_magic_effect_cost); the converter report counts agreement with SPIT.
double magic_effect_cost(double base_cost, double magnitude, double duration, bool concentration);

// Appends the nine tables and a report section.
void convert_magic_tables(const esm::LoadOrder &lo, QuestSink &sink, std::vector<world::Payload> &out,
                          std::map<std::string, int> &counts, std::string &report, MagicStats *stats = nullptr);

}  // namespace rec
}  // namespace osk
