/* Story manager: SMEN/SMBN/SMQN node tree ('SMND', osk/records_dialogue.h). Owner: Q2.
 * An event walks the tree below the SMEN node of its type: children in sibling order (SNAM = previous sibling),
 * node conditions evaluated with the event data, quest nodes start the first eligible quests (not running, run-once
 * respected, QUST event conditions true). Fill-from-event aliases take the event's refs/locations. The event is
 * consumed by the first quest node that started a quest unless that node "shares event" (quest flag 0x2).
 * T-QUEST3: a quest node starts one quest per event (the first eligible one), or up to MNAM with "num quests to run"
 * (quest flag 0x4, MNAM 0 = all). Node flag 0x1 "random": the quests are tried from a random one on. Quest flag 0x1
 * "do all before repeating": quests that already ran are skipped while some quest of the node has not run yet.
 * T-QUEST8: not before its hours until reset (SMHR) are over.
 * (Before, every eligible quest of the node started: one WE trigger started 44 world encounters in one update.) */
#include "quest/quest_internal.h"

#include "core/log.h"

static const OskRecTableHeader *hdr(const void *t) { return (const OskRecTableHeader *)t; }

typedef struct SmView { u32 n; const u32 *keys; const OskRecSmnd *rows; } SmView;

static SmView view(const OskQuestSys *qs) {
    SmView v = {0, 0, 0};
    if (!qs->t.smnd) return v;
    v.n = hdr(qs->t.smnd)->count;
    v.keys = (const u32 *)((const u8 *)qs->t.smnd + hdr(qs->t.smnd)->keys_offset);
    v.rows = (const OskRecSmnd *)((const u8 *)qs->t.smnd + hdr(qs->t.smnd)->rows_offset);
    return v;
}

/* Node index: for every row its first child and its next sibling (rows, -1 none). The walk read the whole table once
 * per child before (571 nodes). Built once; when two rows name the same parent + previous sibling the lower row wins. */
size_t osk_q_story_index_size(const OskQuestTables *t) {
    return t->smnd ? (((size_t)hdr(t->smnd)->count * 2u * sizeof(s16)) + 15u) & ~(size_t)15u : 0;
}
static int row_of(const SmView *v, u32 form) {
    u32 lo = 0, hi = v->n;
    while (lo < hi) {
        u32 m = (lo + hi) / 2;
        if (v->keys[m] < form) lo = m + 1; else hi = m;
    }
    return lo < v->n && v->keys[lo] == form ? (int)lo : -1;
}
void osk_q_story_index(OskQuestSys *qs, s16 *mem) {
    SmView v = view(qs);
    if (v.n > 32767u) v.n = 0;
    qs->sm_first = mem;
    qs->sm_next = mem + v.n;
    for (u32 i = 0; i < 2 * v.n; i++) mem[i] = -1;
    for (u32 i = v.n; i-- > 0;) {
        const OskRecSmnd *r = &v.rows[i];
        int k = row_of(&v, r->prev ? r->prev : r->parent);
        if (k < 0) continue;
        if (!r->prev) qs->sm_first[k] = (s16)i;
        else if (v.rows[k].parent == r->parent) qs->sm_next[k] = (s16)i;
    }
}

/* returns 1 when the event was consumed */
static u32 sm_rand(OskQuestSys *qs, u32 n) {
    qs->rng = qs->rng * 1664525u + 1013904223u;
    return n ? (qs->rng >> 8) % n : 0;
}

