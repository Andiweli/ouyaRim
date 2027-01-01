/* What lies in wait: the furniture a creature waits in and what it does there. Skyrim's IDLE records choose it the same way,
 * by the furniture (GetInFurniture), one idle to be in and one to come out with, for each behaviour graph. `out_s`: how long
 * the second one is. `way`: where it takes the creature (the clip's root motion: seconds, right, forward, up, turn; the bones
 * stay about the root in every clip). A clip the paks do not have: the creature stands there, and steps out without it. */
#ifndef OSK_WORLD_PROP_AMBUSH_H
#define OSK_WORLD_PROP_AMBUSH_H

#include <stdio.h>
#include <string.h>

#include <osk/hash.h>
#include <osk/types.h>

typedef struct OskPropAmbush {
    const char *actor; /* folder of its skeleton */
    u32 furniture;     /* FURN, in load order (Skyrim 00, Dawnguard 02, Dragonborn 04) */
    const char *in, *out;
    f32 out_s;
    const f32 (*way)[5];
    u32 ways;
    f32 least_scale; /* of several rows: the first this actor is not too small for */
} OskPropAmbush;
static const f32 kWay_alcove_wake[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.73f, 0.f, 2.29f, 0.f, 0.f}, {1.33f, 0.f, 22.86f, 0.f, 0.f}, {2.13f, 0.f, 55.39f, 0.f, 0.f}, {2.6f, 0.f, 60.77f, 0.f, 0.f}, {3.f, 0.f, 60.77f, 0.f, 0.f}};
static const f32 kWay_ambush[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.77f, 0.f, 1.92f, 0.f, 0.f}, {1.37f, 0.f, 42.85f, 0.f, 0.f}, {1.67f, 0.f, 44.78f, 0.f, 0.f}};
static const f32 kWay_coffin_awake[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {1.13f, 6.44f, 0.f, 0.f, -0.08f}, {1.33f, 10.2f, 0.f, 0.f, -0.32f}, {1.8f, 13.57f, 0.f, 0.f, -1.53f}, {2.33f, 14.94f, 0.f, 0.f, -1.57f}, {2.63f, 32.72f, 0.f, 0.f, -1.57f}, {3.6f, 135.36f, 0.f, 0.f, -1.57f}, {4.3f, 178.6f, 0.f, 0.f, -1.57f}, {4.47f, 179.95f, 0.f, 0.f, -1.57f}};
static const f32 kWay_fspidertrap_exit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.07f, 0.f, 0.1f, -18.81f, 0.f}, {0.17f, 0.f, 0.1f, -78.5f, 0.f}, {0.27f, 0.f, 0.04f, -174.88f, 0.f}, {0.5f, 0.f, 6.94f, -184.73f, 0.f}, {0.63f, 0.f, 8.5f, -211.17f, 0.f}, {0.73f, 0.f, 9.34f, -237.77f, 0.f}, {1.03f, 0.f, 12.12f, -376.02f, 0.f}, {1.33f, 0.f, 17.09f, -375.88f, 0.f}, {1.43f, 0.f, 36.41f, -375.78f, 0.f}, {1.6f, 0.f, 48.17f, -446.59f, 0.f}, {2.3f, 0.f, 47.23f, -425.26f, 0.f}};
static const f32 kWay_horizontalportexit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.03f, 0.f, 0.11f, 9.44f, 0.f}, {0.1f, 0.f, 1.7f, 51.f, 0.f}, {0.13f, 0.f, 3.67f, 60.45f, 0.f}, {0.2f, 0.f, 25.98f, 0.f, 0.f}, {0.27f, 0.f, 55.03f, 0.f, 0.f}, {0.47f, 0.f, 103.5f, 0.f, 0.f}, {1.f, 0.f, 105.79f, 0.f, 0.f}};
static const f32 kWay_idlecoffin_exit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.2f, -1.7f, 0.f, 0.f, 0.02f}, {0.23f, -1.99f, 0.f, 0.f, 1.57f}, {5.f, -54.46f, 0.f, 0.f, 1.57f}};
static const f32 kWay_mediumspidertrap_exit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.03f, 0.f, 0.04f, -21.06f, 0.f}, {0.17f, 0.f, 0.1f, -180.91f, 0.f}, {0.27f, 0.f, 0.04f, -332.59f, 0.f}, {0.3f, 0.f, 0.04f, -409.87f, 0.f}, {0.33f, 0.f, 0.04f, -440.03f, 0.f}, {0.53f, 0.f, 7.36f, -453.2f, 0.f}, {0.73f, 0.f, 9.34f, -502.91f, 0.f}, {1.f, 0.f, 11.74f, -634.25f, 0.f}, {1.33f, 0.f, 17.09f, -641.02f, 0.f}, {1.43f, 0.f, 36.41f, -640.93f, 0.f}, {1.6f, 0.f, 48.17f, -711.74f, 0.f}};
static const f32 kWay_podexit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.93f, 0.f, 252.68f, 0.f, 0.f}};
static const f32 kWay_smallspidertrap_exit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.23f, 0.f, 0.05f, -269.14f, 0.f}, {0.53f, 0.f, 7.36f, -666.27f, 0.f}, {0.57f, 0.f, 7.85f, -718.16f, 0.f}, {0.6f, 0.f, 8.3f, -803.19f, 0.f}, {0.67f, 0.f, 9.02f, -910.42f, 0.f}, {0.73f, 0.f, 9.34f, -921.9f, 0.f}, {1.f, 0.f, 11.74f, -1053.23f, 0.f}, {1.33f, 0.f, 17.09f, -1060.01f, 0.f}, {1.43f, 0.f, 36.41f, -1059.91f, 0.f}, {1.6f, 0.f, 48.17f, -1130.72f, 0.f}};
static const f32 kWay_specialanim_portexit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.17f, 0.f, 2.14f, 0.f, 0.f}, {1.f, 0.f, 55.61f, 0.f, 0.f}, {1.57f, 0.f, 168.54f, 0.f, 0.f}, {1.83f, 0.f, 168.54f, 0.f, 0.f}};
static const f32 kWay_specialidle_alcovelayingexit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {1.1f, 1.45f, 6.29f, 0.f, 0.f}, {4.f, 11.98f, 51.9f, 0.f, 0.f}, {5.f, 12.93f, 55.99f, 0.f, 0.f}};
static const f32 kWay_specialidle_sarcophagusexit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.9f, 6.11f, -1.33f, 0.f, 0.f}, {3.8f, 74.16f, -16.17f, 0.f, 0.f}, {4.7f, 83.51f, -18.21f, 0.f, 0.f}, {5.f, 83.56f, -18.22f, 0.f, 0.f}};
static const f32 kWay_specialidle_sitexit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.97f, 0.f, 2.75f, 0.f, 0.f}, {2.53f, 0.f, 47.92f, 0.f, 0.f}, {3.f, 0.f, 49.62f, 0.f, 0.f}};
static const f32 kWay_specialidle_sitslouched2exit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.97f, 0.f, 2.75f, 0.f, 0.f}, {2.53f, 0.f, 47.92f, 0.f, 0.f}, {3.f, 0.f, 49.62f, 0.f, 0.f}};
static const f32 kWay_specialidle_sitslouchedexit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.97f, 0.f, 2.75f, 0.f, 0.f}, {2.53f, 0.f, 47.92f, 0.f, 0.f}, {3.f, 0.f, 49.62f, 0.f, 0.f}};
static const f32 kWay_verticalportexit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.07f, 0.f, 21.23f, -5.72f, 0.f}, {0.2f, 0.f, 104.64f, -27.73f, 0.f}, {0.33f, 0.f, 132.7f, -33.f, 0.f}, {0.43f, 0.f, 161.2f, -0.55f, 0.f}, {0.53f, 0.f, 204.26f, -4.73f, 0.f}, {0.67f, 0.f, 209.74f, -51.43f, 0.f}, {0.77f, 0.f, 215.22f, -124.52f, 0.f}};
static const f32 kWay_webidleexit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {2.47f, 0.f, 0.f, 0.f, 0.f}, {2.53f, 0.f, 7.51f, 0.f, 0.f}, {2.63f, 0.f, 26.81f, 0.f, 0.f}, {2.67f, 0.f, 28.95f, 0.f, 0.f}};
/* Dawnguard, Dragonborn */
static const f32 kWay_hunter_podexit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.03f, 0.f, 10.36f, -1.46f, 0.f}, {0.07f, 0.f, 37.15f, -5.61f, 0.f}, {0.1f, 0.f, 73.98f, -12.08f, 0.f}, {0.17f, 0.f, 152.14f, -30.56f, 0.f}, {0.2f, 0.f, 180.65f, -41.85f, 0.f}, {0.27f, 0.f, 224.12f, -71.45f, 0.f}, {0.4f, 0.f, 304.26f, -146.52f, 0.f}, {0.47f, 0.f, 336.8f, -178.46f, 0.f}, {0.5f, 0.f, 350.28f, -190.09f, 0.f}, {0.53f, 0.f, 361.56f, -197.68f, 0.f}, {0.6f, 0.f, 377.71f, -200.4f, 0.f}, {0.8f, 0.f, 414.17f, -200.4f, 0.f}, {1.03f, 0.f, 441.89f, -200.4f, 0.f}, {1.27f, 0.f, 455.77f, -200.4f, 0.f}, {1.43f, 0.f, 458.46f, -200.4f, 0.f}};
static const f32 kWay_hunter_ambush_vert[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {1.57f, 0.f, 2.13f, 0.f, 0.f}, {1.93f, 0.f, 15.12f, 0.f, 0.f}, {2.23f, 0.f, 39.68f, 0.f, 0.f}, {2.6f, 0.f, 87.85f, 0.f, 0.f}, {3.27f, 0.f, 188.72f, 0.f, 0.f}, {3.57f, 0.f, 222.59f, 0.f, 0.f}, {3.8f, 0.f, 237.38f, 0.f, 0.f}, {3.93f, 0.f, 239.84f, 0.f, 0.f}};
static const f32 kWay_ambushdigout[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.2f, 0.f, 6.81f, 0.f, 0.f}, {0.47f, 0.f, 25.67f, 0.4f, 0.f}, {0.63f, 0.f, 34.67f, 0.f, 0.f}, {0.87f, 0.f, 64.85f, 0.f, 0.f}, {1.23f, 0.f, 120.63f, 0.f, 0.f}, {1.43f, 0.f, 136.83f, 0.f, 0.f}, {1.67f, 0.f, 140.57f, 0.f, 0.f}};
static const f32 kWay_mt_ambush_tree_exit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.03f, 0.f, 3.41f, 0.f, 0.f}, {0.07f, 0.f, 12.67f, 0.f, 0.f}, {0.13f, 0.f, 42.85f, 0.f, 0.f}, {0.23f, 0.f, 95.7f, 0.f, 0.f}, {0.3f, 0.f, 122.65f, 0.f, 0.f}, {0.4f, 0.f, 146.33f, 0.f, 0.f}, {0.53f, 0.f, 153.26f, 0.f, 0.f}, {1.f, 0.f, 153.48f, 0.f, 0.f}};
static const f32 kWay_mt_ambush_bush_exit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.07f, 0.f, 7.45f, 0.f, 0.f}, {0.17f, 0.f, 37.82f, 0.f, 0.f}, {0.3f, 0.f, 84.84f, 0.f, 0.f}, {0.37f, 0.f, 98.55f, 0.f, 0.f}, {1.f, 0.f, 100.55f, 0.f, 0.f}};
static const f32 kWay_statueexit[][5] = {{0.f, 0.f, 0.f, 0.f, 0.f}, {0.23f, -6.09f, -1.68f, 0.f, 0.f}, {0.33f, -10.28f, 5.45f, 0.f, 0.f}, {0.53f, -13.57f, 37.32f, 0.f, 0.f}, {0.7f, -12.4f, 52.09f, 0.f, 0.f}, {0.97f, -23.8f, 75.35f, 0.f, 0.f}, {1.27f, -26.12f, 82.08f, 0.f, 0.f}, {1.43f, -25.33f, 72.78f, 0.f, 0.f}, {1.57f, -24.19f, 62.73f, 0.f, 0.f}};
#define OSK_AMB_WAY(w) w, sizeof w / sizeof w[0]
static const OskPropAmbush kOskPropAmbush[] = {
    {"draugr", 0x00038A49u, "alcove_idle", "alcove_wake", 3.f, OSK_AMB_WAY(kWay_alcove_wake), 0.f}, /* CreatureAlcoveMarker: upright */
    {"draugr", 0x00046B81u, "specialidle_alcovelayingidle", "specialidle_alcovelayingexit", 5.f, OSK_AMB_WAY(kWay_specialidle_alcovelayingexit), 0.f}, /* CreatureAlcoveBgMarker */
    {"draugr", 0x00046EDEu, "specialidle_sarcophagusidle", "specialidle_sarcophagusexit", 5.f, OSK_AMB_WAY(kWay_specialidle_sarcophagusexit), 0.f}, /* DragonPriestCoffinMarker */
    {"draugr", 0x0007DD71u, "specialidle_sitidle", "specialidle_sitexit", 3.f, OSK_AMB_WAY(kWay_specialidle_sitexit), 0.f}, /* CreatureSitMarker01 */
    {"draugr", 0x0008CDDEu, "specialidle_sitslouchedidle", "specialidle_sitslouchedexit", 3.f, OSK_AMB_WAY(kWay_specialidle_sitslouchedexit), 0.f}, /* CreatureSitMarker02 */
    {"draugr", 0x0008CDE7u, "specialidle_sitslouched2idle", "specialidle_sitslouched2exit", 3.f, OSK_AMB_WAY(kWay_specialidle_sitslouched2exit), 0.f}, /* CreatureSitMarker03 */
    {"dragonpriest", 0x00046EDEu, "coffin_idle", "coffin_awake", 4.4667f, OSK_AMB_WAY(kWay_coffin_awake), 0.f},
    {"dwarvenspider", 0x00070387u, "verticalportidle", "verticalportexit", 0.7667f, OSK_AMB_WAY(kWay_verticalportexit), 0.f}, /* DwePipeCapSpiderExVert */
    {"dwarvenspider", 0x00070386u, "horizontalportidle", "horizontalportexit", 1.f, OSK_AMB_WAY(kWay_horizontalportexit), 0.f}, /* DwePipeCapSpiderExHorz */
    {"dwarvenspherecenturion", 0x00071E61u, "specialanim_portidle", "specialanim_portexit", 1.8333f, OSK_AMB_WAY(kWay_specialanim_portexit), 0.f}, /* DweSphereCenturionPort01 */
    {"dwarvensteamcenturion", 0x00023635u, "specialidle_hibernateidle", "specialidle_hibernateexit", 3.f, NULL, 0, 0.f}, /* DweCenturionAmbush01 */
    {"dwarvensteamcenturion", 0x00038A49u, "specialidle_hibernateidle", "specialidle_hibernateexit", 3.f, NULL, 0, 0.f},
    {"falmer", 0x000BCF21u, "podexitidle", "podexit", 0.9333f, OSK_AMB_WAY(kWay_podexit), 0.f}, /* FalmerWallPod01 */
    {"frostbitespider", 0x00042D31u, "fspidertrapidle", "fspidertrap exit", 2.3f, OSK_AMB_WAY(kWay_fspidertrap_exit), 1.5f}, /* FrostSpiderAmbush01: giant */
    {"frostbitespider", 0x00042D31u, "fspidertrapidle", "mediumspidertrap exit", 1.6f, OSK_AMB_WAY(kWay_mediumspidertrap_exit), 1.f}, /* .. large */
    {"frostbitespider", 0x00042D31u, "fspidertrapidle", "smallspidertrap exit", 1.6f, OSK_AMB_WAY(kWay_smallspidertrap_exit), 0.f},
    {"icewraith", 0x00033DCFu, "ambush_vert_idle", "ambush_vert", 1.8333f, NULL, 0, 0.f}, /* IceWraithVAMarker01 */
    {"icewraith", 0x0004F007u, "ambush_horz_idle", "ambush_horz", 0.0333f, NULL, 0, 0.f}, /* IceWraithHAMarker01 */
    {"spriggan", 0x000E49A7u, NULL, "ambush", 1.6667f, OSK_AMB_WAY(kWay_ambush), 0.f}, /* SprigganAmbushMarker01: in the bark it is the first pose */
    {"wisp", 0x000EF957u, "ambushidle", "ambush", 5.f, NULL, 0, 0.f}, /* WispAmbush */
    {"character", 0x00046EDEu, "idlecoffin_idle", "idlecoffin_exit", 5.f, OSK_AMB_WAY(kWay_idlecoffin_exit), 0.f},
    {"character", 0x00045D99u, "webidlebreathing", "webidleexit", 2.6667f, OSK_AMB_WAY(kWay_webidleexit), 0.f}, /* WebFurnitureMarker */
    /* Dawnguard, Dragonborn */
    {"draugr", 0x0200825Du, NULL, "dlc01/special_groundemerge", 6.f, NULL, 0, 0.f}, /* DLC1GroundAmbush01: a skeleton digs itself out */
    {"draugr", 0x04034F98u, NULL, "dlc01/special_groundemerge", 6.f, NULL, 0, 0.f}, /* .. Dragonborn's own */
    {"dlc01/chaurusflyer", 0x000BCF21u, "ambush_podidle", "ambush_podexit", 1.4333f, OSK_AMB_WAY(kWay_hunter_podexit), 0.f}, /* FalmerWallPod01 */
    {"dlc01/chaurusflyer", 0x00033DCFu, "ambush_vert_idle", "ambush_vert", 3.4333f, OSK_AMB_WAY(kWay_hunter_ambush_vert), 0.f}, /* IceWraithVAMarker01 */
    {"dlc01/vampirebrute", 0x020176D5u, "statueidle", "statueexit", 1.5667f, OSK_AMB_WAY(kWay_statueexit), 0.f}, /* GargoyleAmbushMarker */
    {"dlc02/riekling", 0x0401D8C6u, "mt_ambush_bush_idle", "mt_ambush_bush_exit", 1.f, OSK_AMB_WAY(kWay_mt_ambush_bush_exit), 0.f}, /* DLC2InvRieklingBushAmbush */
    {"dlc02/riekling", 0x0401D8C7u, "mt_ambush_ground_idle", "mt_ambush_ground_exit", 1.f, NULL, 0, 0.f}, /* DLC2InvRieklingGroundAmbush */
    {"dlc02/riekling", 0x0401E8B5u, "mt_ambush_tree_idle", "mt_ambush_tree_exit", 1.f, OSK_AMB_WAY(kWay_mt_ambush_tree_exit), 0.f}, /* DLC2InvRieklingTreeAmbush */
    {"dlc02/scrib", 0x04024FB9u, "ambushidle", "ambushdigout", 1.6667f, OSK_AMB_WAY(kWay_ambushdigout), 0.f}, /* DLC2ScribGroundAmbush01 */
    {"dlc02/benthiclurker", 0x0402A8DDu, NULL, "ambush", 1.9667f, NULL, 0, 0.f}, /* DLC2BenthicLurkerAmbushFurniture: under the water it is the first pose */
    {"dlc02/dwarvenballistacenturion", 0x04033650u, "ambush_idle", "ambush_getup", 1.1333f, NULL, 0, 0.f}, /* DLC2BallistaGroundAmbush01 */
};

