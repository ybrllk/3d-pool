#include "app/renderer/table_mesh.hpp"

#include "app/branding.hpp"
#include "app/renderer/cut_sheet.hpp"
#include "app/renderer/tournament_cabinets.hpp"
#include "app/renderer/mesh_builder.hpp"
#include "app/renderer/procedural_textures.hpp"
#include "app/renderer/table_model_data.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <numeric>
#include <span>

namespace snooker::renderer {

namespace {

using V2 = Vector2; // (x, z) in plan view

V2 v2(const Vec2& p) { return {static_cast<float>(p.x), static_cast<float>(p.z)}; }
float angOf(V2 c, V2 p) { return std::atan2(p.y - c.y, p.x - c.x); }
float wrapPi(float a) {
    while (a > PI) a -= 2.0f * PI;
    while (a <= -PI) a += 2.0f * PI;
    return a;
}
float dist2(V2 a, V2 b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y); }
float cross2(V2 a, V2 b, V2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

// Surfaces (sRGB albedo, roughness, metallic)
const Surface kLiner{{34, 28, 24, 255}, 0.70f, 0.0f};
const Surface kHole{{26, 21, 17, 255}, 0.72f, 0.0f};
constexpr float kHoleLip = 0.0025f; // Cloth rolls this far over the slate edge into the hole
const Surface kPearl{{236, 232, 220, 255}, 0.22f, 0.0f};
const Surface kUnderside{{20, 14, 10, 255}, 0.80f, 0.0f};
// Inside the pocket cut the leather is in the rail's shadow: it darkens toward the slate, so
// the pocket reads as a hole and not as a lit cylinder standing in the rail.
Surface linerShade(float t) { // t = 0 at the leather lip, 1 at the slate
    const float k = 1.0f - std::pow(t, 0.6f);
    auto ch = [&](float hi, float lo) { return static_cast<unsigned char>(lo + (hi - lo) * k); };
    return {{ch(96.0f, 16.0f), ch(84.0f, 13.0f), ch(68.0f, 11.0f), 255}, 0.6f + 0.25f * t, 0.0f};
}
const Surface kPlate{{255, 255, 255, 255}, 0.30f, 1.0f};
const Surface kNet{{226, 218, 200, 255}, 0.85f, 0.0f};
const Surface kCloth{{255, 255, 255, 255}, 0.9f, 0.0f};
// X-frame cabinet
const Surface kRedLacquer{{232, 34, 36, 255}, 0.30f, 0.0f};
const Surface kStripe{{240, 238, 232, 255}, 0.35f, 0.0f};
const Surface kGraphite{{26, 26, 28, 255}, 0.40f, 0.2f};
const Surface kChrome{{236, 238, 242, 255}, 0.24f, 0.85f};
const Surface kWine{{118, 14, 26, 255}, 0.26f, 0.0f};
const Surface kBlackGloss{{14, 14, 16, 255}, 0.28f, 0.0f};

// Box with centre c, right-handed unit axes u, v (w = u x v) and half extents along each.
void orientedBox(MeshBuilder& mb, Vector3 c, Vector3 u, Vector3 v, Vector3 h, const Surface& s) {
    const Vector3 w = Vector3CrossProduct(u, v);
    const Vector3 U = Vector3Scale(u, h.x), V = Vector3Scale(v, h.y), W = Vector3Scale(w, h.z);
    auto face = [&](Vector3 n, Vector3 a, Vector3 b) {
        const Vector3 o = Vector3Add(c, n);
        auto p = [&](float sa, float sb) { return Vector3Add(o, Vector3Add(Vector3Scale(a, sa), Vector3Scale(b, sb))); };
        mb.quad(p(-1, -1), p(1, -1), p(1, 1), p(-1, 1), s);
    };
    face(U, V, W);
    face(Vector3Negate(U), W, V);
    face(V, W, U);
    face(Vector3Negate(V), U, W);
    face(W, U, V);
    face(Vector3Negate(W), V, U);
}

void quadUV(MeshBuilder& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector2 ua, Vector2 ub,
            Vector2 uc, Vector2 ud, const Surface& s) {
    const Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
    mb.triangle(a, b, c, n, n, n, ua, ub, uc, s);
    mb.triangle(a, c, d, n, n, n, ua, uc, ud, s);
}

// Four outward-facing vertical quads around a rectangle, optional UV tiling (metres per U).
void rectBand(MeshBuilder& mb, float hx, float hz, float y0, float y1, const Surface& s, float uPerMetre = 1.0f) {
    const Vector3 c[4] = {{-hx, 0, -hz}, {hx, 0, -hz}, {hx, 0, hz}, {-hx, 0, hz}};
    float u = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const Vector3 a = c[i], b = c[(i + 1) % 4];
        const float len = Vector3Distance(a, b) * uPerMetre;
        quadUV(mb, {a.x, y0, a.z}, {b.x, y0, b.z}, {b.x, y1, b.z}, {a.x, y1, a.z}, {u, 1}, {u + len, 1},
               {u + len, 0}, {u, 0}, s);
        u += len;
    }
}

// Horizontal rectangular ring between two rectangles at height y.
void rectRing(MeshBuilder& mb, float ohx, float ohz, float ihx, float ihz, float y, const Surface& s) {
    const V2 o[4] = {{-ohx, -ohz}, {ohx, -ohz}, {ohx, ohz}, {-ohx, ohz}};
    const V2 in[4] = {{-ihx, -ihz}, {ihx, -ihz}, {ihx, ihz}, {-ihx, ihz}};
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) % 4;
        mb.quad({o[i].x, y, o[i].y}, {o[j].x, y, o[j].y}, {in[j].x, y, in[j].y}, {in[i].x, y, in[i].y}, s);
    }
}

// Appends arc points from angle a0 sweeping `delta` (excluding the start point).
void appendArc(std::vector<V2>& out, std::vector<bool>& liner, V2 c, float r, float a0, float delta,
               int segs, bool isLiner) {
    for (int i = 1; i <= segs; ++i) {
        const float a = a0 + delta * static_cast<float>(i) / segs;
        out.push_back({c.x + r * std::cos(a), c.y + r * std::sin(a)});
        liner.push_back(isLiner);
    }
}

} // namespace

std::vector<int> triangulatePolygon(const std::vector<Vector2>& poly) {
    std::vector<int> out;
    const int n = static_cast<int>(poly.size());
    if (n < 3) return out;
    std::vector<int> idx(n);
    std::iota(idx.begin(), idx.end(), 0);
    double area = 0.0;
    for (int i = 0; i < n; ++i) {
        const V2 a = poly[i], b = poly[(i + 1) % n];
        area += static_cast<double>(a.x) * b.y - static_cast<double>(b.x) * a.y;
    }
    if (area < 0.0) std::reverse(idx.begin(), idx.end());

    auto inside = [&](V2 p, V2 a, V2 b, V2 c) {
        const float e = -1e-9f;
        return cross2(a, b, p) > e && cross2(b, c, p) > e && cross2(c, a, p) > e;
    };
    int guard = 0;
    while (idx.size() > 3 && guard++ < 100000) {
        const int m = static_cast<int>(idx.size());
        bool clipped = false;
        for (int i = 0; i < m; ++i) {
            const int ia = idx[(i + m - 1) % m], ib = idx[i], ic = idx[(i + 1) % m];
            const V2 a = poly[ia], b = poly[ib], c = poly[ic];
            if (cross2(a, b, c) <= 1e-12f) continue;
            bool ear = true;
            for (int k = 0; k < m && ear; ++k) {
                const int ip = idx[k];
                if (ip == ia || ip == ib || ip == ic) continue;
                const V2 p = poly[ip];
                if ((p.x == a.x && p.y == a.y) || (p.x == b.x && p.y == b.y) || (p.x == c.x && p.y == c.y)) continue;
                if (inside(p, a, b, c)) ear = false;
            }
            if (!ear) continue;
            out.insert(out.end(), {ia, ib, ic});
            idx.erase(idx.begin() + i);
            clipped = true;
            break;
        }
        if (!clipped) {
            // Drop a collinear/degenerate vertex; if none, the polygon is malformed.
            bool removed = false;
            for (int i = 0; i < m; ++i) {
                const V2 a = poly[idx[(i + m - 1) % m]], b = poly[idx[i]], c = poly[idx[(i + 1) % m]];
                if (std::fabs(cross2(a, b, c)) <= 1e-9f) {
                    idx.erase(idx.begin() + i);
                    removed = true;
                    break;
                }
            }
            if (!removed) break;
        }
    }
    if (idx.size() == 3) out.insert(out.end(), {idx[0], idx[1], idx[2]});
    return out;
}

