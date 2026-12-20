/* Papyrus, quest, condition, story manager and speech parity (engine/script, engine/quest, engine/dialogue).
 * Everything is synthetic and built here: an index, script classes whose functions call one native each, OSKR tables for a
 * few people, quests, story nodes and topics. The expected numbers are TESV.exe's: the condition function list is its
 * script function table (opcode 0x1000 + index, the entries with an evaluator), the event members its BGSStoryManager
 * registrations, the bribe / intimidation numbers its two formulas with its default settings. */
#include "core_check.h"
#include "dialogue/dialogue.h"
#include "quest/quest.h"
#include "script/script_vm.h"

#include <osk/actor_values.h>
#include <osk/records_dialogue.h>
#include <osk/records_door.h>
#include <osk/records_quest.h>
#include <osk/script.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FCC(s) OSK_FOURCC((s)[0], (s)[1], (s)[2], (s)[3])
#define PLAYER 0x14u
#define AV_SPEECH 17 /* Speechcraft */
enum { /* the world */
    ANNA = 0x200, BORIS = 0x201, CRATE = 0x210, NPC_ANNA = 0x300, NPC_BORIS = 0x301, BASE_CRATE = 0x310, NPC_PLAYER = 7,
    TOWN = 0x400, FACTION = 0x410, VOICE_A = 0x420, VOICE_B = 0x421, VOICES = 0x422, CLASS_A = 0x430, CELL = 0x440,
    EFFECT = 0x500, KEYWORD = 0x501, SHADER = 0x502, WEATHER = 0x503, MESG = 0x504, SOUND = 0x505, INGR = 0x506, LIST = 0x507, ASSOC = 0x508,
    SWORD = 0x509, HORSE = 0x50A, SPELL = 0x50B,
    Q_STORY = 0x1000, Q_FAIL = 0x1100, Q_FAIL2 = 0x1101, Q_PLAIN = 0x1200, Q_TALK = 0x1201, SM_EVENT = 0x2000, SM_NODE = 0x2100, SM_EXTRA = 0x2200,
    T_HELLO = 0x3000, T_PERSUADE, T_BRIBE, T_THREAT, T_BRAWL, T_PLAIN, I_HELLO = 0x3100, I_YES, I_NO, I_BRIBE, I_THREAT, I_BRAWL, I_PLAIN
};

/* ---------------------------------------------------------------- tables */
static u32 pad4(u32 n) { return (n + 3u) & ~3u; }
static void *table(const char *type, u32 row, u32 n, const u32 *keys, const void *rows, const u32 *lists, u32 nl) {
    const u32 ko = sizeof(OskRecTableHeader), ro = (ko + n * 4u + 7u) & ~7u, lo = pad4(ro + n * row);
    u8 *b = (u8 *)calloc(1, lo + nl * 4u + 16u);
    OskRecTableHeader h;
    memset(&h, 0, sizeof h);
    h.magic = OSK_RECORDS_MAGIC, h.version = OSK_RECORDS_VERSION, h.rec_type = FCC(type);
    h.count = n, h.row_size = row, h.keys_offset = keys ? ko : 0, h.rows_offset = ro, h.lists_offset = lo, h.lists_count = nl;
    memcpy(b, &h, sizeof h);
    for (u32 i = 1; keys && i < n; i++) CHECK(keys[i - 1] < keys[i]);
    if (keys) memcpy(b + ko, keys, n * 4u);
    if (n * row) memcpy(b + ro, rows, n * row);
    if (nl) memcpy(b + lo, lists, nl * 4u);
    return b;
}
typedef struct Pool { char b[2048]; u32 n; } Pool;
static u32 pool_add(Pool *p, const char *s) {
    if (!p->n) p->n = 1;
    const u32 at = p->n, len = (u32)strlen(s) + 1u;
    CHECK(at + len <= sizeof p->b);
    memcpy(p->b + at, s, len);
    p->n += len;
    return at;
}

/* ---------------------------------------------------------------- scripts */
#define MAX_NAMES 600
static char s_name[MAX_NAMES][48];
static u32 s_names = 1; /* 0 = "" */
static u32 name_id(const char *s) {
    char low[48];
    u32 n = 0;
    for (; s[n] && n < 47; n++) low[n] = (char)(s[n] >= 'A' && s[n] <= 'Z' ? s[n] + 32 : s[n]);
    low[n] = 0;
    for (u32 i = 0; i < s_names; i++) if (!strcmp(s_name[i], low)) return i;
    CHECK(s_names < MAX_NAMES);
    memcpy(s_name[s_names], low, n + 1);
    return s_names++;
}
/* Natives the tests call: class, function, arguments (i f b s o), result (n i f b s o), 1 = global. */
typedef struct Nat { const char *cls, *fn, *args; char ret; u8 global; } Nat;
static const Nat kNat[] = {
    {"test", "put", "o", 'n', 1}, {"test", "nap", "i", 'i', 1},
    {"utility", "wait", "f", 'n', 1}, {"utility", "waitgametime", "f", 'n', 1}, {"utility", "gametimetostring", "f", 's', 1},
    {"objectreference", "playanimationandwait", "ss", 'b', 0}, {"objectreference", "waitforanimationevent", "s", 'b', 0},
    {"message", "show", "fffffffff", 'i', 0}, {"sound", "playandwait", "o", 'b', 0}, {"actor", "pathtoreference", "of", 'b', 0},
    {"actor", "showgiftmenu", "bobb", 'i', 0},
    {"effectshader", "play", "of", 'n', 0}, {"effectshader", "stop", "o", 'n', 0}, {"actor", "setallowflying", "b", 'n', 0}, {"actor", "isallowedtofly", "", 'b', 0},
    {"objectreference", "setdestroyed", "b", 'n', 0}, {"game", "requestsave", "", 'n', 1}, {"game", "requestautosave", "", 'n', 1},
    {"game", "setinchargen", "bbb", 'n', 1}, {"game", "addachievement", "i", 'n', 1}, {"game", "precachechargen", "", 'n', 1}, {"game", "precachechargenclear", "", 'n', 1},
    {"objectreference", "adddependentanimatedobjectreference", "o", 'b', 0}, {"objectreference", "removedependentanimatedobjectreference", "o", 'b', 0},
    {"objectreference", "hasnode", "s", 'b', 0}, {"objectreference", "playimpacteffect", "osffffbb", 'b', 0}, {"weather", "getclassification", "", 'i', 0},
    {"objectreference", "additem", "oi", 'n', 0}, {"objectreference", "removeitem", "oi", 'n', 0}, {"objectreference", "placeatme", "oi", 'o', 0},
    {"objectreference", "getbaseobject", "", 'o', 0},
    {"quest", "isstarting", "", 'b', 0}, {"quest", "isstopping", "", 'b', 0}, {"quest", "start", "", 'b', 0}, {"quest", "stop", "", 'n', 0}, {"quest", "isrunning", "", 'b', 0},
    {"actor", "getequippeditemtype", "i", 'i', 0}, {"actor", "hasmagiceffect", "o", 'b', 0}, {"actor", "hasmagiceffectwithkeyword", "o", 'b', 0},
    {"objectreference", "setscale", "f", 'n', 0}, {"objectreference", "getscale", "", 'f', 0}, {"objectreference", "setactorowner", "o", 'n', 0}, {"objectreference", "getactorowner", "", 'o', 0},
    {"objectreference", "applyhavokimpulse", "ffff", 'n', 0}, {"objectreference", "createdetectionevent", "oi", 'n', 0}, {"objectreference", "calculateencounterlevel", "i", 'i', 0},
    {"actor", "drawweapon", "", 'n', 0}, {"actor", "isweapondrawn", "", 'b', 0}, {"actor", "startsneaking", "", 'n', 0}, {"actor", "issneaking", "", 'b', 0},
    {"actor", "setunconscious", "b", 'n', 0}, {"actor", "isunconscious", "", 'b', 0}, {"actor", "setdontmove", "b", 'n', 0},
    {"actor", "setexpressionoverride", "ii", 'n', 0}, {"actor", "clearexpressionoverride", "", 'n', 0}, {"actor", "setdoingfavor", "b", 'n', 0}, {"actor", "isdoingfavor", "", 'b', 0},
    {"actor", "startdeferredkill", "", 'n', 0}, {"actor", "enddeferredkill", "", 'n', 0}, {"actor", "getkiller", "", 'o', 0}, {"actor", "unequipall", "", 'n', 0},
    {"actor", "setrelationshiprank", "oi", 'n', 0}, {"actor", "getrelationshiprank", "o", 'i', 0}, {"actor", "hasassociation", "oo", 'b', 0},
    {"actor", "hasfamilyrelationship", "o", 'b', 0}, {"actor", "hasparentrelationship", "o", 'b', 0},
    {"actor", "getbribeamount", "", 'i', 0}, {"actor", "getgoldamount", "", 'i', 0}, {"actor", "setbribed", "b", 'n', 0}, {"actor", "isbribed", "", 'b', 0},
    {"actor", "willintimidatesucceed", "", 'b', 0}, {"actor", "setintimidated", "b", 'n', 0}, {"actor", "isintimidated", "", 'b', 0},
    {"actor", "setactorvalue", "sf", 'n', 0}, {"actor", "getactorvalue", "s", 'f', 0}, {"actor", "getactorvaluepercentage", "s", 'f', 0},
    {"actor", "damageactorvalue", "sf", 'n', 0}, {"actor", "restoreactorvalue", "sf", 'n', 0}, {"actor", "modactorvalue", "sf", 'n', 0}, {"actor", "forceactorvalue", "sf", 'n', 0},
    {"game", "addperkpoints", "i", 'n', 1}, {"game", "getgamesettingfloat", "s", 'f', 1}, {"game", "getgamesettingint", "s", 'i', 1}, {"game", "getgamesettingstring", "s", 's', 1},
    {"game", "getplayerslastriddenhorse", "", 'o', 1}, {"game", "servetime", "", 'n', 1}, {"game", "triggerscreenblood", "i", 'n', 1}, {"game", "quittomainmenu", "", 'n', 1},
    {"game", "disableplayercontrols", "bbbbbbbbi", 'n', 1}, {"game", "enableplayercontrols", "bbbbbbbbi", 'n', 1},
    {"game", "ismovementcontrolsenabled", "", 'b', 1}, {"game", "isfightingcontrolsenabled", "", 'b', 1}, {"game", "iscamswitchcontrolsenabled", "", 'b', 1},
    {"game", "islookingcontrolsenabled", "", 'b', 1}, {"game", "issneakingcontrolsenabled", "", 'b', 1}, {"game", "ismenucontrolsenabled", "", 'b', 1},
    {"game", "isactivatecontrolsenabled", "", 'b', 1}, {"game", "isjournalcontrolsenabled", "", 'b', 1}, {"game", "isfasttravelcontrolsenabled", "", 'b', 1},
    {"math", "sin", "f", 'f', 1}, {"math", "cos", "f", 'f', 1}, {"math", "tan", "f", 'f', 1}, {"math", "asin", "f", 'f', 1}, {"math", "acos", "f", 'f', 1},
    {"math", "atan", "f", 'f', 1}, {"math", "degreestoradians", "f", 'f', 1}, {"math", "radianstodegrees", "f", 'f', 1},
    {"math", "logicaland", "ii", 'i', 1}, {"math", "logicalor", "ii", 'i', 1}, {"math", "logicalxor", "ii", 'i', 1}, {"math", "logicalnot", "i", 'i', 1},
    {"ingredient", "learneffect", "i", 'n', 0}, {"ingredient", "learnnexteffect", "", 'i', 0}, {"ingredient", "learnalleffects", "", 'n', 0},
    {"leveleditem", "addform", "oii", 'n', 0}, {"leveleditem", "revert", "", 'n', 0},
    {"spell", "remotecast", "ooo", 'n', 0}, {"weapon", "fire", "oo", 'n', 0}, {"debug", "setgodmode", "b", 'n', 1}, {"debug", "quitgame", "", 'n', 1}};
#define NNAT ((u32)(sizeof kNat / sizeof kNat[0]))
/* The story manager's events and the members their OnStory* event hands over (r R refs, l L locations, k form, v V numbers). */
static const struct { const char *type, *event, *args; } kEvents[] = {
    {"KILL", "onstorykillactor", "rRlvV"}, {"CLOC", "onstorychangelocation", "rlL"}, {"SCPT", "onstoryscript", "klrRvV"}, {"ADIA", "onstorydialogue", "lrR"},
    {"AIPL", "onstoryaddtoplayer", "rRlkv"}, {"REMP", "onstoryremovefromplayer", "rRlkv"}, {"LEVL", "onstoryincreaselevel", "v"}, {"CAST", "onstorycastmagic", "rRlk"},
    {"CRFT", "onstorycraftitem", "rlk"}, {"JAIL", "onstoryjail", "rklv"}, {"ASSU", "onstoryassaultactor", "rRlv"}, {"ARRT", "onstoryarrest", "rRlv"},
    {"TRES", "onstorytrespass", "rRlv"}, {"PFIN", "onstorypayfine", "rRkv"}, {"BRIB", "onstorybribenpc", "r"}, {"INTM", "onstoryintimidatenpc", "r"},
    {"FLAT", "onstoryflatternpc", "r"}, {"PRFV", "onstoryplayergetsfavor", "r"}, {"NVPE", "onstorynewvoicepower", "rk"}, {"DEAD", "onstorydiscoverdeadbody", "rRl"},
    {"ESJA", "onstoryescapejail", "lk"}, {"STIJ", "onstoryservedtime", "lkvV"}, {"CHRR", "onstoryrelationshipchange", "rRvV"}, {"LOCK", "onstorypicklock", "rR"},
    {"AFAV", "onstoryactivateactor", "lr"}, {"AHEL", "onstoryhello", "lrR"}, {"INFC", "onstoryinfection", "rk"}, {"CURE", "onstorycure", "k"},
    {"SKIL", "onstoryincreaseskill", "s"}, {"ADCR", "onstorycrimegold", "rRkvV"}};
