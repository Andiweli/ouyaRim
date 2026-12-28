/* The faults no script sees (facts.h). */
#include "app/host/facts.h"

#include "actor/actor.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { F_SLOTS = 64 };
#define F_TPOSE 0.03f /* (some stand nearly like that by themselves, a chicken: they breathe, a T-pose does not) */

void facts_frame(f32 dt) {
    static struct { u32 ref, sum; f32 tpose, still, bare; u8 told; } S[F_SLOTS];
    static int on = -1;
    static double t;
    if (on < 0) on = getenv("OSK_FACTS") ? atoi(getenv("OSK_FACTS")) : 0;
    if (!on) return;
    t += dt;
    for (u32 i = 0; i < F_SLOTS; i++) {
        OskActorInfo a;
        if (!osk_actors_debug_info(i, &a)) { S[i].ref = 0; continue; }
        u32 sum = 0;
        const f32 far = osk_actors_pose_distance(i, &sum);
        if (on == 2 && fmod(t, 0.5) < (double)dt)
            printf("OSK Q %.2f %08X %.4f from its skeleton's pose, mode %u, walk %.2f, run %.2f, clip %08x\n", t, (unsigned)a.ref_id, (double)far, (unsigned)a.mode, (double)a.walk_w, (double)a.run_w, (unsigned)a.clip);
        if (S[i].ref != a.ref_id) S[i].ref = a.ref_id, S[i].tpose = S[i].still = S[i].bare = 0.f, S[i].told = 0;
        S[i].tpose = far >= 0.f && far < F_TPOSE && sum == S[i].sum && !a.dead ? S[i].tpose + dt : 0.f;
        /* nobody moves one that is not to be seen, and the centurion's idle is one pose */
        const int moves = a.drawn && far >= 0.f && !a.dead && !a.ragdoll && !strstr(a.skeleton, "/dwarvensteamcenturion/");
        S[i].still = moves && sum == S[i].sum ? S[i].still + dt : 0.f;
        S[i].bare = a.meshes_failed || !a.mesh_count ? S[i].bare + dt : 0.f;
        S[i].sum = sum;
        if (S[i].tpose > 0.4f && !(S[i].told & 1u)) S[i].told |= 1u, printf("OSK P %.2f %08X stands in a T-pose (%s, combat %u)\n", t, (unsigned)a.ref_id, a.skeleton, (unsigned)a.combat);
        if (S[i].still > 2.5f && !(S[i].told & 2u)) S[i].told |= 2u, printf("OSK P %.2f %08X is frozen in its pose (%s, combat %u)\n", t, (unsigned)a.ref_id, a.skeleton, (unsigned)a.combat);
        if (S[i].bare > 3.f && !(S[i].told & 4u)) S[i].told |= 4u, printf("OSK P %.2f %08X lacks %u of %u meshes\n", t, (unsigned)a.ref_id, (unsigned)a.meshes_failed, (unsigned)a.mesh_count);
        if (S[i].tpose <= 0.f) S[i].told &= (u8)~1u;
        if (S[i].still <= 0.f) S[i].told &= (u8)~2u;
    }
}