void TableMesh::addBatch(Mesh mesh, ShadingModel model, Texture2D tex, float clearcoat, const PbrShader& shader) {
    if (mesh.vertexCount == 0) return;
    Batch b;
    b.mesh = mesh;
    b.material = shader.material();
    if (tex.id != 0) b.material.maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    b.model = model;
    b.clearcoat = clearcoat;
    b.loaded = true;
    batches_.push_back(b);
}

TableStyle cabinetFor(TableKind kind, TableStyle chinese) {
    switch (kind) {
        case TableKind::American: return TableStyle::American;
        case TableKind::Snooker: return TableStyle::FullSize;
        case TableKind::Chinese: break;
    }
    return chinese;
}

Vector4 TableMesh::railTopShade() const {
    if (style_ == TableStyle::American) return {0.006f, 0.0065f, 0.0075f, 0.0f};
    if (style_ == TableStyle::FullSize) return {0.078f, 0.0085f, 0.0085f, 1.0f}; // Polished mahogany
    if (style_ == TableStyle::XFrameRed) return {0.020f, 0.020f, 0.022f, 0.0f};  // Graphite
    return {0.150f, 0.0050f, 0.0070f, 1.0f};                                     // Cherry red
}

Vector4 TableMesh::railCaps() const {
    if (style_ == TableStyle::American) return {0.215f, 0.092f, 0.70f, cabinetShape(TableKind::American).round};
    if (style_ == TableStyle::XFrameRed) return {0.20f, 0.085f, 0.0f, 0.0f};
    return {0.0f, 0.0f, 0.0f, cabinetShape(style_ == TableStyle::FullSize ? TableKind::Snooker : TableKind::Chinese).round};
}

