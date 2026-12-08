/* App singleton for the quest runtime: mounts records.osk + scripts.osk, creates the VM and the quest system,
 * runs scripts each frame under a budget. See quest.h. Owner: Q1. */
#include "quest/quest_internal.h"

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/script.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset/pak.h"
#include "core/log.h"
#include "core/mem.h"
#include "core/profile.h"

#define MAX_HELD 64
/* (Q2) held tables: records 16 + scripts 2 */

static struct {
    int ok;
    OskQuestAppConfig cfg;
    OskPak *rec, *scr;
    void *held[MAX_HELD];
    u32 nheld;
    size_t held_bytes;
    void *vm_mem, *qs_mem;
    size_t vm_mem_size, qs_mem_size;
    OskScriptVM *vm;
    OskQuestSys *qs;
    OskQuestVmUser vmu;
    char hud[192];
    u32 hud_frame;
    u64 instr_total;
    u32 last_us, peak_us;
    int have_space;      /* Q3: osk_quest_set_player_space called */
    u32 world, cell;
} G;

void osk_quest_set_player_space(u32 world, u32 interior_cell) {
    G.have_space = 1;
    G.world = world;
    G.cell = interior_cell;
}

static void *read_entry(OskPak *pak, u64 key, u32 *size) {
    const OskPakEntry *e = pak ? osk_pak_find(pak, key) : NULL;
    if (!e) return NULL;
    void *p = malloc(e->size ? e->size : 1);
    if (!p) return NULL;
    if (osk_pak_read_sync(pak, e, 0, p, e->size) != (s64)e->size) {
        free(p);
        return NULL;
    }
    osk_mem_track(OSK_MEM_SCRIPT, (ptrdiff_t)e->size);
    G.held_bytes += e->size;
    if (size) *size = e->size;
    return p;
}

static void *hold(void *p) {
    if (p && G.nheld < MAX_HELD) G.held[G.nheld++] = p;
    return p;
}

static void *table(u32 fourcc) {
    return hold(read_entry(G.rec, osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, fourcc, 0), NULL));
}

/* Class payloads: demand loaded with a synchronous read (classes are small, a few KB; v1 never unloads). Kept on
 * a list (16-byte link header keeps the payload 16-byte aligned) and freed at shutdown. */
typedef struct ClassNode { struct ClassNode *next; u32 size; u32 pad[2]; } ClassNode;
static ClassNode *g_classes;
static const void *load_class(void *user, u32 name_id, u64 key, u32 *size) {
    (void)user;
    (void)name_id;
    const OskPakEntry *e = G.scr ? osk_pak_find(G.scr, key) : NULL;
    if (!e) return NULL;
    ClassNode *n = (ClassNode *)malloc(sizeof(ClassNode) + e->size);
    if (!n) return NULL;
    if (osk_pak_read_sync(G.scr, e, 0, n + 1, e->size) != (s64)e->size) { free(n); return NULL; }
    n->next = g_classes;
    n->size = e->size;
    g_classes = n;
    osk_mem_track(OSK_MEM_SCRIPT, (ptrdiff_t)e->size);
    *size = e->size;
    return n + 1;
}

void osk_quest_app_default_config(OskQuestAppConfig *cfg) {
    memset(cfg, 0, sizeof *cfg);
    cfg->data_root = "";
    cfg->world_form_id = 0x3C;
    cfg->detail_radius = 2;
    cfg->vm_mem_kb = 4096;
    cfg->start_game_quests = 1;
    cfg->instant_scenes = 0;          /* Q2: timed scenes (falls back to instant without SCEN data) */
    cfg->scene_phase_timeout = 20.f;
    cfg->timescale = 20.f;
}

