/* The pace log (pace.h). */
#include "app/host/pace.h"

#include "actor/actor.h"
#include "app/app.h"
#include "quest/quest.h"

#include <stdio.h>
#include <stdlib.h>

void pace_frame(u32 frame, f32 dt) {
    static FILE *f;
    static int init;
    static double t;
    static f32 due, step = 0.1f;
    if (!init) {
        const char *p = getenv("OSK_PACE");
        init = 1;
        if (getenv("OSK_PACE_STEP")) step = (f32)atof(getenv("OSK_PACE_STEP"));
        if (p && (f = fopen(p, "w")))
            fprintf(f, "frame\tt\tref\tx\ty\tz\thead\tmode\tspeed\tdir\tqpkg\tproc\tspkg\tgx\tgy\tgz\tscene\tclip\ttied\thands\trag\tcombat\tdead\ttalk\tfurn\tlooks\tstage\n");
    }
    t += dt;
    if (!f || (due -= dt) > 0.f) return;
    due += step;
    if (due < 0.f) due = 0.f;
    OskQuestSys *qs = osk_quest_app_sys();
    OskActorInfo a;
    for (u32 i = 0; i < 64u; i++) {
        if (!osk_actors_debug_info(i, &a)) continue;
        OskQuestAiDirective d;
        const int q = qs && osk_quest_ai_directive(qs, a.ref_id, &d);
        fprintf(f, "%u\t%.2f\t%08x\t%.0f\t%.0f\t%.0f\t%.2f\t%u\t%.0f\t%u\t%08x\t%u\t%08x\t%.0f\t%.0f\t%.0f\t%d\t%08x\t%u\t%.1f\t%u\t%u\t%u\t%u\t%u\t%08x\t%d\n", (unsigned)frame, t,
                (unsigned)a.ref_id, (double)a.pos[0], (double)a.pos[1], (double)a.pos[2], (double)a.heading, (unsigned)a.mode, (double)a.speed,
                (unsigned)a.directed, q ? (unsigned)d.package : 0u, q ? (unsigned)d.proc : 0u, (unsigned)a.package, (double)a.goal[0], (double)a.goal[1],
                (double)a.goal[2], qs ? osk_quest_actor_in_scene(qs, a.ref_id) : 0, (unsigned)a.clip, (unsigned)a.tied, (double)a.hands, (unsigned)a.ragdoll,
                (unsigned)a.combat, (unsigned)a.dead, (unsigned)a.talking, (unsigned)a.furn_state, (unsigned)a.look_target,
                qs ? osk_quest_get_stage(qs, 0x0003372Bu) : -1);
    }
}
