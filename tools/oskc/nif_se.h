// Models of Skyrim Special Edition (NIF 20.2.0.7, user version 12, stream 100) turned into the 2011 game's kind (stream 83),
// byte for byte a file like the ones every reader here understands: BsaArchive::extract does it, so no converter sees the
// difference. What the later edition changed, and what becomes of it:
//   BSTriShape, BSDynamicTriShape   -> NiTriShape + NiTriShapeData (appended, so the other blocks keep their numbers)
//   BSSubIndexTriShape              -> BSSegmentedTriShape + NiTriShapeData
//   BSMeshLODTriShape               -> BSLODTriShape + NiTriShapeData
//   NiSkinPartition (holds the vertices of skinned shapes) -> the 2011 layout, weights and bones per partition
//   NiParticleSystem and its kin    -> the 2011 order of the same fields
// Everything else (nodes, shader properties, controllers, collision) has the same bytes in both.
#pragma once

#include <osk/types.h>

#include <string>
#include <vector>

namespace oska {

// Is this a model of the Special Edition?
bool nif_is_se(const u8 *data, size_t size);
// False with `err` when the file is damaged or of an unknown build; `out` is then unchanged.
bool nif_from_se(const std::vector<u8> &in, std::vector<u8> &out, std::string &err);

}  // namespace oska
