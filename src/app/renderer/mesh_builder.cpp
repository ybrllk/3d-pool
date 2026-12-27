#include "app/renderer/mesh_builder.hpp"

#include "app/renderer/shared_corners.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <type_traits>

namespace snooker::renderer {

void MeshBuilder::clear() {
    positions_.clear();
    normals_.clear();
    uvs_.clear();
    uv2_.clear();
    colors_.clear();
}

void MeshBuilder::push(Vector3 p, Vector3 n, Vector2 uv, const Surface& s) {
    positions_.insert(positions_.end(), {p.x, p.y, p.z});
    normals_.insert(normals_.end(), {n.x, n.y, n.z});
    uvs_.insert(uvs_.end(), {uv.x, uv.y});
    uv2_.insert(uv2_.end(), {s.roughness, s.metallic});
    colors_.insert(colors_.end(), {s.albedo.r, s.albedo.g, s.albedo.b, s.albedo.a});
}

void MeshBuilder::triangle(Vector3 a, Vector3 b, Vector3 c, Vector3 na, Vector3 nb, Vector3 nc,
                           Vector2 ua, Vector2 ub, Vector2 uc, const Surface& s) {
    push(a, na, ua, s);
    push(b, nb, ub, s);
    push(c, nc, uc, s);
}

void MeshBuilder::triangleFlat(Vector3 a, Vector3 b, Vector3 c, const Surface& s) {
    const Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
    triangle(a, b, c, n, n, n, {0, 0}, {1, 0}, {1, 1}, s);
}

void MeshBuilder::quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, const Surface& s) {
    const Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
    triangle(a, b, c, n, n, n, {0, 0}, {1, 0}, {1, 1}, s);
    triangle(a, c, d, n, n, n, {0, 0}, {1, 1}, {0, 1}, s);
}

void MeshBuilder::quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector2 from, Vector2 to, const Surface& s) {
    const Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
    triangle(a, b, c, n, n, n, from, {to.x, from.y}, to, s);
    triangle(a, c, d, n, n, n, from, to, {from.x, to.y}, s);
}

void MeshBuilder::box(Vector3 c, Vector3 h, const Surface& s, float yawRad) {
    const float cs = std::cos(yawRad), sn = std::sin(yawRad);
    auto P = [&](float x, float y, float z) {
        const float lx = x * h.x, lz = z * h.z;
        return Vector3{c.x + lx * cs + lz * sn, c.y + y * h.y, c.z - lx * sn + lz * cs};
    };
    // +Y, -Y, +X, -X, +Z, -Z (counter-clockwise seen from outside)
    quad(P(-1, 1, 1), P(1, 1, 1), P(1, 1, -1), P(-1, 1, -1), s);
    quad(P(-1, -1, -1), P(1, -1, -1), P(1, -1, 1), P(-1, -1, 1), s);
    quad(P(1, -1, 1), P(1, -1, -1), P(1, 1, -1), P(1, 1, 1), s);
    quad(P(-1, -1, -1), P(-1, -1, 1), P(-1, 1, 1), P(-1, 1, -1), s);
    quad(P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1), s);
    quad(P(1, -1, -1), P(-1, -1, -1), P(-1, 1, -1), P(1, 1, -1), s);
}

void MeshBuilder::lathe(Vector3 center, const std::vector<Vector2>& profile, int segments,
                        const Surface& s, bool smooth, float angle0, float angle1, bool capEnds) {
    if (profile.size() < 2 || segments < 3) return;
    segments = corners(segments);
    const bool fullTurn = std::fabs(angle1 - angle0 - 2.0f * PI) < 1e-4f;
    auto ring = [&](float ang, Vector2 rp) {
        return Vector3{center.x + std::cos(ang) * rp.x, center.y + rp.y, center.z + std::sin(ang) * rp.x};
    };
    // Smooth normals: 2D profile normal (outward), rotated around the axis.
    auto profNormal = [&](std::size_t i) {
        const Vector2 a = profile[i == 0 ? 0 : i - 1];
        const Vector2 b = profile[i + 1 < profile.size() ? i + 1 : i];
        const Vector2 t = Vector2Normalize(Vector2Subtract(b, a));
        return Vector2{t.y, -t.x}; // (dr, dy) rotated: outward when the profile runs bottom -> top
    };
    for (int k = 0; k < segments; ++k) {
        const float a0 = angle0 + (angle1 - angle0) * static_cast<float>(k) / segments;
        const float a1 = angle0 + (angle1 - angle0) * static_cast<float>(k + 1) / segments;
        for (std::size_t i = 0; i + 1 < profile.size(); ++i) {
            const Vector3 p00 = ring(a0, profile[i]), p01 = ring(a0, profile[i + 1]);
            const Vector3 p10 = ring(a1, profile[i]), p11 = ring(a1, profile[i + 1]);
            const float v0 = static_cast<float>(i) / (profile.size() - 1);
            const float v1 = static_cast<float>(i + 1) / (profile.size() - 1);
            const float u0 = static_cast<float>(k) / segments, u1 = static_cast<float>(k + 1) / segments;
            if (smooth) {
                const Vector2 n0 = profNormal(i), n1 = profNormal(i + 1);
                auto N = [&](float ang, Vector2 pn) {
                    return Vector3Normalize(Vector3{std::cos(ang) * pn.x, pn.y, std::sin(ang) * pn.x});
                };
                // Winding: (p00, p01, p11) is counter-clockwise seen from outside for angle increasing
                triangle(p00, p01, p11, N(a0, n0), N(a0, n1), N(a1, n1), {u0, v0}, {u0, v1}, {u1, v1}, s);
                triangle(p00, p11, p10, N(a0, n0), N(a1, n1), N(a1, n0), {u0, v0}, {u1, v1}, {u1, v0}, s);
            } else {
                // Faceted: one normal per quad (diamond-cut look)
                const Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(p01, p00),
                                                                       Vector3Subtract(p11, p00)));
                const bool degenerate = Vector3Length(n) < 0.5f;
                const Vector3 nn = degenerate
                                       ? Vector3Normalize(Vector3CrossProduct(Vector3Subtract(p11, p00),
                                                                              Vector3Subtract(p10, p00)))
                                       : n;
                triangle(p00, p01, p11, nn, nn, nn, {u0, v0}, {u0, v1}, {u1, v1}, s);
                triangle(p00, p11, p10, nn, nn, nn, {u0, v0}, {u1, v1}, {u1, v0}, s);
            }
        }
    }
    if (capEnds && !fullTurn) {
        // Close the open sides of a partial revolution with flat fans to the axis.
        for (int side = 0; side < 2; ++side) {
            const float ang = side == 0 ? angle0 : angle1;
            for (std::size_t i = 0; i + 1 < profile.size(); ++i) {
                const Vector3 a = ring(ang, profile[i]);
                const Vector3 b = ring(ang, profile[i + 1]);
                const Vector3 ai{center.x, center.y + profile[i].y, center.z};
                const Vector3 bi{center.x, center.y + profile[i + 1].y, center.z};
                if (side == 0) quad(ai, a, b, bi, s);
                else quad(a, ai, bi, b, s);
            }
        }
    }
}

