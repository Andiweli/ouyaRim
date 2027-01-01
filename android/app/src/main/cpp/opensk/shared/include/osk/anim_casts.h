/* osk/anim_casts.h: the clips somebody casts with, by skeleton folder. The converter takes the creatures' from here
 * (tools/oskc/anim_build.cpp), engine/actor plays them (actor.c, "An NPC casting"). Times from the projects' animation data
 * (MLh_SpellFire_Event, Spell_Stop, Magic_Pre_Out). Plain data, C11 and C++. */
#ifndef OSK_ANIM_CASTS_H
#define OSK_ANIM_CASTS_H

/* per hand (MC_HAND clips apart, left first) the clips of each way to cast */
enum { MC_PRE = 0, MC_REL, MC_SELF_PRE, MC_SELF_REL, MC_CON_PRE, MC_CON_LOOP, MC_SELFCON_PRE, MC_SELFCON_LOOP, MC_WARD_PRE,
       MC_WARD_LOOP, MC_STF_PRE, MC_STF_REL, MC_STFCON_PRE, MC_STFCON_LOOP, MC_STF_IDLE, MC_HAND, MC_COUNT = 2 * MC_HAND };
enum { MCS_AIMED = 0, MCS_SELF, MCS_CON, MCS_SELFCON, MCS_WARD, MCS_STAFF, MCS_STAFFCON, MCS_COUNT };
enum { MF_HUMAN = 0, MF_DRAUGR, MF_PRIEST, MF_FLAME, MF_STORM, MF_FALMER, MF_SPRIGGAN, 
       MF_WISP, MF_HAGRAVEN, MF_CHAURUS, MF_SPIDER, MF_DWSPIDER, MF_HUNTER, MF_LURKER, MF_SEEKER, MF_VLORD,
       MF_COUNT }; /* whose: rows of kMagFam */
/* fire: when the spell leaves (after the release begins; a held one: after the cast begins), end: when the release is over */
typedef struct { float fire[2], end[2]; } McTime; /* left, right hand */
typedef struct {
    const char *actor;                /* its folder below meshes/actors/ */
    unsigned char whole, left_only;   /* the clip takes the whole body, not just the arm */
    McTime t[MCS_COUNT];              /* aimed, on itself, a stream, one on itself, a ward, a staff, one with a stream */
    const char *clip[MC_HAND][2];     /* left, right hand; none for the right: the left one's */
} OskCastClips;
/* The creatures have one hand for it (the wisp its right one, whatever it is called here) and no clips for wards and staffs of
 * their own: a stream's, a spell's. */
