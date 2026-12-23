/* Stage setter index (HOST tool, T-QUEST2): which game mechanism sets quest stage (Q, S).
 *
 * Static scan of the compiled scripts (scripts.osk) and their bindings (ESM VMAD): every SetStage call site whose stage
 * is a constant (or an int property with a bound value) and whose receiver is the executing quest (self), the owning
 * quest (GetOwningQuest(): alias scripts, topic info / scene / package fragments) or a quest property with a bound
 * value, attributed to the form that runs it. The function the call sits in (fragment of an INFO / SCEN / PACK / QUST,
 * or an event: OnTriggerEnter, OnDeath, OnContainerChanged, ...) gives the mechanism the game uses for that stage.
 * Calls through other functions (a quest script helper called from an alias event) are attributed to the helper
 * ("script function"). T-QUEST8: the calls that lead to a setter are followed back: who calls that helper, who starts
 * the scene whose fragment it is (Scene.Start / ForceStart), so the line or the trigger that begins it all is found;
 * and what starts a quest (Quest.Start, or the story event of its story manager node). Used by osk-quest-replay --setters and by the census to name the first blocking cause. */
#include "setters.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset/pak.h"
#include "core/log.h"
#include "quest/quest_internal.h"
#include <osk/records_ai.h>
#include <osk/script.h>

typedef struct Site {
    u32 cls, func;          /* class name id, function name id */
    u8 recv, stage_kind;    /* receiver: 0 self, 1 owning quest, 2 var (property) ; stage: 0 const, 1 var, 2 a variable's key */
    u16 pad;
    u32 recv_var, stage;    /* var slot (absolute) / constant or var slot */
    u32 recv_base;          /* recv 3..5: of whose script recv_var names the property (5: the var slot that holds the form) */
} Site;

/* T-QUEST8: a method call with a known receiver, and the same resolved to the form it is called on */
typedef struct CSite { u32 cls, func, callee, recv_var, recv_base, argvar[3]; s32 imm; /* the second argument, -1 no constant */ u8 recv, pad[3]; } CSite;
typedef struct Call { u32 target, talias, callee, form, kind, cls, func, alias, arg[3]; } Call;
/* defaultSetStageAliasScript hands every event on with its number (testForTrigger(who, 0) for OnActivate): only the one of
 * its TriggerType sets the stage. Without that a letter to be read and a man to be killed looked like things to use. */
/* a function that starts the quest it gets as a parameter (CompanionsHousekeepingScript.StartStoryQuest) */
typedef struct PSite { u32 func, param; } PSite;

static struct {
    const OskScrIndexHeader *ix;
    u8 *ix_mem;
    OskPak *pak;
    Site *sites;
    u32 nsites, capsites;
    OskStageSetter *set;
    u32 nset, capset;
    u32 *hkey, hcap;  /* open-addressed (quest, stage) -> first setter + 1; the setters of one key are chained in order */
    u32 *hlast;       /* last setter + 1 of the same slot (append) */
    u32 *next;        /* per setter: the next one of the same (quest, stage) + 1 */
    CSite *cs;
    u32 ncs, capcs;
    Call *calls;
    PSite ps[64];
    u32 nps, n_start, n_test, n_type, n_after[3];
    u32 ncalls, capcalls;
    const OskQuestSys *qs;
    /* class payload cache (props), by class dir index */
    u8 **cls_mem;
} S;

static const char *nm(u32 id) {
    if (!S.ix || id >= S.ix->name_count) return "?";
    const u32 *offs = (const u32 *)((const u8 *)S.ix + S.ix->name_off_off);
    return (const char *)S.ix + offs[id];
}
static u32 name_id(const char *s) {
    const u32 *offs = (const u32 *)((const u8 *)S.ix + S.ix->name_off_off);
    for (u32 i = 0; i < S.ix->name_count; i++)
        if (!strcmp((const char *)S.ix + offs[i], s)) return i;
    return 0xFFFFFFFFu;
}
static const OskScrClassDir *dir_at(u32 i) {
    return (const OskScrClassDir *)((const u8 *)S.ix + S.ix->class_off) + i;
}
static int dir_find(u32 name) {
    u32 lo = 0, hi = S.ix->class_count;
    while (lo < hi) {
        u32 m = (lo + hi) / 2;
        u32 n = dir_at(m)->name;
        if (n == name) return (int)m;
        if (n < name) lo = m + 1; else hi = m;
    }
    return -1;
}
static const OskScrClassHeader *cls_load(int di) {
    if (di < 0) return NULL;
    if (S.cls_mem[di]) return (const OskScrClassHeader *)S.cls_mem[di];
    const OskScrClassDir *d = dir_at((u32)di);
    const OskPakEntry *e = osk_pak_find(S.pak, d->key);
    if (!e) return NULL;
    u8 *m = (u8 *)malloc(e->size);
    if (!m || osk_pak_read_sync(S.pak, e, 0, m, e->size) != (s64)e->size) { free(m); return NULL; }
    S.cls_mem[di] = m;
    return (const OskScrClassHeader *)m;
}
/* property name of an absolute var slot (this class or its parents) */
static u32 slot_prop(u32 cls, u32 slot) {
    for (int depth = 0; depth < 8 && cls; depth++) {
        const OskScrClassHeader *h = cls_load(dir_find(cls));
        if (!h) return 0xFFFFFFFFu;
        const OskScrProp *p = (const OskScrProp *)((const u8 *)h + h->prop_off);
        for (u32 i = 0; i < h->prop_count; i++)
            if (p[i].var_slot == slot) return p[i].name;
        cls = h->parent;
    }
    return 0xFFFFFFFFu;
}

