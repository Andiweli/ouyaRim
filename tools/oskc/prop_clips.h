// The clips of a model's NiControllerManager -> 'PCLP' / 'PCLS' of doors.osk (prop_clip_format.h).
#pragma once

#include "nif.h"
#include "prop_clip_format.h"

#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace oska {

struct PropClip {
    struct Node {
        std::string name;
        u32 flags = 0;
        std::array<std::array<f32, 7>, OSK_PROP_KEYS> key{};
    };
    std::string name;
    f32 seconds = 0, frequency = 1;
    u32 cycle = OSK_PROPC_CLAMP;
    std::vector<Node> nodes;
    std::vector<std::pair<f32, std::string>> texts;
    std::string unread;  // an interpolator type this reader does not know, that some node of the clip uses ("" = none)
};
struct PropModel {
    std::vector<PropClip> clips;
    std::string behavior;  // BSBehaviorGraphExtraData, normalised ("" = none)
    bool empty() const { return clips.empty() && behavior.empty(); }
};

// Reads every NiControllerSequence of a NIF. False only for a file that cannot be parsed.
bool read_prop_model(const std::vector<u8> &nif, PropModel &out, std::string &err);

class PropClipTables {
public:
    void add(u32 base_form, const std::string &path, const PropModel &m);
    size_t models() const { return rows_.size(); }
    std::vector<u8> clips() const;    // 'PCLP'
    std::vector<u8> strings() const;  // 'PCLS'

    u32 str(const std::string &s);    // its place in 'PCLS'

private:
    std::map<u32, OskRecPropModel> rows_;
    std::map<std::string, OskRecPropModel> by_path_;
    std::vector<u32> lists_;
    std::vector<u8> pool_{0};
    std::map<std::string, u32> at_;
};

}  // namespace oska
