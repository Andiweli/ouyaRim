// Reference transform math for Skyrim REFR placement. Owner: B2.
//
// Convention (verified, see tests/oskc_world_test.cpp and the converter report's "euler check"):
//   REFR DATA = pos[3], rot[3] (radians, about world X, Y, Z). Gamebryo/Creation Engine rotation matrices
//   are "clockwise" (MakeXRotation(a) == standard Rx(-a)), and NiMatrix3::FromEulerAnglesXYZ composes
//   X * Y * Z. With column vectors (D-006) the object->world rotation is therefore
//
//       R = Rx(-rx) * Ry(-ry) * Rz(-rz)          (standard right-handed Rk(a) = counter-clockwise by a)
//       world = [ s*R | pos ]                     (3x4 row-major, acting on column vectors)
//
//   i.e. the object is rotated about Z first, then Y, then X, each clockwise when looking down the axis.
//   Same as OpenMW's makeOsgQuat (osg::Quat(rz,-Z) * Quat(ry,-Y) * Quat(rx,-X), OSG applies left first)
//   and OpenSKY's ref_transform (fitted to tilted road pieces).
//   Closed form with cX = cos(rx), sX = sin(rx), etc.:
//     R = | cY*cZ             cY*sZ            -sY    |
//         | sX*sY*cZ - cX*sZ  sX*sY*sZ + cX*cZ  sX*cY |
//         | cX*sY*cZ + sX*sZ  cX*sY*sZ - sX*cZ  cX*cY |
#pragma once

#include <osk/types.h>

#include <cmath>

namespace osk {
namespace world {

inline void skyrim_ref_matrix(const f32 pos[3], const f32 rot[3], f32 scale, f32 out[12]) {
    const double cx = std::cos((double)rot[0]), sx = std::sin((double)rot[0]);
    const double cy = std::cos((double)rot[1]), sy = std::sin((double)rot[1]);
    const double cz = std::cos((double)rot[2]), sz = std::sin((double)rot[2]);
    const double r[3][3] = {
        {cy * cz, cy * sz, -sy},
        {sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy},
        {cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy},
    };
    for (int i = 0; i < 3; i++) {
        out[i * 4 + 0] = (f32)(r[i][0] * scale);
        out[i * 4 + 1] = (f32)(r[i][1] * scale);
        out[i * 4 + 2] = (f32)(r[i][2] * scale);
        out[i * 4 + 3] = pos[i];
    }
}

// Alternative order (R = Rz(-rz) Ry(-ry) Rx(-rx)); used only by the validation "euler check".
inline void skyrim_ref_matrix_zyx_alt(const f32 rot[3], f32 out[9]) {
    auto mul = [](const double a[9], const double b[9], double o[9]) {
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++) o[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
    };
    double x = -rot[0], y = -rot[1], z = -rot[2];
    double Rx[9] = {1, 0, 0, 0, std::cos(x), -std::sin(x), 0, std::sin(x), std::cos(x)};
    double Ry[9] = {std::cos(y), 0, std::sin(y), 0, 1, 0, -std::sin(y), 0, std::cos(y)};
    double Rz[9] = {std::cos(z), -std::sin(z), 0, std::sin(z), std::cos(z), 0, 0, 0, 1};
    double t[9], m[9];
    mul(Rz, Ry, t);
    mul(t, Rx, m);
    for (int i = 0; i < 9; i++) out[i] = (f32)m[i];
}

inline void xform_point(const f32 m[12], const f32 p[3], f32 o[3]) {
    for (int i = 0; i < 3; i++) o[i] = m[i * 4] * p[0] + m[i * 4 + 1] * p[1] + m[i * 4 + 2] * p[2] + m[i * 4 + 3];
}

inline int grid_of(f32 v) { return (int)std::floor(v / OSK_CELL_SIZE); }

}  // namespace world
}  // namespace osk
