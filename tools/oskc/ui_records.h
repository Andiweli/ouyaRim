// What the menus need from the plugins (osk/records_ui.h): perks, skill trees, recipes, loading screens, messages, names,
// benches, vendors, locks, owners, harvests and item models. Tool: osk-uirec (main_uirec.cpp).
#pragma once

#include "bsa.h"
#include "esm_reader.h"
#include "strings_table.h"

#include <set>
#include <string>
#include <vector>

namespace osk {
namespace uirec {

struct TableOut {
    u32 type;
    size_t rows;
    std::vector<u8> bytes;
};

struct Result {
    std::vector<TableOut> tables;  // the string pool 'STRU' is the last one
    std::set<std::string> books, notes, screens;  // models of the open books / of the single sheets / of the loading screens
    std::set<std::string> models;          // models of the items and spells
    size_t model_count = 0, scabbards = 0;
    u32 no_model = 0, bad_cameras = 0;
};

// `bsa` gives the item models their inventory pose ('INVM'); with an empty set that table stays empty.
void build(const esm::LoadOrder &lo, const esm::StringTables *st, oska::BsaSet &bsa, Result &out);

}  // namespace uirec
}  // namespace osk
