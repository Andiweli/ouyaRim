// Issue #16, AnimObjects: osk-records reads out of a behaviour graph which clip shows which prop in which hand ('AOBJ',
// tools/oskc/anim_props.cpp), and the runtime finds them again (engine/actor/anim_props.c). Synthetic graph and NIFs.
#include "anim_props.h"
#include "hkx_pack_builder.h"
#include "nif_builder.h"

extern "C" {
#include "actor/anim_props.h"
}
#include <osk/anim.h>
#include <osk/hash.h>
#include <osk/pak.h>

#include <cstdio>

using namespace osk;

static int g_fail = 0;
#define CHECK(c)                                                                         \
    do {                                                                                 \
        if (!(c)) { g_fail++; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } \
    } while (0)

// A state that loads a ledger and a quill as it begins and draws the ledger, over a clip that draws the quill a second in
// and puts both away half a second before its end; a clip beside it without triggers; a clip of no such state.
static std::vector<u8> graph() {
    PackBuilder P;
    const u32 c_str = P.class_name("hkbBehaviorGraphStringData"), c_state = P.class_name("hkbStateMachineStateInfo"),
              c_enter = P.class_name("hkbStateMachineEventPropertyArray"), c_pay = P.class_name("hkbStringEventPayload"),
              c_blend = P.class_name("hkbManualSelectorGenerator"), c_clip = P.class_name("hkbClipGenerator"),
              c_trig = P.class_name("hkbClipTriggerArray"), c_end = P.class_name("hkbVariableBindingSet");
    const u32 names = P.object(20, c_str), state = P.object(16, c_state), enter = P.object(20, c_enter), ledger = P.object(12, c_pay),
              quill = P.object(12, c_pay), either = P.object(16, c_blend), write = P.object(24, c_clip), read = P.object(24, c_clip),
              bare = P.object(24, c_clip), trig = P.object(20, c_trig);
    P.object(8, c_end); // (what follows belongs to no object looked at)
    const char *const ev[] = {"AnimObjLoad", "AnimObjDraw", "AnimObjectUnequip", "SoundPlay"};
    const u32 ea = P.alloc(16, 4);
    P.array(names + 8, ea, 4);
    for (u32 i = 0; i < 4; i++) P.str_field(ea + i * 4, ev[i]);
    P.str_field(ledger + 8, "AnimObjectLedger");
    P.str_field(quill + 8, "AnimObjectQuill");
    P.ptr_global(state + 8, enter);
    P.ptr_global(state + 12, either);
    const u32 en = P.alloc(24, 4);
    P.array(enter + 8, en, 3);
    P.w32(en, 0), P.ptr_global(en + 4, ledger);
    P.w32(en + 8, 0), P.ptr_global(en + 12, quill);
    P.w32(en + 16, 1), P.ptr_global(en + 20, ledger);
    P.ptr_global(either + 8, write);
    P.ptr_global(either + 12, read);
    P.str_field(write + 8, "WriteList"), P.str_field(write + 12, "Animations\\Male\\WriteList.hkx");
    P.str_field(read + 8, "ReadList"), P.str_field(read + 12, "Animations\\ReadList.hkx");
    P.str_field(bare + 8, "Wave"), P.str_field(bare + 12, "Animations\\Wave.hkx");
    P.ptr_global(write + 16, trig);
    const u32 tr = P.alloc(48, 4);
    P.array(trig + 8, tr, 3);
    P.wf(tr, 1.f), P.w32(tr + 4, 1), P.ptr_global(tr + 8, quill);
    P.wf(tr + 16, 0.5f), P.w32(tr + 20, 2), P.data[tr + 28] = 1; // from the end
    P.wf(tr + 32, 2.f), P.w32(tr + 36, 3);
    return P.finish(names);
}
static std::vector<u8> prop_nif(const char *node) {
    NifBuilder nb;
    W x;
    x.u32_(nb.sidx("Prn"));
    x.u32_(nb.sidx(node));
    const s32 e = nb.add("NiStringExtraData", x);
    W n;
    const f32 at[3] = {0, 0, 0};
    nb.av(n, "Prop", at, 1.f, 0x0E, {e});
    n.u32_(0);
    n.u32_(0);
    return nb.finish(nb.add("NiNode", n));
}

