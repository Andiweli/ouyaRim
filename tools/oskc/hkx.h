// Havok 2010.2.0 binary packfile reader (Skyrim LE: 32-bit little-endian layout; the 64-bit SE layout is
// handled by the same pointer-size-parameterised field offsets) and the animation objects osk-anim needs:
//   hkRootLevelContainer -> hkaAnimationContainer -> hkaSkeleton / hkaSplineCompressedAnimation /
//   hkaAnimationBinding, plus annotation tracks (animation events).
// Independent implementation from public format knowledge; see docs/anim/README.md.
#pragma once

#include <osk/types.h>

#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace oskanim {

// ---- packfile -------------------------------------------------------------------------------
struct HkxSection {
    std::string tag;
    u32 start = 0;  // absolute file offset of section data
    u32 local = 0, global = 0, virt = 0, exports = 0, imports = 0, end = 0;  // relative to start
};

class HkxPack {
public:
    // Parses header, sections and fixups. `data` is kept (copied in).
    bool parse(std::vector<u8> data, std::string *err);

    u32 ptr_size() const { return ptr_; }
    const std::string &contents_version() const { return version_; }
    const std::vector<HkxSection> &sections() const { return sections_; }
    const std::map<u32, std::string> &objects() const { return objects_; }  // abs offset -> class
    u32 root() const { return root_; }                                        // abs offset of contents
    std::vector<u32> of_class(const std::string &cls) const;
    const char *class_of(u32 obj) const;

    // Field access at absolute offsets (bounds-checked: return 0 / empty when out of range).
    u32 u32_at(u32 off) const;
    s32 s32_at(u32 off) const { return (s32)u32_at(off); }
    u16 u16_at(u32 off) const;
    u8 u8_at(u32 off) const;
    f32 f32_at(u32 off) const;
    // hkArray field at `off`: data pointer (via local fixup) + size. Returns false if size>0 but no fixup.
    bool array(u32 off, u32 &dst, u32 &count) const;
    // Pointer field (global fixup) -> absolute object offset, or 0.
    u32 ptr(u32 off) const;
    // hkStringPtr / char* field (local fixup) -> string ("" when null).
    std::string str(u32 off) const;
    const std::vector<u8> &data() const { return data_; }
    // Strings referenced (local fixup -> NUL-terminated char data) by fields in [begin, end).
    std::vector<std::pair<u32, std::string>> strings_in(u32 begin, u32 end) const;
    // End of the object starting at `obj` (start of the next object, or the data section's fixup tables).
    u32 object_end(u32 obj) const;
    bool in_range(u32 off, u32 n) const { return (u64)off + n <= data_.size(); }

    // Layout helpers (pointer-size dependent).
    u32 arr_size() const { return ptr_ + 8; }  // hkArray: ptr, int size, int capacityAndFlags
    u32 refobj_size() const { return ptr_ * 2; }  // hkReferencedObject: vtable, memSizeAndFlags, refCount; filled up to a pointer's size

private:
    std::vector<u8> data_;
    u32 ptr_ = 4;
    std::string version_;
    std::vector<HkxSection> sections_;
    std::unordered_map<u32, u32> local_, global_;
    std::map<u32, std::string> objects_;
    u32 root_ = 0;
};

// ---- objects ------------------------------------------------------------------------------
struct HkxQs {
    f32 t[3] = {0, 0, 0};
    f32 q[4] = {0, 0, 0, 1};  // x y z w
    f32 s[3] = {1, 1, 1};
};

struct HkxSkeleton {
    std::string name;
    std::vector<std::string> bones;
    std::vector<s16> parents;
    std::vector<HkxQs> ref_pose;
    std::vector<std::string> float_slots;  // "hkVis:<node>": whether that node is seen
    std::vector<f32> ref_floats;           // their values at rest; empty = all 0
};

struct HkxAnnotation {
    f32 time;
    std::string text;
};

// Decoded spline curve for one channel group (position / rotation / scale) of one track in one block.
struct HkxCurve {
    int degree = 0;          // 0 = constant
    std::vector<f32> knots;  // in block-local frames
    std::vector<double> cps; // (n_cp x dims) control points
    int dims = 3;
};

struct HkxTrackBlock {
    HkxCurve pos, rot, scl;
    u8 quant = 0, pos_mask = 0, rot_mask = 0, scl_mask = 0;
};

struct HkxSplineAnim {
    f32 duration = 0;
    u32 num_tracks = 0, num_float_tracks = 0;
    u32 num_frames = 0, num_blocks = 0, max_frames_per_block = 0;
    f32 block_duration = 0, frame_duration = 0;
    std::vector<std::vector<HkxTrackBlock>> blocks;  // [block][track]
    std::vector<std::vector<HkxCurve>> floats;       // [block][float track], one number each; empty = none, or not readable
    std::vector<std::vector<HkxAnnotation>> annotation_tracks;
    std::vector<std::string> annotation_track_names;
    u32 rot_quant_hist[6] = {0};  // histogram of rotation quantisation types (diagnostics)
    u32 pos_quant_hist[2] = {0};
    u32 rot_cp_flips = 0;         // adjacent rotation control points in opposite hemispheres (fixed on load)

    // Evaluates track `tr` at animation time `time` (seconds, clamped to [0, duration]).
    void eval(u32 tr, double time, double t[3], double q[4], double s[3]) const;
    // The same for float track `tr` (0 when `floats` is empty).
    double eval_float(u32 tr, double time) const;

private:
    u32 block_at(double time, double &u) const;
};

struct HkxBinding {
    std::string skeleton_name;
    std::vector<s16> track_to_bone;  // empty = identity
    std::vector<s16> float_to_slot;  // empty = identity
    int blend_hint = 0;              // 0 normal, 1 additive (hkaAnimationBinding::BlendHint)
};

// Reads every hkaSkeleton in the pack.
bool hkx_read_skeletons(const HkxPack &pk, std::vector<HkxSkeleton> &out, std::string *err);
// Reads the first animation (must be hkaSplineCompressedAnimation) + its binding.
bool hkx_read_animation(const HkxPack &pk, HkxSplineAnim &anim, HkxBinding &bind, std::string *err);

// Quaternion decoders (exposed for tests). out = x y z w.
void hkx_quat_polar32(const u8 *b, double out[4]);
void hkx_quat_threecomp40(const u8 *b, double out[4]);
void hkx_quat_threecomp48(const u8 *b, double out[4]);
// THREECOMP24 (3 bytes) and STRAIGHT16 (2 bytes): the smallest-three layout of the THREECOMP40 codec at lower
// precision, little-endian bit field v:
//   THREECOMP24: components 3 x 7 bits (bits 0..20, unsigned, centre 63), largest-component index bits 21..22, sign 23
//   STRAIGHT16:  components 3 x 4 bits (bits 0..11, centre 7), index bits 12..13, sign bit 14 (bit 15 unused)
// Each component c maps to (c - centre) * (1/sqrt2) / centre; the largest one is sqrt(1 - sum of squares).
// Skyrim LE's exporter does not use them (the anim report counts tracks per quantisation); these decoders keep such
// tracks instead of dropping the rotation channel.
void hkx_quat_threecomp24(const u8 *b, double out[4]);
void hkx_quat_straight16(const u8 *b, double out[4]);
// Encoders for the same layouts (tests / tools).
void hkx_quat_encode_threecomp24(const double q[4], u8 out[3]);
void hkx_quat_encode_straight16(const double q[4], u8 out[2]);

}  // namespace oskanim