OskResult osk_quest_init(const OskQuestAppConfig *cfg) {
    memset(&G, 0, sizeof G);
    G.cfg = *cfg;
    char path[512];
    snprintf(path, sizeof path, "%srecords.osk", cfg->data_root);
    G.rec = osk_pak_mount(path);
    snprintf(path, sizeof path, "%sscripts.osk", cfg->data_root);
    G.scr = osk_pak_mount(path);
    if (!G.rec || !G.scr) {
        OSK_LOGW("quest: records.osk or scripts.osk missing, quests disabled");
        return OSK_ERR_NOT_FOUND;
    }
    u64 t0 = osk_time_us();
    u32 isz = 0, bsz = 0;
    void *index = hold(read_entry(G.scr, osk_scr_index_key(), &isz));
    void *bind = hold(read_entry(G.scr, osk_scr_bindings_key(), &bsz));
    if (!index || !bind) { OSK_LOGW("quest: scripts.osk has no index/bindings"); return OSK_ERR_FORMAT; }
    OskQuestConfig qc;
    osk_quest_default_config(&qc);
    qc.tables.qust = table(OSK_FOURCC('Q', 'U', 'S', 'T'));
    qc.tables.glob = table(OSK_FOURCC('G', 'L', 'O', 'B'));
    qc.tables.refl = table(OSK_FOURCC('R', 'E', 'F', 'L'));
    qc.tables.lctn = table(OSK_FOURCC('L', 'C', 'T', 'N'));
    qc.tables.fdir = table(OSK_FOURCC('F', 'D', 'I', 'R'));
    qc.tables.npc = table(OSK_FOURCC('N', 'P', 'C', '_'));
    qc.tables.fact = table(OSK_FOURCC('F', 'A', 'C', 'T'));
    qc.tables.strp = table(OSK_FOURCC('S', 'T', 'R', 'P'));
    /* Q2: conditions, dialogue, scenes, story manager (absent in older records.osk: features stay off) */
    qc.tables.cndp = table(OSK_FOURCC('C', 'N', 'D', 'P'));
    qc.tables.qcnd = table(OSK_FOURCC('Q', 'C', 'N', 'D'));
    qc.tables.dial = table(OSK_FOURCC('D', 'I', 'A', 'L'));
    qc.tables.info = table(OSK_FOURCC('I', 'N', 'F', 'O'));
    qc.tables.scen = table(OSK_FOURCC('S', 'C', 'E', 'N'));
    qc.tables.smnd = table(OSK_FOURCC('S', 'M', 'N', 'D'));
    qc.tables.vtyp = table(OSK_FOURCC('V', 'T', 'Y', 'P'));
    qc.tables.strd = table(OSK_FOURCC('S', 'T', 'R', 'D'));
    if (!qc.tables.qust) { OSK_LOGW("quest: records.osk has no QUST table (re-run osk-records)"); return OSK_ERR_FORMAT; }

    G.vm_mem_size = (size_t)(cfg->vm_mem_kb ? cfg->vm_mem_kb : 4096) << 10;
    G.vm_mem = malloc(G.vm_mem_size);
    if (!G.vm_mem) return OSK_ERR_NOMEM;
    OskScriptConfig sc;
    memset(&sc, 0, sizeof sc);
    sc.mem = G.vm_mem;
    sc.mem_size = G.vm_mem_size;
    sc.max_events = 1024;
    sc.load_class = load_class;
    sc.form_is_a = osk_quest_vm_form_is_a;
    sc.attach_on_demand = osk_quest_vm_attach_on_demand;
    sc.host_user = &G.vmu;
    G.vm = osk_script_vm_create(&sc, index, isz);
    if (!G.vm) return OSK_ERR_NOMEM;

    qc.vm = G.vm;
    qc.bindings = bind;
    qc.detail_radius = cfg->detail_radius;
    qc.timescale = cfg->timescale;
    qc.assume_loaded = cfg->assume_loaded;
    qc.instant_scenes = cfg->instant_scenes && !qc.tables.scen ? 1 : cfg->instant_scenes;
    qc.scene_phase_timeout = cfg->scene_phase_timeout;
    G.qs_mem_size = osk_quest_sys_mem_size(&qc);
    G.qs_mem = malloc(G.qs_mem_size);
    if (!G.qs_mem) return OSK_ERR_NOMEM;
    osk_mem_track(OSK_MEM_SCRIPT, (ptrdiff_t)G.qs_mem_size);
    qc.mem = G.qs_mem;
    qc.mem_size = G.qs_mem_size;
    G.qs = osk_quest_sys_create(&qc);
    if (!G.qs) return OSK_ERR_GENERIC;
    G.vmu.sys = G.qs;
    if (cfg->start_game_quests) osk_quest_sys_start_game(G.qs, cfg->new_game_quest);
    else if (cfg->new_game_quest) osk_quest_start(G.qs, cfg->new_game_quest);
    G.ok = 1;
    OSK_LOGI("quest: init %.1f ms, data %u KB, VM %u KB, state %u KB", (double)(osk_time_us() - t0) / 1000.0,
             (unsigned)(G.held_bytes >> 10), (unsigned)(G.vm_mem_size >> 10), (unsigned)(G.qs_mem_size >> 10));
    return OSK_OK;
}

void osk_quest_update(f32 dt, const f32 player_pos[3], u32 budget_us) {
    if (!G.ok) return;
    osk_quest_sys_set_player(G.qs, player_pos, G.have_space ? G.world : G.cfg.world_form_id, G.have_space ? G.cell : 0);
    u64 t0 = osk_time_us();
    G.instr_total += osk_quest_sys_update(G.qs, dt, budget_us);
    G.last_us = (u32)(osk_time_us() - t0);
    if (G.last_us > G.peak_us) G.peak_us = G.last_us;
}

const char *osk_quest_hud_text(void) {
    if (!G.ok) return "";
    char obj[160];
    u32 q = 0;
    if (osk_quest_active_objective(G.qs, obj, sizeof obj, &q))
        snprintf(G.hud, sizeof G.hud, "quest %s: %s  (script %u us)", osk_quest_name(G.qs, q), obj, G.last_us);
    else {
        OskQuestStats s;
        osk_quest_sys_stats(G.qs, &s);
        snprintf(G.hud, sizeof G.hud, "quests running %u  stages %u  script %u us (peak %u)", s.quests_running, s.stages_set,
                 G.last_us, G.peak_us);
    }
    return G.hud;
}

OskQuestSys *osk_quest_app_sys(void) { return G.ok ? G.qs : NULL; }
OskScriptVM *osk_quest_app_vm(void) { return G.ok ? G.vm : NULL; }

void osk_quest_shutdown(void) {
    if (G.vm) osk_script_vm_destroy(G.vm);
    for (u32 i = 0; i < G.nheld; i++) free(G.held[i]);
    osk_mem_track(OSK_MEM_SCRIPT, -(ptrdiff_t)G.qs_mem_size);
    free(G.vm_mem);
    free(G.qs_mem);
    if (G.rec) osk_pak_unmount(G.rec);
    if (G.scr) osk_pak_unmount(G.scr);
    while (g_classes) {
        ClassNode *n = g_classes;
        g_classes = n->next;
        osk_mem_track(OSK_MEM_SCRIPT, -(ptrdiff_t)n->size);
        free(n);
    }
    osk_mem_track(OSK_MEM_SCRIPT, -(ptrdiff_t)G.held_bytes);
    memset(&G, 0, sizeof G);
}