/* T-QUEST8: the value a script variable starts with (CW01Script's SuccessStage = 100: not a property) */
static const OskScrValue *slot_init(u32 cls, u32 slot) {
    for (int depth = 0; depth < 8 && cls; depth++) {
        const OskScrClassHeader *h = cls_load(dir_find(cls));
        if (!h) return NULL;
        if (slot >= h->var_base && slot < (u32)h->var_base + h->var_count)
            return &((const OskScrVar *)((const u8 *)h + h->var_off))[slot - h->var_base].init;
        cls = h->parent;
    }
    return NULL;
}
static void add_site(const Site *s) {
    if (S.nsites == S.capsites) {
        S.capsites = S.capsites ? S.capsites * 2 : 1024;
        S.sites = (Site *)realloc(S.sites, S.capsites * sizeof(Site));
    }
    S.sites[S.nsites++] = *s;
}

/* RS_SELFP / RS_OWNP / RS_VARP: a property of another script on the form itself, the owning quest or a form in a variable
 * ("(GetOwningQuest() as TGRShellScript).pTGRadiantStartHC"): rv = its name, rb = the variable */
enum { RS_UNK = 0, RS_SELF, RS_OWN, RS_VAR, RS_CONST, RS_PARAM, RS_SELFP, RS_OWNP, RS_VARP };
static void add_csite(const OskScrClassHeader *h, u32 cls, u32 func, u32 callee, const u32 *a, u32 argc, const u8 *rk, const u32 *rv, const u32 *rb) {
    const u32 recv_op = a[1];
    CSite c;
    memset(&c, 0, sizeof c);
    c.cls = cls;
    c.func = func;
    c.callee = callee;
    u32 sk = OSK_SCR_OPERAND_KIND(recv_op), si = OSK_SCR_OPERAND_INDEX(recv_op);
    if (sk == OSK_SCR_OPK_SELF || (sk == OSK_SCR_OPK_REG && si < 256 && rk[si] == RS_SELF)) c.recv = 0;
    else if (sk == OSK_SCR_OPK_REG && si < 256 && rk[si] == RS_OWN) c.recv = 1;
    else if (sk == OSK_SCR_OPK_VAR) { c.recv = 2; c.recv_var = si; }
    else if (sk == OSK_SCR_OPK_REG && si < 256 && rk[si] == RS_VAR) { c.recv = 2; c.recv_var = rv[si]; }
    else if (sk == OSK_SCR_OPK_REG && si < 256 && rk[si] >= RS_SELFP) { c.recv = (u8)(rk[si] - RS_SELFP + 3); c.recv_var = rv[si]; c.recv_base = rb[si]; }
    else {
        if (sk == OSK_SCR_OPK_REG && si < 256 && rk[si] == RS_PARAM && callee == S.n_start && S.nps < 64) {
            S.ps[S.nps].func = func;
            S.ps[S.nps++].param = rv[si];
        }
        return;
    }
    c.imm = -1;
    if (argc >= 5) {
        const u32 ak = OSK_SCR_OPERAND_KIND(a[4]), ai = OSK_SCR_OPERAND_INDEX(a[4]);
        const OskScrValue *k = (const OskScrValue *)((const u8 *)h + h->const_off);
        if (ak == OSK_SCR_OPK_IMM) c.imm = (s32)osk_scr_operand_imm(a[4]);
        else if (ak == OSK_SCR_OPK_CONST && ai < h->const_count && k[ai].type == OSK_SCR_T_INT) c.imm = k[ai].v.i;
    }
    for (u32 i = 0; i < 3; i++) {
        c.argvar[i] = 0xFFFFFFFFu;
        if (3 + i >= argc) continue;
        u32 ak = OSK_SCR_OPERAND_KIND(a[3 + i]), ai = OSK_SCR_OPERAND_INDEX(a[3 + i]);
        if (ak == OSK_SCR_OPK_VAR) c.argvar[i] = ai;
        else if (ak == OSK_SCR_OPK_REG && ai < 256 && rk[ai] == RS_VAR) c.argvar[i] = rv[ai];
    }
    if (S.ncs == S.capcs) {
        S.capcs = S.capcs ? S.capcs * 2 : 4096;
        S.cs = (CSite *)realloc(S.cs, S.capcs * sizeof(CSite));
    }
    S.cs[S.ncs++] = c;
}