void TableMesh::init(const TableGeometry& geom, PbrShader& pbr, int quality, TableStyle style) {
    shutdown();
    style_ = style;
    const bool xf = style == TableStyle::XFrameRed, us = style == TableStyle::American, full = style == TableStyle::FullSize, cn = style == TableStyle::Tour;
    const TableSpec& spec = geom.spec();
    const float hw = static_cast<float>(spec.halfWidth());
    const float hl = static_cast<float>(spec.halfLength());
    const float ohx = static_cast<float>(spec.outerWidth * 0.5);
    const float ohz = static_cast<float>(spec.outerLength * 0.5);
    railTopY_ = static_cast<float>(spec.railTopY);
    floorY_ = railTopY_ - static_cast<float>(spec.totalHeight);
    const float top = railTopY_;
    const int arcSegs = quality >= 2 ? 14 : 8;
    const int backSegs = quality >= 2 ? 28 : 14;
    const int latheSegs = quality >= 2 ? 40 : 20;
    const CabinetShape shape = xf ? CabinetShape{} : cabinetShape(us ? TableKind::American : full ? TableKind::Snooker : TableKind::Chinese);
    const bool rounded = !xf;
    const CabinetSize size{ohx, ohz, top, floorY_, shape, quality};

    // ------------------------------------------------------------------ Contour
    contour_.clear();
    contourIsLiner_.clear();
    std::vector<int> order(6);
    std::iota(order.begin(), order.end(), 0);
    auto sortKey = [&](int p) {
        const V2 c = v2(geom.pockets()[p].mouthCenter);
        float a = std::atan2(c.y, c.x) + PI * 0.5f; // start from -Z, counter-clockwise
        while (a < 0.0f) a += 2.0f * PI;
        return a;
    };
    std::sort(order.begin(), order.end(), [&](int a, int b) { return sortKey(a) < sortKey(b); });

    auto railTangentPoint = [&](const CushionKnuckle& k) {
        V2 best{};
        float bestD = 1e9f;
        for (const auto& r : geom.rails()) {
            for (V2 e : {v2(r.a), v2(r.b)}) {
                const float d = std::fabs(std::sqrt(dist2(e, v2(k.center))) - static_cast<float>(k.radius));
                if (d < bestD) {
                    bestD = d;
                    best = e;
                }
            }
        }
        return best;
    };
    auto throatFor = [&](int pocket, const CushionKnuckle& k) {
        const ThroatWall* best = nullptr;
        float bestD = 1e9f;
        for (const auto& t : geom.throatWalls()) {
            if (t.pocketIndex != pocket) continue;
            const float d = std::fabs(std::sqrt(dist2(v2(t.a), v2(k.center))) - static_cast<float>(k.radius));
            if (d < bestD) {
                bestD = d;
                best = &t;
            }
        }
        return best;
    };
    auto push = [&](V2 p, bool liner) {
        if (!contour_.empty() && dist2(contour_.back(), p) < 1e-12f) {
            contourIsLiner_.back() = contourIsLiner_.back() && liner;
            return;
        }
        contour_.push_back(p);
        contourIsLiner_.push_back(liner);
    };

    struct CutRange {
        int first = -1, last = -1; // Contour indices of the pocket cut (rail end to rail end)
        bool corner = false;
    };
    std::vector<CutRange> cuts;
    push({0.0f, -hl}, false);
    for (std::size_t oi = 0; oi < order.size(); ++oi) {
        const int p = order[oi];
        const PocketZone& pz = geom.pockets()[p];
        const CushionKnuckle* ks[2] = {nullptr, nullptr};
        int nk = 0;
        for (const auto& k : geom.knuckles())
            if (k.pocketIndex == p && nk < 2) ks[nk++] = &k;
        if (nk < 2) continue;
        // Incoming knuckle: tangent point nearest the current end of the contour.
        const V2 last = contour_.back();
        if (dist2(railTangentPoint(*ks[1]), last) < dist2(railTangentPoint(*ks[0]), last)) std::swap(ks[0], ks[1]);
        const CushionKnuckle& kin = *ks[0];
        const CushionKnuckle& kout = *ks[1];
        const ThroatWall* tin = throatFor(p, kin);
        const ThroatWall* tout = throatFor(p, kout);
        if (!tin || !tout) continue;

        // Rail endpoint -> knuckle arc -> throat -> back arc -> throat -> knuckle arc -> rail.
        const V2 ein = railTangentPoint(kin), eout = railTangentPoint(kout);
        const V2 kc = v2(kin.center);
        const float kr = static_cast<float>(kin.radius);
        push(ein, false);
        CutRange cut{};
        cut.first = static_cast<int>(contour_.size()) - 1;
        cut.corner = pz.isCorner;
        {
            const float a0 = angOf(kc, ein), a1 = angOf(kc, v2(tin->a));
            appendArc(contour_, contourIsLiner_, kc, kr, a0, wrapPi(a1 - a0), arcSegs, false);
        }
        push(v2(tin->b), true);
        {
            const auto& arc = geom.pocketBackArcs()[p];
            const V2 c = v2(arc.center);
            const float r = static_cast<float>(arc.radius);
            const float a0 = angOf(c, v2(tin->b)), a1 = angOf(c, v2(tout->b));
            const float d1 = wrapPi(a1 - a0);
            const float d2 = d1 > 0.0f ? d1 - 2.0f * PI : d1 + 2.0f * PI;
            const V2 outDir = v2(pz.outwardDir);
            auto score = [&](float d) {
                const float m = a0 + d * 0.5f;
                return std::cos(m) * outDir.x + std::sin(m) * outDir.y;
            };
            const float delta = score(d1) > score(d2) ? d1 : d2;
            appendArc(contour_, contourIsLiner_, c, r, a0, delta, backSegs, true);
        }
        push(v2(tout->b), true);
        push(v2(tout->a), false);
        {
            const V2 kc2 = v2(kout.center);
            const float a0 = angOf(kc2, v2(tout->a)), a1 = angOf(kc2, eout);
            appendArc(contour_, contourIsLiner_, kc2, static_cast<float>(kout.radius), a0, wrapPi(a1 - a0),
                      arcSegs, false);
        }
        push(eout, false);
        cut.last = static_cast<int>(contour_.size()) - 1;
        cuts.push_back(cut);
        // Midpoint of the end rails so the rail top can be split at x = 0.
        if (oi + 1 < order.size()) {
            const V2 next = v2(geom.pockets()[order[oi + 1]].mouthCenter);
            const V2 cur = v2(pz.mouthCenter);
            if (cur.x * next.x < 0.0f && cur.y * next.y > 0.0f) push({0.0f, cur.y > 0 ? hl : -hl}, false);
        }
    }
    if (!contour_.empty() && dist2(contour_.back(), contour_.front()) < 1e-12f) {
        contour_.pop_back();
        contourIsLiner_.pop_back();
    }
    const int nc = static_cast<int>(contour_.size());

    // Per-vertex outward normal (contour is counter-clockwise in x/z: outside is on the right).
    std::vector<V2> outward(nc);
    for (int i = 0; i < nc; ++i) {
        const V2 a = contour_[(i + nc - 1) % nc], b = contour_[i], c = contour_[(i + 1) % nc];
        V2 t1{b.x - a.x, b.y - a.y}, t2{c.x - b.x, c.y - b.y};
        const float l1 = std::hypot(t1.x, t1.y), l2 = std::hypot(t2.x, t2.y);
        V2 n1{t1.y / l1, -t1.x / l1}, n2{t2.y / l2, -t2.x / l2};
        V2 n{n1.x + n2.x, n1.y + n2.y};
        const float ln = std::hypot(n.x, n.y);
        outward[i] = ln > 1e-6f ? V2{n.x / ln, n.y / ln} : n2;
    }

    if (!xf && showsTableModel(quality))
        if (const auto model = tableModelFor(spec)) return initModel(*model, spec, pbr);

    // ------------------------------------------------------------------ Cloth (slate + cushions)
    MeshBuilder cloth;
    {
        const Vector3 up{0, 1, 0};
        // The flat slate, cut where the edge of each hole starts to curve
        std::vector<SheetHole> holes;
        for (const auto& pz : geom.pockets())
            holes.push_back({{static_cast<float>(pz.dropCenter.x), static_cast<float>(pz.dropCenter.z)},
                             static_cast<float>(pz.dropRadius + spec.pocketEdgeRadius)});
        for (const auto& t : roundSheet(cutSheet(ohx - shape.clothIn, ohz - shape.clothIn, holes, latheSegs), ohx - shape.clothIn, ohz - shape.clothIn, shape.round - shape.clothIn)) {
            const auto at = [](const SheetPoint& p) { return Vector3{p.x, 0.0f, p.z}; };
            cloth.triangle(at(t[0]), at(t[1]), at(t[2]), up, up, up, {}, {}, {}, kCloth);
        }
        // Cushion rubber face profile (offset along outward normal, height). The nose sits 2.4 mm
        // inside the collision line so a resting ball visibly touches it at nose height.
        const float noseIn = static_cast<float>(
            spec.ballRadius -
            std::sqrt(std::max(0.0, spec.ballRadius * spec.ballRadius -
                                        std::pow(spec.cushionHeight - spec.ballRadius, 2.0))));
        const V2 prof[4] = {{0.0f, top}, {-noseIn, static_cast<float>(spec.cushionHeight)}, {0.004f, 0.020f}, {0.010f, 0.0f}};
        for (int i = 0; i < nc; ++i) {
            const int j = (i + 1) % nc;
            if (contourIsLiner_[i] && contourIsLiner_[j]) continue;
            for (int k = 0; k < 3; ++k) {
                const V2 p0 = prof[k], p1 = prof[k + 1];
                V2 n2{p1.y - p0.y, -(p1.x - p0.x)};
                const float l = std::hypot(n2.x, n2.y);
                n2 = {n2.x / l, n2.y / l};
                if (n2.x > 0.0f) n2 = {-n2.x, -n2.y};
                auto P = [&](int ci, V2 pr) {
                    return Vector3{contour_[ci].x + outward[ci].x * pr.x, pr.y, contour_[ci].y + outward[ci].y * pr.x};
                };
                auto N = [&](int ci) {
                    return Vector3Normalize(Vector3{outward[ci].x * n2.x, n2.y, outward[ci].y * n2.x});
                };
                cloth.triangle(P(i, p0), P(j, p0), P(j, p1), N(i), N(j), N(j), {0, 0}, {1, 0}, {1, 1}, kCloth);
                cloth.triangle(P(i, p0), P(j, p1), P(i, p1), N(i), N(j), N(i), {0, 0}, {1, 1}, {0, 1}, kCloth);
            }
        }
    }
    // Cloth rolled over the rounded slate edge into each drop hole. The flat slate is cut where
    // the edge starts to curve (hole radius + edge radius); this quarter round
    // carries it down to the hole wall, the same curve a ball rolls over in the physics.
    const float edgeR = static_cast<float>(geom.spec().pocketEdgeRadius);
    for (const auto& pz : geom.pockets()) {
        const Vector3 c{static_cast<float>(pz.dropCenter.x), 0.0f, static_cast<float>(pz.dropCenter.z)};
        const float r = static_cast<float>(pz.dropRadius);
        std::vector<Vector2> prof;
        prof.push_back({r - kHoleLip * 0.4f, -0.0005f - edgeR - 0.004f});
        for (int k = 8; k >= 0; --k) {
            const float a = 0.5f * PI * static_cast<float>(k) / 8.0f;
            prof.push_back({r + edgeR - edgeR * std::sin(a), -0.0005f - edgeR * (1.0f - std::cos(a))});
        }
        prof.push_back({r + edgeR + 0.0004f, -0.0005f});
        cloth.lathe(c, prof, latheSegs, kCloth);
    }
    addBatch(cloth.upload(), ShadingModel::Cloth, Texture2D{}, 0.0f, pbr);

    // ------------------------------------------------------------------ Rail top (ring)
    MeshBuilder rail;
    {
        int midTop = -1;
        for (int i = 0; i < nc; ++i)
            if (std::fabs(contour_[i].x) < 1e-6f && contour_[i].y > 0.0f) midTop = i;
        if (midTop > 0) {
            std::vector<V2> right(contour_.begin(), contour_.begin() + midTop + 1);
            std::vector<V2> left(contour_.begin() + midTop, contour_.end());
            left.push_back(contour_.front());
            if (rounded) { // From one middle to the other, round two corners
                const float x = ohx - shape.roll, z = ohz - shape.roll;
                const auto o = roundedOutline(x, z, shape.round - shape.roll, size.segs());
                const auto corner = [&](std::vector<V2>& poly, int c) {
                    for (int i = size.segs(); i >= 0; --i) {
                        const SheetPoint q = o[static_cast<std::size_t>(c * (size.segs() + 1) + i)].at;
                        poly.push_back({q.x, q.z});
                    }
                };
                right.push_back({0.0f, z});
                corner(right, 2);
                corner(right, 1);
                right.push_back({0.0f, -z});
                left.push_back({0.0f, -z});
                corner(left, 0);
                corner(left, 3);
                left.push_back({0.0f, z});
            } else {
                right.insert(right.end(), {{0.0f, ohz}, {ohx, ohz}, {ohx, -ohz}, {0.0f, -ohz}});
                left.insert(left.end(), {{0.0f, -ohz}, {-ohx, -ohz}, {-ohx, ohz}, {0.0f, ohz}});
            }
            for (const auto* poly : {&right, &left}) {
                const auto tris = triangulatePolygon(*poly);
                const Vector3 up{0, 1, 0};
                for (std::size_t t = 0; t + 2 < tris.size(); t += 3) {
                    const V2 a = (*poly)[tris[t]], b = (*poly)[tris[t + 1]], c = (*poly)[tris[t + 2]];
                    rail.triangle({a.x, top, a.y}, {b.x, top, b.y}, {c.x, top, c.y}, up, up, up,
                                  {a.x, a.y}, {b.x, b.y}, {c.x, c.y}, kCloth);
                }
            }
        }
    }
    if (us) americanRailEdge(rail, size);
    if (full) snookerRailEdge(rail, size);
    if (cn) tourRailEdge(rail, size);
    addBatch(rail.upload(), ShadingModel::RailTop, Texture2D{}, 0.0f, pbr);

    // ------------------------------------------------------------------ Lacquered rail sides
    const float railBottom = -0.035f; // Of the square table
    MeshBuilder lacquer;
    if (xf) {
        rectBand(lacquer, ohx, ohz, railBottom, top, kRedLacquer);
        // White pinstripe under the rail top edge
        rectBand(lacquer, ohx + 0.0012f, ohz + 0.0012f, top - 0.0075f, top - 0.0045f, kStripe);
    }
    addBatch(lacquer.upload(), ShadingModel::Standard, Texture2D{}, 1.0f, pbr);

    // ------------------------------------------------------------------ Body
    // The X-frame cabinet has a shallow red apron: the ball baskets hang below it in view.
    const float apronTop = -0.045f, apronBottom = xf ? -0.150f : us ? kAmericanFoot : full ? kSnookerFoot : kTourFoot;
    const float apronOut = 0.004f;
    if (xf) {
        MeshBuilder apron;
        rectBand(apron, ohx + apronOut, ohz + apronOut, apronBottom, apronTop, kRedLacquer);
        rectBand(apron, ohx + apronOut + 0.0012f, ohz + apronOut + 0.0012f, apronBottom + 0.010f,
                 apronBottom + 0.014f, kStripe);
        rectBand(apron, ohx + apronOut + 0.0012f, ohz + apronOut + 0.0012f, apronTop - 0.010f, apronTop - 0.007f,
                 kStripe);
        addBatch(apron.upload(), ShadingModel::Standard, Texture2D{}, 1.0f, pbr);
    } else if (us) {
        MeshBuilder apron;
        americanBody(apron, size);
        addBatch(apron.upload(), ShadingModel::Standard, Texture2D{}, 0.3f, pbr);
    } else if (full) {
        MeshBuilder band, frame;
        snookerBand(band, size);
        addBatch(band.upload(), ShadingModel::Standard, Texture2D{}, 0.5f, pbr);
        snookerFrame(frame, size);
        addBatch(frame.upload(), ShadingModel::RailTop, Texture2D{}, 0.0f, pbr); // The wood of the rails
    } else {
        MeshBuilder body, panel;
        tourBody(body, size);
        addBatch(body.upload(), ShadingModel::Standard, Texture2D{}, 0.5f, pbr);
        tourPanel(panel, size);
        addBatch(panel.upload(), ShadingModel::Standard, Texture2D{}, 1.0f, pbr);
    }

    // ------------------------------------------------------------------ Trim, liners, legs, sights
    MeshBuilder misc;
    // Trim bands above and below the apron, with closing rings.
    if (xf) {
        rectBand(misc, ohx + 0.007f, ohz + 0.007f, apronTop, railBottom, kGraphite);
        rectRing(misc, ohx + 0.007f, ohz + 0.007f, ohx, ohz, railBottom, kGraphite);
        rectRing(misc, ohx + 0.007f, ohz + 0.007f, ohx, ohz, apronTop, kGraphite);
        rectBand(misc, ohx + 0.008f, ohz + 0.008f, apronBottom - 0.009f, apronBottom, kGraphite);
        rectRing(misc, ohx + 0.008f, ohz + 0.008f, ohx - 0.10f, ohz - 0.10f, apronBottom - 0.009f, kGraphite);
    }
    // Underside of the cabinet (hides the inside from low cameras)
    undersideY_ = apronBottom - 0.009f;
    MeshBuilder below;
    below.quad({-(ohx - 0.1f), undersideY_, -(ohz - 0.1f)}, {ohx - 0.1f, undersideY_, -(ohz - 0.1f)},
               {ohx - 0.1f, undersideY_, ohz - 0.1f}, {-(ohx - 0.1f), undersideY_, ohz - 0.1f}, kUnderside);
    addBatch(below.upload(), ShadingModel::Standard, Texture2D{}, 0.0f, pbr);
    batches_.back().underside = true;

    // Slate drop holes (the pocket back liners are leather, drawn with the rims)
    for (const auto& pz : geom.pockets()) {
        // Below the cloth-wrapped lip (drawn with the cloth): the slate edge and leather pocket
        const Vector3 c{static_cast<float>(pz.dropCenter.x), 0.0f, static_cast<float>(pz.dropCenter.z)};
        const float r = static_cast<float>(pz.dropRadius) - kHoleLip * 0.4f;
        misc.lathe(c, {{r, -0.060f}, {r, -0.0005f - static_cast<float>(geom.spec().pocketEdgeRadius) - 0.004f}},
                   latheSegs, kHole);
    }

    if (us) {
        americanLegs(misc, size);
    } else if (cn) {
        tourLegs(misc, size);
        snookerFittings(misc, size, geom);
    } else if (full) {
        snookerLegs(misc, size);
        snookerFittings(misc, size, geom);
    }

    // 18 mother-of-pearl diamond sights; a snooker table has none
    if (!full) {
        const float y = top + 0.0008f;
        const float railMid = 0.5f * (static_cast<float>(spec.halfWidth()) + 0.05f + ohx);
        const float endMid = 0.5f * (static_cast<float>(spec.halfLength()) + 0.05f + ohz);
        auto diamond = [&](float x, float z, bool alongZ) {
            const float a = us ? 0.015f : 0.012f, b = us ? 0.0075f : 0.0055f;
            const Vector3 p0 = alongZ ? Vector3{x, y, z - a} : Vector3{x - a, y, z};
            const Vector3 p1 = alongZ ? Vector3{x + b, y, z} : Vector3{x, y, z + b};
            const Vector3 p2 = alongZ ? Vector3{x, y, z + a} : Vector3{x + a, y, z};
            const Vector3 p3 = alongZ ? Vector3{x - b, y, z} : Vector3{x, y, z - b};
            misc.quad(p0, p3, p2, p1, kPearl);
        };
        const float stepZ = hl * 2.0f / 8.0f, stepX = hw * 2.0f / 4.0f;
        for (int k = 1; k <= 7; ++k) {
            if (k == 4) continue;
            const float z = -hl + stepZ * k;
            diamond(-railMid, z, true);
            diamond(railMid, z, true);
        }
        for (int k = 1; k <= 3; ++k) {
            const float x = -hw + stepX * k;
            diamond(x, -endMid, false);
            diamond(x, endMid, false);
        }
    }
    addBatch(misc.upload(), ShadingModel::Standard, Texture2D{}, 0.0f, pbr);

    // ------------------------------------------------------------------ X-frame base
    if (xf) {
        MeshBuilder base;
        const float under = apronBottom - 0.009f;
        const float fy = floorY_;
        const Vector3 X{1.0f, 0.0f, 0.0f};
        // Two crossing beams seen as an X from the long side, wide across the table
        auto beam = [&](Vector3 a, Vector3 b, float halfWidth, float halfThick, const Surface& s) {
            const Vector3 d = Vector3Subtract(b, a);
            const float len = Vector3Length(d);
            const Vector3 u = Vector3Scale(d, 1.0f / len);
            orientedBox(base, Vector3Scale(Vector3Add(a, b), 0.5f), u, X, {0.5f * len, halfWidth, halfThick}, s);
        };
        const float zTop = 0.98f, zFoot = 0.62f;
        beam({0.0f, under - 0.03f, -zTop}, {0.0f, fy + 0.07f, zFoot}, 0.30f, 0.075f, kWine);
        beam({0.0f, under - 0.03f, zTop}, {0.0f, fy + 0.07f, -zFoot}, 0.30f, 0.075f, kWine);
        // Black inner panels, slightly narrower and proud of the red
        beam({0.0f, under - 0.06f, -zTop + 0.05f}, {0.0f, fy + 0.10f, zFoot - 0.05f}, 0.22f, 0.082f, kBlackGloss);
        beam({0.0f, under - 0.06f, zTop - 0.05f}, {0.0f, fy + 0.10f, -zFoot + 0.05f}, 0.22f, 0.082f, kBlackGloss);
        // Top mounts under the cabinet, feet across the table and a low plinth
        for (float sz : {-1.0f, 1.0f}) {
            base.box({0.0f, under - 0.025f, sz * zTop}, {0.42f, 0.025f, 0.10f}, kBlackGloss);
            base.box({0.0f, fy + 0.035f, sz * zFoot}, {0.46f, 0.035f, 0.085f}, kBlackGloss);
            for (float sx : {-1.0f, 1.0f})
                base.box({sx * 0.44f, fy + 0.012f, sz * zFoot}, {0.045f, 0.012f, 0.06f}, kGraphite);
        }
        base.box({0.0f, fy + 0.014f, 0.0f}, {0.34f, 0.014f, 0.70f}, kWine);
        addBatch(base.upload(), ShadingModel::Standard, Texture2D{}, 1.0f, pbr);
    }

    // ------------------------------------------------------------------ Leather pocket rims
    // A leather band that follows the pocket cut from one cushion end to the other: it rolls
    // over the edge into the pocket, sits a few millimetres proud of the rail and feathers
    // into the rail top at the jaws.
    MeshBuilder hoods;
    {
        // (offset into the rail from the cut line, height above the rail top), lip to outer edge
        const std::vector<Vector2> prof = {{-0.0020f, -0.0120f}, {-0.0021f, -0.0050f}, {-0.0012f, 0.0012f},
                                           {0.0015f, 0.0040f},   {0.0060f, 0.0052f},   {0.70f, 0.0050f},
                                           {0.92f, 0.0032f},     {1.00f, 0.0004f}};
        auto bandPoint = [&](int ci, Vector2 pr, float width, float lift) {
            // Entries past 0.5 are fractions of the band width; the lip is in metres.
            const float off = pr.x > 0.5f ? pr.x * width : pr.x;
            const float y = top + (pr.y > 0.0f ? pr.y * lift : pr.y);
            float x = contour_[ci].x + outward[ci].x * off;
            float z = contour_[ci].y + outward[ci].y * off;
            x = std::clamp(x, -ohx, ohx);
            z = std::clamp(z, -ohz, ohz);
            return Vector3{x, y, z};
        };
        for (const CutRange& cut : cuts) {
            if (cut.first < 0 || cut.last <= cut.first) continue;
            // Start half-way round each knuckle: the cushion tips stay cloth, as on the table
            CutRange r = cut;
            r.first += arcSegs / 2;
            r.last -= arcSegs / 2;
            if (r.last - r.first < 4) r = cut;
            if (rounded) { // The cushions run into the pocket: only the back of the cut has a rim
                const auto onCloth = [&](V2 p) { return std::max(std::fabs(p.x) - hw, std::fabs(p.y) - hl) < 0.048f; };
                while (r.first < r.last && onCloth(contour_[r.first])) ++r.first;
                while (r.last > r.first && onCloth(contour_[r.last])) --r.last;
            }
            // Arc length along the cut for the taper and texture coordinates
            std::vector<float> len(static_cast<std::size_t>(r.last - r.first + 1), 0.0f);
            for (int i = r.first + 1; i <= r.last; ++i)
                len[static_cast<std::size_t>(i - r.first)] =
                    len[static_cast<std::size_t>(i - 1 - r.first)] + std::sqrt(dist2(contour_[i], contour_[i - 1]));
            const float total = std::max(1e-4f, len.back());
            // X-frame: a thin chrome lip; the casting plate itself is drawn by the rail-top shader.
            const float fullWidth = xf || us ? 0.020f : 0.012f;
            const float ramp = std::min(0.035f, total * 0.25f);
            auto taper = [&](int ci) {
                const float d = len[static_cast<std::size_t>(ci - r.first)];
                const float t = std::clamp(std::min(d, total - d) / ramp, 0.0f, 1.0f);
                return t * t * (3.0f - 2.0f * t);
            };
            for (int i = r.first; i < r.last; ++i) {
                const int j = i + 1;
                const float ti = taper(i), tj = taper(j);
                const float wi = 0.008f + (fullWidth - 0.008f) * ti, wj = 0.008f + (fullWidth - 0.008f) * tj;
                const float li = 0.15f + 0.85f * ti, lj = 0.15f + 0.85f * tj;
                const float ui = len[static_cast<std::size_t>(i - r.first)] * 18.0f;
                const float uj = len[static_cast<std::size_t>(j - r.first)] * 18.0f;
                for (std::size_t k = 0; k + 1 < prof.size(); ++k) {
                    const Vector3 a = bandPoint(i, prof[k], wi, li), b = bandPoint(j, prof[k], wj, lj);
                    const Vector3 c2 = bandPoint(j, prof[k + 1], wj, lj), d = bandPoint(i, prof[k + 1], wi, li);
                    // Smooth normals from the profile direction, oriented away from the cut
                    auto nrm = [&](int ci, std::size_t kk, float w, float l) {
                        const Vector3 p0 = bandPoint(ci, prof[kk], w, l), p1 = bandPoint(ci, prof[kk + 1], w, l);
                        const Vector3 along{outward[ci].y, 0.0f, -outward[ci].x};
                        Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(p1, p0), along));
                        if (n.y < 0.0f && kk >= 2) n = Vector3Negate(n);
                        return n;
                    };
                    const Vector3 na = nrm(i, k, wi, li), nb = nrm(j, k, wj, lj);
                    const float va = static_cast<float>(k) / static_cast<float>(prof.size() - 1);
                    const float vb = static_cast<float>(k + 1) / static_cast<float>(prof.size() - 1);
                    const Surface& rim = xf ? kChrome : us ? kPocketRubber : full ? kTanLeather : kWhiteLeather;
                    hoods.triangle(a, b, c2, na, nb, nb, {ui, va}, {uj, va}, {uj, vb}, rim);
                    hoods.triangle(a, c2, d, na, nb, na, {ui, va}, {uj, vb}, {ui, vb}, rim);
                }
            }
        }
    }
    if (full || cn)
        for (const CutRange& cut : cuts)
            pocketLeather(hoods, size, hw + 0.050f, hl + 0.050f, std::vector<V2>(contour_.begin() + cut.first, contour_.begin() + cut.last + 1), cut.corner, cn);
    // Pocket back liners: the same leather lines the inside of the cut, a shade darker
    for (int i = 0; i < nc; ++i) {
        const int j = (i + 1) % nc;
        if (!(contourIsLiner_[i] && contourIsLiner_[j])) continue;
        const V2 a = contour_[i], b = contour_[j];
        const float ua = 18.0f * a.x + 18.0f * a.y, ub = 18.0f * b.x + 18.0f * b.y;
        const Vector3 na{-outward[i].x, 0.0f, -outward[i].y}, nb{-outward[j].x, 0.0f, -outward[j].y};
        constexpr int kBands = 10;
        const float y0 = top - 0.012f, y1 = -0.004f;
        for (int band = 0; band < kBands; ++band) {
            const float va = static_cast<float>(band) / kBands, vb = static_cast<float>(band + 1) / kBands;
            const float ya = y0 + (y1 - y0) * va, yb = y0 + (y1 - y0) * vb;
            Surface shade = linerShade(0.5f * (va + vb));
            if (us) shade = {{15, 15, 17, 255}, 0.75f, 0.0f}; // Moulded rubber all the way down
            if (xf) { // Dark cast throat under the chrome
                shade.albedo = {static_cast<unsigned char>(shade.albedo.r / 2), static_cast<unsigned char>(shade.albedo.g / 2),
                                static_cast<unsigned char>(shade.albedo.b / 2), 255};
                shade.metallic = 0.3f;
            }
            const Vector3 pa{a.x, ya, a.y}, pb{b.x, ya, b.y};
            const Vector3 qa{a.x, yb, a.y}, qb{b.x, yb, b.y};
            hoods.triangle(pa, qb, pb, na, nb, nb, {ua, va}, {ub, vb}, {ub, va}, shade);
            hoods.triangle(pa, qa, qb, na, na, nb, {ua, va}, {ua, vb}, {ub, vb}, shade);
        }
    }
    if (us) {
        addBatch(hoods.upload(), ShadingModel::Standard, Texture2D{}, 0.0f, pbr);
    } else if (xf) {
        // Metal castings wrap the outside of the rail at each pocket
        const Surface& cast = kChrome;
        const float y0 = railBottom - 0.004f, y1 = top + 0.0005f, o = 0.0016f, a = 0.20f;
        for (const auto& pz : geom.pockets()) {
            const float sx = pz.mouthCenter.x < 0.0 ? -1.0f : 1.0f;
            const float sz = pz.mouthCenter.z < 0.0 ? -1.0f : (pz.mouthCenter.z > 0.0 ? 1.0f : 0.0f);
            const float X = sx * (ohx + o);
            if (pz.isCorner) {
                const float Z = sz * (ohz + o);
                // Long-side face and end face, each `a` long from the corner
                const float z0 = Z - sz * a;
                const float x0 = X - sx * a;
                if (sx * sz > 0.0f) {
                    hoods.quad({X, y0, z0}, {X, y0, Z}, {X, y1, Z}, {X, y1, z0}, cast);
                    hoods.quad({X, y0, Z}, {x0, y0, Z}, {x0, y1, Z}, {X, y1, Z}, cast);
                } else {
                    hoods.quad({X, y0, Z}, {X, y0, z0}, {X, y1, z0}, {X, y1, Z}, cast);
                    hoods.quad({x0, y0, Z}, {X, y0, Z}, {X, y1, Z}, {x0, y1, Z}, cast);
                }
            } else {
                const float h = 0.085f;
                if (sx > 0.0f) hoods.quad({X, y0, h}, {X, y0, -h}, {X, y1, -h}, {X, y1, h}, cast);
                else hoods.quad({X, y0, -h}, {X, y0, h}, {X, y1, h}, {X, y1, -h}, cast);
            }
        }
        addBatch(hoods.upload(), ShadingModel::Standard, Texture2D{}, 0.6f, pbr);
    } else {
        Texture2D leatherTex = proctex::upload(proctex::leather(quality >= 2 ? 256 : 128));
        textures_.push_back(leatherTex);
        addBatch(hoods.upload(), ShadingModel::Standard, leatherTex, 0.0f, pbr);
    }

    // ------------------------------------------------------------------ Wire ball baskets
    if (xf) {
        MeshBuilder wire;
        const int sides = quality >= 2 ? 8 : 6;
        for (const auto& pz : geom.pockets()) {
            const float r = static_cast<float>(pz.dropRadius);
            // Inside the cabinet footprint, under the hole
            const Vector3 c{std::clamp(static_cast<float>(pz.dropCenter.x), -(ohx - 0.07f), ohx - 0.07f), 0.0f,
                            std::clamp(static_cast<float>(pz.dropCenter.z), -(ohz - 0.07f), ohz - 0.07f)};
            // Trough runs along the end rail toward the centre (corners), toward the head (waist)
            const Vector3 d = pz.isCorner ? Vector3{c.x < 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f} : Vector3{0.0f, 0.0f, 1.0f};
            const Vector3 l{-d.z, 0.0f, d.x};
            const float halfSpan = 0.038f, bottom = apronBottom - 0.075f, run = 0.32f;
            auto depthAt = [&](float o) { const float q = o / halfSpan; return bottom + 0.032f * q * q; };
            auto at = [&](float o, float along, float y) {
                return Vector3{c.x + l.x * o + d.x * along, y, c.z + l.z * o + d.z * along};
            };
            for (int k = 0; k < 5; ++k) {
                const float o = (static_cast<float>(k) - 2.0f) * (halfSpan / 2.0f);
                const float yb = depthAt(o);
                std::vector<Vector3> path;
                // Down out of the hole, round the bend, along the trough, curling up at the end
                const int bend = 8;
                for (int i = 0; i <= bend; ++i) {
                    const float t = static_cast<float>(i) / bend;
                    const float ang = t * 0.5f * PI;
                    // Quarter ellipse: straight down out of the hole, level along the trough
                    const float ra = 0.06f + r * 0.4f, rb = -0.03f - yb;
                    path.push_back(at(o, -r * 0.4f + ra * (1.0f - std::cos(ang)), yb + rb * (1.0f - std::sin(ang))));
                }
                path.push_back(at(o, run, yb));
                for (int i = 1; i <= 4; ++i) {
                    const float ang = static_cast<float>(i) / 4.0f * 0.5f * PI;
                    path.push_back(at(o, run + 0.035f * std::sin(ang), yb + 0.035f * (1.0f - std::cos(ang))));
                }
                wire.tube(path, 0.0028f, sides, kChrome);
            }
            // Cross ribs holding the rods
            for (float along : {0.07f, 0.20f, run}) {
                std::vector<Vector3> rib;
                for (int i = 0; i <= 8; ++i) {
                    const float o = -halfSpan + 2.0f * halfSpan * static_cast<float>(i) / 8.0f;
                    rib.push_back(at(o, along, depthAt(o) - 0.004f));
                }
                wire.tube(rib, 0.0034f, sides, kChrome);
            }
            // Ring under the hole
            std::vector<Vector3> ring;
            for (int i = 0; i <= 24; ++i) {
                const float ang = static_cast<float>(i) / 24.0f * 2.0f * PI;
                ring.push_back({c.x + (r + 0.004f) * std::cos(ang), -0.034f, c.z + (r + 0.004f) * std::sin(ang)});
            }
            wire.tube(ring, 0.0035f, sides, kChrome);
        }
        addBatch(wire.upload(), ShadingModel::Standard, Texture2D{}, 0.0f, pbr);
    }

    // ------------------------------------------------------------------ Woven nets
    MeshBuilder nets;
    for (const auto& pz : geom.pockets()) {
        if (xf || us) break; // Wire baskets; a ball return in the dark
        // Keep the bag inside the cabinet: it must not poke through the apron below the rail.
        constexpr float rBag = 0.056f;
        const float lim = 0.012f;
        auto clampAxis = [&](float v, float outer) {
            const float m = outer - lim - rBag;
            return std::clamp(v, -m, m);
        };
        const Vector3 c{clampAxis(static_cast<float>(pz.dropCenter.x), ohx), 0.0f,
                        clampAxis(static_cast<float>(pz.dropCenter.z), ohz)};
        if (full) { // Hung outside the frame, under the leather
            const float sx = c.x < 0.0f ? -1.0f : 1.0f, sz = c.z < 0.0f ? -1.0f : 1.0f, in = pz.isCorner ? 0.092f : 0.072f;
            nets.lathe({sx * (ohx - in), 0.0f, pz.isCorner ? sz * (ohz - in) : c.z},
                       {{0.0f, -0.186f}, {0.026f, -0.181f}, {0.043f, -0.158f}, {0.049f, -0.120f}, {0.052f, -0.060f}}, latheSegs, kNet);
            continue;
        }
        // From the underside of the rail down
        nets.lathe(c, {{0.0f, -0.198f}, {0.028f, -0.19f}, {0.048f, -0.16f}, {rBag, -0.11f}, {0.050f, -0.079f}}, latheSegs, kNet);
    }
    if (!nets.empty()) addBatch(nets.upload(), ShadingModel::Net, Texture2D{}, 0.0f, pbr);
    if (us) {
        MeshBuilder wells; // A black well under each hole, so that nobody sees the floor through it
        for (const auto& pz : geom.pockets()) {
            const float r = static_cast<float>(pz.dropRadius);
            wells.lathe({static_cast<float>(pz.dropCenter.x), 0.0f, static_cast<float>(pz.dropCenter.z)},
                        {{0.0f, -0.155f}, {r * 0.92f, -0.150f}, {r, -0.058f}}, latheSegs, {{9, 9, 10, 255}, 0.9f, 0.0f});
        }
        addBatch(wells.upload(), ShadingModel::Standard, Texture2D{}, 0.0f, pbr);
    }
    if (xf || us) return; // Unbranded: no nameplates

    // ------------------------------------------------------------------ Nameplates
    const float out = 0.0015f - shape.skin;
    addPlates(full ? 0.068f : 0.056f, full ? -0.045f : -0.044f, full ? -0.001f : -0.008f, ohx + out, ohz + out, hl * 0.5f, pbr);
}

