// Papyrus .pex -> OSK runtime image compiler (docs/script/script_format.h). Owner: S.
//
//   script::Compiler c;
//   c.add(pex_file);                  // every script of the set (base types too: Form, ObjectReference...)
//   c.compile();                      // resolves hierarchy, natives, operands, jumps
//   c.index_payload(), c.class_payloads()   -> bytes for scripts.osk
//   c.names() / c.intern()            shared with the VMAD binding converter (script_vmad.h)
#pragma once

#include "pex.h"

#include <osk/script.h>

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace script {

// Little helper to build aligned, offset-based payloads.
struct Blob {
    std::vector<u8> b;
    u32 size() const { return (u32)b.size(); }
    void align(u32 a = 4) { while (b.size() % a) b.push_back(0); }
    u32 put(const void *p, size_t n) {
        u32 at = size();
        b.insert(b.end(), (const u8 *)p, (const u8 *)p + n);
        return at;
    }
    template <class T> u32 put(const T &v) { return put(&v, sizeof v); }
    template <class T> u32 put_vec(const std::vector<T> &v) {
        align();
        u32 at = size();
        if (!v.empty()) put(v.data(), v.size() * sizeof(T));
        return at;
    }
    u32 put_str(const std::string &s) { u32 at = put(s.data(), s.size()); b.push_back(0); return at; }
    template <class T> T *at(u32 off) { return (T *)(b.data() + off); }
};

struct NameTable {
    std::vector<std::string> names{""};
    std::unordered_map<std::string, u32> ids{{"", 0}};
    u32 intern(const std::string &s);           // case-folded
    u32 find(const std::string &s) const;       // OSK_SCR_NONE if absent
};

struct ClassInfo {
    std::string name;  // original case
    std::string lname;
    u32 name_id = 0, parent_id = 0;
    std::string parent_lname;
    const pex::File *file = nullptr;
    const pex::Object *obj = nullptr;
    ClassInfo *parent = nullptr;
    int var_base = -1;
    u32 flags = 0;
    std::vector<u8> payload;
    bool failed = false;
    std::string error;
};

struct NativeInfo {
    u32 class_name, func_name;
    u16 flags;
    u8 params, ret;
    u32 refs = 0;
    std::string label;  // "ObjectReference.Enable"
};

struct Stats {
    size_t classes = 0, failed = 0, functions = 0, native_decls = 0, instructions = 0, code_words = 0;
    size_t calls_native = 0, calls_dynamic = 0, calls_static_script = 0, calls_parent = 0;
    size_t unknown_receiver_type = 0, unresolved_dynamic = 0, missing_parent = 0;
    size_t propget = 0, propset = 0, latent_calls = 0;
    std::map<u8, size_t> opcode_counts;
    std::map<std::string, size_t> dynamic_names;  // callmethod targets that stay dynamic (lname)
};

class Compiler {
public:
    void add(std::unique_ptr<pex::File> f);
    bool compile(std::string *err = nullptr);

    std::vector<u8> index_payload() const;
    const std::vector<ClassInfo *> &classes() const { return order_; }
    const std::vector<NativeInfo> &natives() const { return natives_; }
    NameTable &names() { return names_; }
    const Stats &stats() const { return stats_; }
    ClassInfo *find_class(const std::string &lname) const;

private:
    bool compile_class(ClassInfo &c);
    int compute_var_base(ClassInfo &c, int depth);
    // Converter-time method resolution in a static class chain (default state only).
    // Returns native id (>= 0), -1 = script function found (dynamic), -2 = not found.
    int resolve_method(const ClassInfo *c, u32 name_id, bool want_global) const;

    std::vector<std::unique_ptr<pex::File>> files_;
    std::vector<std::unique_ptr<ClassInfo>> owned_;
    std::unordered_map<std::string, ClassInfo *> by_name_;
    std::vector<ClassInfo *> order_;
    NameTable names_;
    std::vector<NativeInfo> natives_;
    std::map<std::pair<u32, u32>, u32> native_ids_;
    // (class_name_id << 32) | func_name_id: methods overridden in a non-default state or by any subclass
    std::unordered_set<u64> overridden_methods_;
    Stats stats_;
};

}  // namespace script
