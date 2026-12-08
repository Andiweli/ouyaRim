// osk-soundscape converter pieces: CTDA GetCurrentTime flattening and the havok material table.
#include "soundscape_convert.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static osk::esm::Subrecord ctda(u8 *buf, u8 op, f32 value, u16 fn) {
    std::memset(buf, 0, 32);
    buf[0] = op;
    std::memcpy(buf + 4, &value, 4);
    std::memcpy(buf + 8, &fn, 2);
    return {osk::esm::tag("CTDA"), buf, 32};
}

static bool at(u64 m, f32 hour) { return (m & osk_ssc_hour_bit(hour)) != 0; }

int main() {
    u8 a[32], b[32];
    // Day: GetCurrentTime >= 8 AND <= 18 (MUSExploreDay09 in Skyrim.esm: op 0x60, 0xA0)
    osk::esm::Subrecord d0 = ctda(a, 0x60, 8, 18), d1 = ctda(b, 0xA0, 18, 18);
    bool unknown = true;
    u64 day = ossc::hour_mask_from_ctda({&d0, &d1}, &unknown);
    CHECK(!unknown);
    CHECK(!at(day, 7.5f) && at(day, 8.0f) && at(day, 12) && at(day, 17.9f) && !at(day, 18.5f) && !at(day, 23));
    // Night: >= 22 OR <= 5 (MUSExploreNight06: op 0x61, 0xA1)
    osk::esm::Subrecord n0 = ctda(a, 0x61, 22, 18), n1 = ctda(b, 0xA1, 5, 18);
    u64 night = ossc::hour_mask_from_ctda({&n0, &n1}, &unknown);
    CHECK(at(night, 23) && at(night, 0) && at(night, 4.5f) && !at(night, 5.5f) && !at(night, 12) && at(night, 22.1f));
    // No conditions: all hours. Other functions: true + flagged.
    CHECK(ossc::hour_mask_from_ctda({}, &unknown) == OSK_SSC_ALL_HOURS && !unknown);
    osk::esm::Subrecord k = ctda(a, 0x00, 1, 707);
    CHECK(ossc::hour_mask_from_ctda({&k}, &unknown) == OSK_SSC_ALL_HOURS && unknown);
    // Material table covers the CRCs found in collision.osk.
    CHECK(std::strcmp(ossc::havok_material_name(3741512247u), "MaterialStone") == 0);
    CHECK(std::strcmp(ossc::havok_material_name(3106094762u), "MaterialDirt") == 0);
    CHECK(ossc::havok_material_name(12345u) == nullptr);
    std::printf("soundscape_convert: ok\n");
    return 0;
}