static int run_node(OskQuestSys *qs, const SmView *v, u32 node_row, const OskStoryEvent *ev, u32 *started, int depth) {
    if (depth > 12) return 0;
    /* the children in sibling order; a "Random" branch / event node (flag 0x1) tries them from a random one on */
    s16 kids[256];
    u32 nk = 0;
    for (int ci = qs->sm_first[node_row]; ci >= 0 && nk < 256; ci = qs->sm_next[ci]) kids[nk++] = (s16)ci;
    const u32 first_kid = (v->rows[node_row].type != OSK_SM_QUEST && (v->rows[node_row].flags & 0x1u) && nk > 1) ? sm_rand(qs, nk) : 0;
    for (u32 kk = 0; kk < nk; kk++) {
        const u32 row = (u32)kids[(first_kid + kk) % nk];
        const OskRecSmnd *c = &v->rows[row];
        OskCondCtx ctx = {0, ev->ref1, ev->ref2, ev, 0, 0};
        if (!osk_quest_cond_eval(qs, c->cond, &ctx)) continue;
        if (c->type == OSK_SM_BRANCH) {
            if (run_node(qs, v, row, ev, started, depth + 1)) return 1;
            continue;
        }
        if (c->type != OSK_SM_QUEST) continue;
        const u32 *q = osk_rec_list(qs->t.smnd, c->quests, 1);
        u32 n_here = 0, nq = c->quests.count, qf = c->flags >> 16;
        u32 limit = (qf & 0x4) ? (c->max_quests ? c->max_quests : nq) : 1;
        u32 first = 0;
        if ((c->flags & 0x1) && nq > 1) first = sm_rand(qs, nq);
        int fresh_only = 0; /* do all before repeating: some quest of the node has not run yet */
        if (qf & 0x1)
            for (u32 i = 0; i < nq && !fresh_only; i++) fresh_only = !osk_q_quest_ran(qs, q[i]);
        for (u32 k = 0; k < nq; k++) {
            u32 i = (first + k) % nq;
            if (n_here >= limit) break;
            if (osk_quest_is_running(qs, q[i])) continue;
            if (fresh_only && osk_q_quest_ran(qs, q[i])) continue;
            /* T-QUEST8: hours until reset: the same two people do not have the same talk over and over */
            const f32 *hours = qs->t.smhr ? (const f32 *)osk_rec_find(qs->t.smhr, q[i]) : NULL;
            const u32 now = (u32)(qs->game_days * 1440.) + 1;
            if (hours) {
                const u32 *was = osk_q_kv(qs, KV_SMSTART, q[i], 0, 0);
                if (was && *was && now >= *was && (f32)(now - *was) < *hours * 60.f) continue;
            }
            const OskRecQcnd *qc = osk_q2_qcnd(qs, q[i]);
            OskCondCtx qctx = {q[i], ev->ref1, ev->ref2, ev, 0, 0};
            if (qc && !osk_quest_cond_eval(qs, qc->event, &qctx)) continue;
            const int qi = osk_q_index(qs, q[i]);
            if (qi >= 0 && !osk_q2_event_fits(qs, qi, ev)) continue;
            /* T-QSPIKE: whether a quest starts does not depend on its alias fills (optional or not, as before), so the
             * walk decides here and the fills may finish in later updates (OskQuestConfig.start_slice_us) */
            if (osk_q_start_deferred(qs, q[i], ev)) {
                n_here++;
                u32 *at = hours ? osk_q_kv(qs, KV_SMSTART, q[i], 0, 1) : NULL;
                if (at) *at = now;
                (*started)++;
                qs->q2.story_quests_started++;
                OSK_LOGI("quest: story event %c%c%c%c started %s", (char)ev->type, (char)(ev->type >> 8),
                         (char)(ev->type >> 16), (char)(ev->type >> 24), osk_quest_edid(qs, q[i]));
            }
        }
        if (n_here && !((c->flags >> 16) & 0x2)) return 1;
    }
    return 0;
}

u32 osk_quest_story_event(OskQuestSys *qs, const OskStoryEvent *ev) {
    SmView v = view(qs);
    if (v.n > 32767u) v.n = 0; /* no index (osk_q_story_index) */
    u32 started = 0;
    qs->q2.story_events++;
    for (u32 i = 0; i < v.n; i++) {
        if (v.rows[i].type != OSK_SM_EVENT || v.rows[i].event != ev->type) continue;
        OskCondCtx ctx = {0, ev->ref1, ev->ref2, ev, 0, 0};
        if (!osk_quest_cond_eval(qs, v.rows[i].cond, &ctx)) continue;
        run_node(qs, &v, i, ev, &started, 0);
    }
    return started;
}

