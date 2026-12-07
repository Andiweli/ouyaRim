// Skyrim behaviour-side animation data: meshes/animationdatasinglefile.txt (per project: clip generators with
// triggers, root motion per clip id) + hkbClipGenerator name -> animation file mapping from behaviour graphs.
#pragma once

#include "hkx.h"
#include "hkx_bsa.h"

#include <map>
#include <string>
#include <vector>

namespace oskanim {

struct AdTrigger {
    std::string name;
    f32 time;
};
struct AdClip {
    std::string name;
    int id = -1;
    f32 speed = 1, crop_start = 0, crop_end = 0;
    std::vector<AdTrigger> triggers;
};
struct AdMotion {
    f32 duration = 0;
    std::vector<std::vector<f32>> trans;  // t x y z
    std::vector<std::vector<f32>> rot;    // t qx qy qz qw
};
struct AdProject {
    std::string name;                     // "DefaultMale.txt"
    std::vector<std::string> files;       // behaviour / character / skeleton files (project-relative)
    std::vector<AdClip> clips;
    std::map<int, AdMotion> motion;
};

bool ad_parse(const std::string &text, std::vector<AdProject> &out, std::string *err);

// hkbClipGenerator objects of a behaviour graph -> (clip generator name, animation file as written).
void behavior_clip_generators(const HkxPack &pk, std::vector<std::pair<std::string, std::string>> &out);

// Per-animation behaviour data resolved for one project.
struct AnimBehaviorData {
    std::string clip_name;   // clip generator chosen (first non-mirrored one with motion, else first)
    int clip_id = -1;
    const AdMotion *motion = nullptr;
    std::vector<AdTrigger> triggers;
    u32 clip_generators = 0; // how many clip generators reference this file
};

// Builds anim path (normalised, "meshes/...hkx") -> data for `project_name` whose files live under
// `project_dir` ("meshes/actors/character"). Returns false with *err on failure.
bool ad_resolve_project(const HkxBsa &bsa, const std::vector<AdProject> &projects, const std::string &project_name,
                        const std::string &project_dir, std::map<std::string, AnimBehaviorData> &out,
                        std::string *report, std::string *err);

}  // namespace oskanim