namespace {

struct PieceLook {
    Vector3 color; // Linear; multiplies the picture
    float rough, metal, coat;
    float relief = 0.0f;
    std::span<const uint8_t> (*picture)() = nullptr;
};
PieceLook lookOf(TablePiece piece) {
    switch (piece) {
        case TablePiece::RailWood: return {{0.62f, 0.30f, 0.14f}, 0.45f, 0.0f, 1.0f, 0.000001f, table_files::wood};
        case TablePiece::Leather: return {{0.56f, 0.60f, 0.65f}, 0.62f, 0.0f, 0.0f, 0.00011f, table_files::leather};
        case TablePiece::Silver: return {{0.80f, 0.84f, 0.90f}, 0.34f, 0.90f, 0.0f, 0.00002f, table_files::silver};
        case TablePiece::Gold: return {{0.80f, 0.50f, 0.17f}, 0.24f, 1.0f, 0.0f};
        case TablePiece::GoldSatin: return {{0.72f, 0.44f, 0.15f}, 0.36f, 1.0f, 0.0f};
        case TablePiece::Panel: return {{0.085f, 0.004f, 0.006f}, 0.26f, 0.0f, 0.8f};
        case TablePiece::BlackLacquer: return {{0.008f, 0.008f, 0.010f}, 0.22f, 0.0f, 0.6f};
        case TablePiece::PocketLining: return {{0.012f, 0.009f, 0.008f}, 0.62f, 0.0f, 0.0f};
        case TablePiece::Thread: return {{0.30f, 0.17f, 0.08f}, 0.70f, 0.0f, 0.0f};
        case TablePiece::Pearl: return {{0.86f, 0.84f, 0.78f}, 0.16f, 0.0f, 1.0f};
        case TablePiece::Underside: return {{0.004f, 0.004f, 0.004f}, 0.90f, 0.0f, 0.0f};
        case TablePiece::Mahogany: return {{0.75f, 0.50f, 0.40f}, 0.45f, 0.0f, 1.0f, 0.000001f, table_files::mahogany};
        case TablePiece::TanLeather: return {{0.38f, 0.25f, 0.19f}, 0.62f, 0.0f, 0.0f, 0.00011f, table_files::leather};
        case TablePiece::GoldPaint: return {{0.72f, 0.325f, 0.046f}, 0.36f, 0.62f, 0.4f};
        case TablePiece::DarkMould: return {{0.030f, 0.010f, 0.008f}, 0.32f, 0.0f, 0.35f};
        case TablePiece::Iron: return {{0.030f, 0.030f, 0.034f}, 0.34f, 0.9f, 0.0f};
        case TablePiece::Brass: return {{0.78f, 0.52f, 0.20f}, 0.22f, 1.0f, 0.0f};
        case TablePiece::Charcoal: return {{0.024f, 0.025f, 0.028f}, 0.40f, 0.0f, 0.25f};
        case TablePiece::Aluminium: return {{0.80f, 0.84f, 0.90f}, 0.30f, 0.90f, 0.0f, 0.00002f, table_files::silver};
        case TablePiece::Rubber: return {{0.012f, 0.012f, 0.013f}, 0.42f, 0.0f, 0.0f};
        case TablePiece::BlackSatin: return {{0.011f, 0.011f, 0.013f}, 0.33f, 0.0f, 0.35f};
        case TablePiece::Maple: return {{0.62f, 0.42f, 0.20f}, 0.24f, 0.0f, 0.7f};
        case TablePiece::Cloth:
        case TablePiece::Count: break;
    }
    return {{1.0f, 1.0f, 1.0f}, 0.9f, 0.0f, 0.0f}; // The cloth has a shading of its own
}

template <class T, class From> T* copied(const std::vector<From>& from) {
    static_assert(sizeof(T) == sizeof(From));
    T* to = static_cast<T*>(RL_MALLOC(from.size() * sizeof(T))); // UnloadMesh frees it
    if (to != nullptr) std::memcpy(to, from.data(), from.size() * sizeof(T));
    return to;
}

} // namespace