#define NEV ((u32)(sizeof kEvents / sizeof kEvents[0]))

typedef struct Fn { u32 name, nparam, nreg, ncode, flags; u8 reg[16]; u32 code[96]; } Fn;
static Fn s_fn[256];
static u8 type_of(char c) {
    switch (c) { case 'i': return OSK_SCR_T_INT; case 'f': return OSK_SCR_T_FLOAT; case 'b': return OSK_SCR_T_BOOL; case 's': return OSK_SCR_T_STRING; case 'o': return OSK_SCR_T_OBJECT; default: return OSK_SCR_T_NONE; }
}
static u32 s_native_row[NNAT]; /* kNat index -> id in the index's table */
static u32 nat(const char *cls, const char *fn) {
    for (u32 i = 0; i < NNAT; i++) if (!strcmp(kNat[i].cls, cls) && !strcmp(kNat[i].fn, fn)) return i;
    printf("no native %s.%s in kNat\n", cls, fn);
    CHECK(0);
    return 0;
}
#define REG(n) OSK_SCR_OPERAND(OSK_SCR_OPK_REG, n)
#define IMM(n) OSK_SCR_OPERAND(OSK_SCR_OPK_IMM, n)
#define NONE_OP OSK_SCR_OPERAND(OSK_SCR_OPK_NONE, 0)
static void emit(Fn *f, u32 w) { CHECK(f->ncode < 96); f->code[f->ncode++] = w; }
static void emit_native(Fn *f, u32 k, u32 self, u32 dest, const u32 *args, u32 n) {
    emit(f, OSK_SCR_INSN(OSK_SCR_OP_CALLNATIVE, 3 + n, 0));
    emit(f, IMM(s_native_row[k]));
    emit(f, self);
    emit(f, dest);
    for (u32 i = 0; i < n; i++) emit(f, args[i]);
}
static void emit_put(Fn *f, u32 value) { emit_native(f, 0, NONE_OP, NONE_OP, &value, 1); }
static void emit_ret(Fn *f) { emit(f, OSK_SCR_INSN(OSK_SCR_OP_RETURN, 1, 0)); emit(f, NONE_OP); }
static int by_name(const void *a, const void *b) { const u32 x = ((const OskScrMethod *)a)->name, y = ((const OskScrMethod *)b)->name; return x < y ? -1 : x > y; }
/* one class payload; `extra` bytes of padding make it as big as a test wants */
static OskScrClassHeader *make_class(const char *name, const Fn *fn, u32 nfn, u32 extra) {
    const u32 cap = 4096u + nfn * 800u + extra;
    u8 *b = (u8 *)calloc(1, cap);
    u32 p = sizeof(OskScrClassHeader);
    OskScrClassHeader h;
    memset(&h, 0, sizeof h);
    h.magic = OSK_SCR_MAGIC_CLASS, h.version = OSK_SCR_VERSION, h.name = name_id(name);
    h.type_count = 6, h.type_off = p;
    for (u32 i = 0; i < 6; i++, p += sizeof(OskScrTypeRef)) { OskScrTypeRef t = {(u8)i, 0, 0, 0}; memcpy(b + p, &t, sizeof t); }
    h.var_off = h.prop_off = h.const_off = h.str_off = p;
    h.state_count = 1, h.state_off = p;
    OskScrState st = {0, nfn, p + (u32)sizeof(OskScrState)};
    memcpy(b + p, &st, sizeof st);
    p += sizeof st;
    OskScrMethod *m = (OskScrMethod *)(void *)(b + p);
    for (u32 i = 0; i < nfn; i++) m[i].name = fn[i].name, m[i].func = i;
    qsort(m, nfn, sizeof *m, by_name);
    p += nfn * (u32)sizeof *m;
    h.func_count = nfn, h.func_off = p;
    OskScrFunc *f = (OskScrFunc *)(void *)(b + p);
    p += nfn * (u32)sizeof *f;
    for (u32 i = 0; i < nfn; i++) {
        f[i].name = fn[i].name, f[i].flags = (u16)fn[i].flags, f[i].param_count = (u16)fn[i].nparam, f[i].reg_count = (u16)fn[i].nreg;
        f[i].native_id = OSK_SCR_NONE, f[i].max_args = 10, f[i].reg_type_off = p;
        for (u32 r = 0; r < fn[i].nreg; r++, p += 4) { const u32 t = fn[i].reg[r]; memcpy(b + p, &t, 4); }
    }
    h.code_off = p;
    for (u32 i = 0; i < nfn; i++) {
        f[i].code_start = h.code_words, f[i].code_words = fn[i].ncode;
        memcpy(b + p, fn[i].code, fn[i].ncode * 4u);
        p += fn[i].ncode * 4u;
        h.code_words += fn[i].ncode;
    }
    h.size = p + extra;
    CHECK(h.size <= cap);
    memcpy(b, &h, sizeof h);
    return (OskScrClassHeader *)(void *)b;
}
#define MAX_CLS 16
static OskScrClassHeader *s_cls[MAX_CLS];
static u32 s_ncls;
static void *s_index, *s_bind;
static u32 s_index_size;
static int by_native(const void *a, const void *b) {
    const OskScrNative *x = (const OskScrNative *)a, *y = (const OskScrNative *)b;
    return x->class_name != y->class_name ? (x->class_name < y->class_name ? -1 : 1) : x->func_name < y->func_name ? -1 : x->func_name > y->func_name;
}
static int by_hash(const void *a, const void *b) {
    const OskScrNameHash *x = (const OskScrNameHash *)a, *y = (const OskScrNameHash *)b;
    return x->hash != y->hash ? (x->hash < y->hash ? -1 : 1) : x->id < y->id ? -1 : x->id > y->id;
}
static int by_class(const void *a, const void *b) { const u32 x = ((const OskScrClassDir *)a)->name, y = ((const OskScrClassDir *)b)->name; return x < y ? -1 : x > y; }

#define LOCAL_MARK 4242 /* a local every calling function keeps over its call */
static void make_scripts(void) {
    OskScrNative n[NNAT];
    memset(n, 0, sizeof n);
    for (u32 i = 0; i < NNAT; i++) {
        n[i].class_name = name_id(kNat[i].cls), n[i].func_name = name_id(kNat[i].fn), n[i].flags = kNat[i].global ? OSK_SCR_FF_GLOBAL | OSK_SCR_FF_NATIVE : OSK_SCR_FF_NATIVE;
        n[i].param_count = (u8)strlen(kNat[i].args), n[i].ret_type = type_of(kNat[i].ret);
    }
    qsort(n, NNAT, sizeof n[0], by_native);
    for (u32 i = 0; i < NNAT; i++)
        for (u32 k = 0; k < NNAT; k++)
            if (n[k].class_name == name_id(kNat[i].cls) && n[k].func_name == name_id(kNat[i].fn)) s_native_row[i] = k;
    /* t_call: c<i>(self, args...): local = 4242, result = native(args), put(result), put(local) */
    for (u32 i = 0; i < NNAT; i++) {
        Fn *f = &s_fn[i];
        char nm[16];
        snprintf(nm, sizeof nm, "c%u", (unsigned)i);
        const u32 na = (u32)strlen(kNat[i].args);
        memset(f, 0, sizeof *f);
        f->name = name_id(nm), f->flags = OSK_SCR_FF_GLOBAL, f->nparam = na + 1, f->nreg = na + 3;
        f->reg[0] = OSK_SCR_T_OBJECT;
        u32 a[16];
        for (u32 k = 0; k < na; k++) f->reg[k + 1] = type_of(kNat[i].args[k]), a[k] = REG(k + 1);
        f->reg[na + 1] = OSK_SCR_T_INT, f->reg[na + 2] = type_of(kNat[i].ret);
        emit(f, OSK_SCR_INSN(OSK_SCR_OP_ASSIGN, 2, 0)), emit(f, REG(na + 1)), emit(f, IMM(LOCAL_MARK));
        emit_native(f, i, kNat[i].global ? NONE_OP : REG(0), kNat[i].ret == 'n' ? NONE_OP : REG(na + 2), a, na);
        emit_put(f, REG(na + 2));
        emit_put(f, REG(na + 1));
        emit_ret(f);
    }
    s_cls[s_ncls++] = make_class("t_call", s_fn, NNAT, 0);
    /* t_obj: slow: put 1, wait, put 3; quick: put 2; busy: put 1, put 3 */
    memset(s_fn, 0, sizeof s_fn);
    s_fn[0].name = name_id("slow"), s_fn[1].name = name_id("quick"), s_fn[2].name = name_id("nap2"), s_fn[2].nreg = 1, s_fn[2].reg[0] = OSK_SCR_T_INT;
    u32 one = IMM(1);
    emit_put(&s_fn[0], IMM(1)), emit_native(&s_fn[0], nat("utility", "wait"), NONE_OP, NONE_OP, &one, 1), emit_put(&s_fn[0], IMM(3)), emit_ret(&s_fn[0]);
    emit_put(&s_fn[1], IMM(2)), emit_ret(&s_fn[1]);
    u32 seven = IMM(7);
    emit_native(&s_fn[2], nat("test", "nap"), NONE_OP, REG(0), &seven, 1), emit_put(&s_fn[2], REG(0)), emit_ret(&s_fn[2]);
    s_cls[s_ncls++] = make_class("t_obj", s_fn, 3, 0);
    /* t_story: one function per OnStory* event that puts its arguments */
    memset(s_fn, 0, sizeof s_fn);
    for (u32 i = 0; i < NEV; i++) {
        Fn *f = &s_fn[i];
        f->name = name_id(kEvents[i].event), f->nparam = f->nreg = (u32)strlen(kEvents[i].args);
        for (u32 k = 0; k < f->nparam; k++) {
            const char c = kEvents[i].args[k];
            f->reg[k] = c == 'v' || c == 'V' ? OSK_SCR_T_INT : c == 's' ? OSK_SCR_T_STRING : OSK_SCR_T_OBJECT;
            emit_put(f, REG(k));
        }
        emit_ret(f);
    }
    Fn *init = &s_fn[NEV];
    init->name = name_id("oninit"), emit_put(init, IMM(777)), emit_ret(init);
    s_cls[s_ncls++] = make_class("t_story", s_fn, NEV + 1, 0);
    /* t_big0..5: 20 KB each */
    memset(s_fn, 0, sizeof s_fn);
    for (u32 i = 0; i < 6; i++) {
        char nm[16];
        snprintf(nm, sizeof nm, "t_big%u", (unsigned)i);
        memset(&s_fn[0], 0, sizeof s_fn[0]);
        s_fn[0].name = name_id("go"), s_fn[0].flags = OSK_SCR_FF_GLOBAL;
        emit_put(&s_fn[0], IMM(100 + i)), emit_native(&s_fn[0], nat("utility", "wait"), NONE_OP, NONE_OP, &one, 1), emit_put(&s_fn[0], IMM(200 + i)), emit_ret(&s_fn[0]);
        s_cls[s_ncls++] = make_class(nm, s_fn, 1, 20000);
    }
    /* bindings: t_story on the quests of the story manager */
    u32 forms[NEV + 2], nf = 0;
    for (u32 i = 0; i < NEV; i++) forms[nf++] = Q_STORY + i;
    forms[nf++] = Q_FAIL, forms[nf++] = Q_FAIL2;
    const u32 bsz = (u32)(sizeof(OskScrBindHeader) + nf * (sizeof(OskScrBindForm) + sizeof(OskScrBindAttach)));
    u8 *b = (u8 *)calloc(1, bsz);
    OskScrBindHeader bh = {OSK_SCR_MAGIC_BIND, OSK_SCR_VERSION, bsz, nf, sizeof(OskScrBindHeader), 0, {0, 0}};
    memcpy(b, &bh, sizeof bh);
    for (u32 i = 0; i < nf; i++) {
        const u32 at = (u32)(sizeof bh + nf * sizeof(OskScrBindForm) + i * sizeof(OskScrBindAttach));
        OskScrBindForm f = {forms[i], OSK_SCR_BK_QUST, 1, at, 0, at};
        OskScrBindAttach a = {name_id("t_story"), 0, 0, at};
        memcpy(b + sizeof bh + i * sizeof f, &f, sizeof f);
        memcpy(b + at, &a, sizeof a);
    }
    s_bind = b;
    /* names the engine looks up */
    static const char *const kMore[] = {"onbeginstate", "onendstate", "actor", "quest", "form", "referencealias", "locationalias", "alias", "ondeath", "ondying", "onactivate"};
    for (u32 i = 0; i < OSK_ARRAY_COUNT(kMore); i++) name_id(kMore[i]);
    /* index */
    const u32 cap = 1024u + s_names * (4u + 8u + 48u) + NNAT * (u32)sizeof(OskScrNative) + MAX_CLS * (u32)sizeof(OskScrClassDir);
    u8 *x = (u8 *)calloc(1, cap);
    OskScrIndexHeader h;
    memset(&h, 0, sizeof h);
    u32 p = (u32)sizeof h;
    h.magic = OSK_SCR_MAGIC_INDEX, h.version = OSK_SCR_VERSION;
    h.class_count = s_ncls, p = (p + 7u) & ~7u, h.class_off = p;
    OskScrClassDir *cd = (OskScrClassDir *)(void *)(x + p);
    for (u32 i = 0; i < s_ncls; i++) cd[i].name = s_cls[i]->name, cd[i].size = s_cls[i]->size, cd[i].key = osk_scr_class_key(s_cls[i]->name);
    qsort(cd, s_ncls, sizeof *cd, by_class);
    p += s_ncls * (u32)sizeof *cd;
    h.native_count = NNAT, h.native_off = p;
    memcpy(x + p, n, sizeof n);
    p += (u32)sizeof n;
    h.name_count = s_names, h.name_off_off = p, p += s_names * 4u;
    OskScrNameHash *nh = (OskScrNameHash *)(void *)(x + p);
    h.name_hash_off = p, p += s_names * 8u;
    for (u32 i = 0; i < s_names; i++) {
        const u32 len = (u32)strlen(s_name[i]);
        nh[i].hash = osk_scr_name_hash(s_name[i], len), nh[i].id = i;
        memcpy(x + h.name_off_off + 4u * i, &p, 4);
        memcpy(x + p, s_name[i], len + 1);
        p += len + 1;
    }
    qsort(nh, s_names, sizeof *nh, by_hash);
    h.builtin_names[OSK_SCR_BN_ONINIT] = name_id("oninit");
    h.builtin_names[OSK_SCR_BN_ONBEGINSTATE] = name_id("onbeginstate");
    h.builtin_names[OSK_SCR_BN_ONENDSTATE] = name_id("onendstate");
    h.size = s_index_size = pad4(p);
    CHECK(h.size <= cap);
    memcpy(x, &h, sizeof h);
    s_index = x;
}
static int s_loads, s_releases;
static const void *load_class(void *user, u32 name, u64 key, u32 *size) {
    (void)user, (void)key;
    for (u32 i = 0; i < s_ncls; i++) if (s_cls[i]->name == name) { s_loads++; *size = s_cls[i]->size; return s_cls[i]; }
    return NULL;
}
static void release_class(void *user, u32 name, u64 key) { (void)user, (void)name, (void)key; s_releases++; }