u32 osk_quest_player_changed_location(OskQuestSys *qs, u32 old_loc, u32 new_loc) {
    qs->player_location = new_loc;
    /* T-QUEST2: Actor.OnLocationChange(akOldLoc, akNewLoc) on the player's scripts and the alias scripts holding the
     * player (MQ102PlayerScript: arriving in Riverwood sets MQ102A 35) */
    if (old_loc != new_loc) {
        OskScriptValue a[2] = {osk_script_obj(old_loc, 0), osk_script_obj(new_loc, 0)};
        osk_q_ref_event(qs, OSK_PLAYER_REF, osk_script_name(qs->vm, "onlocationchange"), a, 2);
    }
    /* 'CLOC' event data (CK "Change Location Event"): R1 actor, L1 old location, L2 new location */
    OskStoryEvent ev = {OSK_FOURCC('C', 'L', 'O', 'C'), OSK_PLAYER_REF, 0, old_loc, new_loc, 0, 0, 0};
    u32 n = osk_quest_story_event(qs, &ev);
    qs->q3.loc_changes++;
    qs->q3.loc_quests_started += n;
    OSK_LOGI("quest: player location %08x -> %08x: CLOC event started %u quests", (unsigned)old_loc, (unsigned)new_loc, (unsigned)n);
    return n;
}

/* ---- OnStory* events: a quest the story manager started hears the event that started it (after OnInit) ----
 * Argument layout per event type: r = R1, R = R2, l = L1, L = L2, k = the event's form (K1 / item / spell), v = V1,
 * V = V2 (Papyrus Quest event signatures). */
static const struct { u32 type; const char *event, *args; } kStoryEvents[] = {
    {OSK_FOURCC('K', 'I', 'L', 'L'), "onstorykillactor", "rRlvV"},
    {OSK_FOURCC('C', 'L', 'O', 'C'), "onstorychangelocation", "rlL"},
    {OSK_FOURCC('S', 'C', 'P', 'T'), "onstoryscript", "klrRvV"},
    {OSK_FOURCC('A', 'D', 'I', 'A'), "onstorydialogue", "lrR"},
    {OSK_FOURCC('A', 'I', 'P', 'L'), "onstoryaddtoplayer", "rRlkv"},
    {OSK_FOURCC('R', 'E', 'M', 'P'), "onstoryremovefromplayer", "rRlkv"},
    {OSK_FOURCC('L', 'E', 'V', 'L'), "onstoryincreaselevel", "v"},
    {OSK_FOURCC('C', 'A', 'S', 'T'), "onstorycastmagic", "rRlk"},
    {OSK_FOURCC('C', 'R', 'F', 'T'), "onstorycraftitem", "rlk"},
    {OSK_FOURCC('J', 'A', 'I', 'L'), "onstoryjail", "rklv"},
    {OSK_FOURCC('A', 'S', 'S', 'U'), "onstoryassaultactor", "rRlv"},
    {OSK_FOURCC('A', 'R', 'R', 'T'), "onstoryarrest", "rRlv"},
    {OSK_FOURCC('T', 'R', 'E', 'S'), "onstorytrespass", "rRlv"},
    {OSK_FOURCC('P', 'F', 'I', 'N'), "onstorypayfine", "rRkv"},
    {OSK_FOURCC('B', 'R', 'I', 'B'), "onstorybribenpc", "r"},
    {OSK_FOURCC('I', 'N', 'T', 'M'), "onstoryintimidatenpc", "r"},
    {OSK_FOURCC('F', 'L', 'A', 'T'), "onstoryflatternpc", "r"},
    {OSK_FOURCC('P', 'R', 'F', 'V'), "onstoryplayergetsfavor", "r"},
    {OSK_FOURCC('N', 'V', 'P', 'E'), "onstorynewvoicepower", "rk"},
    {OSK_FOURCC('D', 'E', 'A', 'D'), "onstorydiscoverdeadbody", "rRl"},
    {OSK_FOURCC('E', 'S', 'J', 'A'), "onstoryescapejail", "lk"},
    {OSK_FOURCC('S', 'T', 'I', 'J'), "onstoryservedtime", "lkvV"},
    {OSK_FOURCC('C', 'H', 'R', 'R'), "onstoryrelationshipchange", "rRvV"},
    {OSK_FOURCC('L', 'O', 'C', 'K'), "onstorypicklock", "rR"},
    {OSK_FOURCC('A', 'F', 'A', 'V'), "onstoryactivateactor", "lr"},
    {OSK_FOURCC('A', 'H', 'E', 'L'), "onstoryhello", "lrR"},
};

