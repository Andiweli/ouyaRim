/* What a perk lets the player do with somebody or something besides the usual ("Add Activate Choice", entry point 14): a
 * vampire's Feed on a sleeper, Namira's ring, the blood Septimus wants of five elves (DA04), the Tower Stone's lock, the
 * werewolf's meal. The game asks "What would you like to do?"; an entry that runs at once takes the place of the usual.
 * Part of app.c. Here too: the perks scripts give and take reach the perk engine. */
#define PERK_CHOICES 6
enum { PC_BODY, PC_PERSON, PC_LOCK };
static struct {
    u32 ref, skip, n; /* skip: the usual was picked, it is not asked again */
    int kind, wanted; /* wanted: the test player's pick (1.. = the n-th choice), 0: the usual */
    struct { u32 perk, spell; u16 fragment; char label[64]; } c[PERK_CHOICES];
} s_pc;

static void perk_choice_run(u32 i) {
    OskQuestSys *qs = osk_quest_app_sys();
    OSK_LOGI("items: \"%s\" on %08x (perk %08x)", s_pc.c[i].label, (unsigned)s_pc.ref, (unsigned)s_pc.c[i].perk);
    if (s_pc.c[i].spell) app_magic_script_cast(0x14u, s_pc.c[i].spell, s_pc.ref, script_spell_hit);
    else if (qs) osk_quest_perk_choice(qs, s_pc.c[i].perk, s_pc.c[i].fragment, s_pc.ref);
}
static void perk_choice_answer(void *user, int button) {
    (void)user;
    if (!s_pc.ref) return;
    if (button > 0 && button <= (int)s_pc.n) perk_choice_run((u32)button - 1);
    else if (button == 0) s_pc.skip = s_pc.ref;
    if (button) s_pc.ref = 0;
}
/* 1 = he is asked (or it is done): nothing else happens with it now */
static int perk_choice_offer(u32 ref, int kind) {
    if (s_pc.skip == ref) { s_pc.skip = 0; return 0; }
    if (!ref || !s_perk_engine_ready) return 0;
    const OskPerkActive *a[PERK_CHOICES];
    u32 n = osk_pperk_activate_choices(&s_player_perks, ref, a, PERK_CHOICES);
    if (!n) return 0;
    if (n > PERK_CHOICES) n = PERK_CHOICES;
    memset(&s_pc.c, 0, sizeof s_pc.c);
    s_pc.ref = ref, s_pc.kind = kind, s_pc.n = n;
    const char *b[PERK_CHOICES + 2] = {kind == PC_BODY ? "Search" : kind == PC_LOCK ? "Unlock" : A.player.sneaking ? "Pickpocket" : "Talk"};
    int at_once = -1;
    for (u32 i = 0; i < n; i++) {
        const OskRecPerkEntry *e = a[i]->entry;
        s_pc.c[i].perk = a[i]->perk, s_pc.c[i].spell = e->form, s_pc.c[i].fragment = (u16)e->value[1];
        if (!e->label || !osk_rec_shared_str(e->label, s_pc.c[i].label, sizeof s_pc.c[i].label)) snprintf(s_pc.c[i].label, sizeof s_pc.c[i].label, "Activate");
        b[i + 1] = s_pc.c[i].label;
        if (e->stage_or_flags & 1 && at_once < 0) at_once = (int)i;
    }
    if (at_once < 0 && s_bot) at_once = s_pc.wanted - 1; /* (nobody to answer a box) */
    if (at_once >= 0 && at_once < (int)n) { perk_choice_run((u32)at_once); s_pc.ref = 0; return 1; }
    b[n + 1] = "Cancel";
    if (!osk_ui_box("What would you like to do?", b, n + 2, perk_choice_answer, NULL)) { s_pc.ref = 0; return 0; }
    osk_app_pause(1);
    return 1;
}
static void pickpocket_begin(u32 ref);
static void perk_choice_frame(void) {
    OskQuestSys *qs = osk_quest_app_sys();
    if (s_pc.skip && !app_paused()) { /* the usual, after all */
        const u32 ref = s_pc.ref;
        s_pc.ref = 0;
        OskActorState as;
        if (s_pc.kind == PC_PERSON) {
            s_pc.skip = 0;
            if (A.player.sneaking) pickpocket_begin(ref);
            else if (osk_actors_get(ref, &as) && !as.dead) osk_dialogue_begin(ref);
        } else if (s_pc.kind == PC_LOCK) unlock(ref, ref_lock(ref));
        else if (IT.target.ref == ref) items_activate();
        s_pc.skip = 0;
    }
    if (!qs || !s_perk_engine_ready || A.frame_index % 64u) return;
    static OskQuestScriptPerk was[128];
    static u32 nwas;
    OskQuestScriptPerk now[128];
    const u32 n = osk_quest_script_perks(qs, now, OSK_ARRAY_COUNT(now));
    for (u32 i = 0; i < nwas; i++) { /* taken away, or of another save */
        u32 k = 0;
        while (k < n && now[k].perk != was[i].perk) k++;
        if (was[i].has && (k == n || !now[k].has)) osk_perks_remove(&s_player_perks, was[i].perk);
    }
    for (u32 i = 0; i < n; i++)
        if (now[i].has && !osk_perks_has(&s_player_perks, now[i].perk) && osk_perks_add(&s_player_perks, now[i].perk, 1))
            OSK_LOGI("skills: perk %08x by a script", (unsigned)now[i].perk);
    memcpy(was, now, n * sizeof now[0]), nwas = n;
}