/* what the scripts put */
static OskScriptValue s_log[256];
static char s_text[256][24];
static u32 s_nlog;
static int n_put(OskScriptCall *c, void *u) {
    (void)u;
    if (s_nlog < 256) {
        s_log[s_nlog] = c->args[0];
        snprintf(s_text[s_nlog++], 24, "%s", c->args[0].type == OSK_SCR_T_STRING ? osk_script_string_get(c->vm, c->args[0]) : "");
    }
    return OSK_SCRIPT_DONE;
}
static int n_nap(OskScriptCall *c, void *u) { (void)u; return osk_script_call_latent(c, 99, (u32)c->args[0].v.i, 5, 2.f, 0); }
#define VM_MEM (3u << 20)
static struct { OskScriptVM *vm; void *mem; } s_vms[4];
static void free_vm(OskScriptVM *vm) {
    osk_script_vm_destroy(vm);
    for (u32 i = 0; i < 4; i++) if (s_vms[i].vm == vm) { free(s_vms[i].mem); s_vms[i].vm = NULL; s_vms[i].mem = NULL; }
}
static OskScriptVM *make_vm(u32 budget) {
    OskScriptConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.load_class = load_class;
    cfg.release_class = release_class;
    cfg.class_budget = budget;
    cfg.max_instances = 512, cfg.max_stacks = 32, cfg.max_classes = 64;
    cfg.mem = malloc(VM_MEM), cfg.mem_size = VM_MEM;
    OskScriptVM *vm = osk_script_vm_create(&cfg, s_index, s_index_size);
    CHECK(vm);
    u32 slot = 0;
    while (slot < 4 && s_vms[slot].vm) slot++;
    CHECK(slot < 4);
    s_vms[slot].vm = vm, s_vms[slot].mem = cfg.mem;
    CHECK(!osk_script_bind_native(vm, "test", "put", n_put, NULL));
    CHECK(!osk_script_bind_native(vm, "test", "nap", n_nap, NULL));
    return vm;
}
static u32 begin(OskScriptVM *vm, const char *cls, const char *fn, u32 self, const OskScriptValue *a, u32 n) {
    const u32 i = nat(cls, fn);
    char nm[16];
    OskScriptValue v[12];
    snprintf(nm, sizeof nm, "c%u", (unsigned)i);
    CHECK(n == strlen(kNat[i].args));
    v[0] = osk_script_obj(self, 0);
    for (u32 k = 0; k < n; k++) v[k + 1] = a[k];
    s_nlog = 0;
    const u32 id = osk_script_call_static(vm, osk_script_name(vm, "t_call"), osk_script_name(vm, nm), v, n + 1);
    CHECK(id);
    return id;
}

/* ---------------------------------------------------------------- records */
static OskQuestTables s_t;
static OskRecCond *s_cond;  /* the condition pool: 0..7 scratch, then the topics' */
static Pool s_strp, s_strd;
static void make_tables(void) {
    memset(&s_t, 0, sizeof s_t);
    /* people and things */
    static const u32 rk[] = {PLAYER, ANNA, BORIS, CRATE};
    OskRecRefLoc r[4];
    memset(r, 0, sizeof r);
    for (u32 i = 0; i < 4; i++) r[i].cell = CELL, r[i].scale = 1.f, r[i].flags = OSK_REFL_PERSISTENT, r[i].pos[0] = 100.f * (f32)i, r[i].location = TOWN;
    r[0].base = NPC_PLAYER, r[1].base = NPC_ANNA, r[2].base = NPC_BORIS, r[3].base = BASE_CRATE;
    r[0].flags |= OSK_REFL_ACTOR, r[1].flags |= OSK_REFL_ACTOR, r[2].flags |= OSK_REFL_ACTOR;
    r[1].rot[2] = 1.5707963f, r[3].scale = 2.f;
    s_t.refl = table("REFL", sizeof r[0], 4, rk, r, NULL, 0);
    static const u32 nk[] = {NPC_PLAYER, NPC_ANNA, NPC_BORIS};
    OskRecNpc np[3];
    memset(np, 0, sizeof np);
    np[0].name = pool_add(&s_strp, "Prisoner"), np[1].name = pool_add(&s_strp, "Anna"), np[2].name = pool_add(&s_strp, "Boris");
    for (u32 i = 0; i < 3; i++) np[i].level = (s16)(i ? 10 : 1), np[i].klass = CLASS_A, np[i].race = 0x13746, np[i].ai[1] = 2, np[i].voice = VOICE_A;
    np[1].acbs_flags = 1, np[2].ai[1] = 4, np[2].ai[3] = 3, np[2].voice = VOICE_B;
    s_t.npc = table("NPC_", sizeof np[0], 3, nk, np, NULL, 0);
    static const u32 fk[] = {NPC_PLAYER, NPC_ANNA, NPC_BORIS, BASE_CRATE, TOWN, FACTION, VOICE_A, VOICE_B, VOICES};
    const u32 ft[] = {FCC("NPC_"), FCC("NPC_"), FCC("NPC_"), FCC("ACTI"), FCC("LCTN"), FCC("FACT"), FCC("VTYP"), FCC("VTYP"), FCC("FLST")};
    s_t.fdir = table("FDIR", 4, 9, fk, ft, NULL, 0);
    static const u32 flk[] = {VOICES};
    OskRecFlst fl = {{0, 1}};
    u32 fll[] = {VOICE_B};
    s_t.flst = table("FLST", sizeof fl, 1, flk, &fl, fll, 1);
    static const u32 lk[] = {TOWN};
    OskRecLctn lc;
    memset(&lc, 0, sizeof lc);
    s_t.lctn = table("LCTN", sizeof lc, 1, lk, &lc, NULL, 0);
    static const u32 ak[] = {BASE_CRATE}; /* it opens like a gate does: three seconds */
    OskRecDoorAnim da;
    memset(&da, 0, sizeof da);
    da.flags = OSK_DOORF_SCRIPTED, da.open_s = da.close_s = 3.f;
    s_t.dran = table("DRAN", sizeof da, 1, ak, &da, NULL, 0);
    static const u32 gk[] = {0xD16A3, 0xD16A4, 0xD16A5, 0xD1953, 0xD1954};
    OskRecGlob g[5];
    memset(g, 0, sizeof g);
    static const f32 gv[5] = {10, 25, 50, 75, 100};
    for (u32 i = 0; i < 5; i++) g[i].value = gv[i], g[i].type = 'f';
    s_t.glob = table("GLOB", sizeof g[0], 5, gk, g, NULL, 0);
    /* quests: one per event; two with a required alias nobody can fill (after one that can); two ordinary ones */
    enum { NQ = NEV + 4 };
    u32 qk[NQ];
    OskRecQust q[NQ];
    OskRecQcnd qc[NQ];
    OskRecQuestAlias al[5];
    memset(q, 0, sizeof q), memset(qc, 0, sizeof qc), memset(al, 0, sizeof al);
    for (u32 i = 0; i < NEV; i++) qk[i] = Q_STORY + i, q[i].event = FCC(kEvents[i].type);
    qk[NEV] = Q_FAIL, qk[NEV + 1] = Q_FAIL2, qk[NEV + 2] = Q_PLAIN, qk[NEV + 3] = Q_TALK;
    u32 ql[4 * 16 + 4 * 16 + 4];
    memset(ql, 0, sizeof ql);
    for (u32 i = 0; i < 4; i++) {
        al[i].id = i & 1, al[i].name = pool_add(&s_strp, i & 1 ? "Nobody" : "Somebody"), al[i].alias_ref = -1;
        al[i].fill = i & 1 ? OSK_QFILL_FROM_EVENT : OSK_QFILL_FORCED_REF;
        al[i].forced = al[i].resolved = i & 1 ? 0 : (u32)ANNA;
    }
    memcpy(ql, al, 4 * sizeof al[0]);
    q[NEV].aliases.first = 0, q[NEV].aliases.count = 2, q[NEV + 1].aliases.first = 2, q[NEV + 1].aliases.count = 2;
    q[NEV].event = q[NEV + 1].event = FCC("SCPT");
    s_t.qust = table("QUST", sizeof q[0], NQ, qk, q, ql, 64);
    s_t.qcnd = table("QCND", sizeof qc[0], NQ, qk, qc, NULL, 0);
    /* story tree: event -> quest; the script event's: node(Q_FAIL), branch(node(Q_FAIL2, the event's quest)) */
    OskRecSmnd sm[2 * NEV + 2];
    u32 sk[2 * NEV + 2], sl[NEV + 2], ns = 0;
    memset(sm, 0, sizeof sm);
    u32 scpt = 0;
    for (u32 i = 0; i < NEV; i++) { sk[ns] = SM_EVENT + i, sm[ns].type = OSK_SM_EVENT, sm[ns++].event = FCC(kEvents[i].type); if (!strcmp(kEvents[i].type, "SCPT")) scpt = i; }
    for (u32 i = 0; i < NEV; i++) sk[ns] = SM_NODE + i, sm[ns].type = OSK_SM_QUEST, sm[ns].parent = SM_EVENT + i, sm[ns].quests.first = i, sm[ns++].quests.count = 1, sl[i] = Q_STORY + i;
    sl[NEV] = Q_FAIL2, sl[NEV + 1] = Q_STORY + scpt;
    OskRecSmnd *node = &sm[NEV + scpt];
    sl[scpt] = Q_FAIL; /* first child: only the quest that cannot start */
    sk[ns] = SM_EXTRA, sm[ns].type = OSK_SM_BRANCH, sm[ns].parent = SM_EVENT + scpt, sm[ns++].prev = SM_NODE + scpt;
    sk[ns] = SM_EXTRA + 1, sm[ns].type = OSK_SM_QUEST, sm[ns].parent = SM_EXTRA, sm[ns].quests.first = NEV, sm[ns++].quests.count = 2;
    CHECK(node->quests.first == scpt);
    s_t.smnd = table("SMND", sizeof sm[0], ns, sk, sm, sl, NEV + 2);
    /* topics */
    OskRecCond c[16];
    memset(c, 0, sizeof c);
    for (u32 i = 0; i < 16; i++) c[i].param3 = -1;
    c[8].func = OSK_CF_GET_ACTOR_VALUE, c[8].param1 = AV_SPEECH, c[8].op = OSK_COND_GE, c[8].flags = OSK_COND_F_USE_GLOBAL, c[8].value.glob = 0xD16A4, c[8].run_on = OSK_COND_RUN_REFERENCE, c[8].reference = PLAYER;
    s_t.cndp = table("CNDP", sizeof c[0], 16, NULL, c, NULL, 0);
    s_cond = (OskRecCond *)(void *)((u8 *)(size_t)s_t.cndp + ((const OskRecTableHeader *)s_t.cndp)->rows_offset);
    static const u32 tk[] = {T_HELLO, T_PERSUADE, T_BRIBE, T_THREAT, T_BRAWL, T_PLAIN}, ik[] = {I_HELLO, I_YES, I_NO, I_BRIBE, I_THREAT, I_BRAWL, I_PLAIN};
    static const char *const kPrompt[] = {"", "Let me through. (Persuade)", "Take this. (<BribeCost> gold)", "Or else. (Intimidate)", "A hundred says I win. (Brawl)", "Goodbye."};
    static const u32 first[] = {0, 1, 3, 4, 5, 6}, count[] = {1, 2, 1, 1, 1, 1};
    OskRecDial d[6];
    OskRecInfo in[7];
    u32 il[7], rl[7 * 4];
    memset(d, 0, sizeof d), memset(in, 0, sizeof in);
    for (u32 i = 0; i < 6; i++) {
        d[i].name = kPrompt[i][0] ? pool_add(&s_strp, kPrompt[i]) : 0;
        d[i].quest = Q_TALK, d[i].subtype = i ? FCC("CUST") : FCC("HELO"), d[i].priority = 50.f, d[i].branch = i ? 0x3200 + i : 0;
        d[i].branch_flags = i ? OSK_DIAL_BRANCH_START | 1u : 0, d[i].infos.first = first[i], d[i].infos.count = count[i];
        for (u32 k = 0; k < count[i]; k++) in[first[i] + k].topic = tk[i];
    }
    static const u32 emo[7][2] = {{5, 50}, {6, 80}, {1, 100}, {2, 10}, {3, 70}, {7, 20}, {4, 30}};
    for (u32 i = 0; i < 7; i++) {
        char line[24];
        snprintf(line, sizeof line, "Line %u", (unsigned)i);
        il[i] = ik[i];
        rl[4 * i] = pool_add(&s_strd, line), rl[4 * i + 1] = emo[i][0] | emo[i][1] << 8, rl[4 * i + 2] = 1, rl[4 * i + 3] = 0;
        in[i].responses.first = i, in[i].responses.count = 1;
    }
    in[1].cond.first = 8, in[1].cond.count = 1;
    s_t.dial = table("DIAL", sizeof d[0], 6, tk, d, il, 7);
    s_t.info = table("INFO", sizeof in[0], 7, ik, in, rl, 28);
    s_t.strp = table("STRP", 1, s_strp.n, NULL, s_strp.b, NULL, 0);
    s_t.strd = table("STRD", 1, s_strd.n, NULL, s_strd.b, NULL, 0);
}

