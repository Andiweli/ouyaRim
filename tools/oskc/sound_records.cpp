#include "sound_records.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>

namespace oskaud {
using osk::esm::Record;
using osk::esm::RecordData;
using osk::esm::tag;

std::string normalize_sound_path(const std::string &in) {
    std::string s;
    for (char c : in) s += c == '\\' ? '/' : (char)std::tolower((unsigned char)c);
    while (!s.empty() && s[0] == '/') s.erase(0, 1);
    if (s.rfind("data/", 0) == 0) s.erase(0, 5);
    if (s.rfind("sound/", 0) != 0 && s.rfind("music/", 0) != 0) s = "sound/" + s;
    return s;
}

namespace {

u8 category_of(std::string name) {
    for (auto &c : name) c = (char)std::tolower((unsigned char)c);
    if (name.rfind("audiocategory", 0) == 0) name.erase(0, 13);
    if (name.rfind("amb", 0) == 0) return OSK_SCAT_AMBIENT;
    if (name.rfind("mus", 0) == 0) return OSK_SCAT_MUSIC;
    if (name.rfind("ui", 0) == 0 || name.rfind("pausedduringmenu_ui", 0) == 0) return OSK_SCAT_UI;
    if (name.rfind("voc", 0) == 0 || name.rfind("voice", 0) == 0 || name.rfind("dialogue", 0) == 0)
        return OSK_SCAT_VOICE;
    return OSK_SCAT_SFX;
}

struct OutputModel {
    bool attenuates = false;
    f32 min_distance = 0, max_distance = 0;
    u8 curve[5] = {100, 50, 20, 5, 0};
    u8 nam1_flags = 0;
    u8 reverb_send_pct = 0;
    bool has_reverb_send = false;
    u32 mnam_type = 0;
    bool has_onam = false;
    u8 onam_weights[24] = {};
};

struct SnctNode {
    u32 parent = 0;
    std::string edid;
    u8 cat = OSK_SCAT_SFX;
    bool explicit_cat = false;
};

}  // namespace

SoundRecords read_sound_records(const osk::esm::LoadOrder &lo) {
    SoundRecords out;
    std::unordered_map<u32, SnctNode> snct_nodes;
    std::unordered_map<u32, u8> categories;
    std::unordered_map<u32, OutputModel> models;
    std::unordered_map<u32, std::string> quests;
    std::map<u32, const Record *> sndr, soun;
    u32 dial_quest = 0;

    for (const Record &r : lo.records()) {
        const bool winner = lo.winner(r.form_id) == &r && !r.deleted();
        RecordData d;
        if (r.type == tag("DIAL")) {
            // Topic children follow their DIAL in file order.
            u32 q = 0;
            dial_quest = lo.read(r, d) && d.get(tag("QNAM"), q) ? lo.resolve(r.plugin, q) : 0;
        } else if (r.type == tag("INFO")) {
            if (!dial_quest) continue;
            auto it = quests.find(dial_quest);
            if (it == quests.end()) {
                const Record *q = lo.winner(dial_quest);
                std::string edid = q && lo.read(*q, d) ? d.zstring(tag("EDID")) : std::string();
                it = quests.emplace(dial_quest, edid).first;
            }
            out.info_quest[r.form_id] = it->second;
        } else if (!winner) {
            continue;
        } else if (r.type == tag("SNCT")) {
            if (lo.read(r, d)) {
                SnctNode n;
                n.edid = d.zstring(tag("EDID"));
                u32 p = 0;
                if (d.get(tag("PNAM"), p) && p) n.parent = lo.resolve(r.plugin, p);
                n.cat = category_of(n.edid);
                std::string lo_name = n.edid;
                for (auto &c : lo_name) c = (char)std::tolower((unsigned char)c);
                if (lo_name.rfind("audiocategory", 0) == 0) lo_name.erase(0, 13);
                n.explicit_cat = (lo_name.rfind("amb", 0) == 0 || lo_name.rfind("mus", 0) == 0 ||
                                  lo_name.rfind("ui", 0) == 0 || lo_name.rfind("voc", 0) == 0 ||
                                  lo_name.rfind("voice", 0) == 0 || lo_name.rfind("dialogue", 0) == 0 ||
                                  lo_name.rfind("sfx", 0) == 0 || lo_name.rfind("fst", 0) == 0 ||
                                  lo_name.rfind("mag", 0) == 0);
                snct_nodes[r.form_id] = std::move(n);
            }
        } else if (r.type == tag("SOPM")) {
            if (!lo.read(r, d)) continue;
            OutputModel m;
            if (const auto *s = d.find(tag("NAM1"))) {
                if (s->size >= 1) {
                    m.nam1_flags = s->data[0];
                    m.attenuates = (s->data[0] & 1) != 0;
                }
                if (s->size >= 4) {
                    m.reverb_send_pct = s->data[3] > 100 ? 100 : s->data[3];
                    m.has_reverb_send = true;
                }
            }
            u32 mnam = 0;
            if (d.get(tag("MNAM"), mnam)) m.mnam_type = mnam;
            if (const auto *s = d.find(tag("ONAM")); s && s->size >= 24) {
                std::memcpy(m.onam_weights, s->data, 24);
                m.has_onam = true;
            }
            if (const auto *s = d.find(tag("ANAM"))) {
                if (s->size >= 17) {
                    std::memcpy(&m.min_distance, s->data + 4, 4);
                    std::memcpy(&m.max_distance, s->data + 8, 4);
                    std::memcpy(m.curve, s->data + 12, 5);
                }
            } else {
                m.attenuates = false;
            }
            models[r.form_id] = m;
        } else if (r.type == tag("SNDR")) {
            sndr[r.form_id] = &r;
        } else if (r.type == tag("SOUN")) {
            soun[r.form_id] = &r;
        } else if (r.type == tag("RACE")) {
            // issue #4: a playable race's voice types are the player's (shout words)
            if (!lo.read(r, d)) continue;
            const auto *data = d.find(tag("DATA"));
            const auto *vtck = d.find(tag("VTCK"));
            if (!data || data->size < 36 || !(data->data[32] & 1) || !vtck || vtck->size < 8) continue;
            for (int k = 0; k < 2; k++) {
                u32 v = 0;
                std::memcpy(&v, vtck->data + 4 * k, 4);
                const Record *t = v ? lo.winner(lo.resolve(r.plugin, v)) : nullptr;
                RecordData td;
                if (!t || !lo.read(*t, td)) continue;
                std::string e = td.zstring(tag("EDID"));
                for (auto &ch : e) ch = (char)std::tolower((unsigned char)ch);
                if (!e.empty() && std::find(out.player_voice_types.begin(), out.player_voice_types.end(), e) ==
                                      out.player_voice_types.end())
                    out.player_voice_types.push_back(e);
            }
        }
    }

    // Resolve SNCT parent-child hierarchy so child categories inherit parent OSK_SCAT_* when unnamed/generic.
    for (const auto &kv : snct_nodes) {
        u32 cur = kv.first;
        u8 resolved = kv.second.cat;
        for (int depth = 0; cur && depth < 12; depth++) {
            auto it = snct_nodes.find(cur);
            if (it == snct_nodes.end()) break;
            if (it->second.explicit_cat) {
                resolved = it->second.cat;
                break;
            }
            cur = it->second.parent;
        }
        categories[kv.first] = resolved;
    }

    for (auto &it : sndr) {
        const Record &r = *it.second;
        RecordData d;
        if (!lo.read(r, d)) continue;
        SoundDescriptor s;
        s.editor_id = d.zstring(tag("EDID"));
        s.d.form_id = r.form_id;
        s.d.edid_hash = osk_sound_name_hash(s.editor_id.c_str());
        for (const auto &sub : d.subs())
            if (sub.type == tag("ANAM") && sub.size > 1)
                s.files.push_back(normalize_sound_path(
                    std::string((const char *)sub.data, strnlen((const char *)sub.data, sub.size))));
        u32 ref = 0;
        if (d.get(tag("GNAM"), ref)) {
            auto c = categories.find(lo.resolve(r.plugin, ref));
            if (c != categories.end()) s.d.category = c->second;
        }
        s.d.min_distance = 150;
        s.d.max_distance = 4096;
        const u8 def_curve[5] = {100, 50, 20, 5, 0};
        std::memcpy(s.d.curve, def_curve, 5);
        if (d.get(tag("ONAM"), ref)) {
            auto m = models.find(lo.resolve(r.plugin, ref));
            if (m != models.end()) {
                if (m->second.attenuates && m->second.max_distance > m->second.min_distance) {
                    s.d.flags |= OSK_SDESC_3D;
                    s.d.min_distance = m->second.min_distance;
                    s.d.max_distance = m->second.max_distance;
                    std::memcpy(s.d.curve, m->second.curve, 5);
                }
                if (m->second.has_reverb_send) {
                    /* Encode reverb_send_pct (0..100) as 1..101 in reserved so 0 means the default (OSK_AUDIO_DEFAULT_SEND). */
                    s.d.reserved = (u8)(m->second.reverb_send_pct + 1u);
                }
            }
        }
        if (const auto *sub = d.find(tag("LNAM")))
            if (sub->size >= 2 && (sub->data[1] & 0x38)) s.d.flags |= OSK_SDESC_LOOP;
        s.d.priority = 128;
        if (const auto *sub = d.find(tag("BNAM"))) {
            if (sub->size >= 6) {
                s.d.freq_shift_pct = (s8)sub->data[0];
                s.d.freq_var_pct = sub->data[1];
                s.d.priority = sub->data[2];
                s.d.db_var = sub->data[3];
                s.d.static_atten_cdb = (u16)(sub->data[4] | (sub->data[5] << 8));
            }
        }
        out.descriptors.push_back(std::move(s));
    }
    for (auto &it : soun) {
        RecordData d;
        u32 ref = 0;
        if (lo.read(*it.second, d) && d.get(tag("SDSC"), ref))
            out.aliases.emplace_back(it.first, lo.resolve(it.second->plugin, ref));
    }
    return out;
}

std::vector<u8> build_sound_bank(const SoundRecords &r, bool (*exists)(void *, const std::string &), void *user,
                                 size_t *missing) {
    std::vector<OskSoundDesc> descs;
    std::vector<u64> files;
    std::unordered_map<u32, u32> index;
    size_t miss = 0;
    for (const auto &s : r.descriptors) {
        OskSoundDesc d = s.d;
        d.first_file = (u32)files.size();
        for (const auto &f : s.files) {
            if (exists && !exists(user, f)) {
                miss++;
                continue;
            }
            files.push_back(osk_path_key(f.c_str()));
        }
        d.file_count = (u16)(files.size() - d.first_file);
        index[d.form_id] = (u32)descs.size();
        descs.push_back(d);
    }
    std::vector<OskSoundAlias> aliases;
    for (const auto &a : r.aliases) {
        auto it = index.find(a.second);
        if (it != index.end()) aliases.push_back({a.first, it->second});
    }
    std::sort(aliases.begin(), aliases.end(),
              [](const OskSoundAlias &a, const OskSoundAlias &b) { return a.soun_form_id < b.soun_form_id; });

    OskSoundBankHeader h{};
    h.magic = OSK_SOUND_BANK_MAGIC;
    h.version = OSK_SOUND_BANK_VERSION;
    h.header_size = sizeof h;
    h.desc_count = (u32)descs.size();
    h.desc_offset = sizeof h;
    h.file_count = (u32)files.size();
    h.file_offset = (u32)OSK_ALIGN_UP(h.desc_offset + descs.size() * sizeof(OskSoundDesc), (size_t)8);
    h.alias_count = (u32)aliases.size();
    h.alias_offset = (u32)(h.file_offset + files.size() * 8);
    std::vector<u8> out(h.alias_offset + aliases.size() * sizeof(OskSoundAlias));
    std::memcpy(out.data(), &h, sizeof h);
    if (!descs.empty()) std::memcpy(out.data() + h.desc_offset, descs.data(), descs.size() * sizeof(OskSoundDesc));
    if (!files.empty()) std::memcpy(out.data() + h.file_offset, files.data(), files.size() * 8);
    if (!aliases.empty())
        std::memcpy(out.data() + h.alias_offset, aliases.data(), aliases.size() * sizeof(OskSoundAlias));
    if (missing) *missing = miss;
    return out;
}

}  // namespace oskaud