static void site_recv(Site *s, u32 op, const u8 *rk, const u32 *rv, const u32 *rb, int *ok) {
    const u32 sk = OSK_SCR_OPERAND_KIND(op), si = OSK_SCR_OPERAND_INDEX(op);
    const u8 k = sk == OSK_SCR_OPK_SELF ? RS_SELF : sk == OSK_SCR_OPK_VAR ? RS_VAR : sk == OSK_SCR_OPK_REG && si < 256 ? rk[si] : RS_UNK;
    s->recv_var = sk == OSK_SCR_OPK_VAR ? si : sk == OSK_SCR_OPK_REG && si < 256 ? rv[si] : 0;
    if (k == RS_SELF) s->recv = 0;
    else if (k == RS_OWN) s->recv = 1;
    else if (k == RS_VAR) s->recv = 2;
    else if (k >= RS_SELFP) { s->recv = (u8)(k - RS_SELFP + 3); s->recv_base = rb[si]; }
    else *ok = 0;
}
/* Linear scan of one function: register provenance (self / GetOwningQuest() / var / propget self.Prop). */
static void scan_func(u32 cls_name, const OskScrClassHeader *h, const OskScrFunc *fn, u32 n_setstage, u32 n_owning) {
    u8 rk[256];
    u32 rv[256], rb[256];
    memset(rk, 0, sizeof rk);
    memset(rb, 0, sizeof rb);
    for (u32 i = 0; i < fn->param_count && i < 256; i++) { rk[i] = RS_PARAM; rv[i] = i; }
    const u32 *code = (const u32 *)((const u8 *)h + h->code_off) + fn->code_start;
    const OskScrValue *consts = (const OskScrValue *)((const u8 *)h + h->const_off);
    const OskScrNative *nat = (const OskScrNative *)((const u8 *)S.ix + S.ix->native_off);
    for (u32 pc = 0; pc < fn->code_words;) {
        u32 w = code[pc];
        u32 op = w & 0xFF, argc = (w >> 8) & 0xFF;
        const u32 *a = code + pc + 1;
        pc += 1 + argc;
        if (op == OSK_SCR_OP_ASSIGN || op == OSK_SCR_OP_CAST) {
            if (argc < 2) continue;
            u32 dk = OSK_SCR_OPERAND_KIND(a[0]), di = OSK_SCR_OPERAND_INDEX(a[0]);
            u32 sk = OSK_SCR_OPERAND_KIND(a[1]), si = OSK_SCR_OPERAND_INDEX(a[1]);
            if (dk != OSK_SCR_OPK_REG || di >= 256) continue;
            if (sk == OSK_SCR_OPK_REG && si < 256) { rk[di] = rk[si]; rv[di] = rv[si]; rb[di] = rb[si]; }
            else if (sk == OSK_SCR_OPK_SELF) rk[di] = RS_SELF;
            else if (sk == OSK_SCR_OPK_VAR) { rk[di] = RS_VAR; rv[di] = si; }
            else rk[di] = RS_UNK;
            continue;
        }
        if (op == OSK_SCR_OP_PROPGET && argc >= 3) {
            u32 dk = OSK_SCR_OPERAND_KIND(a[2]), di = OSK_SCR_OPERAND_INDEX(a[2]);
            if (dk != OSK_SCR_OPK_REG || di >= 256) continue;
            rk[di] = RS_UNK;
            if (OSK_SCR_OPERAND_KIND(a[1]) == OSK_SCR_OPK_SELF) {
                /* self.Prop: the property's backing variable */
                u32 pn = OSK_SCR_OPERAND_INDEX(a[0]);
                const OskScrProp *p = (const OskScrProp *)((const u8 *)h + h->prop_off);
                for (u32 i = 0; i < h->prop_count; i++)
                    if (p[i].name == pn && p[i].var_slot != 0xFFFF) { rk[di] = RS_VAR; rv[di] = p[i].var_slot; }
            } else {
                const u32 sk = OSK_SCR_OPERAND_KIND(a[1]), si = OSK_SCR_OPERAND_INDEX(a[1]);
                const int from = sk == OSK_SCR_OPK_VAR ? RS_VAR : sk == OSK_SCR_OPK_REG && si < 256 ? rk[si] : RS_UNK;
                if (from == RS_SELF || from == RS_OWN || from == RS_VAR) {
                    rb[di] = from == RS_VAR ? (sk == OSK_SCR_OPK_VAR ? si : rv[si]) : 0;
                    rk[di] = from == RS_SELF ? RS_SELFP : from == RS_OWN ? RS_OWNP : RS_VARP;
                    rv[di] = OSK_SCR_OPERAND_INDEX(a[0]);
                }
            }
            continue;
        }
        if (op == OSK_SCR_OP_PROPSET && argc >= 3) { /* "(GetOwningQuest() as DialogueRiftenQuestScript).pDia20 = 1": a condition asks for it */
            Site s;
            int ok = 1;
            memset(&s, 0, sizeof s);
            s.cls = cls_name, s.func = fn->name, s.stage_kind = 2, s.stage = OSK_SETTER_VAR | OSK_SCR_OPERAND_INDEX(a[0]);
            site_recv(&s, a[1], rk, rv, rb, &ok);
            if (ok) add_site(&s);
            continue;
        }
        if (op != OSK_SCR_OP_CALLMETHOD && op != OSK_SCR_OP_CALLNATIVE) {
            /* any other instruction writing a register: unknown (conservative: first operand is the destination for
             * arithmetic / compare / strcat / array ops) */
            if (argc >= 1 && OSK_SCR_OPERAND_KIND(a[0]) == OSK_SCR_OPK_REG && OSK_SCR_OPERAND_INDEX(a[0]) < 256 &&
                op != OSK_SCR_OP_JMPT && op != OSK_SCR_OP_JMPF && op != OSK_SCR_OP_RETURN && op != OSK_SCR_OP_PROPSET &&
                op != OSK_SCR_OP_ARRAY_SETELEMENT)
                rk[OSK_SCR_OPERAND_INDEX(a[0])] = RS_UNK;
            continue;
        }
        if (argc < 3) continue;
        u32 fname = op == OSK_SCR_OP_CALLNATIVE ? nat[(u32)osk_scr_operand_imm(a[0])].func_name : OSK_SCR_OPERAND_INDEX(a[0]);
        u32 dk = OSK_SCR_OPERAND_KIND(a[2]), di = OSK_SCR_OPERAND_INDEX(a[2]);
        if (fname == n_owning) {
            if (dk == OSK_SCR_OPK_REG && di < 256) rk[di] = RS_OWN;
            continue;
        }
        if (fname != n_setstage) add_csite(h, cls_name, fn->name, fname, a, argc, rk, rv, rb);
        if (fname == n_setstage && argc >= 4) {
            Site s;
            memset(&s, 0, sizeof s);
            s.cls = cls_name;
            s.func = fn->name;
            const u32 sk = OSK_SCR_OPERAND_KIND(a[1]), si = OSK_SCR_OPERAND_INDEX(a[1]);
            int ok = 1;
            site_recv(&s, a[1], rk, rv, rb, &ok);
            if (!ok && sk == OSK_SCR_OPK_REG && si < 256 && rk[si] == RS_PARAM && S.nps < 64) { /* SetStage starts it too */
                S.ps[S.nps].func = fn->name;
                S.ps[S.nps++].param = rv[si];
            }
            u32 ak = OSK_SCR_OPERAND_KIND(a[3]), ai = OSK_SCR_OPERAND_INDEX(a[3]);
            if (ak == OSK_SCR_OPK_IMM) { s.stage_kind = 0; s.stage = (u32)osk_scr_operand_imm(a[3]); }
            else if (ak == OSK_SCR_OPK_CONST && ai < h->const_count && consts[ai].type == OSK_SCR_T_INT) { s.stage_kind = 0; s.stage = (u32)consts[ai].v.i; }
            else if (ak == OSK_SCR_OPK_VAR) { s.stage_kind = 1; s.stage = ai; }
            else if (ak == OSK_SCR_OPK_REG && ai < 256 && rk[ai] == RS_VAR) { s.stage_kind = 1; s.stage = rv[ai]; }
            else ok = 0;
            if (ok) add_site(&s);
        }
        if (dk == OSK_SCR_OPK_REG && di < 256) rk[di] = RS_UNK;
    }
}