/* ---------------------------------------------------------------- the world around the quests */
typedef struct World { OskScriptVM *vm; OskQuestSys *qs; void *mem; } World;
static World W;
static struct {
    int action[OSK_QDO_COUNT], service, service_n, saves, fx_kw;
    u32 a, b, ref, nf, stack, shown;
    f32 f[8];
    char s[64];
    s32 amount;
    f32 level[3], speech[3]; /* player, Anna, Boris */
    s32 gold;
    f32 intimidation;
    int checks, check_kind, check_passed;
    f32 light;
} G;
static int cb_action(void *u, int what, u32 ref, u32 a, u32 b, const f32 *f, u32 nf, const char *s) {
    (void)u;
    G.action[what]++, G.ref = ref, G.a = a, G.b = b, G.nf = nf;
    for (u32 i = 0; i < nf && i < 8; i++) G.f[i] = f[i];
    snprintf(G.s, sizeof G.s, "%s", s ? s : "");
    if (what == OSK_QDO_GIFT_MENU) memcpy(&G.stack, f, 4);
    return 1;
}
static int cb_query(void *u, int what, u32 ref, u32 a, u32 b, const char *s, f32 *v) {
    (void)u, (void)ref, (void)b;
    if (what == OSK_QASK_HAS_NODE) { *v = !strcmp(s, "NPC Head"); return 1; }
    if (what == OSK_QASK_ENCOUNTER_LEVEL) { *v = 10.f + (f32)a; return 1; }
    return 0;
}
static int cb_effect(void *u, u32 ref, u32 mgef, u32 keyword) { (void)u; G.fx_kw += keyword != 0; return ref == BORIS && (mgef == EFFECT || keyword == KEYWORD); }
static s32 cb_weather(void *u, u32 w) { (void)u; return w == WEATHER ? 3 : -1; }
static s32 cb_eqtype(void *u, u32 actor, int hand) { (void)u; return actor == PLAYER ? (hand ? 7 : 10) : actor == BORIS ? (hand ? 5 : 0) : -1; }
static int cb_path(void *u, u32 actor, u32 target, f32 run, u32 stack) { (void)u, (void)run; G.ref = actor, G.a = target, G.stack = stack, G.shown++; return 1; }
static int cb_save(void *u, int autosave) { (void)u; G.saves += autosave ? 10 : 1; return 1; }
static int cb_rel(void *u, u32 a, u32 b, u32 i, OskQuestRelation *o) { /* Anna is Boris' mother, and his friend */
    (void)u;
    if (i || !((a == NPC_ANNA && (b == NPC_BORIS || !b)) || (a == NPC_BORIS && (b == NPC_ANNA || !b)))) return 0;
    o->rank = 1, o->assoc = ASSOC, o->family = 1, o->parent = a == NPC_ANNA;
    return 1;
}
static f32 cb_perk(void *u, u32 actor, int entry, u32 target, f32 v) { (void)u, (void)actor, (void)target; return entry == 43 ? v * G.intimidation : v; }
static void cb_service(void *u, int s, u32 actor, s32 amount) { (void)u, (void)actor; G.service = s, G.amount = amount, G.service_n++; }
static int cb_gmst(void *u, const char *n, f32 *f, s32 *i, const char **s) {
    (void)u;
    if (!strcmp(n, "fTest")) { *f = 2.5f; return 1; }
    if (!strcmp(n, "iTest")) { *i = 12; return 1; }
    if (!strcmp(n, "sTest")) { *s = "words"; return 1; }
    return 0;
}
static int who(u32 a) { return a == PLAYER ? 0 : a == ANNA ? 1 : a == BORIS ? 2 : -1; }
static int av_get(void *u, u32 a, int av, int base, f32 *out) { (void)u, (void)base; if (av != AV_SPEECH || who(a) < 0) return 0; *out = G.speech[who(a)]; return 1; }
static s32 av_level(void *u, u32 a) { (void)u; return who(a) < 0 ? -1 : (s32)G.level[who(a)]; }
static s32 item_count(void *u, u32 c, u32 item) { (void)u; return c == PLAYER && item == 0xF ? G.gold : -1; }
enum { LVL_GOLD = 0x520, LVL_TWO = 0x521, LVL_NOTHING = 0x522, GOLD = 0xF, AXE = 0x523 }; /* issue #29: levelled lists */
static int item_roll(void *u, u32 list, s32 count, u32 *form, s32 *n, u32 cap) {
    (void)u;
    CHECK(cap >= 2 && count > 0);
    if (list == LVL_GOLD) { form[0] = GOLD, n[0] = 250 * count; return 1; }
    if (list == LVL_TWO) { form[0] = AXE, n[0] = count, form[1] = GOLD, n[1] = 5; return 2; }
    return list == LVL_NOTHING ? 0 : -1;
}
static s32 held(World *w, u32 ref, u32 item) {
    u32 it[32];
    s32 n[32], sum = 0;
    for (u32 i = 0, k = osk_quest_held_items(w->qs, ref, it, n, 32); i < k; i++) {
        CHECK(it[i] < LVL_GOLD || it[i] > LVL_NOTHING); /* never the list itself */
        if (it[i] == item) sum += n[i];
    }
    return sum;
}
static int world_cond(void *u, u32 func, u32 ref, u32 p1, u32 p2, f32 *v) {
    (void)u, (void)p1, (void)p2;
    if (func == 711 && ref == PLAYER) { *v = G.light; return 1; }
    return 0;
}
static int h_message(void *u, u32 form, const f32 *a, u32 n, u32 stack) { (void)u, (void)form, (void)a, (void)n; G.stack = stack, G.shown++; return 1; }
static int h_sound(void *u, u32 form, u32 ref, u32 stack) { (void)u, (void)form, (void)ref; G.stack = stack, G.shown++; return 1; }
static void world_open(World *w, int callbacks, u32 slice_us) {
    w->vm = make_vm(0);
    OskQuestConfig cfg;
    osk_quest_default_config(&cfg);
    cfg.vm = w->vm, cfg.bindings = s_bind, cfg.tables = s_t, cfg.assume_loaded = 1, cfg.start_slice_us = slice_us, cfg.instant_scenes = 0;
    cfg.hooks.message_show = h_message, cfg.hooks.sound_wait = h_sound;
    cfg.mem_size = osk_quest_sys_mem_size(&cfg);
    cfg.mem = w->mem = malloc(cfg.mem_size);
    w->qs = osk_quest_sys_create(&cfg);
    CHECK(w->qs);
    static const OskQuestAvFns av = {av_get, NULL, NULL, av_level, NULL};
    OskQuestItemFns it;
    OskQuestWorldFns wf;
    memset(&it, 0, sizeof it), memset(&wf, 0, sizeof wf);
    it.count = item_count, it.roll = item_roll, wf.condition = world_cond;
    osk_quest_sys_set_av_fns(w->qs, &av);
    osk_quest_sys_set_item_fns(w->qs, &it);
    osk_quest_sys_set_world_fns(w->qs, &wf);
    if (callbacks) {
        OskQuestCallbacks cb;
        memset(&cb, 0, sizeof cb);
        cb.action = cb_action, cb.query = cb_query, cb.active_effect = cb_effect, cb.weather_class = cb_weather, cb.equipped_type = cb_eqtype;
        cb.path_to = cb_path, cb.save_request = cb_save, cb.relationship = cb_rel, cb.perk_entry = cb_perk, cb.service = cb_service, cb.game_setting = cb_gmst;
        osk_quest_sys_set_callbacks(w->qs, &cb);
    }
    const f32 pos[3] = {0, 0, 0};
    osk_quest_sys_set_player(w->qs, pos, 0, CELL);
    osk_quest_sys_set_player_location(w->qs, TOWN);
}
static void world_close(World *w) { osk_quest_sys_destroy(w->qs); free_vm(w->vm); free(w->mem); memset(w, 0, sizeof *w); }
/* calls a native from a script and returns what the script got (s_said: as a string) */
static const char *s_said;
static OskScriptValue call(const char *cls, const char *fn, u32 self, u32 n, const OskScriptValue *a) {
    const u32 id = begin(W.vm, cls, fn, self, a, n);
    osk_script_run(W.vm, 0.f, 0, 0);
    for (u32 i = 1; i < s_nlog && !osk_script_stack_alive(W.vm, id); i++) /* an event the call raised may have put things too */
        if (s_log[i].type == OSK_SCR_T_INT && s_log[i].v.i == LOCAL_MARK) { s_said = s_text[i - 1]; return s_log[i - 1]; }
    printf("%s.%s: the call did not come back\n", cls, fn);
    CHECK(0);
    return s_log[0];
}
#define O(x) osk_script_obj((x), 0)
#define I(x) osk_script_int(x)
#define F(x) osk_script_float(x)
#define B(x) osk_script_bool(x)
#define S(x) osk_script_string(W.vm, (x))
#define ARGS(...) (OskScriptValue[]){__VA_ARGS__}
#define CALL(cls, fn, self, ...) call(cls, fn, self, (u32)(sizeof(ARGS(__VA_ARGS__)) / sizeof(OskScriptValue)), ARGS(__VA_ARGS__))
#define CALL0(cls, fn, self) call(cls, fn, self, 0, NULL)
static int near(f32 a, f32 b) { return fabsf(a - b) < 1e-3f * (1.f + fabsf(b)); }

