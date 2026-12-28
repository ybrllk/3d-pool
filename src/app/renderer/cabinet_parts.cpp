#include "app/renderer/cabinet_parts.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>

namespace snooker::renderer {

using V2 = Vector2;

void skin(MeshBuilder& mb, const std::vector<std::vector<Vector3>>& rows, const Surface& s, Vector3 way, float uScale, bool closed) {
    const int nr = static_cast<int>(rows.size()), nc = static_cast<int>(rows[0].size());
    const std::size_t mk = rows.size() / 2, mi = rows[0].size() / 2;
    const bool flip = Vector3DotProduct(Vector3CrossProduct(Vector3Subtract(rows[mk][mi + 1], rows[mk][mi - 1]),
                                                                 Vector3Subtract(rows[mk + 1 < rows.size() ? mk + 1 : mk][mi], rows[mk - 1][mi])), way) < 0.0f;
    const auto normal = [&](int k, int i) {
        const Vector3 du = Vector3Subtract(rows[k][i + 1 < nc ? i + 1 : closed ? 1 : i], rows[k][i > 0 ? i - 1 : closed ? nc - 2 : 0]);
        const Vector3 dv = Vector3Subtract(rows[std::min(k + 1, nr - 1)][i], rows[std::max(k - 1, 0)][i]);
        const Vector3 n = Vector3Normalize(Vector3CrossProduct(du, dv));
        return flip ? Vector3Negate(n) : n;
    };
    // Along and across in metres; across it folds back before the stitches of the picture
    std::vector<std::vector<Vector2>> uv(rows.size(), std::vector<Vector2>(rows[0].size()));
    for (int k = 0; k < nr; ++k)
        for (int i = 0; i < nc; ++i) {
            uv[k][i].x = i == 0 ? 0.0f : uv[k][i - 1].x + Vector3Distance(rows[nr - 1][i], rows[nr - 1][i - 1]);
            uv[k][i].y = k == 0 ? 0.0f : uv[k - 1][i].y + Vector3Distance(rows[k][i], rows[k - 1][i]);
        }
    const auto tex = [&](int k, int i) {
        const float v = uv[k][i].y * uScale / 0.55f, f = v - 2.0f * std::floor(v * 0.5f);
        return Vector2{uv[k][i].x * uScale, 0.55f * (f > 1.0f ? 2.0f - f : f)};
    };
    for (int k = 0; k + 1 < nr; ++k)
        for (int i = 0; i + 1 < nc; ++i) {
            const Vector3 a = rows[k][i], b = rows[k][i + 1], c = rows[k + 1][i + 1], d = rows[k + 1][i];
            const Vector3 na = normal(k, i), nb = normal(k, i + 1), nc2 = normal(k + 1, i + 1), nd = normal(k + 1, i);
            mb.triangle(a, b, c, na, nb, nc2, tex(k, i), tex(k, i + 1), tex(k + 1, i + 1), s);
            mb.triangle(a, c, d, na, nc2, nd, tex(k, i), tex(k + 1, i + 1), tex(k + 1, i), s);
        }
}

void moulding(MeshBuilder& mb, float halfX, float halfZ, float round, int segs, const std::vector<Vector2>& profile, const Surface& s) {
    const auto o = roundedOutline(halfX, halfZ, round, segs);
    const int n = static_cast<int>(o.size());
    const auto way = [&](std::size_t k) { // Out and up, square to the piece from k to k + 1
        const V2 d{profile[k + 1].x - profile[k].x, profile[k + 1].y - profile[k].y};
        const float l = std::max(1e-6f, std::hypot(d.x, d.y));
        return V2{-d.y / l, d.x / l};
    };
    float u = 0.0f;
    for (int i = 0; i < n; ++i) {
        const OutlinePoint &a = o[static_cast<std::size_t>(i)], &b = o[static_cast<std::size_t>((i + 1) % n)];
        const float u1 = u + std::hypot(a.at.x - b.at.x, a.at.z - b.at.z);
        for (std::size_t k = 0; k + 1 < profile.size(); ++k) {
            const V2 w = way(k);
            const auto soft = [&](std::size_t j, bool there) { // Rounded where the pieces nearly line up, else a crisp edge
                if (!there) return w;
                const V2 q = way(j);
                if (q.x * w.x + q.y * w.y < 0.6f) return w;
                const float l = std::hypot(q.x + w.x, q.y + w.y);
                return V2{(q.x + w.x) / l, (q.y + w.y) / l};
            };
            const V2 n0 = soft(k - 1, k > 0), n1 = soft(k + 1, k + 2 < profile.size());
            const auto at = [&](const OutlinePoint& q, Vector2 pr) { return Vector3{q.at.x + q.out.x * pr.x, pr.y, q.at.z + q.out.z * pr.x}; };
            const auto face = [&](const OutlinePoint& q, V2 m) { return Vector3{q.out.x * m.x, m.y, q.out.z * m.x}; };
            const float v0 = static_cast<float>(k) / static_cast<float>(profile.size() - 1), v1 = static_cast<float>(k + 1) / static_cast<float>(profile.size() - 1);
            mb.triangle(at(a, profile[k]), at(b, profile[k]), at(b, profile[k + 1]), face(a, n0), face(b, n0), face(b, n1), {u, v0}, {u1, v0}, {u1, v1}, s);
            mb.triangle(at(a, profile[k]), at(b, profile[k + 1]), at(a, profile[k + 1]), face(a, n0), face(b, n1), face(a, n1), {u, v0}, {u1, v1}, {u, v1}, s);
        }
        u = u1;
    }
}

} // namespace snooker::renderer