/* The slot of (quest, stage): the key's own, or the free one it would take. */
static u32 set_slot(u32 quest, u32 stage) {
    u32 h = (quest * 2654435761u) ^ (stage * 2246822519u);
    h ^= h >> 15;
    for (u32 i = h & (S.hcap - 1);; i = (i + 1) & (S.hcap - 1)) {
        const u32 k = S.hkey[i];
        if (!k || (S.set[k - 1].quest == quest && S.set[k - 1].stage == stage)) return i;
    }
}
static void set_link(u32 i) {
    const u32 at = set_slot(S.set[i].quest, S.set[i].stage);
    S.next[i] = 0;
    if (S.hkey[at]) S.next[S.hlast[at] - 1] = i + 1;
    else S.hkey[at] = i + 1;
    S.hlast[at] = i + 1;
}
static void add_setter(u32 quest, u32 stage, u32 form, u32 kind, u32 cls, u32 func, u32 alias) {
    for (u32 i = S.hcap ? S.hkey[set_slot(quest, stage)] : 0; i; i = S.next[i - 1]) {
        const OskStageSetter *x = &S.set[i - 1];
        if (x->form == form && x->cls == cls && x->func == func && x->alias == alias) return;
    }
    if (S.nset == S.capset) {
        S.capset = S.capset ? S.capset * 2 : 4096;
        S.set = (OskStageSetter *)realloc(S.set, S.capset * sizeof(OskStageSetter));
        S.next = (u32 *)realloc(S.next, S.capset * 4);
        free(S.hkey);
        free(S.hlast);
        S.hcap = S.capset * 2;
        S.hkey = (u32 *)calloc(S.hcap, 4);
        S.hlast = (u32 *)calloc(S.hcap, 4);
        for (u32 i = 0; i < S.nset; i++) set_link(i);
    }
    OskStageSetter *o = &S.set[S.nset++];
    o->quest = quest;
    o->stage = stage;
    o->form = form;
    o->form_kind = kind;
    o->cls = cls;
    o->func = func;
    o->alias = alias;
    o->derived = 0;
    o->after = 0;
    set_link(S.nset - 1);
}