/* ---------------------------------------------------------------- 1: the VM */
static u8 s_blob[4 << 20];
static u32 find_tag(const u8 *b, u32 n, const char *tag) { for (u32 i = 0; i + 4 <= n; i++) if (!memcmp(b + i, tag, 4)) return i; return 0; }
static void test_vm_saves(void) {
    OskScriptVM *vm = make_vm(0);
    /* a named latent wait: goes on waiting after the load with the time it had left, and can be answered */
    const OskScriptValue seven = I(7);
    for (int mode = 0; mode < 3; mode++) { /* 0 answered, 1 times out, 2 a save without the section */
        osk_script_reset(vm);
        begin(vm, "test", "nap", 0, &seven, 1);
        osk_script_run(vm, 0.f, 0, 0), osk_script_run(vm, 0.5f, 0, 0);
        CHECK(s_nlog == 0 && osk_script_latent_count(vm, 99) == 1 && osk_script_latent_count(vm, 0) == 1 && !osk_script_latent_count(vm, 98));
        u32 n = osk_script_save(vm, s_blob, sizeof s_blob);
        const u32 at = find_tag(s_blob, n, "STKX");
        CHECK(n && at);
        if (mode == 2) { /* as written before there was one */
            OskScrSaveHeader h;
            memcpy(&h, s_blob, sizeof h);
            h.section_count--, h.size -= n - at;
            memcpy(s_blob, &h, sizeof h);
            n = at;
        }
        OskScriptVM *v2 = make_vm(0);
        CHECK(!osk_script_load(v2, s_blob, n));
        OskScriptStats st;
        osk_script_stats(v2, &st);
        CHECK(st.stacks_restored == 1 && !st.stacks_dropped_on_load);
        s_nlog = 0;
        if (mode == 2) { osk_script_run(v2, 0.f, 0, 0); CHECK(s_nlog == 2 && s_log[0].v.i == 0 && s_log[1].v.i == LOCAL_MARK); }
        else {
            osk_script_run(v2, 1.f, 0, 0);
            CHECK(!s_nlog && osk_script_latent_count(v2, 99) == 1);
            if (mode == 0) CHECK(!osk_script_latent_resume(v2, 99, 8, 5, I(1)) && osk_script_latent_resume(v2, 99, 7, 5, I(31)) == 1);
            else osk_script_run(v2, 0.6f, 0, 0);
            osk_script_run(v2, 0.f, 0, 0);
            CHECK(s_nlog == 2 && s_log[0].v.i == (mode ? 0 : 31) && s_log[1].v.i == LOCAL_MARK && !osk_script_latent_count(v2, 0));
        }
        free_vm(v2);
    }
    /* Utility.Wait needs nothing new in the save: older builds read it, and the rest of the time is kept */
    osk_script_reset(vm);
    const OskScriptInst ob = osk_script_instance_create(vm, 0x900, 0, osk_script_name(vm, "t_obj"));
    CHECK(ob);
    s_nlog = 0;
    osk_script_send_event_to(vm, ob, osk_script_name(vm, "slow"), NULL, 0);
    osk_script_run(vm, 0.f, 0, 0);
    osk_script_run(vm, 0.6f, 0, 0);
    CHECK(s_nlog == 1);
    const u32 n = osk_script_save(vm, s_blob, sizeof s_blob);
    CHECK(n && !find_tag(s_blob, n, "STKX"));
    OskScriptVM *v2 = make_vm(0);
    CHECK(!osk_script_load(v2, s_blob, n));
    osk_script_run(v2, 0.3f, 0, 0);
    CHECK(s_nlog == 1);
    osk_script_run(v2, 0.2f, 0, 0);
    CHECK(s_nlog == 2 && s_log[1].v.i == 3);
    free_vm(v2);
    /* cut short files are refused, not run */
    for (u32 cut = 8; cut < n; cut += 7) { OskScriptVM *v = make_vm(0); osk_script_load(v, s_blob, cut); osk_script_run(v, 1.f, 0, 1000); free_vm(v); }
    free_vm(vm);
}
static void test_vm_locks(void) { /* a latent call lets the object's other events in; they do not mix otherwise */
    OskScriptVM *vm = make_vm(0);
    const OskScriptInst a = osk_script_instance_create(vm, 0x900, 0, osk_script_name(vm, "t_obj"));
    s_nlog = 0;
    osk_script_send_event_to(vm, a, osk_script_name(vm, "slow"), NULL, 0);
    osk_script_send_event_to(vm, a, osk_script_name(vm, "quick"), NULL, 0);
    for (int i = 0; i < 8; i++) osk_script_run(vm, 0.25f, 0, 0);
    CHECK(s_nlog == 3 && s_log[0].v.i == 1 && s_log[1].v.i == 2 && s_log[2].v.i == 3);
    /* cut off by the budget in the middle of a function: the object's next event waits for the end of it */
    s_nlog = 0;
    osk_script_send_event_to(vm, a, osk_script_name(vm, "quick"), NULL, 0);
    osk_script_send_event_to(vm, a, osk_script_name(vm, "slow"), NULL, 0);
    for (int i = 0; i < 40; i++) osk_script_run(vm, 0.1f, 0, 1);
    CHECK(s_nlog == 3 && s_log[0].v.i == 2 && s_log[1].v.i == 1 && s_log[2].v.i == 3);
    free_vm(vm);
}
static void test_vm_lru(void) {
    OskScriptVM *vm = make_vm(0);
    OskScriptStats st;
    const u32 go = osk_script_name(vm, "go");
    u32 big[6];
    s_nlog = 0, s_loads = s_releases = 0;
    for (u32 i = 0; i < 6; i++) {
        char nm[16];
        snprintf(nm, sizeof nm, "t_big%u", (unsigned)i);
        big[i] = osk_script_name(vm, nm);
        if (i < 5) CHECK(osk_script_call_static(vm, big[i], go, NULL, 0));
        osk_script_run(vm, 0.f, 0, 0), osk_script_run(vm, i < 4 ? 2.f : 0.f, 0, 0); /* the fifth is still waiting */
    }
    CHECK(osk_script_instance_create(vm, 0x901, 0, big[5]));
    osk_script_call_static(vm, big[0], go, NULL, 0); /* the first is the one used last */
    osk_script_run(vm, 0.f, 0, 0), osk_script_run(vm, 0.9f, 0, 0);
    osk_script_stats(vm, &st);
    CHECK(st.class_bytes > 120000 && !st.class_evictions && s_releases == 0);
    /* room for four: the two used longest ago go */
    CHECK(osk_script_trim_classes(vm, st.class_bytes - 30000) >= 40000);
    CHECK(!osk_script_class_loaded(vm, big[1]) && !osk_script_class_loaded(vm, big[2]) && osk_script_class_loaded(vm, big[3]));
    osk_script_trim_classes(vm, 0);
    CHECK(!osk_script_class_loaded(vm, big[3]) && osk_script_class_loaded(vm, big[0]) && osk_script_class_loaded(vm, big[4]) && osk_script_class_loaded(vm, big[5]));
    CHECK(s_releases == 3);
    osk_script_run(vm, 1.f, 0, 0); /* the waiting ones go on */
    /* and back on demand */
    const int loads = s_loads;
    s_nlog = 0;
    CHECK(osk_script_call_static(vm, big[2], go, NULL, 0));
    osk_script_run(vm, 0.f, 0, 0), osk_script_run(vm, 1.1f, 0, 0);
    CHECK(s_loads == loads + 1 && s_nlog == 2 && s_log[0].v.i == 102 && s_log[1].v.i == 202);
    osk_script_stats(vm, &st);
    CHECK(st.class_evictions == 3 && st.class_reloads == 1 && !st.errors);
    free_vm(vm);
    /* by itself, over the budget: classes not used for a while */
    vm = make_vm(50000);
    for (u32 i = 0; i < 4; i++) osk_script_call_static(vm, big[i], go, NULL, 0);
    for (u32 i = 0; i < 900; i++) osk_script_run(vm, 0.033f, 0, 0);
    osk_script_stats(vm, &st);
    CHECK(st.class_evictions >= 2 && st.class_bytes <= 50000);
    free_vm(vm);
}
/* Waits of the game's own natives over a quest save. */
static void test_latent_natives(void) {
    enum { WAIT, GAMETIME, ANIM_EVENT, PLAY_ANIM, MESSAGE, SOUND_WAIT, PATH, GIFT, N };
    for (int k = 0; k < N; k++) {
        memset(&G, 0, sizeof G);
        world_open(&W, 1, 0);
        const OskScriptValue f1 = F(1.f), f2 = F(2.f), two[2] = {S("Open"), S("Done")}, gift[4] = {B(1), O(0), B(0), B(0)}, to[2] = {O(CRATE), F(1.f)}, at = O(CRATE);
        OskScriptValue nine[9];
        for (int i = 0; i < 9; i++) nine[i] = F(0.f);
        switch (k) {
        case WAIT: begin(W.vm, "utility", "wait", 0, &f1, 1); break;
        case GAMETIME: begin(W.vm, "utility", "waitgametime", 0, &f2, 1); break;
        case ANIM_EVENT: begin(W.vm, "objectreference", "waitforanimationevent", CRATE, &two[1], 1); break;
        case PLAY_ANIM: begin(W.vm, "objectreference", "playanimationandwait", CRATE, two, 2); break;
        case MESSAGE: begin(W.vm, "message", "show", MESG, nine, 9); break;
        case SOUND_WAIT: begin(W.vm, "sound", "playandwait", SOUND, &at, 1); break;
        case PATH: begin(W.vm, "actor", "pathtoreference", ANNA, to, 2); break;
        default: begin(W.vm, "actor", "showgiftmenu", ANNA, gift, 4); break;
        }
        osk_quest_sys_update(W.qs, 0.f, 0);
        osk_quest_sys_update(W.qs, 0.5f, 0);
        osk_quest_sys_update(W.qs, 0.1f, 0);
        if (s_nlog) { printf("latent %d did not wait\n", k); CHECK(0); }
        const u32 shown = G.shown + (u32)G.action[OSK_QDO_GIFT_MENU], n = osk_quest_save(W.qs, s_blob, sizeof s_blob);
        CHECK(n);
        world_close(&W);
        world_open(&W, 1, 0);
        CHECK(!osk_quest_load(W.qs, s_blob, n));
        osk_quest_sys_update(W.qs, 0.05f, 0);
        s32 want = 0;
        const u32 again = G.shown + (u32)G.action[OSK_QDO_GIFT_MENU];
        if (k != SOUND_WAIT) CHECK(s_nlog == 0);
        switch (k) {
        case WAIT: osk_quest_sys_update(W.qs, 0.2f, 0); CHECK(!s_nlog); osk_quest_sys_update(W.qs, 0.5f, 0); break;
        case GAMETIME: osk_quest_sys_update(W.qs, 200.f, 0); CHECK(!s_nlog); osk_quest_sys_update(W.qs, 170.f, 0); break;
        case ANIM_EVENT: case PLAY_ANIM: osk_quest_anim_event(W.qs, CRATE, "Other"); CHECK(!s_nlog); osk_quest_anim_event(W.qs, CRATE, "done"); want = 1; break;
        case MESSAGE: CHECK(again == shown + 1); osk_quest_message_done(W.qs, G.stack, 2); want = 2; break;
        case SOUND_WAIT: want = 1; break; /* it is over */
        case PATH: CHECK(again == shown + 1 && G.a == CRATE); osk_quest_path_done(W.qs, G.stack, 1); want = 1; break;
        default: CHECK(again == shown + 1); osk_quest_gift_menu_done(W.qs, G.stack, 35); want = 35; break;
        }
        osk_quest_sys_update(W.qs, 0.01f, 0);
        if (s_nlog != 2 || s_log[0].v.i != want || s_log[1].v.i != LOCAL_MARK) { printf("latent %d: %u values, %d\n", k, (unsigned)s_nlog, (int)s_log[0].v.i); CHECK(0); }
        world_close(&W);
    }
    /* nobody sends the event: false, after a while, not for ever */
    world_open(&W, 1, 0);
    const OskScriptValue ev = S("Never");
    begin(W.vm, "objectreference", "waitforanimationevent", ANNA, &ev, 1);
    for (int i = 0; i < 100; i++) osk_quest_sys_update(W.qs, 0.1f, 0);
    CHECK(s_nlog == 2 && !s_log[0].v.i);
    world_close(&W);
}

