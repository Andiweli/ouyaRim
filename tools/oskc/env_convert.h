// Environment converter (Agent W): WTHR/CLMT/REGN/IMGS/LGTM/CELL lighting -> env payload
// (shared/include/osk/env.h). Layouts and sources: docs/env/WEATHER_NOTES.md.
#pragma once

#include <osk/env.h>
#include "esm_reader.h"

#include <map>
#include <string>
#include <vector>

namespace osk {
namespace env {

struct Weather {
    OskEnvWeather w{};
    std::vector<OskEnvCloud> clouds;
};
struct Chance {
    u32 weather = 0; // form id (converted to a table index at serialisation)
    s32 chance = 0;
    u32 global = 0;
};
struct Climate {
    OskEnvClimate c{};
    std::vector<Chance> list;
};
struct Region {
    OskEnvRegion r{};
    std::vector<Chance> list;
    std::vector<std::vector<OskEnvPoint>> polys;
};
// Interior cell before LTMP inheritance (flags = XCLL inherit mask).
struct Interior {
    OskEnvInterior i{};
    char editor_id[OSK_ENV_NAME_LEN] = {};
    u32 inherit = 0;
    bool has_xcll = false;
};

struct Database {
    f32 timescale = 20.0f, start_hour = 8.0f, start_days = 1.0f;
    f32 sun_x = 400.0f, sun_y = 40.0f, sun_z = -150.0f, sun_dir_x = 200.0f, trans_accel = 16.0f;
    u32 default_climate = 0;
    std::map<u32, Weather> weathers;
    std::map<u32, Climate> climates;
    std::map<u32, Region> regions;
    std::map<u32, OskEnvImagespace> imagespaces;
    std::map<u32, OskEnvTemplate> templates;
    std::map<u32, Interior> interiors;
    std::map<u32, OskEnvWorld> worlds;
    std::map<std::string, u32> texture_paths; // normalised path -> use count
    std::vector<std::string> warnings;
};

// Per record parsers. `plugin` is the load index of the record's plugin (for form id remapping).
bool parse_weather(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db);
bool parse_climate(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db);
bool parse_region(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db);
bool parse_imagespace(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db);
bool parse_template(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db);
bool parse_cell(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db);

// Parse every relevant winning record of a built load order, then resolve inheritance.
bool convert(const esm::LoadOrder &lo, Database &db, std::string *err);
// Room markers with a lighting template or imagespace of their own, sorted by form id.
bool read_rooms(const esm::LoadOrder &lo, std::vector<OskEnvRoom> &out, std::string *err);
// Apply LTMP inheritance to interiors (called by convert; exposed for tests).
void resolve_interiors(Database &db);

std::vector<u8> serialize(const Database &db);
// Human readable dump of a serialised payload.
std::string dump(const std::vector<u8> &payload, const Database &db);

} // namespace env
} // namespace osk