static const OskScrBindProp *bind_prop(const void *bind, const OskScrBindAttach *at, u32 prop_name) {
    const OskScrBindProp *p = (const OskScrBindProp *)((const u8 *)bind + at->prop_off);
    for (u32 i = 0; i < at->prop_count; i++)
        if (p[i].name == prop_name) return &p[i];
    return NULL;
}

/* The object in property `name` of whatever script on `form` has it */
static u32 form_prop(const void *bind, u32 form, u32 name, u32 *aux) {
    const OskScrBindForm *bf = form ? osk_script_bindings_find(bind, form) : NULL;
    const OskScrBindAttach *at = bf ? (const OskScrBindAttach *)((const u8 *)bind + bf->attach_off) : NULL;
    for (u32 k = 0; bf && k < bf->attach_count; k++) {
        const OskScrBindProp *p = at[k].alias ? NULL : bind_prop(bind, &at[k], name);
        if (p && p->value.type == OSK_SCR_T_OBJECT) { if (aux) *aux = p->value.aux; return p->value.v.u; }
    }
    return 0;
}
static u32 slot_prop_form(const void *bind, const OskScrBindAttach *at, u32 cls, u32 slot) {
    const OskScrBindProp *p = at ? bind_prop(bind, at, slot_prop(cls, slot)) : NULL;
    return p && p->value.type == OSK_SCR_T_OBJECT ? p->value.v.u : 0;
}
/* Resolves the sites of class `cls` (+ parents) run by `form` (attach `at`, may be NULL for fragments without
 * properties); `only_func` != ~0: only that function (fragments). */
static void resolve(const OskQuestSys *qs, const void *bind, const OskScrBindForm *bf, const OskScrBindAttach *at, u32 cls,
                    u32 only_func) {
    u32 owner = 0;
    u32 form = bf->form_id;
    switch (bf->kind) {
    case OSK_SCR_BK_QUST: owner = form; break;
    case OSK_SCR_BK_INFO: {
        const OskRecInfo *in = qs->t.info ? (const OskRecInfo *)osk_rec_find(qs->t.info, form) : NULL;
        const OskRecDial *d = in && qs->t.dial ? (const OskRecDial *)osk_rec_find(qs->t.dial, in->topic) : NULL;
        owner = d ? d->quest : 0;
        break;
    }
    case OSK_SCR_BK_SCEN: {
        const OskRecScen *sc = qs->t.scen ? (const OskRecScen *)osk_rec_find(qs->t.scen, form) : NULL;
        owner = sc ? sc->quest : 0;
        break;
    }
    default: break;
    }
    for (int depth = 0; depth < 8 && cls; depth++) {
        for (u32 i = 0; i < S.nsites; i++) {
            const Site *s = &S.sites[i];
            if (s->cls != cls || (only_func != 0xFFFFFFFFu && s->func != only_func)) continue;
            u32 quest = 0;
            if (s->recv == 0) quest = (bf->kind == OSK_SCR_BK_QUST && (!at || at->alias == 0)) ? form : 0;
            else if (s->recv == 1) quest = owner;
            else if (s->recv > 2) quest = form_prop(bind, s->recv == 3 ? form : s->recv == 4 ? owner : slot_prop_form(bind, at, cls, s->recv_base), s->recv_var, NULL);
            else if (at) {
                const OskScrBindProp *p = bind_prop(bind, at, slot_prop(cls, s->recv_var));
                if (p && p->value.type == OSK_SCR_T_OBJECT) quest = p->value.v.u;
            }
            if (!quest || osk_q_index(qs, quest) < 0) continue;
            u32 stage = s->stage;
            if (s->stage_kind == 1) {
                const OskScrBindProp *p = at ? bind_prop(bind, at, slot_prop(cls, s->stage)) : NULL;
                const OskScrValue *v = p ? &p->value : slot_init(cls, s->stage);
                if (!v || v->type != OSK_SCR_T_INT) continue;
                stage = (u32)v->v.i;
            }
            const u32 had = S.nset;
            add_setter(quest, stage, form, bf->kind, s->cls, s->func, at ? at->alias : 0);
            for (u32 k = 0; at && S.nset > had && k < 3; k++) { /* (the trigger of stage 100 that counts from stage 50 on) */
                const OskScrBindProp *p = S.n_after[k] != OSK_SCR_NONE ? bind_prop(bind, at, S.n_after[k]) : NULL;
                if (p && p->value.type == OSK_SCR_T_INT && p->value.v.i > 0) S.set[S.nset - 1].after = (u32)p->value.v.i;
            }
        }
        u32 lo = 0, hi = S.ncs; /* sorted by class (cmp_csite) */
        while (lo < hi) { u32 m = (lo + hi) / 2; if (S.cs[m].cls < cls) lo = m + 1; else hi = m; }
        for (u32 i = lo; i < S.ncs && S.cs[i].cls == cls; i++) {
            const CSite *c = &S.cs[i];
            if (only_func != 0xFFFFFFFFu && c->func != only_func) continue;
            if (at && c->callee == S.n_test && c->imm >= 0 && c->recv == 0) {
                const OskScrBindProp *p = bind_prop(bind, at, S.n_type);
                if ((p ? p->value.v.i : 0) != c->imm) continue;
            }
            u32 target = 0, talias = 0;
            if (c->recv == 0) { target = form; talias = at ? at->alias : 0; }
            else if (c->recv == 1) target = owner;
            else if (c->recv > 2) target = form_prop(bind, c->recv == 3 ? form : c->recv == 4 ? owner : slot_prop_form(bind, at, cls, c->recv_base), c->recv_var, &talias);
            else if (at) {
                const OskScrBindProp *p = bind_prop(bind, at, slot_prop(cls, c->recv_var));
                if (p && p->value.type == OSK_SCR_T_OBJECT) { target = p->value.v.u; talias = p->value.aux; }
            }
            if (!target) continue;
            if (S.ncalls == S.capcalls) {
                S.capcalls = S.capcalls ? S.capcalls * 2 : 4096;
                S.calls = (Call *)realloc(S.calls, S.capcalls * sizeof(Call));
            }
            Call *k = &S.calls[S.ncalls++];
            k->target = target;
            k->talias = talias;
            k->callee = c->callee;
            k->form = form;
            k->kind = bf->kind;
            k->cls = c->cls;
            k->func = c->func;
            k->alias = at ? at->alias : 0;
            for (u32 j = 0; j < 3; j++) {
                const OskScrBindProp *p = at && c->argvar[j] != 0xFFFFFFFFu ? bind_prop(bind, at, slot_prop(cls, c->argvar[j])) : NULL;
                k->arg[j] = p && p->value.type == OSK_SCR_T_OBJECT ? p->value.v.u : 0;
            }
        }
        const OskScrClassHeader *h = cls_load(dir_find(cls));
        cls = h ? h->parent : 0;
    }
}