/* ---------------------------------------------------------------- 2: natives */
static void test_natives(void) {
    memset(&G, 0, sizeof G);
    G.level[0] = 20, G.level[1] = G.level[2] = 10, G.speech[0] = 40, G.speech[1] = G.speech[2] = 15, G.intimidation = 1.f;
    world_open(&W, 1, 0);
    for (u32 i = 0; i < NNAT; i++) if (!osk_script_native_bound(W.vm, s_native_row[i])) { printf("unbound: %s.%s\n", kNat[i].cls, kNat[i].fn); CHECK(0); }
    /* what were stubs */
    u32 sh[4];
    f32 left[4];
    CALL("effectshader", "play", SHADER, O(ANNA), F(3.f));
    CHECK(G.action[OSK_QDO_SHADER] == 1 && G.ref == ANNA && G.a == SHADER && G.b == 1);
    CHECK(osk_quest_effect_shaders(W.qs, ANNA, sh, left, 4) == 1 && sh[0] == SHADER && near(left[0], 3.f));
    osk_quest_sys_update(W.qs, 4.f, 0);
    CHECK(osk_quest_effect_shaders(W.qs, ANNA, sh, left, 4) == 0);
    CALL("effectshader", "play", SHADER, O(ANNA), F(-1.f));
    osk_quest_sys_update(W.qs, 60.f, 0);
    CHECK(osk_quest_effect_shaders(W.qs, ANNA, sh, left, 4) == 1 && left[0] < 0);
    CALL("effectshader", "stop", SHADER, O(ANNA));
    CHECK(osk_quest_effect_shaders(W.qs, ANNA, sh, left, 4) == 0 && G.b == 0);
    CHECK(CALL0("actor", "isallowedtofly", ANNA).v.i == 1);
    CALL("actor", "setallowflying", ANNA, B(0));
    CHECK(CALL0("actor", "isallowedtofly", ANNA).v.i == 0 && CALL0("actor", "isallowedtofly", BORIS).v.i == 1);
    CALL("objectreference", "setdestroyed", CRATE, B(1));
    CHECK(osk_quest_actor_state(W.qs, CRATE) & OSK_QAS_DESTROYED);
    CALL0("game", "requestsave", 0), CALL0("game", "requestautosave", 0);
    CHECK(G.saves == 11 && !osk_quest_take_save_request(W.qs));
    int a = 0, b = 0, c = 0;
    CHECK(!osk_quest_in_chargen(W.qs, &a, &b, &c));
    CALL("game", "setinchargen", 0, B(1), B(0), B(1));
    CHECK(osk_quest_in_chargen(W.qs, &a, &b, &c) && a && !b && c);
    CALL("game", "addachievement", 0, I(5));
    CHECK(G.action[OSK_QDO_ACHIEVEMENT] == 1 && G.a == 5);
    CALL0("game", "precachechargen", 0);
    CHECK(G.action[OSK_QDO_CHARGEN_PRECACHE] == 1 && G.a == 1);
    CALL0("game", "precachechargenclear", 0);
    CHECK(G.action[OSK_QDO_CHARGEN_PRECACHE] == 2 && G.a == 0);
    CHECK(CALL("objectreference", "adddependentanimatedobjectreference", CRATE, O(ANNA)).v.i == 1);
    CHECK(CALL("objectreference", "adddependentanimatedobjectreference", CRATE, O(BORIS)).v.i == 1);
    u32 dep[4];
    CHECK(osk_quest_dependent_refs(W.qs, CRATE, dep, 4) == 2);
    CHECK(CALL("objectreference", "removedependentanimatedobjectreference", CRATE, O(ANNA)).v.i == 1);
    CHECK(osk_quest_dependent_refs(W.qs, CRATE, dep, 4) == 1 && dep[0] == BORIS);
    CHECK(CALL("objectreference", "hasnode", ANNA, S("NPC Head")).v.i == 1 && CALL("objectreference", "hasnode", ANNA, S("Tail")).v.i == 0);
    CHECK(CALL("objectreference", "playimpacteffect", ANNA, O(EFFECT), S("NPC Head"), F(0), F(0), F(-1), F(512), B(1), B(0)).v.i == 1);
    CHECK(G.action[OSK_QDO_IMPACT] == 1 && G.f[2] == -1.f && G.f[3] == 512.f && !strcmp(G.s, "NPC Head"));
    CHECK(CALL0("weather", "getclassification", WEATHER).v.i == 3 && CALL0("weather", "getclassification", 0x999).v.i == -1);
    CHECK(CALL("actor", "getequippeditemtype", PLAYER, I(1)).v.i == 7 && CALL("actor", "getequippeditemtype", PLAYER, I(0)).v.i == 10);
    CHECK(CALL("actor", "getequippeditemtype", BORIS, I(1)).v.i == 5);
    CHECK(CALL("actor", "hasmagiceffect", BORIS, O(EFFECT)).v.i == 1 && CALL("actor", "hasmagiceffect", ANNA, O(EFFECT)).v.i == 0);
    CHECK(CALL("actor", "hasmagiceffectwithkeyword", BORIS, O(KEYWORD)).v.i == 1 && G.fx_kw);
    /* a quest's life */
    CHECK(!CALL0("quest", "isrunning", Q_PLAIN).v.i && CALL0("quest", "start", Q_PLAIN).v.i == 1);
    CHECK(CALL0("quest", "isrunning", Q_PLAIN).v.i && !CALL0("quest", "isstarting", Q_PLAIN).v.i && !CALL0("quest", "isstopping", Q_PLAIN).v.i);
    CALL0("quest", "stop", Q_PLAIN);
    osk_quest_sys_update(W.qs, 0.1f, 0);
    CHECK(!osk_quest_is_running(W.qs, Q_PLAIN));
    /* actors */
    CALL0("actor", "drawweapon", ANNA);
    CHECK(G.action[OSK_QDO_DRAW_WEAPON] == 1 && CALL0("actor", "isweapondrawn", ANNA).v.i == 1 && !CALL0("actor", "isweapondrawn", BORIS).v.i);
    CALL0("actor", "startsneaking", ANNA);
    CHECK(CALL0("actor", "issneaking", ANNA).v.i == 1);
    CALL("actor", "setunconscious", ANNA, B(1));
    CHECK(CALL0("actor", "isunconscious", ANNA).v.i == 1);
    CALL("actor", "setunconscious", ANNA, B(0));
    CHECK(!CALL0("actor", "isunconscious", ANNA).v.i);
    CALL("actor", "setdontmove", ANNA, B(1));
    CHECK(osk_quest_actor_state(W.qs, ANNA) & OSK_QAS_DONT_MOVE);
    s32 mood = -1, strength = -1;
    CALL("actor", "setexpressionoverride", ANNA, I(5), I(60));
    CHECK(osk_quest_expression(W.qs, ANNA, &mood, &strength) && mood == 5 && strength == 60);
    CALL0("actor", "clearexpressionoverride", ANNA);
    CHECK(!osk_quest_expression(W.qs, ANNA, &mood, &strength));
    CALL("actor", "setdoingfavor", ANNA, B(1));
    CHECK(CALL0("actor", "isdoingfavor", ANNA).v.i == 1 && G.service == OSK_QSVC_FAVOR && G.amount == 1);
    CALL0("actor", "unequipall", ANNA);
    CHECK(G.action[OSK_QDO_UNEQUIP_ALL] == 1);
    CHECK(CALL("actor", "getrelationshiprank", ANNA, O(BORIS)).v.i == 1); /* the record's */
    CALL("actor", "setrelationshiprank", ANNA, O(BORIS), I(-3));
    CHECK(CALL("actor", "getrelationshiprank", ANNA, O(BORIS)).v.i == -3);
    CHECK(CALL("actor", "hasassociation", ANNA, O(ASSOC), O(BORIS)).v.i == 1 && !CALL("actor", "hasassociation", ANNA, O(ASSOC), O(PLAYER)).v.i);
    CHECK(CALL("actor", "hasfamilyrelationship", BORIS, O(ANNA)).v.i == 1);
    CHECK(CALL("actor", "hasparentrelationship", ANNA, O(BORIS)).v.i != CALL("actor", "hasparentrelationship", BORIS, O(ANNA)).v.i);
    CALL("actor", "setactorvalue", ANNA, S("Health"), F(200.f));
    CALL("actor", "damageactorvalue", ANNA, S("Health"), F(50.f));
    CHECK(near(CALL("actor", "getactorvalue", ANNA, S("Health")).v.f, 150.f) && near(CALL("actor", "getactorvaluepercentage", ANNA, S("Health")).v.f, 0.75f));
    CALL("actor", "restoreactorvalue", ANNA, S("Health"), F(500.f));
    CHECK(near(CALL("actor", "getactorvalue", ANNA, S("Health")).v.f, 200.f)); /* never over the maximum */
    /* a killed actor under StartDeferredKill dies at its end */
    CALL0("actor", "startdeferredkill", BORIS);
    CHECK(!osk_quest_actor_killed(W.qs, BORIS, PLAYER) && !osk_quest_ref_dead(W.qs, BORIS) && (osk_quest_actor_state(W.qs, BORIS) & OSK_QAS_DEFERRED_DEAD));
    CALL0("actor", "enddeferredkill", BORIS);
    CHECK(osk_quest_ref_dead(W.qs, BORIS) && CALL0("actor", "getkiller", BORIS).v.u == PLAYER);
    /* references */
    CHECK(near(CALL0("objectreference", "getscale", CRATE).v.f, 2.f));
    CALL("objectreference", "setscale", CRATE, F(0.5f));
    CHECK(near(CALL0("objectreference", "getscale", CRATE).v.f, 0.5f) && near(osk_quest_ref_scale(W.qs, CRATE), 0.5f) && G.action[OSK_QDO_SCALE] == 1);
    CALL("objectreference", "setactorowner", CRATE, O(NPC_ANNA));
    CHECK(CALL0("objectreference", "getactorowner", CRATE).v.u == NPC_ANNA);
    CALL("objectreference", "applyhavokimpulse", CRATE, F(1), F(0), F(0), F(80));
    CHECK(G.action[OSK_QDO_HAVOK_IMPULSE] == 1 && G.f[3] == 80.f);
    CALL("objectreference", "createdetectionevent", CRATE, O(ANNA), I(25));
    CHECK(G.action[OSK_QDO_DETECTION] == 1 && G.a == ANNA && G.b == 25);
    CHECK(CALL("objectreference", "calculateencounterlevel", CRATE, I(4)).v.i == 14);
    /* game, maths, debug */
    CHECK(CALL("game", "getgamesettingfloat", 0, S("fTest")).v.f == 2.5f && CALL("game", "getgamesettingint", 0, S("iTest")).v.i == 12);
    CALL("game", "getgamesettingstring", 0, S("sTest"));
    CHECK(!strcmp(s_said, "words"));
    CALL("game", "addperkpoints", 0, I(3));
    CHECK(G.action[OSK_QDO_PERK_POINTS] == 1 && G.a == 3);
    osk_quest_set_last_horse(W.qs, HORSE);
    CHECK(CALL0("game", "getplayerslastriddenhorse", 0).v.u == HORSE);
    CALL0("game", "servetime", 0), CALL("game", "triggerscreenblood", 0, I(10)), CALL0("game", "quittomainmenu", 0), CALL("debug", "setgodmode", 0, B(1)), CALL0("debug", "quitgame", 0);
    CHECK(G.action[OSK_QDO_SERVE_TIME] && G.action[OSK_QDO_SCREEN_BLOOD] && G.action[OSK_QDO_MAIN_MENU] && G.action[OSK_QDO_GOD_MODE] && G.action[OSK_QDO_QUIT]);
    static const char *const kCtl[] = {"ismovementcontrolsenabled", "isfightingcontrolsenabled", "iscamswitchcontrolsenabled", "islookingcontrolsenabled",
                                       "issneakingcontrolsenabled", "ismenucontrolsenabled", "isactivatecontrolsenabled", "isjournalcontrolsenabled"};
    for (u32 i = 0; i < 8; i++) {
        OskScriptValue d[9];
        for (u32 k = 0; k < 8; k++) d[k] = B(k == i);
        d[8] = I(0);
        CHECK(CALL0("game", kCtl[i], 0).v.i == 1);
        call("game", "disableplayercontrols", 0, 9, d);
        for (u32 k = 0; k < 8; k++) CHECK(CALL0("game", kCtl[k], 0).v.i == (k != i));
        call("game", "enableplayercontrols", 0, 9, d);
    }
    CHECK(near(CALL("math", "sin", 0, F(30.f)).v.f, 0.5f) && near(CALL("math", "cos", 0, F(60.f)).v.f, 0.5f) && near(CALL("math", "tan", 0, F(45.f)).v.f, 1.f)); /* degrees */
    CHECK(near(CALL("math", "asin", 0, F(0.5f)).v.f, 30.f) && near(CALL("math", "acos", 0, F(0.5f)).v.f, 60.f) && near(CALL("math", "atan", 0, F(1.f)).v.f, 45.f));
    CHECK(near(CALL("math", "degreestoradians", 0, F(180.f)).v.f, 3.14159265f) && near(CALL("math", "radianstodegrees", 0, F(3.14159265f)).v.f, 180.f));
    CHECK(CALL("math", "logicaland", 0, I(12), I(10)).v.i == 8 && CALL("math", "logicalor", 0, I(12), I(10)).v.i == 14);
    CHECK(CALL("math", "logicalxor", 0, I(12), I(10)).v.i == 6 && CALL("math", "logicalnot", 0, I(0)).v.i == -1);
    CALL("ingredient", "learneffect", INGR, I(2));
    CHECK(osk_quest_ingredient_known(W.qs, INGR) == 4);
    CHECK(CALL0("ingredient", "learnnexteffect", INGR).v.i == 0 && CALL0("ingredient", "learnnexteffect", INGR).v.i == 1 && CALL0("ingredient", "learnnexteffect", INGR).v.i == 3);
    CHECK(osk_quest_ingredient_known(W.qs, INGR) == 15);
    u32 form = 0;
    s32 lv = 0, cnt = 0;
    CALL("leveleditem", "addform", LIST, O(SWORD), I(5), I(2));
    CHECK(osk_quest_leveled_added(W.qs, LIST, 0, &form, &lv, &cnt) == 1 && form == SWORD && lv == 5 && cnt == 2);
    CALL0("leveleditem", "revert", LIST);
    CHECK(!osk_quest_leveled_added(W.qs, LIST, 0, &form, &lv, &cnt));
    CALL("weapon", "fire", SWORD, O(CRATE), O(0)), CALL("spell", "remotecast", SPELL, O(CRATE), O(ANNA), O(BORIS));
    CHECK(G.action[OSK_QDO_FIRE_WEAPON] == 1 && G.action[OSK_QDO_REMOTE_CAST] == 1 && G.ref == CRATE && G.a == SPELL && G.b == BORIS);
    /* what scripts set is in the save */
    CALL("objectreference", "setscale", CRATE, F(0.25f)), CALL("actor", "setexpressionoverride", ANNA, I(3), I(40));
    const u32 n = osk_quest_save(W.qs, s_blob, sizeof s_blob);
    CHECK(n);
    world_close(&W);
    world_open(&W, 0, 0); /* and with no callbacks at all: state, defaults, nothing crashes */
    CHECK(!osk_quest_load(W.qs, s_blob, n));
    CHECK(near(osk_quest_ref_scale(W.qs, CRATE), 0.25f) && osk_quest_expression(W.qs, ANNA, &mood, &strength) && mood == 3 && strength == 40);
    CHECK(!CALL0("actor", "isallowedtofly", ANNA).v.i && osk_quest_ingredient_known(W.qs, INGR) == 15 && CALL0("game", "getplayerslastriddenhorse", 0).v.u == HORSE);
    CALL0("game", "requestautosave", 0);
    CHECK(osk_quest_take_save_request(W.qs) == 2 && osk_quest_take_save_request(W.qs) == 0);
    CHECK(CALL0("weather", "getclassification", WEATHER).v.i == -1 && CALL("objectreference", "hasnode", ANNA, S("NPC Head")).v.i == 1); /* a thing that is there has the nodes scripts name */
    CHECK(!CALL("actor", "pathtoreference", ANNA, O(0), F(1.f)).v.i);
    OskScriptStats st;
    osk_script_stats(W.vm, &st);
    CHECK(!st.unbound_native_calls);
    world_close(&W);
}

/* ---------------------------------------------------------------- 3: conditions */
/* TESV.exe: the 395 functions of the script function table with a condition evaluator */
static const u16 kExe[][2] = {
    {0, 1}, {5, 6}, {8, 8}, {10, 12}, {14, 14}, {18, 18}, {24, 27}, {32, 32}, {35, 36}, {39, 39}, {41, 50}, {53, 53}, {56, 56}, {58, 75}, {77, 77}, {79, 81}, {84, 84},
    {91, 91}, {98, 99}, {101, 103}, {106, 112}, {116, 118}, {122, 123}, {125, 125}, {127, 136}, {141, 150}, {152, 154}, {157, 157}, {159, 159}, {161, 163}, {170, 170},
    {172, 172}, {175, 176}, {180, 182}, {185, 185}, {190, 190}, {192, 193}, {195, 195}, {197, 197}, {199, 199}, {203, 203}, {214, 215}, {219, 219}, {223, 230}, {235, 235},
    {237, 237}, {242, 242}, {244, 244}, {246, 250}, {254, 255}, {258, 259}, {261, 267}, {274, 274}, {277, 278}, {280, 280}, {282, 282}, {285, 289}, {300, 300}, {304, 306},
    {309, 310}, {312, 315}, {318, 318}, {320, 320}, {323, 323}, {325, 325}, {327, 327}, {329, 329}, {332, 332}, {338, 339}, {353, 354}, {358, 362}, {365, 368}, {370, 370},
    {372, 373}, {375, 376}, {378, 378}, {381, 381}, {390, 391}, {396, 398}, {402, 403}, {407, 410}, {414, 416}, {426, 427}, {429, 430}, {432, 432}, {434, 435}, {437, 437},
    {444, 450}, {453, 454}, {458, 459}, {463, 463}, {465, 465}, {470, 470}, {473, 473}, {476, 477}, {479, 479}, {487, 488}, {491, 491}, {493, 495}, {497, 497}, {499, 501},
    {503, 503}, {508, 508}, {513, 513}, {515, 525}, {528, 528}, {530, 530}, {533, 535}, {543, 543}, {547, 547}, {550, 550}, {552, 552}, {554, 555}, {560, 563}, {565, 572},
    {574, 574}, {576, 577}, {579, 580}, {584, 584}, {589, 592}, {594, 598}, {600, 606}, {608, 608}, {610, 627}, {629, 633}, {635, 642}, {644, 647}, {650, 652}, {654, 657},
    {659, 660}, {664, 664}, {672, 676}, {678, 678}, {680, 684}, {691, 694}, {696, 707}, {709, 711}, {713, 716}, {718, 726}, {730, 733}};