void MeshBuilder::tube(const std::vector<Vector3>& path, float radius, int sides, const Surface& s) {
    if (path.size() < 2) return;
    sides = corners(sides);
    std::vector<Vector3> prev;
    Vector3 up{0, 1, 0};
    for (std::size_t i = 0; i < path.size(); ++i) {
        const Vector3 dir = Vector3Normalize(
            i + 1 < path.size() ? Vector3Subtract(path[i + 1], path[i]) : Vector3Subtract(path[i], path[i - 1]));
        if (std::fabs(Vector3DotProduct(dir, up)) > 0.95f) up = {1, 0, 0};
        const Vector3 side = Vector3Normalize(Vector3CrossProduct(dir, up));
        const Vector3 up2 = Vector3CrossProduct(side, dir);
        std::vector<Vector3> cur(sides), nrm(sides);
        for (int k = 0; k < sides; ++k) {
            const float a = 2.0f * PI * k / sides;
            nrm[k] = Vector3Add(Vector3Scale(side, std::cos(a)), Vector3Scale(up2, std::sin(a)));
            cur[k] = Vector3Add(path[i], Vector3Scale(nrm[k], radius));
        }
        if (!prev.empty()) {
            for (int k = 0; k < sides; ++k) {
                const int k1 = (k + 1) % sides;
                const Vector3 n0 = Vector3Normalize(Vector3Subtract(prev[k], path[i - 1]));
                const Vector3 n1 = Vector3Normalize(Vector3Subtract(prev[k1], path[i - 1]));
                triangle(prev[k], cur[k], cur[k1], n0, nrm[k], nrm[k1], {0, 0}, {0, 1}, {1, 1}, s);
                triangle(prev[k], cur[k1], prev[k1], n0, nrm[k1], n1, {0, 0}, {1, 1}, {1, 0}, s);
            }
        }
        prev = cur;
    }
}

Mesh MeshBuilder::upload() const {
    Mesh m{};
    const std::size_t vc = vertexCount();
    if (vc == 0) return m;
    // Every number of a corner side by side, its colour as one
    constexpr std::size_t kWidth = 11;
    std::vector<float> corners(vc * kWidth);
    for (std::size_t i = 0; i < vc; ++i) {
        float* c = corners.data() + i * kWidth;
        std::copy_n(positions_.data() + i * 3, 3, c);
        std::copy_n(normals_.data() + i * 3, 3, c + 3);
        std::copy_n(uvs_.data() + i * 2, 2, c + 6);
        std::copy_n(uv2_.data() + i * 2, 2, c + 8);
        std::memcpy(c + 10, colors_.data() + i * 4, 4);
    }
    const SharedCorners shared = shareCorners(corners, kWidth);
    const std::size_t count = shared.places.empty() ? vc : shared.first.size();
    const auto pick = [&](const auto& from, std::size_t width) {
        using T = typename std::decay_t<decltype(from)>::value_type;
        auto* p = static_cast<T*>(MemAlloc(static_cast<unsigned int>(count * width * sizeof(T))));
        for (std::size_t i = 0; i < count; ++i) std::copy_n(from.data() + (shared.places.empty() ? i : shared.first[i]) * width, width, p + i * width);
        return p;
    };
    m.vertexCount = static_cast<int>(count);
    m.triangleCount = static_cast<int>(vc / 3);
    m.vertices = pick(positions_, 3);
    m.normals = pick(normals_, 3);
    m.texcoords = pick(uvs_, 2);
    m.texcoords2 = pick(uv2_, 2);
    m.colors = pick(colors_, 4);
    if (!shared.places.empty()) {
        m.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned int>(vc * sizeof(unsigned short))));
        std::copy(shared.places.begin(), shared.places.end(), m.indices);
    }
    UploadMesh(&m, false);
    return m;
}

} // namespace snooker::renderer