void TableMesh::initModel(const TableModel& model, const TableSpec& spec, const PbrShader& pbr) {
    std::array<Texture2D, static_cast<std::size_t>(TablePiece::Count)> pictures{};
    for (const TableModelPart& part : model.parts) {
        const PieceLook look = lookOf(part.piece);
        Mesh mesh{};
        mesh.vertexCount = static_cast<int>(part.positions.size() / 3);
        mesh.triangleCount = static_cast<int>(part.indices.size() / 3);
        mesh.vertices = copied<float>(part.positions);
        mesh.normals = copied<float>(part.normals);
        mesh.texcoords = copied<float>(part.uvs);
        mesh.colors = copied<unsigned char>(part.light);
        mesh.indices = copied<unsigned short>(part.indices);
        UploadMesh(&mesh, false);
        Texture2D& picture = pictures[static_cast<std::size_t>(part.piece)];
        if (look.picture != nullptr && picture.id == 0) {
            const auto file = look.picture();
            picture = proctex::upload(LoadImageFromMemory(".png", file.data(), static_cast<int>(file.size())));
            textures_.push_back(picture);
        }
        const bool cloth = part.piece == TablePiece::Cloth;
        addBatch(mesh, cloth ? ShadingModel::Cloth : ShadingModel::Standard, picture, look.coat, pbr);
        Batch& b = batches_.back();
        b.stored = true;
        b.box = boxAround(part.positions);
        if (cloth) continue; // Its colour is the player's choice
        b.rough = look.rough;
        b.metal = look.metal;
        b.relief = look.relief;
        const Vector4 c{look.color.x, look.color.y, look.color.z, 1.0f};
        const auto byte = [](float v) { return static_cast<unsigned char>(255.0f * (v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f) + 0.5f); };
        b.material.maps[MATERIAL_MAP_DIFFUSE].color = {byte(c.x), byte(c.y), byte(c.z), 255};
    }

    const float x = static_cast<float>(spec.outerWidth) * 0.5f, z = static_cast<float>(spec.outerLength) * 0.5f, along = static_cast<float>(spec.halfLength()) * 0.5f;
    if (spec.kind == TableKind::Chinese) { // The name, on the gold plates of the model (PLATE in tools/table-model/chinese.py)
        constexpr float kHalf = 0.0500f, kTall = 0.0155f, kY = -0.0233f, kOut = 0.0038f;
        addPlates(kHalf, kY - kTall, kY + kTall, x + kOut, z + kOut, along, pbr);
    } else if (spec.kind == TableKind::Snooker) { // On the gold band (GoldBand in snooker.py), which bulges out to 8.4 mm behind the edge
        constexpr float kHalf = 0.0600f, kTall = 0.0190f, kY = -0.0400f, kOut = -0.0078f;
        addPlates(kHalf, kY - kTall, kY + kTall, x + kOut, z + kOut, along, pbr);
    }
}

