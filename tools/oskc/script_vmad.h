// ESM VMAD (script attachments) -> OskScrBindHeader payload (docs/script/script_format.h). Owner: S.
//
// VMAD layout (Skyrim, little-endian, wstring = u16 length + bytes):
//   s16 version (5), s16 obj_format (1: u32 form, s16 alias, u16 0 | 2: u16 0, s16 alias, u32 form), u16 nscripts,
//   script { wstring name, u8 status (v>=4), u16 nprops, prop { wstring name, u8 type, u8 status (v>=4), value } }
//   value types: 1 object, 2 wstring, 3 s32, 4 f32, 5 u8 bool, 11..15 arrays (u32 count + elements)
//   then record-specific fragment data:
//   INFO: u8 ?, u8 flags (1 begin, 2 end), wstring file, per set flag { u8 ?, wstring script, wstring fragment }
//   PACK: u8 ?, u8 flags (1 begin, 2 end, 4 change), wstring file, per set flag { u8 ?, wstring, wstring }
//   PERK: u8 ?, wstring file, u16 n, { u16 index, u16 ?, u8 ?, wstring, wstring }
//   QUST: u8 ?, u16 nfrag, wstring file, { u16 stage, u16 ?, s32 log, u8 ?, wstring, wstring },
//         u16 naliases, { object (alias id), s16 version, s16 obj_format, u16 nscripts, script[] }
//   SCEN: u8 ?, u8 flags, wstring file, begin/end per flag, u16 nphase, { u8 flags, u32 phase, u8 ?, wstring, wstring }
#pragma once

#include "esm_reader.h"
#include "script_compile.h"

#include <map>
#include <string>
#include <vector>

namespace script {

struct VmadStats {
    std::map<std::string, size_t> records_with_vmad;  // by record type
    std::map<std::string, size_t> parse_failures;     // by record type
    std::map<std::string, size_t> trailing_bytes;     // parsed but bytes left over (format doubt), by type
    size_t scripts_attached = 0, properties = 0, fragments = 0, alias_scripts = 0, scripts_removed = 0;
    size_t missing_class_refs = 0;
    std::map<std::string, size_t> missing_classes;    // script name -> count
    std::string first_error;
};

// Builds the bindings payload from all winning records of `lo` that carry VMAD. Interns names into `c.names()`.
std::vector<u8> build_bindings(const osk::esm::LoadOrder &lo, Compiler &c, VmadStats &st);

}  // namespace script