static int in_exe(u32 f) { for (u32 i = 0; i < OSK_ARRAY_COUNT(kExe); i++) if (f >= kExe[i][0] && f <= kExe[i][1]) return 1; return 0; }
/* does `func(p1, p2) op value` hold for subj; *known = the evaluator has the function */
static int cond(u32 func, u32 p1, u32 p2, u32 subj, u32 target, int op, f32 value, int *known) {
    OskRecCond *c = &s_cond[0];
    memset(c, 0, sizeof *c);
    c->op = (u8)op, c->func = (u16)func, c->value.f = value, c->param1 = p1, c->param2 = p2, c->param3 = -1;
    const OskCondCtx ctx = {.quest = Q_TALK, .subject = subj, .target = target};
    const OskRecCondRef r = {0, 1};
    OskQuestQ2Stats a, b;
    osk_quest_q2_stats(W.qs, &a);
    const int ok = osk_quest_cond_eval(W.qs, r, &ctx);
    osk_quest_q2_stats(W.qs, &b);
    if (known) *known = a.cond_unknown == b.cond_unknown;
    return ok;
}
static int is(u32 func, u32 p1, u32 p2, u32 subj, f32 value) {
    int k = 0;
    const int r = cond(func, p1, p2, subj, 0, OSK_COND_EQ, value, &k);
    if (!k) { printf("condition %u is not known\n", (unsigned)func); CHECK(0); }
    return r;
}
/* issue #29: a reward that is a levelled list, given by AddItem, as a form list's item, or as a reference made of it */
static void test_list_rewards(void) {
    memset(&G, 0, sizeof G);
    world_open(&W, 1, 0);
    CALL("objectreference", "additem", CRATE, O(LVL_GOLD), I(1));
    CHECK(held(&W, CRATE, GOLD) == 250);
    CALL("objectreference", "additem", CRATE, O(LVL_TWO), I(2));
    CHECK(held(&W, CRATE, GOLD) == 255 && held(&W, CRATE, AXE) == 2);
    CALL("objectreference", "additem", CRATE, O(LVL_NOTHING), I(1));
    CALL("objectreference", "additem", CRATE, O(VOICES), I(3)); /* (any form list will do) */
    CHECK(held(&W, CRATE, VOICE_B) == 3 && held(&W, CRATE, VOICES) == 0);
    CALL("objectreference", "removeitem", CRATE, O(VOICES), I(2));
    CHECK(held(&W, CRATE, VOICE_B) == 1);
    const u32 ref = CALL("objectreference", "placeatme", ANNA, O(LVL_GOLD), I(1)).v.u;
    CHECK(ref && CALL0("objectreference", "getbaseobject", ref).v.u == GOLD);
    CALL("objectreference", "additem", ANNA, O(ref), I(1));
    CHECK(held(&W, ANNA, GOLD) == 250);
    world_close(&W);
}
static void test_conditions(void) {
    memset(&G, 0, sizeof G);
    G.level[0] = 20, G.level[1] = G.level[2] = 10, G.speech[0] = 40, G.speech[1] = G.speech[2] = 15, G.intimidation = 1.f, G.light = 73.f;
    world_open(&W, 1, 0);
    u32 n = 0, bad = 0;
    for (u32 f = 0; f < 760; f++) {
        n += (u32)in_exe(f);
        int any = 0;
        for (int i = 0; i < 4; i++) { /* nobody, the player, somebody, a thing: none of them may crash it */
            static const u32 who4[4] = {0, PLAYER, ANNA, CRATE};
            int known = 0;
            cond(f, i == 2 ? ANNA : 0, 0, who4[i], PLAYER, OSK_COND_EQ, 1.f, &known);
            any |= known;
        }
        /* about a package's data (325, 611, 612), an event (576) or a script's variable (629, 630) that is not there */
        const int nothing = f == 325 || f == 611 || f == 612 || f == 576 || f == 629 || f == 630;
        if (any != (in_exe(f) && !nothing)) { printf("condition %u: known %d, in TESV.exe %d\n", (unsigned)f, any, in_exe(f)); bad++; }
    }
    CHECK(n == 395 && !bad);
    /* with the numbers they have in the game */
    CHECK(is(1 /* GetDistance */, ANNA, 0, PLAYER, 100.f) && is(24 /* GetScale */, 0, 0, CRATE, 2.f));
    CHECK(is(8 /* GetAngle */, 'Z', 0, ANNA, 90.f) && is(6 /* GetPos */, 'X', 0, BORIS, 200.f) && is(10 /* GetStartingPos */, 'X', 0, BORIS, 200.f));
    CHECK(is(70 /* GetIsSex */, 1, 0, ANNA, 1.f) && is(68 /* GetIsClass */, CLASS_A, 0, ANNA, 1.f) && is(129 /* GetPCIsClass */, CLASS_A, 0, ANNA, 1.f) && is(129, TOWN, 0, ANNA, 0.f));
    CHECK(is(426 /* GetIsVoiceType */, VOICE_B, 0, BORIS, 1.f) && is(426, VOICES, 0, BORIS, 1.f) && is(426, VOICES, 0, ANNA, 0.f)); /* a list of voices */
    CHECK(is(80 /* GetLevel */, 0, 0, ANNA, 10.f) && is(14 /* GetActorValue */, AV_SPEECH, 0, PLAYER, 40.f));
    CHECK(is(698 /* IsAllowedToFly */, 0, 0, ANNA, 1.f));
    osk_quest_set_actor_state(W.qs, ANNA, OSK_QAS_NO_FLY | OSK_QAS_UNCONSCIOUS, 1);
    CHECK(is(698, 0, 0, ANNA, 0.f) && is(242 /* GetUnconscious */, 0, 0, ANNA, 1.f) && is(242, 0, 0, BORIS, 0.f));
    CHECK(is(503 /* GetAllowWorldInteractions */, 0, 0, BORIS, 1.f) && is(503, 0, 0, ANNA, 0.f) && is(274 /* IsSmallBump */, 0, 0, ANNA, 1.f) && is(274, 0, 0, CRATE, 0.f));
    CHECK(is(258 /* HasAssociationType */, BORIS, ASSOC, ANNA, 1.f) && is(258, BORIS, KEYWORD, ANNA, 0.f) && is(259 /* HasFamilyRelationship */, ANNA, 0, BORIS, 1.f));
    CHECK(is(617 /* HasAssociationTypeAny */, ASSOC, 0, BORIS, 1.f) && is(615 /* GetHighestRelationshipRank */, 0, 0, ANNA, 1.f) && is(403 /* GetRelationshipRank */, ANNA, 0, BORIS, 1.f));
    CHECK(is(214 /* HasMagicEffect */, EFFECT, 0, BORIS, 1.f) && is(699 /* HasMagicEffectKeyword */, KEYWORD, 0, BORIS, 1.f) && is(699, KEYWORD, 0, ANNA, 0.f));
    CHECK(is(711 /* GetLightLevel: the game answers */, 0, 0, PLAYER, 73.f) && is(555 /* HasLoaded3D */, 0, 0, CRATE, 1.f) && is(640 /* GetActorValuePercent */, OSK_AV_IDX_HEALTH, 0, ANNA, 1.f));
    CHECK(is(43 /* SameRace */, ANNA, 0, BORIS, 1.f) && is(44 /* SameSex */, ANNA, 0, BORIS, 0.f) && is(353 /* IsActor */, 0, 0, ANNA, 1.f) && is(353, 0, 0, CRATE, 0.f));
    /* GetEventData: the event's keyword (K1) is this one; its first reference has this base */
    OskStoryEvent e;
    memset(&e, 0, sizeof e);
    e.type = FCC("SCPT"), e.ref1 = ANNA, e.keyword = KEYWORD;
    const OskCondCtx ectx = {.quest = Q_TALK, .subject = ANNA, .event = &e};
    const OskRecCondRef er = {0, 1};
    for (u32 i = 0; i < 2; i++) {
        memset(&s_cond[0], 0, sizeof s_cond[0]);
        s_cond[0].func = OSK_CF_GET_EVENT_DATA, s_cond[0].value.f = 1.f, s_cond[0].param1 = 0x314B0000u, s_cond[0].param2 = i ? SWORD : KEYWORD, s_cond[0].param3 = -1;
        CHECK(osk_quest_cond_eval(W.qs, er, &ectx) == !i);
    }
    CALL0("actor", "drawweapon", ANNA);
    CHECK(is(263 /* IsWeaponOut */, 0, 0, ANNA, 1.f) && is(263, 0, 0, BORIS, 0.f));
    osk_quest_actor_killed(W.qs, BORIS, PLAYER);
    CHECK(is(46 /* GetDead */, 0, 0, BORIS, 1.f) && is(408 /* IsKiller */, PLAYER, 0, BORIS, 1.f));
    world_close(&W);
    /* no relationship records: not known (passes), never a made-up "no" */
    world_open(&W, 0, 0);
    static const u16 kRel[] = {258, 259, 261, 615, 616, 617, 618};
    for (u32 i = 0; i < OSK_ARRAY_COUNT(kRel); i++) { int k = 1; CHECK(cond(kRel[i], BORIS, ASSOC, ANNA, 0, OSK_COND_EQ, 1.f, &k) && !k); }
    world_close(&W);
}