void TableMesh::addPlates(float halfWide, float y0, float y1, float x, float z, float along, const PbrShader& pbr) {
    MeshBuilder plates;
    // Head and foot ends (facing +Z / -Z)
    quadUV(plates, {-halfWide, y0, z}, {halfWide, y0, z}, {halfWide, y1, z}, {-halfWide, y1, z}, {0, 1}, {1, 1}, {1, 0}, {0, 0}, kPlate);
    quadUV(plates, {halfWide, y0, -z}, {-halfWide, y0, -z}, {-halfWide, y1, -z}, {halfWide, y1, -z}, {0, 1}, {1, 1}, {1, 0}, {0, 0}, kPlate);
    // Long sides, toward the head end (facing +X / -X)
    quadUV(plates, {x, y0, along + halfWide}, {x, y0, along - halfWide}, {x, y1, along - halfWide}, {x, y1, along + halfWide}, {0, 1}, {1, 1}, {1, 0}, {0, 0}, kPlate);
    quadUV(plates, {-x, y0, along - halfWide}, {-x, y0, along + halfWide}, {-x, y1, along + halfWide}, {-x, y1, along - halfWide}, {0, 1}, {1, 1}, {1, 0}, {0, 0}, kPlate);
    Image plate = proctex::nameplate(app::brand::kNameplate, 512, 166);
    ImageResize(&plate, 512, 256); // PbrShader::material
    Texture2D plateTex = proctex::upload(plate);
    textures_.push_back(plateTex);
    addBatch(plates.upload(), ShadingModel::Standard, plateTex, 0.0f, pbr);
}

