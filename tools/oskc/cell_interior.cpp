// Interior cell conversion. See cell_interior.h.
#include "cell_interior.h"
#include "landscape_convert.h"

#include <osk/hash.h>
#include <osk/pak.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <map>
#include <unordered_map>
#include <unordered_set>

namespace osk {
namespace cell {

using esm::Record;
using esm::RecordData;
using esm::tag;

namespace {
bool is_interior_cell(const Record &r, const RecordData &d) {
    if (r.type != tag("CELL") || r.parent_world != 0) return false;
    const auto *s = d.find(tag("DATA"));
    return s && s->size >= 1 && (s->data[0] & 1);
}
}  // namespace

std::vector<InteriorListEntry> list_interiors(const esm::LoadOrder &lo) {
    std::vector<InteriorListEntry> v;
    RecordData d;
    for (const Record &r : lo.records()) {
        if (r.type != tag("CELL") || r.parent_world != 0 || r.deleted() || lo.winner(r.form_id) != &r) continue;
        if (!lo.read(r, d) || !is_interior_cell(r, d)) continue;
        v.push_back({r.form_id, d.zstring(tag("EDID")), lo.lstring(r, d, tag("FULL"))});
    }
    std::sort(v.begin(), v.end(), [](const InteriorListEntry &a, const InteriorListEntry &b) { return a.edid < b.edid; });
    return v;
}

bool convert_interiors(const esm::LoadOrder &lo, const InteriorOptions &opt, InteriorResult &out, std::string *err) {
    out = InteriorResult();
    std::string &rep = out.report;
    appendf(rep, "== OSK interior conversion report ==\n");

    // ---- select cells -------------------------------------------------------------------------
    std::vector<const Record *> sel;
    std::unordered_set<u32> sel_ids;
    RecordData d;
    auto add = [&](const Record *r) {
        if (r && sel_ids.insert(r->form_id).second) sel.push_back(r);
    };
    if (opt.all) {
        for (const auto &e : list_interiors(lo)) add(lo.winner(e.form_id));
    }
    for (const auto &e : opt.edids) {
        const Record *r = lo.find_by_editor_id(tag("CELL"), e);
        RecordData cd;
        if (!r || r->deleted() || !lo.read(*r, cd) || !is_interior_cell(*r, cd)) { out.missing.push_back(e); continue; }
        add(r);
    }
    for (u32 f : opt.form_ids) {
        const Record *r = lo.winner(f);
        RecordData cd;
        if (!r || r->deleted() || !lo.read(*r, cd) || !is_interior_cell(*r, cd)) {
            char b[16];
            std::snprintf(b, sizeof b, "0x%08X", f);
            out.missing.push_back(b);
            continue;
        }
        add(r);
    }
    appendf(rep, "selected interior cells: %zu%s\n", sel.size(), opt.all ? " (all)" : "");
    for (const auto &m : out.missing) appendf(rep, "  NOT FOUND / not an interior: %s\n", m.c_str());

    world::MeshPakBounds bounds;
    if (!opt.mesh_pak.empty()) {
        std::string e;
        if (bounds.open(opt.mesh_pak, &e))
            appendf(rep, "mesh pak %s: %zu mesh spheres, %zu editor-only meshes (refs become markers)\n",
                    opt.mesh_pak.c_str(), bounds.size(), bounds.nonrender_count());
        else appendf(rep, "mesh pak %s: NOT USED (%s)\n", opt.mesh_pak.c_str(), e.c_str());
    } else {
        appendf(rep, "mesh pak: none (bounding spheres are placeholders, radius %.0f, flag 0x%04X)\n", opt.placeholder_radius,
                OSK_REFF_SPHERE_ESTIMATED);
    }

    // ---- gather refs of the selected cells (one pass over the index) ----------------------------
    std::unordered_map<u32, std::vector<const Record *>> refrs;
    std::unordered_map<u32, int> actors;
    std::map<std::string, int> other_types;
    int deleted_refs = 0;
    for (const Record &r : lo.records()) {
        if (r.parent_world != 0 || !r.parent_cell || !sel_ids.count(r.parent_cell)) continue;
        if (r.type == tag("CELL")) continue;
        if (lo.winner(r.form_id) != &r) continue;
        if (r.type == tag("REFR")) {
            if (r.deleted()) { deleted_refs++; continue; }
            refrs[r.parent_cell].push_back(&r);
        } else if (r.type == tag("ACHR")) {
            if (!r.deleted()) actors[r.parent_cell]++;
        } else {
            other_types[esm::tag_str(r.type)]++;
        }
    }
    appendf(rep, "deleted REFRs skipped: %d\n", deleted_refs);
    for (const auto &kv : other_types) appendf(rep, "  non-REFR placed records (not converted): %s x%d\n", kv.first.c_str(), kv.second);

    BaseCache bases(lo);
    CellIndex cell_index(lo);
    DoorStats ds;
    Accum acc;
    acc.refs_csv = "cell_form_id,form_id,base_form_id,base_type,base_edid,cell_x,cell_y,flags,model,pos_x,pos_y,pos_z,rot_x,rot_y,rot_z,scale\n";
    std::set<u32> water_used;
    int no_data = 0, negative_xrds = 0, enable_parents = 0, lighting_template_used = 0, lighting_template_missing = 0,
        lighting_none = 0;

    std::sort(sel.begin(), sel.end(), [](const Record *a, const Record *b) { return a->form_id < b->form_id; });
    for (const Record *cr : sel) {
        RecordData cd;
        if (!lo.read(*cr, cd, err)) return false;
        InteriorCellInfo info;
        info.form_id = cr->form_id;
        info.edid = cd.zstring(tag("EDID"));
        info.name = lo.lstring(*cr, cd, tag("FULL"));
        info.actors = actors[cr->form_id];

        std::vector<RefOut> refs;
        auto &recs = refrs[cr->form_id];
        refs.reserve(recs.size());
        for (const Record *rp : recs) {
            RecordData rd;
            if (!lo.read(*rp, rd, err)) return false;
            RefOut ro;
            if (!decode_ref(lo, *rp, rd, bases, ro)) { no_data++; continue; }
            if (ro.enable_parent) enable_parents++;
            f32 xr;
            if (ro.has_light && rd.get(tag("XRDS"), xr) && xr <= 0) negative_xrds++;
            refs.push_back(std::move(ro));
        }
        std::vector<RefOut *> rlist;
        for (auto &ro : refs) rlist.push_back(&ro);

        OskCellLighting lt{};
        resolve_lighting(lo, *cr, cd, lt);
        if (lt.source & OSK_LIGHTING_SRC_TEMPLATE) lighting_template_used++;
        if (lt.source & OSK_LIGHTING_SRC_TEMPLATE_MISSING) lighting_template_missing++;
        if (lt.source & OSK_LIGHTING_SRC_NONE) lighting_none++;
        info.lighting = lt;

        OskCellHeader ch{};
        ch.magic = OSK_CELL_MAGIC;
        ch.version = OSK_WORLD_VERSION;
        ch.flags = OSK_CELLF_INTERIOR;
        ch.form_id = cr->form_id;
        ch.world_form_id = 0;
        u16 dflags = 0;
        if (const auto *s = cd.find(tag("DATA")); s && s->size >= 1) {
            dflags = s->data[0];
            if (s->size >= 2) dflags |= (u16)(s->data[1] << 8);
        }
        ch.water_height = 0;
        if (const auto *s = cd.find(tag("XCLW")); s && s->size >= 4) {
            f32 w;
            std::memcpy(&w, s->data, 4);
            if (std::fabs(w) < 1e8f) ch.water_height = w;
        }
        if (dflags & 0x2) ch.flags |= OSK_CELLF_HAS_WATER;
        if (const auto *s = cd.find(tag("XCWT")); s && s->size >= 4) {  // [B6] water type (0 = engine default)
            u32 v;
            std::memcpy(&v, s->data, 4);
            ch.water_form_id = lo.resolve(cr->plugin, v);
            if (dflags & 0x2) water_used.insert(ch.water_form_id);
        }
        std::memcpy(ch.ambient, lt.ambient, 4);
        std::memcpy(ch.directional, lt.directional, 4);
        std::memcpy(ch.fog_near_color, lt.fog_near_color, 4);
        std::memcpy(ch.fog_far_color, lt.fog_far_color, 4);
        ch.fog_near = lt.fog_near;
        ch.fog_far = lt.fog_far;
        ch.lighting_template = lt.template_form_id;
        std::snprintf(ch.editor_id, sizeof ch.editor_id, "%s", info.edid.c_str());

        world::CellStats cs;
        cs.form_id = cr->form_id;
        cs.editor_id = info.edid;
        f32 bmin[3] = {FLT_MAX, FLT_MAX, FLT_MAX}, bmax[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
        size_t csv_before = acc.refs_csv.size();
        std::vector<u8> cb;
        const int est_before = acc.estimated_total;
        serialize_cell(ch, rlist, bounds, opt.placeholder_radius, bmin, bmax, cs, acc, cb);
        // prefix the CSV rows of this cell with its form id
        {
            std::string rows = acc.refs_csv.substr(csv_before), pre;
            acc.refs_csv.resize(csv_before);
            char cid[16];
            std::snprintf(cid, sizeof cid, "0x%08X,", cr->form_id);
            size_t p = 0;
            while (p < rows.size()) {
                size_t e = rows.find('\n', p);
                if (e == std::string::npos) e = rows.size();
                acc.refs_csv += cid;
                acc.refs_csv.append(rows, p, e - p + 1);
                p = e + 1;
            }
        }
        const u64 ckey = interior_cell_key(cr->form_id);
        std::vector<u8> xb;
        build_cell_ext(lo, cell_index, ckey, ch, cr, &cd, lt, rlist, true, xb, ds, &info.links);
        ch.flags |= OSK_CELLF_HAS_EXT;
        std::memcpy(cb.data() + offsetof(OskCellHeader, flags), &ch.flags, 2);
        std::memcpy(xb.data() + offsetof(OskCellExtHeader, flags), &ch.flags, 2);

        world::Payload p;
        p.key = ckey;
        p.type = OSK_ASSET_CELL;
        p.bytes = std::move(cb);
        p.name = "cell:interior:" + info.edid;
        out.payloads.push_back(std::move(p));
        world::Payload xp;
        xp.key = cell_ext_key(ckey);
        xp.type = OSK_ASSET_RECORDS;
        xp.bytes = std::move(xb);
        xp.name = "cellx:interior:" + info.edid;
        out.payloads.push_back(std::move(xp));

        // stats
        info.refs = cs.refs;
        info.rendered = cs.rendered;
        info.markers = cs.markers;
        info.lights = cs.lights;
        info.meshes = cs.meshes;
        info.estimated = acc.estimated_total - est_before;
        std::memcpy(info.bmin, ch.bounds_min, 12);
        std::memcpy(info.bmax, ch.bounds_max, 12);
        info.door_links = (int)info.links.size();
        for (const RefOut *ro : rlist) {
            if (ro->r.flags & OSK_REFF_DOOR) info.doors++;
            if (ro->has_room) info.rooms++;
            else if (ro->has_portal) info.portals++;
            else if (ro->base && ro->base->edid == "PlaneMarker") info.planes++;
            else if (ro->has_mbo) info.multibounds++;
        }
        // Entry point: a door here leads to a partner door whose XTEL lands back inside this cell.
        for (const auto &l : info.links) {
            const Record *pr = l.dest_door_form_id ? lo.winner(l.dest_door_form_id) : nullptr;
            RecordData pd;
            if (!pr || !lo.read(*pr, pd)) continue;
            const auto *s = pd.find(tag("XTEL"));
            if (!s || s->size < 28) continue;
            u32 back;
            std::memcpy(&back, s->data, 4);
            if (lo.resolve(pr->plugin, back) != l.ref_form_id) continue;
            info.has_entry = true;
            std::memcpy(info.entry_pos, s->data + 4, 12);
            std::memcpy(info.entry_rot, s->data + 16, 12);
            info.entry_from_door = l.dest_door_form_id;
            if (!(l.flags & OSK_DOORLINK_DEST_INTERIOR)) break;  // prefer the entrance from an exterior
        }
        out.total_refs += cs.refs;
        out.total_rendered += cs.rendered;
        out.cells.push_back(std::move(info));
    }
    out.meshes = acc.meshes;
    out.refs_csv = std::move(acc.refs_csv);
    out.enable_parents = acc.enable_parent_total;
    {  // [B6] OSKQ water table for interiors (world 0)
        std::vector<OskWaterType> wt;
        for (u32 f : water_used) {
            const Record *r = lo.winner(f);
            RecordData x;
            if (!r || r->type != tag("WATR") || !lo.read(*r, x)) continue;
            OskWaterType t;
            std::vector<std::string> noise;
            landscape::decode_watr(lo, *r, x, t, noise);
            for (const auto &n : noise) if (!n.empty()) out.extra_textures.insert(n);
            wt.push_back(t);
        }
        landscape::WaterWorld ww;
        world::Payload p;
        landscape::build_water_payload(ww, wt, p.bytes);
        p.key = osk_water_table_key(0);
        p.type = OSK_ASSET_WORLD;
        p.name = "water:interiors";
        out.payloads.push_back(std::move(p));
        out.water_types = (int)wt.size();
    }

    // ---- report ---------------------------------------------------------------------------------
    appendf(rep, "\ncells: %zu, refs: %d (rendered %d, markers %d, base without model %d, unknown base type %d, lights %d), "
                 "spheres estimated: %d, refs without DATA: %d, enable-parent refs (XESP, stored v1.4): %d, light refs with XRDS <= 0 (ignored): %d\n",
            out.cells.size(), out.total_refs, out.total_rendered, acc.marker_total, acc.no_model_total, acc.unknown_total,
            acc.light_total, acc.estimated_total, no_data, enable_parents, negative_xrds);
    appendf(rep, "lighting: template fields used in %d cells, template missing %d, no lighting %d\n", lighting_template_used,
            lighting_template_missing, lighting_none);
    appendf(rep, "door links: %d (to interior %d, to exterior %d [dest door in persistent world cell %d], unresolved %d)\n", ds.links,
            ds.to_interior, ds.to_exterior, ds.persistent_dest, ds.unresolved);
    appendf(rep, "unique meshes: %zu\n", out.meshes.size());
    appendf(rep, "base types of refs:");
    for (const auto &kv : acc.base_type_hist) appendf(rep, " %s:%d", kv.first.c_str(), kv.second);
    appendf(rep, "\nunknown base types:");
    for (const auto &kv : acc.unknown_hist) appendf(rep, " %s:%d", kv.first.c_str(), kv.second);
    appendf(rep, "\nbase types without model (skipped):");
    for (const auto &kv : acc.nomodel_hist) appendf(rep, " %s:%d", kv.first.c_str(), kv.second);
    appendf(rep, "\n\nper-cell: form edid \"name\" refs rendered markers lights meshes est doors links rooms portals planes "
                 "multibounds actors | bounds | lighting\n");
    for (const auto &c : out.cells) {
        appendf(rep, "  0x%08X %-34s \"%s\" %5d %5d %4d %3d %4d %4d %3d %3d %3d %3d %3d %3d %3d\n", c.form_id, c.edid.c_str(),
                c.name.c_str(), c.refs, c.rendered, c.markers, c.lights, c.meshes, c.estimated, c.doors, c.door_links, c.rooms,
                c.portals, c.planes, c.multibounds, c.actors);
        appendf(rep, "      bounds (%.0f,%.0f,%.0f)..(%.0f,%.0f,%.0f)", c.bmin[0], c.bmin[1], c.bmin[2], c.bmax[0], c.bmax[1],
                c.bmax[2]);
        if (c.has_entry)
            appendf(rep, "  entry (%.1f,%.1f,%.1f) rotz %.3f (from door 0x%08X)", c.entry_pos[0], c.entry_pos[1], c.entry_pos[2],
                    c.entry_rot[2], c.entry_from_door);
        const OskCellLighting &l = c.lighting;
        appendf(rep, "\n      lighting src 0x%X ltmp 0x%08X inherit 0x%03X amb %u,%u,%u dir %u,%u,%u rot %.0f/%.0f deg fog %.0f..%.0f "
                     "pow %.2f max %.2f clip %.0f fade %.0f..%.0f\n",
                l.source, l.template_form_id, l.inherit_flags, l.ambient[0], l.ambient[1], l.ambient[2], l.directional[0],
                l.directional[1], l.directional[2], l.directional_rot[0] * 180.0 / M_PI, l.directional_rot[1] * 180.0 / M_PI,
                l.fog_near, l.fog_far, l.fog_power, l.fog_max, l.fog_clip, l.light_fade_begin, l.light_fade_end);
        for (const auto &dl : c.links) {
            const CellIndex::Info &di = cell_index.get(dl.dest_cell_form_id);
            appendf(rep, "      door 0x%08X -> door 0x%08X cell 0x%08X %-28s %s grid (%d,%d) pos (%.0f,%.0f,%.0f)%s%s\n", dl.ref_form_id,
                    dl.dest_door_form_id, dl.dest_cell_form_id, di.edid.c_str(),
                    (dl.flags & OSK_DOORLINK_DEST_INTERIOR) ? "interior" : "exterior", dl.dest_grid_x, dl.dest_grid_y,
                    dl.dest_pos[0], dl.dest_pos[1], dl.dest_pos[2], (dl.flags & OSK_DOORLINK_DEST_UNRESOLVED) ? " UNRESOLVED" : "",
                    (dl.flags & OSK_DOORLINK_LOCKED) ? " locked" : "");
        }
    }
    return true;
}

}  // namespace cell
}  // namespace osk
