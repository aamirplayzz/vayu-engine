#pragma once
#include "vayu/math/Quat.h"
#include "vayu/math/Vec4.h"

#include <utility>

namespace vayu {

/// 4x4 matrix, column-major (OpenGL layout): element (row r, column c) lives at m[c * 4 + r].
/// Vectors are column vectors, so transforms compose right-to-left: world = parent * local.
struct Mat4 {
    f32 m[16];

    constexpr Mat4() : m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1} {}

    static constexpr Mat4 identity() { return Mat4(); }

    f32& at(int row, int col) { return m[col * 4 + row]; }
    f32 at(int row, int col) const { return m[col * 4 + row]; }
    const f32* data() const { return m; }

    static Mat4 translation(Vec3 t) {
        Mat4 r;
        r.m[12] = t.x;
        r.m[13] = t.y;
        r.m[14] = t.z;
        return r;
    }

    static Mat4 scaling(Vec3 s) {
        Mat4 r;
        r.m[0] = s.x;
        r.m[5] = s.y;
        r.m[10] = s.z;
        return r;
    }

    static Mat4 rotation(const Quat& q) {
        const f32 xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
        const f32 xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
        const f32 wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
        Mat4 r;
        r.m[0] = 1.0f - 2.0f * (yy + zz);
        r.m[1] = 2.0f * (xy + wz);
        r.m[2] = 2.0f * (xz - wy);
        r.m[4] = 2.0f * (xy - wz);
        r.m[5] = 1.0f - 2.0f * (xx + zz);
        r.m[6] = 2.0f * (yz + wx);
        r.m[8] = 2.0f * (xz + wy);
        r.m[9] = 2.0f * (yz - wx);
        r.m[10] = 1.0f - 2.0f * (xx + yy);
        return r;
    }

    static Mat4 rotationZ(f32 rad) {
        const f32 c = std::cos(rad), s = std::sin(rad);
        Mat4 r;
        r.m[0] = c;
        r.m[1] = s;
        r.m[4] = -s;
        r.m[5] = c;
        return r;
    }

    /// translation * rotation * scale
    static Mat4 trs(Vec3 t, const Quat& rot, Vec3 s) {
        Mat4 r = rotation(rot);
        for (int i = 0; i < 3; ++i) {
            r.m[i] *= s.x;
            r.m[4 + i] *= s.y;
            r.m[8 + i] *= s.z;
        }
        r.m[12] = t.x;
        r.m[13] = t.y;
        r.m[14] = t.z;
        return r;
    }

    /// OpenGL-style orthographic projection (clip z in [-1, 1]).
    static Mat4 ortho(f32 left, f32 right, f32 bottom, f32 top, f32 nearZ, f32 farZ) {
        Mat4 r;
        r.m[0] = 2.0f / (right - left);
        r.m[5] = 2.0f / (top - bottom);
        r.m[10] = -2.0f / (farZ - nearZ);
        r.m[12] = -(right + left) / (right - left);
        r.m[13] = -(top + bottom) / (top - bottom);
        r.m[14] = -(farZ + nearZ) / (farZ - nearZ);
        return r;
    }

    /// OpenGL-style perspective projection (clip z in [-1, 1]); fovY in radians.
    static Mat4 perspective(f32 fovY, f32 aspect, f32 nearZ, f32 farZ) {
        const f32 f = 1.0f / std::tan(fovY * 0.5f);
        Mat4 r;
        r.m[0] = f / aspect;
        r.m[5] = f;
        r.m[10] = (farZ + nearZ) / (nearZ - farZ);
        r.m[11] = -1.0f;
        r.m[14] = (2.0f * farZ * nearZ) / (nearZ - farZ);
        r.m[15] = 0.0f;
        return r;
    }

    /// Right-handed view matrix looking from `eye` towards `target`.
    static Mat4 lookAt(Vec3 eye, Vec3 target, Vec3 up) {
        const Vec3 f = (target - eye).normalized();
        const Vec3 s = cross(f, up).normalized();
        const Vec3 u = cross(s, f);
        Mat4 r;
        r.m[0] = s.x;
        r.m[4] = s.y;
        r.m[8] = s.z;
        r.m[1] = u.x;
        r.m[5] = u.y;
        r.m[9] = u.z;
        r.m[2] = -f.x;
        r.m[6] = -f.y;
        r.m[10] = -f.z;
        r.m[12] = -dot(s, eye);
        r.m[13] = -dot(u, eye);
        r.m[14] = dot(f, eye);
        return r;
    }

    Mat4 operator*(const Mat4& o) const {
        Mat4 r;
        for (int c = 0; c < 4; ++c) {
            for (int row = 0; row < 4; ++row) {
                f32 sum = 0.0f;
                for (int k = 0; k < 4; ++k) sum += m[k * 4 + row] * o.m[c * 4 + k];
                r.m[c * 4 + row] = sum;
            }
        }
        return r;
    }

    Vec4 operator*(Vec4 v) const {
        return {m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w,
                m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w,
                m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w,
                m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w};
    }

    /// Affine transform of a point (the bottom row is ignored).
    Vec3 transformPoint(Vec3 p) const {
        return {m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
                m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
                m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]};
    }

    /// Transform of a direction (translation is ignored).
    Vec3 transformDirection(Vec3 d) const {
        return {m[0] * d.x + m[4] * d.y + m[8] * d.z,
                m[1] * d.x + m[5] * d.y + m[9] * d.z,
                m[2] * d.x + m[6] * d.y + m[10] * d.z};
    }

    Vec3 translationPart() const { return {m[12], m[13], m[14]}; }

    Mat4 transposed() const {
        Mat4 r;
        for (int c = 0; c < 4; ++c) {
            for (int row = 0; row < 4; ++row) r.m[c * 4 + row] = m[row * 4 + c];
        }
        return r;
    }

    /// General 4x4 inverse (Gauss-Jordan with partial pivoting). Returns false if singular.
    bool inverse(Mat4& out) const {
        f32 a[4][8];
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                a[r][c] = m[c * 4 + r];
                a[r][4 + c] = (r == c) ? 1.0f : 0.0f;
            }
        }
        for (int col = 0; col < 4; ++col) {
            int pivot = col;
            f32 best = std::fabs(a[col][col]);
            for (int r = col + 1; r < 4; ++r) {
                if (std::fabs(a[r][col]) > best) {
                    best = std::fabs(a[r][col]);
                    pivot = r;
                }
            }
            if (best < 1e-12f) return false;
            if (pivot != col) {
                for (int c = 0; c < 8; ++c) std::swap(a[pivot][c], a[col][c]);
            }
            const f32 invPivot = 1.0f / a[col][col];
            for (int c = 0; c < 8; ++c) a[col][c] *= invPivot;
            for (int r = 0; r < 4; ++r) {
                if (r == col) continue;
                const f32 factor = a[r][col];
                if (factor == 0.0f) continue;
                for (int c = 0; c < 8; ++c) a[r][c] -= factor * a[col][c];
            }
        }
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) out.m[c * 4 + r] = a[r][4 + c];
        }
        return true;
    }

    /// Inverse, or identity if the matrix is singular.
    Mat4 inversed() const {
        Mat4 r;
        return inverse(r) ? r : Mat4();
    }
};

}  // namespace vayu