static int cmp_csite(const void *a, const void *b) {
    const CSite *x = (const CSite *)a, *y = (const CSite *)b;
    return x->cls < y->cls ? -1 : x->cls > y->cls;
}
static int cmp_call(const void *a, const void *b) {
    const Call *x = (const Call *)a, *y = (const Call *)b;
    if (x->target != y->target) return x->target < y->target ? -1 : 1;
    return x->form < y->form ? -1 : x->form > y->form;
}
static u32 call_first(u32 target) {
    u32 lo = 0, hi = S.ncalls;
    while (lo < hi) { u32 m = (lo + hi) / 2; if (S.calls[m].target < target) lo = m + 1; else hi = m; }
    return lo;
}
/* T-QUEST8: calls that lead to a setter become setters themselves (marked `derived`): the caller of a script function,
 * the caller that starts the scene a fragment belongs to. Then what starts quests (stage OSK_SETTER_START). */
static void follow_calls(const OskQuestSys *qs) {
    qsort(S.calls, S.ncalls, sizeof(Call), cmp_call);
    u32 n_start = name_id("start"), n_force = name_id("forcestart"), n_story = name_id("sendstoryevent"), n_storyw = name_id("sendstoryeventandwait");
    const u32 n_end[4] = {name_id("setobjectivecompleted"), name_id("completeallobjectives"), name_id("completequest"), name_id("stop")};
    /* quests started by a call */
    for (u32 i = 0; i < S.ncalls; i++) {
        const Call *c = &S.calls[i];
        if ((c->callee == n_end[0] || c->callee == n_end[1] || c->callee == n_end[2] || c->callee == n_end[3]) && c->target != c->form && osk_q_index(qs, c->target) >= 0)
            add_setter(c->target, OSK_SETTER_END, c->form, c->kind, c->cls, c->func, c->alias);
        if (c->callee == n_start && osk_q_index(qs, c->target) >= 0 && c->target != c->form)
            add_setter(c->target, OSK_SETTER_START, c->form, c->kind, c->cls, c->func, c->alias);
        for (u32 j = 0; j < S.nps; j++)
            if (S.ps[j].func == c->callee && S.ps[j].param < 3 && c->arg[S.ps[j].param] && osk_q_index(qs, c->arg[S.ps[j].param]) >= 0 &&
                c->arg[S.ps[j].param] != c->form)
                add_setter(c->arg[S.ps[j].param], OSK_SETTER_START, c->form, c->kind, c->cls, c->func, c->alias);
    }
    /* ... or by a story event: a quest node whose conditions (or its parents') test the event's keyword */
    const OskRecTableHeader *h = qs->t.smnd ? (const OskRecTableHeader *)qs->t.smnd : NULL;
    const u32 *keys = h ? (const u32 *)((const u8 *)qs->t.smnd + h->keys_offset) : NULL;
    const OskRecSmnd *rows = h ? (const OskRecSmnd *)((const u8 *)qs->t.smnd + h->rows_offset) : NULL;
    for (u32 i = 0; h && i < h->count; i++) {
        if (rows[i].type != OSK_SM_QUEST) continue;
        const u32 *ql = (const u32 *)osk_rec_list(qs->t.smnd, rows[i].quests, 1);
        u32 node = keys[i];
        for (int d = 0; d < 16 && node; d++) {
            const OskRecSmnd *n = (const OskRecSmnd *)osk_rec_find(qs->t.smnd, node);
            if (!n) break;
            for (u32 c = 0; c < n->cond.count; c++) {
                const OskRecCond *cd = osk_quest_cond_at(qs, n->cond.first + c);
                if (!cd || cd->func != OSK_CF_GET_EVENT_DATA || osk_q_fdir(qs, cd->param2) != OSK_FOURCC('K', 'Y', 'W', 'D')) continue;
                for (u32 k = call_first(cd->param2); k < S.ncalls && S.calls[k].target == cd->param2; k++)
                    if (S.calls[k].callee == n_story || S.calls[k].callee == n_storyw)
                        for (u32 q = 0; q < rows[i].quests.count; q++)
                            add_setter(ql[q], OSK_SETTER_START, S.calls[k].form, S.calls[k].kind, S.calls[k].cls, S.calls[k].func, S.calls[k].alias);
            }
            if (n->type == OSK_SM_EVENT) break;
            node = n->parent;
        }
    }
    for (u32 i = 0; i < S.nset && i < 200000; i++) {
        const OskStageSetter s = S.set[i];
        int fn = !strcmp(osk_setter_cause(&s), "script function");
        if (!fn && s.form_kind != OSK_SCR_BK_SCEN) continue;
        for (u32 k = call_first(s.form); k < S.ncalls && S.calls[k].target == s.form; k++) {
            const Call *c = &S.calls[k];
            if (s.form_kind == OSK_SCR_BK_SCEN ? c->callee != n_start && c->callee != n_force : c->callee != s.func || c->talias != s.alias) continue;
            u32 was = S.nset;
            add_setter(s.quest, s.stage, c->form, c->kind, c->cls, c->func, c->alias);
            if (S.nset > was) S.set[was].derived = 1;
        }
    }
}