void TableMesh::shutdown() {
    for (auto& b : batches_) {
        if (!b.loaded) continue;
        UnloadMesh(b.mesh);
        b.material.maps[MATERIAL_MAP_DIFFUSE].texture = Texture2D{}; // owned by textures_
        b.material.shader = Shader{};
        RL_FREE(b.material.maps);
    }
    batches_.clear();
    for (auto& t : textures_)
        if (t.id != 0) UnloadTexture(t);
    textures_.clear();
}

void TableMesh::draw(PbrShader& shader, float eyeY) const {
    // What lies on top first: the rails hide a good part of the cloth, and the two of them most of the body below, which
    // costs nothing where it is hidden already
    const auto isTop = [](const Batch& b) { return b.model == ShadingModel::RailTop || b.model == ShadingModel::Cloth; };
    for (const ShadingModel top : {ShadingModel::RailTop, ShadingModel::Cloth})
        for (const auto& b : batches_)
            if (b.model == top) draw(b, shader);
    for (const auto& b : batches_)
        if (!isTop(b) && b.model != ShadingModel::Net && !(b.underside && eyeY > undersideY_)) draw(b, shader);
}

void TableMesh::drawNets(PbrShader& shader) const {
    // In the same state as the rest: for another one, some drivers build the whole program a second time
    for (const auto& b : batches_)
        if (b.model == ShadingModel::Net) draw(b, shader);
}

void TableMesh::draw(const Batch& b, PbrShader& shader) const {
    if (b.stored && !mayBeSeen(b.box, std::bit_cast<std::array<float, 16>>(MatrixToFloatV(MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection()))))) return;
    rlDisableBackfaceCulling();
    shader.setModel(b.model);
    shader.setSurfaceOverride(false);
    shader.setClearcoat(b.clearcoat, 0.05f);
    if (b.stored) {
        rlEnableBackfaceCulling(); // The model is closed, and its triangles all look outwards: half of them never show
        shader.setSurfaceOverride(b.model == ShadingModel::Standard, b.rough, b.metal);
        shader.setStoredLight(true, b.relief);
    }
    DrawMesh(b.mesh, b.material, MatrixIdentity());
    if (b.stored) {
        shader.setSurfaceOverride(false);
        shader.setStoredLight(false);
    }
    shader.setClearcoat(0.0f);
    rlEnableBackfaceCulling();
}

} // namespace snooker::renderer
