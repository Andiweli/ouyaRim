/* Models that are a trigger themselves: pressure plates, bear traps, tripwires, strings of bones, trapped pedestals, the
 * College's rupture, flocks and gas. Their
 * NIFs have the volume as a Havok phantom (bhkSPCollisionObject, layer L_TRIGGER), where a placed trigger box has an XPRM; the
 * boxes here are those phantoms' (osk-collision writes them as #phantom entries). The scripts hear OnTriggerEnter and
 * OnTriggerLeave of it like of any other volume. */
#ifndef OSK_WORLD_PROP_PAD_H
#define OSK_WORLD_PROP_PAD_H

#include <stdio.h>

#include <osk/hash.h>
#include <osk/types.h>

enum { OSK_PROP_PAD_THINGS = 1 /* it goes by what lies on it */, OSK_PROP_PAD_JAWS = 2 /* "Trigger01" shuts it on who stands in it */ };
typedef struct OskPropPad {
    const char *model;
    f32 min[3], max[3]; /* in the model's space */
    u8 kind; /* OSK_PROP_PAD_* */
} OskPropPad;
static const OskPropPad kOskPropPad[] = {
    {"clutter/magicanomalyspawner/magicanomalyspawner.nif", {-1500.0f, -1500.0f, 0.0f}, {1500.0f, 1500.0f, 500.0f}, 0},
    {"effects/fxbatgroup.nif", {-589.4f, -1329.5f, -663.4f}, {413.3f, 1275.8f, 332.5f}, 0},
    {"effects/fxbirdflockfleepine.nif", {-1714.1f, -1716.7f, -488.1f}, {1803.2f, 1688.9f, 5073.9f}, 0},
    {"effects/fxcobwebroundwall01.nif", {-105.4f, -15.3f, 101.7f}, {105.4f, 15.3f, 321.2f}, 0},
    {"effects/fxdustdrop02.nif", {-243.3f, -555.2f, -651.2f}, {239.8f, 576.8f, -1.6f}, 0},
    {"effects/fxpoisongaswithonoff.nif", {-134.6f, 85.1f, -198.9f}, {107.4f, 274.0f, 41.7f}, 0},
    {"effects/fxpoisongaswithonoffdark.nif", {-134.6f, 92.0f, -191.9f}, {107.4f, 281.0f, 48.7f}, 0},
    {"traps/beartrap/beartrap01.nif", {-24.0f, -24.0f, 0.0f}, {24.0f, 24.0f, 27.0f}, OSK_PROP_PAD_JAWS},
    {"traps/bonealarm01/trapbonealarm01.nif", {-128.0f, -8.0f, -40.0f}, {128.0f, 8.0f, 8.0f}, 0},
    {"traps/bonealarm01/trapbonealarmhavok01.nif", {-122.5f, -3.0f, 23.2f}, {122.5f, 3.0f, 35.2f}, 0},
    {"traps/bonealarm02/trapbonealarm02.nif", {-207.8f, -8.0f, -16.0f}, {0.2f, 8.0f, 16.0f}, 0},
    {"traps/bonealarm02/trapbonealarmbhavok.nif", {-16.0f, -8.0f, -207.8f}, {16.0f, 8.0f, 0.2f}, 0},
    {"traps/pedestaltrap/trapnorpedestal01.nif", {-16.0f, -16.0f, 89.5f}, {16.0f, 16.0f, 121.5f}, OSK_PROP_PAD_THINGS},
    {"traps/pressureplate/trapstonepressureplate01.nif", {-21.0f, -30.0f, 0.0f}, {21.0f, 30.0f, 14.0f}, 0},
    {"traps/pressureplate/trapstonepressureplate02.nif", {-40.0f, -40.0f, 0.0f}, {40.0f, 40.0f, 14.0f}, 0},
    {"traps/pressureplatedwe/trappressureplatedwe01.nif", {-30.0f, -30.0f, 0.0f}, {30.0f, 30.0f, 14.0f}, 0},
    {"traps/pressureplatefire/nortrapfireplate01.nif", {-64.0f, -64.0f, 0.0f}, {64.0f, 64.0f, 14.0f}, 0},
    {"traps/pressureplatefire/nortrapfireplatesafe01.nif", {-64.0f, -64.0f, 0.0f}, {64.0f, 64.0f, 14.0f}, 0},
    {"traps/pressureplatemetal/trappressureplatemetal01.nif", {-30.0f, -30.0f, 0.0f}, {30.0f, 30.0f, 14.0f}, 0},
    {"traps/skypressureplate01/trappressureplateskyhaven01.nif", {-30.0f, -30.0f, 0.0f}, {30.0f, 30.0f, 14.0f}, 0},
    {"traps/skypressureplate02/trappressureplateskyhaven02.nif", {-30.0f, -30.0f, 0.0f}, {30.0f, 30.0f, 14.0f}, 0},
    {"traps/skypressureplate03/trappressureplateskyhaven03.nif", {-30.0f, -30.0f, 0.0f}, {30.0f, 30.0f, 14.0f}, 0},
    {"traps/skypressureplate04/trappressureplateskyhaven04.nif", {-30.0f, -30.0f, 0.0f}, {30.0f, 30.0f, 14.0f}, 0},
    {"traps/skypressureplate05/trappressureplateskyhaven05.nif", {-30.0f, -30.0f, 0.0f}, {30.0f, 30.0f, 14.0f}, 0},
    {"traps/tripwire/traptripwire01.nif", {-81.0f, -3.0f, 13.0f}, {81.0f, 3.0f, 19.0f}, 0},
};
#define OSK_PROP_PADS (sizeof kOskPropPad / sizeof kOskPropPad[0])

static inline const OskPropPad *osk_prop_pad_find(u64 mesh) {
    static u64 key[OSK_PROP_PADS];
    for (u32 i = 0; !key[OSK_PROP_PADS - 1u] && i < OSK_PROP_PADS; i++) {
        char p[160];
        snprintf(p, sizeof p, "meshes/%s", kOskPropPad[i].model);
        key[i] = osk_path_key(p);
    }
    for (u32 i = 0; mesh && i < OSK_PROP_PADS; i++) if (key[i] == mesh) return &kOskPropPad[i];
    return NULL;
}
/* Is an upright body (feet, radius, height) in the volume of a pad placed at m? */
static inline int osk_prop_pad_holds(const OskPropPad *p, const f32 m[12], const f32 feet[3], f32 radius, f32 height) {
    const f32 s2 = m[0] * m[0] + m[4] * m[4] + m[8] * m[8];
    if (s2 < 1e-6f) return 0;
    const f32 s = __builtin_sqrtf(s2);
    for (f32 z = 0.f; z <= height; z += 8.f) { /* up its middle: a pad is flat, a wire thin, and either may be tilted */
        const f32 d[3] = {feet[0] - m[3], feet[1] - m[7], feet[2] + z - m[11]};
        int in = 1;
        for (int a = 0; a < 3 && in; a++) {
            const f32 q = (m[a] * d[0] + m[4 + a] * d[1] + m[8 + a] * d[2]) / s2, up = __builtin_fabsf(m[8 + a]) / s;
            const f32 pad = (radius * (1.f - up) + 4.f * up) / s; /* (not its radius upwards: one can jump over) */
            in = q > p->min[a] - pad && q < p->max[a] + pad;
        }
        if (in) return 1;
    }
    return 0;
}

#endif