int osk_setters_build(const OskQuestSys *qs, const char *data_root) {
    memset(&S, 0, sizeof S);
    S.qs = qs;
    char p[512];
    snprintf(p, sizeof p, "%sscripts.osk", data_root);
    S.pak = osk_pak_mount(p);
    if (!S.pak) return -1;
    const OskPakEntry *e = osk_pak_find(S.pak, osk_scr_index_key());
    if (!e) return -1;
    S.ix_mem = (u8 *)malloc(e->size);
    if (osk_pak_read_sync(S.pak, e, 0, S.ix_mem, e->size) != (s64)e->size) return -1;
    S.ix = (const OskScrIndexHeader *)S.ix_mem;
    S.cls_mem = (u8 **)calloc(S.ix->class_count, sizeof(u8 *));
    S.n_start = name_id("start");
    S.n_test = name_id("testfortrigger"), S.n_type = name_id("triggertype");
    S.n_after[0] = name_id("prereqstageopt"), S.n_after[1] = name_id("prereqstage"), S.n_after[2] = name_id("prereqstage_opt");
    u32 n_setstage = name_id("setstage"), n_owning = name_id("getowningquest");
    for (u32 i = 0; i < S.ix->class_count; i++) {
        const OskScrClassHeader *h = cls_load((int)i);
        if (!h) continue;
        const OskScrFunc *f = (const OskScrFunc *)((const u8 *)h + h->func_off);
        for (u32 k = 0; k < h->func_count; k++)
            if (!(f[k].flags & OSK_SCR_FF_NATIVE) && f[k].code_words) scan_func(dir_at(i)->name, h, &f[k], n_setstage, n_owning);
    }
    qsort(S.cs, S.ncs, sizeof(CSite), cmp_csite);
    const void *bind = osk_quest_bindings(qs);
    const OskScrBindHeader *bh = (const OskScrBindHeader *)bind;
    const OskScrBindForm *forms = (const OskScrBindForm *)((const u8 *)bind + bh->form_off);
    for (u32 i = 0; i < bh->form_count; i++) {
        const OskScrBindForm *bf = &forms[i];
        const OskScrBindAttach *at = (const OskScrBindAttach *)((const u8 *)bind + bf->attach_off);
        for (u32 k = 0; k < bf->attach_count; k++) resolve(qs, bind, bf, &at[k], at[k].class_name, 0xFFFFFFFFu);
        const OskScrBindFrag *fr = (const OskScrBindFrag *)((const u8 *)bind + bf->frag_off);
        for (u32 k = 0; k < bf->frag_count; k++) {
            const OskScrBindAttach *fa = NULL;
            for (u32 j = 0; j < bf->attach_count; j++)
                if (at[j].class_name == fr[k].class_name && at[j].alias == 0) fa = &at[j];
            resolve(qs, bind, bf, fa, fr[k].class_name, fr[k].func_name);
        }
    }
    u32 direct = S.nset;
    follow_calls(qs);
    OSK_LOGI("setters: %u SetStage sites in %u classes, %u (quest, stage) setters, %u more through %u resolved calls (%u call sites)", S.nsites,
             S.ix->class_count, direct, S.nset - direct, S.ncalls, S.ncs);
    return 0;
}