void osk_q_story_script_event(OskQuestSys *qs, u32 quest, const OskStoryEvent *ev) {
    if (!qs || !ev || !quest) return;
    for (u32 i = 0; i < sizeof kStoryEvents / sizeof kStoryEvents[0]; i++) {
        if (kStoryEvents[i].type != ev->type) continue;
        const u32 name = osk_script_name(qs->vm, kStoryEvents[i].event);
        if (name == OSK_SCR_NONE) return; /* no script handles it */
        OskScriptValue a[OSK_SCRIPT_MAX_EVENT_ARGS];
        u32 n = 0;
        for (const char *p = kStoryEvents[i].args; *p && n < OSK_SCRIPT_MAX_EVENT_ARGS; p++) {
            switch (*p) {
            case 'r': a[n++] = osk_script_obj(ev->ref1, 0); break;
            case 'R': a[n++] = osk_script_obj(ev->ref2, 0); break;
            case 'l': a[n++] = osk_script_obj(ev->loc1, 0); break;
            case 'L': a[n++] = osk_script_obj(ev->loc2, 0); break;
            case 'k': a[n++] = osk_script_obj(ev->keyword, 0); break;
            case 'v': a[n++] = osk_script_int(ev->value1); break;
            case 'V': a[n++] = osk_script_int(ev->value2); break;
            default: break;
            }
        }
        osk_script_send_event(qs->vm, osk_script_obj(quest, 0), name, a, n);
        return;
    }
}

/* Story manager events the game raises (convenience: one call with the event's data). */
u32 osk_quest_story_send(OskQuestSys *qs, u32 type, u32 ref1, u32 ref2, u32 loc1, u32 loc2, u32 form, s32 v1, s32 v2) {
    if (!qs) return 0;
    OskStoryEvent ev = {type, ref1, ref2, loc1, loc2, form, v1, v2};
    if (!ev.loc1 && (type == OSK_FOURCC('C', 'A', 'S', 'T') || type == OSK_FOURCC('C', 'R', 'F', 'T') ||
                     type == OSK_FOURCC('A', 'S', 'S', 'U') || type == OSK_FOURCC('T', 'R', 'E', 'S') ||
                     type == OSK_FOURCC('A', 'R', 'R', 'T') || type == OSK_FOURCC('D', 'E', 'A', 'D')))
        ev.loc1 = qs->player_location;
    return osk_quest_story_event(qs, &ev);
}
u32 osk_quest_story_level_up(OskQuestSys *qs, s32 new_level) {
    return osk_quest_story_send(qs, OSK_FOURCC('L', 'E', 'V', 'L'), OSK_PLAYER_REF, 0, 0, 0, 0, new_level, 0);
}
u32 osk_quest_story_cast(OskQuestSys *qs, u32 caster, u32 target, u32 spell) {
    return osk_quest_story_send(qs, OSK_FOURCC('C', 'A', 'S', 'T'), caster, target, 0, 0, spell, 0, 0);
}
u32 osk_quest_story_craft(OskQuestSys *qs, u32 bench, u32 item) {
    return osk_quest_story_send(qs, OSK_FOURCC('C', 'R', 'F', 'T'), bench, 0, 0, 0, item, 0, 0);
}
u32 osk_quest_story_assault(OskQuestSys *qs, u32 victim, u32 attacker, int crime) {
    return osk_quest_story_send(qs, OSK_FOURCC('A', 'S', 'S', 'U'), victim, attacker, 0, 0, 0, crime, 0);
}
u32 osk_quest_story_dead_body(OskQuestSys *qs, u32 finder, u32 body) {
    return osk_quest_story_send(qs, OSK_FOURCC('D', 'E', 'A', 'D'), finder, body, 0, 0, 0, 0, 0);
}