static const OskCastClips kMagFam[MF_COUNT] = {
    {"character", 0, 0, /* MF_HUMAN */
     {{{0.167f, 0.167f}, {0.833f, 0.833f}}, {{0.367f, 0.367f}, {1.000f, 1.000f}}, {{0.300f, 0.300f}, {0, 0}}, {{0.500f, 0.500f},
      {0, 0}}, {{0.467f, 0.467f}, {0, 0}}, {{0.334f, 0.341f}, {0.667f, 0.667f}}, {{0.299f, 0.299f}, {0, 0}}},
     {{"mlh_precharge", "mrh_precharge"}, {"mlh_release", "mrh_release"}, {"mlh_selfprecharge", "mrh_selfprecharge"},
      {"mlh_selfrelease", "mrh_selfrelease"}, {"mlh_preaimedcon", "mrh_preaimedcon"}, {"mlh_aimedconcentration",
      "mrh_aimedconcentration"}, {"mlh_preselfcon", "mrh_preselfcon"}, {"mlh_selfconcentration", "mrh_selfconcentration"},
      {"mlh_prewardcharge", "mrh_prewardcharge"}, {"mlh_wardloop", "mrh_wardloop"}, {"stfmagic_precharge",
      "stfmagicright_precharge"}, {"stfmagic_release", "stfmagicright_release"}, {"stfmagic_preaimcon",
      "stfmagicright_preaimcon"}, {"stfmagic_aimconloop", "stfmagicright_aimconloop"}, {"staff_idle", "staffright_idle"}}},
    {"draugr", 0, 1, /* MF_DRAUGR (the last: Weap_ForceEquipLeft_Staff) */
     {{{0.400f, 0.400f}, {0.661f, 0.661f}}, {{0.395f, 0.395f}, {0.663f, 0.663f}}, {{0.331f, 0.331f}, {0, 0}}, {{0.331f, 0.331f},
      {0, 0}}, {{0.497f, 0.497f}, {0, 0}}, {{0.400f, 0.400f}, {0.661f, 0.661f}}, {{0.331f, 0.331f}, {0, 0}}},
     {{"magleftchargeenter", 0}, {"magleftff", 0}, {"magleftchargeenter", 0}, {"magleftff", 0}, {"magleftconenter", 0},
      {"magleftconloop", 0}, {"magleftconenter", 0}, {"magleftconloop", 0}, {"magleftchargeenter", 0}, {"magleftconloop", 0},
      {"magleftchargeenter", 0}, {"magleftff", 0}, {"magleftconenter", 0}, {"magleftconloop", 0}, {"1hmidle", 0}}},
    {"dragonpriest", 1, 0, /* MF_PRIEST (the graph's only ward is the left hand's) */
     {{{0.167f, 0.100f}, {1.200f, 1.000f}}, {{0.500f, 0.467f}, {1.333f, 1.333f}}, {{1.267f, 1.267f}, {0, 0}}, {{0.500f, 0.500f},
      {0, 0}}, {{1.267f, 1.267f}, {0, 0}}, {{0.167f, 0.100f}, {1.200f, 1.000f}}, {{1.267f, 1.267f}, {0, 0}}},
     {{"mag_lh_ff_r_charge_pre", "mag_rh_ff_r_charge_pre"}, {"mag_lh_ff_r_release", "mag_rh_ff_r_release"},
      {"mag_lh_ff_s_charge_pre", "mag_rh_ff_s_charge_pre"}, {"mag_lh_ff_s_release", "mag_rh_ff_s_release"},
      {"mag_lh_con_range_pre", "mag_rh_con_range_pre"}, {"mag_lh_con_range", "mag_rh_con_range"}, {"mag_lh_con_self_pre",
      "mag_rh_con_self_pre"}, {"mag_lh_con_self", "mag_rh_con_self"}, {"mag_lh_ward_pre", 0}, {"mag_lh_ward", 0},
      {"mag_staff_lh_ff_r_charge_pre", "mag_staff_rh_ff_r_charge_pre"}, {"mag_staff_lh_ff_r_release",
      "mag_staff_rh_ff_r_release"}, {"mag_staff_lh_con_range_pre", "mag_staff_rh_con_range_pre"}, {"mag_staff_lh_con_range",
      "mag_staff_rh_con_range"}, {"mag_staff_idle", "mag_staff_idle"}}},
    {"atronachflame", 1, 0, /* MF_FLAME */
     {{{0.267f, 0.233f}, {1.333f, 1.267f}}, {{0.267f, 0.233f}, {1.333f, 1.267f}}, {{1.133f, 1.133f}, {0, 0}}, {{1.133f, 1.133f},
      {0, 0}}, {{1.133f, 1.133f}, {0, 0}}, {{0.267f, 0.233f}, {1.333f, 1.267f}}, {{1.133f, 1.133f}, {0, 0}}},
     {{"mag_ff_lh_in", "mag_ff_rh_in"}, {"mag_ff_lh_out", "mag_ff_rh_out"}, {"mag_ff_lh_in", "mag_ff_rh_in"}, {"mag_ff_lh_out",
      "mag_ff_rh_out"}, {"mag_con_lh_in", 0}, {"mag_con_lh_loop", 0}, {"mag_con_lh_in", 0}, {"mag_con_lh_loop", 0},
      {"mag_con_lh_in", 0}, {"mag_con_lh_loop", 0}, {"mag_ff_lh_in", "mag_ff_rh_in"}, {"mag_ff_lh_out", "mag_ff_rh_out"},
      {"mag_con_lh_in", 0}, {"mag_con_lh_loop", 0}, {0, 0}}},
    {"atronachstorm", 1, 1, /* MF_STORM (a stream leaves when its first clip is over, as the others' do) */
     {{{0.233f, 0.233f}, {1.298f, 1.298f}}, {{0.233f, 0.233f}, {1.298f, 1.298f}}, {{1.000f, 1.000f}, {0, 0}}, {{1.000f, 1.000f},
      {0, 0}}, {{1.000f, 1.000f}, {0, 0}}, {{0.233f, 0.233f}, {1.298f, 1.298f}}, {{1.000f, 1.000f}, {0, 0}}},
     {{"magic_clap_in", 0}, {"magic_clap_cast", 0}, {"magic_clap_in", 0}, {"magic_clap_cast", 0}, {"magic_con_cast", 0},
      {"magic_con_castloop", 0}, {"magic_con_cast", 0}, {"magic_con_castloop", 0}, {"magic_con_cast", 0}, {"magic_con_castloop",
      0}, {"magic_clap_in", 0}, {"magic_clap_cast", 0}, {"magic_con_cast", 0}, {"magic_con_castloop", 0}, {0, 0}}},
    {"falmer", 1, 1, /* MF_FALMER (a stream leaves when its first clip is over, as the others' do) */
     {{{0.467f, 0.467f}, {1.200f, 1.200f}}, {{0.233f, 0.233f}, {1.567f, 1.567f}}, {{1.267f, 1.267f}, {0, 0}}, {{1.267f, 1.267f},
      {0, 0}}, {{1.267f, 1.267f}, {0, 0}}, {{0.467f, 0.467f}, {1.200f, 1.200f}}, {{1.267f, 1.267f}, {0, 0}}},
     {{"magicfireforgetintroleft", 0}, {"magicfireforgetleftoutro", 0}, {"magicfireforgetselfintroleft", 0},
      {"magicfireforgetselfoutroleft", 0}, {"magicconcentrationchargeintroleft", 0}, {"magicconcentrationleft", 0},
      {"magicconcentrationchargeintroleft", 0}, {"magicconcentrationleft", 0}, {"magicconcentrationchargeintroleft", 0},
      {"magicconcentrationleft", 0}, {"magicfireforgetintroleft", 0}, {"magicfireforgetleftoutro", 0},
      {"magicconcentrationchargeintroleft", 0}, {"magicconcentrationleft", 0}, {0, 0}}},
    {"spriggan", 1, 1, /* MF_SPRIGGAN */
     {{{0.233f, 0.233f}, {0.967f, 0.967f}}, {{0.400f, 0.400f}, {1.533f, 1.533f}}, {{1.133f, 1.133f}, {0, 0}}, {{1.267f, 1.267f},
      {0, 0}}, {{1.133f, 1.133f}, {0, 0}}, {{0.233f, 0.233f}, {0.967f, 0.967f}}, {{1.133f, 1.133f}, {0, 0}}},
     {{"mag_ff_lh_in", 0}, {"mag_ff_lh_out", 0}, {"mag_ff_self_in", 0}, {"mag_ff_self_out", 0}, {"mag_con_lh_in", 0},
      {"mag_con_lh_loop", 0}, {"mag_con_dual_in", 0}, {"mag_con_dual_loop", 0}, {"mag_con_lh_in", 0}, {"mag_con_lh_loop", 0},
      {"mag_ff_lh_in", 0}, {"mag_ff_lh_out", 0}, {"mag_con_lh_in", 0}, {"mag_con_lh_loop", 0}, {0, 0}}},
    {"wisp", 1, 1, /* MF_WISP (a stream leaves when its first clip is over, as the others' do) */
     {{{0.233f, 0.233f}, {1.500f, 1.500f}}, {{0.233f, 0.233f}, {1.333f, 1.333f}}, {{0.500f, 0.500f}, {0, 0}}, {{1.333f, 1.333f},
      {0, 0}}, {{0.500f, 0.500f}, {0, 0}}, {{0.233f, 0.233f}, {1.500f, 1.500f}}, {{0.500f, 0.500f}, {0, 0}}},
     {{"magic_ff_in", 0}, {"magic_ff_out", 0}, {"magic_self_con_in", 0}, {"magic_self_out", 0}, {"magiccon_in", 0},
      {"magiccon_loop", 0}, {"magic_self_con_in", 0}, {"magic_self_con_loop", 0}, {"magiccon_in", 0}, {"magiccon_loop", 0},
      {"magic_ff_in", 0}, {"magic_ff_out", 0}, {"magiccon_in", 0}, {"magiccon_loop", 0}, {0, 0}}},
    {"hagraven", 1, 1, /* MF_HAGRAVEN */
     {{{0.433f, 0.433f}, {1.664f, 1.664f}}, {{0.433f, 0.433f}, {2.000f, 2.000f}}, {{1.067f, 1.067f}, {0, 0}}, {{1.067f, 1.067f},
      {0, 0}}, {{1.067f, 1.067f}, {0, 0}}, {{0.433f, 0.433f}, {1.664f, 1.664f}}, {{1.067f, 1.067f}, {0, 0}}},
     {{"fireforgetintro", 0}, {"fireforgetoutro", 0}, {"fireforgetselfintro", 0}, {"fireforgetselfoutro", 0},
      {"concentrationintro", 0}, {"concentrationloop", 0}, {"concentrationselfintro", 0}, {"concentrationselfloop", 0},
      {"concentrationintro", 0}, {"concentrationloop", 0}, {"fireforgetintro", 0}, {"fireforgetoutro", 0}, {"concentrationintro",
      0}, {"concentrationloop", 0}, {0, 0}}},
    {"chaurus", 1, 1, /* MF_CHAURUS */
     {{{0.100f, 0.100f}, {1.167f, 1.167f}}, {{0.100f, 0.100f}, {1.167f, 1.167f}}, {{0.100f, 0.100f}, {0, 0}}, {{0.100f, 0.100f},
      {0, 0}}, {{0.100f, 0.100f}, {0, 0}}, {{0.100f, 0.100f}, {1.167f, 1.167f}}, {{0.100f, 0.100f}, {0, 0}}},
     {{"spitidle", 0}, {"attack_releasespit", 0}, {"spitidle", 0}, {"attack_releasespit", 0}, {"attack_releasespit", 0},
      {"spitidle", 0}, {"attack_releasespit", 0}, {"spitidle", 0}, {"attack_releasespit", 0}, {"spitidle", 0}, {"spitidle", 0},
      {"attack_releasespit", 0}, {"attack_releasespit", 0}, {"spitidle", 0}, {0, 0}}},
    {"frostbitespider", 1, 1, /* MF_SPIDER */
     {{{0.567f, 0.567f}, {1.500f, 1.500f}}, {{0.567f, 0.567f}, {1.500f, 1.500f}}, {{0.567f, 0.567f}, {0, 0}}, {{0.567f, 0.567f},
      {0, 0}}, {{0.567f, 0.567f}, {0, 0}}, {{0.567f, 0.567f}, {1.500f, 1.500f}}, {{0.567f, 0.567f}, {0, 0}}},
     {{"spitidle", 0}, {"attack_castinga", 0}, {"spitidle", 0}, {"attack_castinga", 0}, {"attack_castinga", 0}, {"spitidle", 0},
      {"attack_castinga", 0}, {"spitidle", 0}, {"attack_castinga", 0}, {"spitidle", 0}, {"spitidle", 0}, {"attack_castinga", 0},
      {"attack_castinga", 0}, {"spitidle", 0}, {0, 0}}},
    {"dwarvenspider", 1, 1, /* MF_DWSPIDER */
     {{{0.267f, 0.267f}, {1.500f, 1.500f}}, {{0.267f, 0.267f}, {1.500f, 1.500f}}, {{0.267f, 0.267f}, {0, 0}}, {{0.267f, 0.267f},
      {0, 0}}, {{0.267f, 0.267f}, {0, 0}}, {{0.267f, 0.267f}, {1.500f, 1.500f}}, {{0.267f, 0.267f}, {0, 0}}},
     {{"spitidle", 0}, {"attack_castinga", 0}, {"spitidle", 0}, {"attack_castinga", 0}, {"attack_castinga", 0}, {"spitidle", 0},
      {"attack_castinga", 0}, {"spitidle", 0}, {"attack_castinga", 0}, {"spitidle", 0}, {"spitidle", 0}, {"attack_castinga", 0},
      {"attack_castinga", 0}, {"spitidle", 0}, {0, 0}}},
    /* Dawnguard, Dragonborn */
    {"dlc01/chaurusflyer", 1, 1, /* MF_HUNTER */
     {{{0.433f, 0.433f}, {1.000f, 1.000f}}, {{0.433f, 0.433f}, {1.000f, 1.000f}}, {{0.433f, 0.433f}, {0, 0}},
      {{0.433f, 0.433f}, {0, 0}}, {{0.433f, 0.433f}, {0, 0}}, {{0.433f, 0.433f}, {1.000f, 1.000f}}, {{0.433f, 0.433f},
      {0, 0}}},
     {{"idle", 0}, {"attack_spit", 0}, {"idle", 0}, {"attack_spit", 0}, {"attack_spit", 0}, {"idle", 0},
      {"attack_spit", 0}, {"idle", 0}, {"attack_spit", 0}, {"idle", 0}, {"idle", 0}, {"attack_spit", 0},
      {"attack_spit", 0}, {"idle", 0}, {0, 0}}},
    {"dlc02/benthiclurker", 1, 1, /* MF_LURKER: it spits, or screams a stream (that clip goes on as long as the stream does) */
     {{{1.235f, 1.235f}, {3.633f, 3.633f}}, {{1.235f, 1.235f}, {3.633f, 3.633f}}, {{1.533f, 1.533f}, {0, 0}},
      {{1.533f, 1.533f}, {0, 0}}, {{1.533f, 1.533f}, {0, 0}}, {{1.235f, 1.235f}, {3.633f, 3.633f}}, {{1.533f, 1.533f},
      {0, 0}}},
     {{"combatidle", 0}, {"equip", 0}, {"combatidle", 0}, {"equip", 0}, {"sonicscream", 0}, {"sonicscream", 0},
      {"sonicscream", 0}, {"sonicscream", 0}, {"sonicscream", 0}, {"sonicscream", 0}, {"combatidle", 0}, {"equip", 0},
      {"sonicscream", 0}, {"sonicscream", 0}, {0, 0}}},
    {"dlc02/hmdaedra", 1, 0, /* MF_SEEKER: its left "hand" is the mouth */
     {{{0.205f, 0.194f}, {0.996f, 0.996f}}, {{0.205f, 0.194f}, {0.996f, 0.996f}}, {{0.267f, 0.167f}, {0, 0}},
      {{0.267f, 0.167f}, {0, 0}}, {{0.267f, 0.167f}, {0, 0}}, {{0.205f, 0.194f}, {0.996f, 0.996f}}, {{0.267f, 0.167f},
      {0, 0}}},
     {{"magic_lchargeenter", "magic_rchargeenter"}, {"magic_lcastff", "magic_rcastff"}, {"magic_lchargeenter",
      "magic_rchargeenter"}, {"magic_lcastff", "magic_rcastff"}, {"magic_lcastconenter", "magic_rcastconenter"},
      {"magic_lcastconloop", "magic_rcastconloop"}, {"magic_lcastconenter", "magic_rcastconenter"},
      {"magic_lcastconloop", "magic_rcastconloop"}, {"magic_lcastconenter", "magic_rcastconenter"},
      {"magic_lcastconloop", "magic_rcastconloop"}, {"magic_lchargeenter", "magic_rchargeenter"}, {"magic_lcastff",
      "magic_rcastff"}, {"magic_lcastconenter", "magic_rcastconenter"}, {"magic_lcastconloop", "magic_rcastconloop"},
      {0, 0}}},
    {"vampirelord", 1, 0, /* MF_VLORD */
     {{{0.400f, 0.400f}, {0.833f, 0.833f}}, {{0.400f, 0.400f}, {0.833f, 0.833f}}, {{0.300f, 0.300f}, {0, 0}},
      {{0.300f, 0.300f}, {0, 0}}, {{0.300f, 0.300f}, {0, 0}}, {{0.400f, 0.400f}, {0.833f, 0.833f}}, {{0.300f, 0.300f},
      {0, 0}}},
     {{"magic_fireforgetleft_charge", "magic_fireforgetright_charge"}, {"magic_fireforgetleft_release_fire",
      "magic_fireforgetright_release_fire"}, {"magic_fireforgetleft_charge", "magic_fireforgetright_charge"},
      {"magic_fireforgetleft_release_fire", "magic_fireforgetright_release_fire"}, {"magic_fireforgetleft_charge",
      "magic_fireforgetright_charge"}, {"magic_fireforgetleft_release", "magic_fireforgetright_release"},
      {"magic_fireforgetleft_charge", "magic_fireforgetright_charge"}, {"magic_fireforgetleft_release",
      "magic_fireforgetright_release"}, {"magic_fireforgetleft_charge", "magic_fireforgetright_charge"},
      {"magic_fireforgetleft_release", "magic_fireforgetright_release"}, {"magic_fireforgetleft_charge",
      "magic_fireforgetright_charge"}, {"magic_fireforgetleft_release_fire", "magic_fireforgetright_release_fire"},
      {"magic_fireforgetleft_charge", "magic_fireforgetright_charge"}, {"magic_fireforgetleft_release",
      "magic_fireforgetright_release"}, {0, 0}}}};

#endif