/* Clips of the same waits that no row starts itself: the drop between the idle and the way out of a ceiling pod or web
 * (the behaviour graphs play them when the creature falls from its furniture). osk-anim converts them with the rows'
 * (tools/oskc/anim_build.cpp anim_builtin_lines), so that every clip a wait can come to is in the paks. */
static const struct { const char *actor, *clip; } kOskPropAmbushMore[] = {
    {"falmer", "podexitfalling"}, {"falmer", "podexitland"},
    {"frostbitespider", "fspidertrapfall"}, {"frostbitespider", "fspidertraplanding"},
};
#define OSK_PROP_AMBUSH_ROWS (sizeof kOskPropAmbush / sizeof kOskPropAmbush[0])
#define OSK_PROP_AMBUSH_MORE (sizeof kOskPropAmbushMore / sizeof kOskPropAmbushMore[0])

static inline const OskPropAmbush *osk_prop_ambush_find(const char *skeleton, u32 furniture, f32 scale) {
    const char *at = skeleton ? strstr(skeleton, "actors/") : NULL;
    for (u32 i = 0; at && i < sizeof kOskPropAmbush / sizeof kOskPropAmbush[0]; i++) {
        const OskPropAmbush *a = &kOskPropAmbush[i];
        const size_t n = strlen(a->actor);
        if (a->furniture == furniture && scale >= a->least_scale && !strncmp(at + 7, a->actor, n) && at[7 + n] == '/') return a;
    }
    return NULL;
}
/* Where the way out has it after t seconds: right, forward, up, turn. */
static inline void osk_prop_ambush_at(const OskPropAmbush *a, f32 t, f32 scale, f32 at[4]) {
    u32 k = 0;
    memset(at, 0, 16);
    if (!a->ways) return;
    while (k + 2u < a->ways && a->way[k + 1u][0] < t) k++;
    const f32 *p = a->way[k], *q = a->way[k + 1u], d = q[0] - p[0];
    const f32 u = t <= p[0] ? 0.f : t >= q[0] || d <= 0.f ? 1.f : (t - p[0]) / d;
    for (int i = 0; i < 4; i++) at[i] = (p[i + 1] + (q[i + 1] - p[i + 1]) * u) * (i < 3 ? scale : 1.f);
}
static inline u64 osk_prop_ambush_clip(const OskPropAmbush *a, const char *clip) {
    char p[160];
    if (!clip) return 0;
    snprintf(p, sizeof p, "meshes/actors/%s/animations/%s.hkx", a->actor, clip);
    return osk_path_key(p);
}

#endif