static void test_graph() {
    oskanim::HkxPack pk;
    std::string err;
    CHECK(pk.parse(graph(), &err));
    std::vector<props::GraphClip> c;
    CHECK(props::graph_props(pk, c));
    CHECK(c.size() == 2);
    if (c.size() != 2) return;
    const props::GraphClip &r = c[0].name == "ReadList" ? c[0] : c[1], &w = c[0].name == "ReadList" ? c[1] : c[0];
    CHECK(w.name == "WriteList" && w.anim == "animations/male/writelist.hkx");
    CHECK(w.props.size() == 2 && w.props[0] == (props::ClipProp{"AnimObjectLedger", 0.f, -0.5f}) &&
          w.props[1] == (props::ClipProp{"AnimObjectQuill", 1.f, -0.5f}));
    // (the quill is loaded for the state and drawn by the other clip: here it is in hand all along)
    CHECK(r.props.size() == 2 && r.props[0] == (props::ClipProp{"AnimObjectLedger", 0.f, 0.f}) &&
          r.props[1] == (props::ClipProp{"AnimObjectQuill", 0.f, 0.f}));
}

static void test_table() {
    CHECK(props::prop_node(prop_nif("AnimObjectL")) == "AnimObjectL");
    CHECK(props::prop_node({1, 2, 3}).empty());
    const std::vector<std::string> files = {
        "meshes\\actors\\character\\behaviors\\test.hkx",      "meshes\\actors\\character\\_1stperson\\behaviors\\test.hkx",
        "meshes\\actors\\character\\animations\\male\\writelist.hkx", "meshes\\actors\\character\\animations\\female\\writelist.hkx",
        "meshes\\actors\\character\\animations\\readlist.hkx", "meshes\\actors\\character\\animations\\wave.hkx"};
    const std::map<std::string, std::string> anio = {{"ANIMOBJECTLEDGER", "AnimObjects\\Ledger.nif"}, {"AnimObjectQuill", "animobjects/quill.nif"}};
    int first_person = 0;
    auto rd = [&](const std::string &p, std::vector<u8> &out) {
        first_person += p.find("_1stperson") != std::string::npos;
        if (p.find("behaviors") != std::string::npos) out = graph();
        else if (p == "meshes/animobjects/ledger.nif") out = prop_nif("AnimObjectL");
        else if (p == "meshes/animobjects/quill.nif") out = prop_nif("AnimObjectR");
        else return false;
        return true;
    };
    actors::Result A;
    A.static_meshes_needed = {"meshes/weapons/axe.nif"};
    props::convert_props(files, rd, anio, A);
    CHECK(A.payloads.size() == 1 && !first_person);
    if (A.payloads.size() != 1) return;
    CHECK(A.payloads[0].key == osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, OSK_FOURCC('A', 'O', 'B', 'J'), 0));
    const void *t = A.payloads[0].bytes.data();
    for (const char *p : {"meshes/actors/character/animations/male/writelist.hkx", "meshes/actors/character/animations/female/writelist.hkx"}) {
        OskClipProp o[OSK_ANIM_PROPS_MAX];
        CHECK(osk_anim_props_of(t, osk_path_key(p), o) == 2);
        CHECK(osk_anim_prop_mesh(&o[0]) == osk_path_key("meshes/animobjects/ledger.nif") && o[0].bone == osk_anim_name_hash("AnimObjectL"));
        CHECK(osk_anim_prop_mesh(&o[1]) == osk_path_key("meshes/animobjects/quill.nif") && o[1].bone == osk_anim_name_hash("AnimObjectR"));
        CHECK(osk_anim_prop_shown(&o[0], 0.f, 4.f) && !osk_anim_prop_shown(&o[1], 0.f, 4.f) && osk_anim_prop_shown(&o[1], 2.f, 4.f));
        CHECK(!osk_anim_prop_shown(&o[0], 3.8f, 4.f) && !osk_anim_prop_shown(&o[1], 3.8f, 4.f));
    }
    OskClipProp o[OSK_ANIM_PROPS_MAX];
    CHECK(osk_anim_props_of(t, osk_path_key("meshes/actors/character/animations/readlist.hkx"), o) == 2);
    CHECK(osk_anim_props_of(t, osk_path_key("meshes/actors/character/animations/wave.hkx"), o) == 0);
    CHECK((A.static_meshes_needed == std::vector<std::string>{"meshes/animobjects/ledger.nif", "meshes/animobjects/quill.nif", "meshes/weapons/axe.nif"}));
}

int main() {
    test_graph();
    test_table();
    if (g_fail) return 1;
    std::printf("oskc_anim_props_test: ok\n");
    return 0;
}
