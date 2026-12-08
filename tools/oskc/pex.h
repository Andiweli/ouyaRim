// Papyrus .pex reader (Skyrim LE: big-endian, magic 0xFA57C0DE, version 3.x, game id 1). Owner: S.
//
// Layout (all integers big-endian, "wstring" = u16 length + bytes, string refs = u16 index into the table):
//   header   u32 magic, u8 major, u8 minor, u16 game_id, u64 compile_time, wstring source, user, machine
//   strings  u16 count, wstring[count]
//   debug    u8 has_debug; if set: u64 mod_time, u16 count, { u16 object, u16 state, u16 function, u8 kind,
//            u16 n, u16 line[n] }
//   uflags   u16 count, { u16 name, u8 bit_index }
//   objects  u16 count, { u16 name, u32 size (incl. itself), u16 parent, u16 doc, u32 uflags, u16 auto_state,
//            vars { u16 name, u16 type, u32 uflags, Value init },
//            props { u16 name, u16 type, u16 doc, u32 uflags, u8 flags(1 read,2 write,4 auto),
//                    flags&4 ? u16 auto_var : (flags&1 ? Function get) (flags&2 ? Function set) },
//            states { u16 name, u16 n, { u16 fname, Function } } }
//   Function u16 return_type, u16 doc, u32 uflags, u8 flags (1 global, 2 native), u16 nparams {name,type},
//            u16 nlocals {name,type}, u16 ninstr, Instruction[]
//   Instruction u8 opcode, fixed Value args, and for call opcodes an Integer Value count + that many Values.
//   Value    u8 type: 0 none, 1 identifier(u16), 2 string(u16), 3 int(s32), 4 float(f32), 5 bool(u8)
#pragma once

#include <osk/types.h>

#include <string>
#include <vector>

namespace pex {

enum ValueType : u8 { V_NONE = 0, V_IDENT = 1, V_STRING = 2, V_INT = 3, V_FLOAT = 4, V_BOOL = 5 };

struct Value {
    u8 type = V_NONE;
    u16 str = 0;  // V_IDENT / V_STRING: string table index
    s32 i = 0;    // V_INT, V_BOOL
    f32 f = 0;    // V_FLOAT
};

enum Op : u8 {
    OP_NOP = 0x00, OP_IADD, OP_FADD, OP_ISUB, OP_FSUB, OP_IMUL, OP_FMUL, OP_IDIV, OP_FDIV, OP_IMOD,
    OP_NOT = 0x0A, OP_INEG, OP_FNEG, OP_ASSIGN, OP_CAST, OP_CMP_EQ, OP_CMP_LT, OP_CMP_LE, OP_CMP_GT, OP_CMP_GE,
    OP_JMP = 0x14, OP_JMPT, OP_JMPF, OP_CALLMETHOD, OP_CALLPARENT, OP_CALLSTATIC, OP_RETURN, OP_STRCAT,
    OP_PROPGET = 0x1C, OP_PROPSET, OP_ARRAY_CREATE, OP_ARRAY_LENGTH, OP_ARRAY_GETELEMENT, OP_ARRAY_SETELEMENT,
    OP_ARRAY_FINDELEMENT = 0x22, OP_ARRAY_RFINDELEMENT = 0x23,
    OP_COUNT = 0x24
};

// Fixed argument count per opcode; call opcodes additionally carry a variable argument list.
int op_fixed_args(u8 op);
bool op_has_varargs(u8 op);
const char *op_name(u8 op);

struct Instruction {
    u8 op = 0;
    std::vector<Value> args;     // fixed args
    std::vector<Value> varargs;  // call arguments (call opcodes only)
};

struct NameType {
    u16 name = 0, type = 0;
};

struct Function {
    u16 return_type = 0, doc = 0;
    u32 user_flags = 0;
    u8 flags = 0;  // 1 = global, 2 = native
    std::vector<NameType> params, locals;
    std::vector<Instruction> code;
    bool is_global() const { return flags & 1; }
    bool is_native() const { return flags & 2; }
};

struct NamedFunction {
    u16 name = 0;
    Function fn;
};

struct State {
    u16 name = 0;  // "" = default (empty) state
    std::vector<NamedFunction> functions;
};

struct Variable {
    u16 name = 0, type = 0;
    u32 user_flags = 0;
    Value init;
};

struct Property {
    u16 name = 0, type = 0, doc = 0;
    u32 user_flags = 0;
    u8 flags = 0;  // 1 read, 2 write, 4 auto
    u16 auto_var = 0;
    bool has_get = false, has_set = false;
    Function get, set;
    bool is_auto() const { return flags & 4; }
};

struct Object {
    u16 name = 0, parent = 0, doc = 0, auto_state = 0;
    u32 user_flags = 0;
    std::vector<Variable> vars;
    std::vector<Property> props;
    std::vector<State> states;
};

struct DebugFunction {
    u16 object = 0, state = 0, function = 0;
    u8 kind = 0;  // 0 normal, 1 getter, 2 setter
    std::vector<u16> lines;
};

struct File {
    u32 magic = 0;
    u8 major = 0, minor = 0;
    u16 game_id = 0;
    u64 compile_time = 0;
    std::string source, user, machine;
    std::vector<std::string> strings;
    bool has_debug = false;
    u64 debug_time = 0;
    std::vector<DebugFunction> debug;
    std::vector<std::pair<u16, u8>> user_flag_names;
    std::vector<Object> objects;

    const std::string &str(u16 i) const;  // "" if out of range
};

constexpr u32 PEX_MAGIC = 0xFA57C0DEu;

// Parses a whole .pex buffer. Returns false with a message on any structural error (bounds, bad opcode,
// bad value type, string index out of range, trailing object size mismatch).
bool parse(const u8 *data, size_t size, File &out, std::string *err);

// Case-insensitive helpers (Papyrus identifiers are case-insensitive).
std::string lower(const std::string &s);

}  // namespace pex
