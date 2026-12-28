// The triangles the placed marks lie on (osk/placed_marks.h), cut out of the converted models and the land.
#pragma once
#include <osk/placed_marks.h>

#include <functional>
#include <string>
#include <vector>

namespace oska {

// paks: meshes, cells and land. is_surface: whether a base form is one that marks are laid on. Fills the refs' center, vert_* and
// index_* and appends to vert and index; a ref under which nothing was found keeps index_count 0.
void mark_shapes(const std::vector<std::string> &paks, const std::function<bool(u32)> &is_surface, const std::vector<OskMarkType> &types,
                 std::vector<OskMarkRef> &refs, std::vector<OskMarkVert> &vert, std::vector<u16> &index);

}  // namespace oska