/* ---------------------------------------------------------------- 4: story manager */
static u32 raise_event(u32 i, OskStoryEvent *e) { /* through the entry point the game uses; e: what the quest should hear */
    OskQuestSys *q = W.qs;
    memset(e, 0, sizeof *e);
    e->type = FCC(kEvents[i].type);
#define EV(r1, r2, l1, l2, k1, v1, v2) (e->ref1 = (r1), e->ref2 = (r2), e->loc1 = (l1), e->loc2 = (l2), e->keyword = (k1), e->value1 = (v1), e->value2 = (v2))
    switch (e->type) {
    case OSK_FOURCC('K', 'I', 'L', 'L'): EV(BORIS, PLAYER, TOWN, 0, 0, 1 /* a crime */, 0); return osk_quest_actor_killed(q, BORIS, PLAYER);
    case OSK_FOURCC('C', 'L', 'O', 'C'): EV(PLAYER, 0, 0, TOWN, 0, 0, 0); return osk_quest_player_changed_location(q, 0, TOWN);
    case OSK_FOURCC('S', 'C', 'P', 'T'): EV(ANNA, BORIS, TOWN, 0, KEYWORD, 3, 4); return osk_quest_story_event(q, e);
    case OSK_FOURCC('A', 'D', 'I', 'A'): EV(ANNA, BORIS, TOWN, 0, 0, 0, 0); return osk_quest_story_dialogue(q, TOWN, ANNA, BORIS);
    case OSK_FOURCC('A', 'I', 'P', 'L'): EV(ANNA, CRATE, TOWN, 0, SWORD, 5, 1); return osk_quest_item_acquired(q, SWORD, 1, ANNA, CRATE, 5);
    case OSK_FOURCC('R', 'E', 'M', 'P'): EV(PLAYER, CRATE, TOWN, 0, SWORD, 2, 0); return osk_quest_story_item_removed(q, PLAYER, CRATE, 0, SWORD, 2);
    case OSK_FOURCC('L', 'E', 'V', 'L'): EV(PLAYER, 0, 0, 0, 0, 12, 0); return osk_quest_story_level_up(q, 12);
    case OSK_FOURCC('C', 'A', 'S', 'T'): EV(PLAYER, ANNA, TOWN, 0, SPELL, 0, 0); return osk_quest_story_cast(q, PLAYER, ANNA, SPELL);
    case OSK_FOURCC('C', 'R', 'F', 'T'): EV(CRATE, 0, TOWN, 0, SWORD, 0, 0); return osk_quest_story_craft(q, CRATE, SWORD);
    case OSK_FOURCC('J', 'A', 'I', 'L'): EV(ANNA, 0, TOWN, 0, FACTION, 40, 0); return osk_quest_story_jail(q, ANNA, FACTION, TOWN, 40);
    case OSK_FOURCC('A', 'S', 'S', 'U'): EV(ANNA, PLAYER, TOWN, 0, 0, 1, 0); return osk_quest_story_assault(q, ANNA, PLAYER, 1);
    case OSK_FOURCC('A', 'R', 'R', 'T'): EV(ANNA, PLAYER, TOWN, 0, 0, 5, 0); return osk_quest_story_arrest(q, ANNA, PLAYER, TOWN, 5);
    case OSK_FOURCC('T', 'R', 'E', 'S'): EV(ANNA, PLAYER, TOWN, 0, 0, 3, 0); return osk_quest_story_trespass(q, ANNA, PLAYER, TOWN, 3);
    case OSK_FOURCC('P', 'F', 'I', 'N'): EV(PLAYER, ANNA, 0, 0, FACTION, 40, 0); return osk_quest_story_pay_fine(q, PLAYER, ANNA, FACTION, 40);
    case OSK_FOURCC('B', 'R', 'I', 'B'): EV(ANNA, 0, 0, 0, 0, 0, 0); return osk_quest_story_bribe(q, ANNA, 30);
    case OSK_FOURCC('I', 'N', 'T', 'M'): EV(ANNA, 0, 0, 0, 0, 0, 0); return osk_quest_story_intimidate(q, ANNA);
    case OSK_FOURCC('F', 'L', 'A', 'T'): EV(ANNA, 0, 0, 0, 0, 0, 0); return osk_quest_story_flatter(q, ANNA);
    case OSK_FOURCC('P', 'R', 'F', 'V'): EV(ANNA, 0, 0, 0, 0, 0, 0); return osk_quest_story_player_favor(q, ANNA);
    case OSK_FOURCC('N', 'V', 'P', 'E'): EV(PLAYER, 0, 0, 0, SPELL, 0, 0); return osk_quest_story_voice_power(q, PLAYER, SPELL);
    case OSK_FOURCC('D', 'E', 'A', 'D'): EV(ANNA, BORIS, TOWN, 0, 0, 0, 0); return osk_quest_story_dead_body(q, ANNA, BORIS);
    case OSK_FOURCC('E', 'S', 'J', 'A'): EV(0, 0, TOWN, 0, FACTION, 0, 0); return osk_quest_story_escape_jail(q, TOWN, FACTION);
    case OSK_FOURCC('S', 'T', 'I', 'J'): EV(0, 0, TOWN, 0, FACTION, 40, 7); return osk_quest_story_served_time(q, TOWN, FACTION, 40, 7);
    case OSK_FOURCC('C', 'H', 'R', 'R'): EV(ANNA, PLAYER, 0, 0, 0, 0, 1); return osk_quest_story_relationship(q, ANNA, PLAYER, 0, 1);
    case OSK_FOURCC('L', 'O', 'C', 'K'): EV(PLAYER, CRATE, 0, 0, 0, 0, 0); return osk_quest_story_pick_lock(q, PLAYER, CRATE);
    case OSK_FOURCC('A', 'F', 'A', 'V'): EV(ANNA, 0, TOWN, 0, 0, 0, 0); return osk_quest_story_activate_actor(q, TOWN, ANNA);
    case OSK_FOURCC('A', 'H', 'E', 'L'): EV(ANNA, BORIS, TOWN, 0, 0, 0, 0); return osk_quest_story_hello(q, TOWN, ANNA, BORIS);
    case OSK_FOURCC('I', 'N', 'F', 'C'): EV(ANNA, 0, 0, 0, SPELL, 0, 0); return osk_quest_story_infection(q, ANNA, SPELL);
    case OSK_FOURCC('C', 'U', 'R', 'E'): EV(0, 0, 0, 0, SPELL, 0, 0); return osk_quest_story_cure(q, SPELL);
    case OSK_FOURCC('S', 'K', 'I', 'L'): EV(0, 0, 0, 0, 0, AV_SPEECH, 0); return osk_quest_story_skill_up(q, AV_SPEECH);
    case OSK_FOURCC('A', 'D', 'C', 'R'): EV(ANNA, PLAYER, 0, 0, FACTION, 40, 4); return osk_quest_story_crime_gold(q, ANNA, PLAYER, FACTION, 40, 4);
    default: CHECK(0); return 0;
    }
}
static void test_story(u32 slice_us) {
    CHECK(NEV == 30);
    for (u32 i = 0; i < NEV; i++) {
        memset(&G, 0, sizeof G);
        world_open(&W, 1, slice_us);
        s_nlog = 0;
        OskStoryEvent e;
        const u32 started = raise_event(i, &e);
        for (int k = 0; k < 20; k++) osk_quest_sys_update(W.qs, 0.033f, 0);
        if (started != 1 || !osk_quest_is_running(W.qs, Q_STORY + i)) { printf("%s did not start its quest (%u)\n", kEvents[i].type, (unsigned)started); CHECK(0); }
        /* OnInit, then the event with its members in the game's order */
        const char *a = kEvents[i].args;
        CHECK(s_nlog == 1 + strlen(a) && s_log[0].v.i == 777);
        for (u32 k = 0; a[k]; k++) {
            const OskScriptValue v = s_log[k + 1];
            const u32 want = a[k] == 'r' ? e.ref1 : a[k] == 'R' ? e.ref2 : a[k] == 'l' ? e.loc1 : a[k] == 'L' ? e.loc2 : a[k] == 'k' ? e.keyword : a[k] == 'v' ? (u32)e.value1 : (u32)e.value2;
            if (a[k] == 's' ? strcmp(s_text[k + 1], "Speechcraft") != 0 && strcmp(s_text[k + 1], "speechcraft") != 0 : v.v.u != want) {
                printf("%s argument %u: %x '%s', not %x\n", kEvents[i].event, (unsigned)k, (unsigned)v.v.u, s_text[k + 1], (unsigned)want);
                CHECK(0);
            }
        }
        if (e.type == FCC("SCPT")) {
            /* two quests before it had a required alias nobody fills: as if they had never been tried */
            OskQuestQ2Stats st;
            osk_quest_q2_stats(W.qs, &st);
            CHECK(st.starts_failed == 2 && st.story_quests_started == 1);
            for (u32 q = Q_FAIL; q <= Q_FAIL2; q++) {
                CHECK(!osk_quest_is_running(W.qs, q) && !osk_quest_get_stage(W.qs, q) && !osk_quest_is_completed(W.qs, q));
                CHECK(!osk_quest_alias_ref(W.qs, q, 0) && !osk_quest_alias_ref(W.qs, q, 1));
            }
            u32 touched[8];
            CHECK(osk_quest_list_touched(W.qs, touched, 8) == 1 && touched[0] == Q_STORY + i);
            CHECK(!osk_quest_start(W.qs, Q_FAIL) && !osk_quest_is_running(W.qs, Q_FAIL)); /* Quest.Start says so too */
        }
        CHECK(osk_quest_starts_pending(W.qs) == 0);
        world_close(&W);
    }
    /* nothing listens: nothing happens */
    world_open(&W, 0, slice_us);
    CHECK(!osk_quest_story_send(W.qs, FCC("NONE"), PLAYER, 0, 0, 0, 0, 0, 0));
    world_close(&W);
}

/* ---------------------------------------------------------------- 5: speech */
static void on_check(void *u, int kind, int passed, u32 speaker, u32 info) { (void)u, (void)speaker, (void)info; G.checks++, G.check_kind = kind, G.check_passed = passed; }
static void test_speech(void) {
    memset(&G, 0, sizeof G);
    G.level[0] = 20, G.level[1] = G.level[2] = 10, G.speech[0] = 40, G.speech[1] = G.speech[2] = 15, G.intimidation = 1.f;
    world_open(&W, 1, 0);
    /* bribe: fBribeScale (1 + morality * fBribeMoralityMult) (player level + level * 0.1 + (100 - speech difference) * 0.1) ^ 1.4 */
    const f32 base = 20.f + 10.f * 0.1f + (100.f - 25.f) * 0.1f;
    CHECK(osk_quest_bribe_cost(W.qs, ANNA) == (s32)(0.5f * powf(base, 1.4f)) && osk_quest_bribe_cost(W.qs, BORIS) == (s32)(0.5f * 4.f * powf(base, 1.4f)));
    CHECK(CALL0("actor", "getbribeamount", ANNA).v.i == osk_quest_bribe_cost(W.qs, ANNA));
    G.gold = osk_quest_bribe_cost(W.qs, ANNA) - 1;
    CHECK(is(654, 0, 0, ANNA, 0.f) && CALL0("actor", "getgoldamount", PLAYER).v.i == G.gold);
    G.gold++;
    CHECK(is(654 /* GetBribeSuccess */, 0, 0, ANNA, 1.f) && is(654, 0, 0, BORIS, 0.f));
    CALL("actor", "setbribed", ANNA, B(1));
    CHECK(CALL0("actor", "isbribed", ANNA).v.i == 1 && is(402 /* IsBribedbyPlayer */, 0, 0, ANNA, 1.f) && G.service == OSK_QSVC_BRIBED && G.amount == G.gold);
    osk_quest_wait(W.qs, 30.f);
    osk_quest_sys_update(W.qs, 0.1f, 0);
    CHECK(!CALL0("actor", "isbribed", ANNA).v.i); /* for a day */
    /* threat: level * confidence multiplier (1 average, 100 foolhardy) <= player level * (1 + speech difference / 100) ^ 1.5, times the perk */
    CHECK(is(655 /* GetIntimidateSuccess */, 0, 0, ANNA, 1.f) && is(655, 0, 0, BORIS, 0.f) && CALL0("actor", "willintimidatesucceed", ANNA).v.i == 1);
    G.level[1] = 28.f; /* 20 * 1.25 ^ 1.5 = 27.95 */
    CHECK(is(655, 0, 0, ANNA, 0.f));
    G.intimidation = 2.f;
    CHECK(is(655, 0, 0, ANNA, 1.f));
    CALL("actor", "setintimidated", ANNA, B(1));
    CHECK(CALL0("actor", "isintimidated", ANNA).v.i == 1 && G.service == OSK_QSVC_INTIMIDATED);
    static const f32 need[5] = {10, 25, 50, 75, 100};
    for (int i = 0; i < 5; i++) CHECK(osk_quest_persuade_skill(W.qs, i) == need[i]);
    /* the conversation */
    CHECK(osk_quest_start(W.qs, Q_TALK));
    OskDialogueConfig dc;
    osk_dialogue_default_config(&dc);
    dc.use_audio = 0, dc.speech_check = on_check;
    CHECK(!osk_dialogue_init(W.qs, &dc));
    OskDialogueCheck k;
    CHECK(osk_dialogue_check(T_PERSUADE, I_YES, ANNA, &k) == OSK_QSPEECH_PERSUADE && k.passes && k.need == 25);
    CHECK(osk_dialogue_check(T_PERSUADE, I_NO, ANNA, &k) == OSK_QSPEECH_PERSUADE && !k.passes && k.need == 25);
    CHECK(osk_dialogue_check(T_BRIBE, I_BRIBE, ANNA, &k) == OSK_QSPEECH_BRIBE && k.need == osk_quest_bribe_cost(W.qs, ANNA));
    CHECK(osk_dialogue_check(T_THREAT, I_THREAT, ANNA, &k) == OSK_QSPEECH_INTIMIDATE && osk_dialogue_check(T_BRAWL, I_BRAWL, ANNA, &k) == OSK_QSPEECH_BRAWL);
    CHECK(osk_dialogue_check(T_PLAIN, I_PLAIN, ANNA, &k) == OSK_QSPEECH_NONE);
    static const int emo[2][2] = {{6, 80}, {1, 100}};
    const OskDialogueInput none = {0, 0, 0, 0, 0};
    for (int fails = 0; fails < 2; fails++) {
        int t = -2, v = -2;
        G.speech[0] = fails ? 24.f : 40.f, G.checks = 0;
        CHECK(!osk_dialogue_emotion(ANNA, &t, &v) && osk_dialogue_begin(ANNA));
        const OskDialogueView *w = osk_dialogue_view();
        CHECK(w->speaking && w->info == I_HELLO && w->emotion == 5 && w->emotion_value == 50); /* happy */
        CHECK(osk_dialogue_emotion(ANNA, &t, &v) && t == 5 && v == 50 && !osk_dialogue_emotion(BORIS, &t, &v));
        CHECK(is(434 /* GetDialogueEmotion */, 0, 0, ANNA, 5.f) && is(435 /* GetDialogueEmotionValue */, 0, 0, ANNA, 50.f));
        for (int i = 0; i < 400 && osk_dialogue_view()->speaking; i++) osk_dialogue_update(0.05f, &none);
        w = osk_dialogue_view();
        CHECK(!w->speaking && w->emotion == -1 && w->nchoices == 5 && !osk_dialogue_emotion(ANNA, &t, &v));
        u32 at = 99;
        for (u32 i = 0; i < w->nchoices; i++) if (w->choice_topic[i] == T_PERSUADE) at = i;
        CHECK(at != 99 && w->choice_check[at].kind == OSK_QSPEECH_PERSUADE && w->choice_check[at].passes == !fails);
        CHECK(osk_dialogue_choose(at));
        w = osk_dialogue_view();
        CHECK(w->info == (fails ? (u32)I_NO : (u32)I_YES) && w->emotion == emo[fails][0] && w->emotion_value == emo[fails][1]);
        CHECK(G.checks == 1 && G.check_kind == OSK_QSPEECH_PERSUADE && G.check_passed == !fails);
        osk_dialogue_end();
        CHECK(!osk_dialogue_emotion(ANNA, &t, &v));
    }
    OskDialogueStats ds;
    osk_dialogue_stats(&ds);
    CHECK(ds.checks == 2 && ds.checks_passed == 1);
    osk_dialogue_shutdown();
    world_close(&W);
}

int main(void) {
    make_scripts();
    make_tables();
    test_vm_saves();
    test_vm_locks();
    test_vm_lru();
    test_latent_natives();
    test_natives();
    test_list_rewards();
    test_conditions();
    test_story(0);
    test_story(50);
    test_speech();
    printf("papyrus/quest parity: ok\n");
    return 0;
}