void osk_setters_free(void) {
    if (S.cls_mem)
        for (u32 i = 0; i < S.ix->class_count; i++) free(S.cls_mem[i]);
    free(S.cls_mem);
    free(S.sites);
    free(S.set);
    free(S.hkey);
    free(S.hlast);
    free(S.next);
    free(S.cs);
    free(S.calls);
    free(S.ix_mem);
    if (S.pak) osk_pak_unmount(S.pak);
    memset(&S, 0, sizeof S);
}

u32 osk_setters_find(u32 quest, u32 stage, const OskStageSetter **out, u32 cap) {
    u32 n = 0;
    for (u32 i = S.hcap ? S.hkey[set_slot(quest, stage)] : 0; i && n < cap; i = S.next[i - 1]) out[n++] = &S.set[i - 1];
    return n;
}

u32 osk_setters_var(const char *name) { /* "::pDia20_var", "pDia20" */
    char b[96];
    if (!S.ix || !name) return 0;
    if (name[0] == ':' && name[1] == ':') name += 2;
    u32 n = 0;
    for (; name[n] && n < sizeof b - 1; n++) b[n] = (char)(name[n] >= 'A' && name[n] <= 'Z' ? name[n] + 32 : name[n]);
    b[n] = 0;
    if (n > 4 && !strcmp(b + n - 4, "_var")) b[n - 4] = 0;
    const u32 id = name_id(b);
    return id == 0xFFFFFFFFu ? 0 : OSK_SETTER_VAR | id;
}
const char *osk_setters_name(u32 id) { return nm(id); }

/* Mechanism of one setter, from the form kind and the function it runs in. */
const char *osk_setter_cause(const OskStageSetter *s) {
    const char *f = nm(s->func);
    switch (s->form_kind) {
    case OSK_SCR_BK_INFO: return "dialogue";
    case OSK_SCR_BK_SCEN: return "scene";
    case OSK_SCR_BK_PACK: return "package";
    default: break;
    }
    if (!strncmp(f, "fragment_", 9)) return s->form_kind == OSK_SCR_BK_QUST ? "stage" : "fragment";
    static const struct { const char *ev, *cause; } k[] = {
        {"ontriggerenter", "trigger"}, {"ontrigger", "trigger"}, {"ontriggerleave", "trigger"}, {"ondeath", "death"}, {"ondying", "death"},
        {"oncontainerchanged", "item"}, {"onitemadded", "item"}, {"onitemremoved", "item"}, {"onequipped", "item"}, {"onobjectequipped", "item"}, {"onobjectunequipped", "item"},
        {"onread", "item"}, {"onactivate", "activate"}, {"onopen", "activate"}, {"onclose", "activate"},
        {"onlocationchange", "location"}, {"oncellload", "location"}, {"oncellattach", "location"}, {"onload", "location"},
        {"onunload", "location"}, {"oncelldetach", "location"},
        {"onupdate", "timer"}, {"onupdategametime", "timer"}, {"onsleepstop", "timer"}, {"onsleepstart", "timer"},
        {"onhit", "combat"}, {"oncombatstatechanged", "combat"}, {"onenterbleedout", "combat"}, {"onmagiceffectapply", "combat"},
        {"onpackageend", "package"}, {"onpackagestart", "package"}, {"onpackagechange", "package"},
        {"onstorylocationchange", "story"}, {"onstoryscript", "story"}, {"onstorykillactor", "story"},
        {"onanimationevent", "animation"}, {"onspellcast", "magic"}, {"onplayerbowshot", "combat"},
        {"onlockstatechanged", "activate"}, {"ontranslationcomplete", "animation"}, {"ongetup", "furniture"},
        {"onsit", "furniture"}, {"oninit", "init"}, {"onbeginstate", "state"}, {"onendstate", "state"},
        {"onreset", "location"}, {"ondestructionstagechanged", "combat"}, {"onstoryactivateactor", "story"},
        {"onstoryincreaseskill", "story"}, {"onstoryincreaselevel", "story"},
    };
    for (u32 i = 0; i < sizeof k / sizeof k[0]; i++)
        if (!strcmp(f, k[i].ev)) return k[i].cause;
    return "script function";
}
