#include "app/renderer/table_mesh.hpp"

#include "app/renderer/mesh_builder.hpp"
#include "app/renderer/procedural_textures.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <numeric>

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
const Surface kGold{{214, 176, 98, 255}, 0.24f, 1.0f};
const Surface kGoldSatin{{200, 162, 88, 255}, 0.38f, 1.0f};
const Surface kLacquer{{8, 8, 9, 255}, 0.30f, 0.0f};
const Surface kLiner{{34, 28, 24, 255}, 0.70f, 0.0f};
const Surface kHole{{14, 12, 11, 255}, 0.90f, 0.0f};
const Surface kPearl{{236, 232, 220, 255}, 0.22f, 0.0f};
const Surface kUnderside{{20, 14, 10, 255}, 0.80f, 0.0f};
const Surface kWhite{{255, 255, 255, 255}, 0.42f, 0.0f};
const Surface kPlate{{255, 255, 255, 255}, 0.30f, 1.0f};
const Surface kNet{{226, 218, 200, 255}, 0.85f, 0.0f};
const Surface kCloth{{255, 255, 255, 255}, 0.9f, 0.0f};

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

void TableMesh::addBatch(Mesh mesh, ShadingModel model, Texture2D tex, float clearcoat, Shader& shader) {
    if (mesh.vertexCount == 0) return;
    Batch b;
    b.mesh = mesh;
    b.material = LoadMaterialDefault();
    b.material.shader = shader;
    if (tex.id != 0) b.material.maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    b.model = model;
    b.clearcoat = clearcoat;
    b.loaded = true;
    batches_.push_back(b);
}

void TableMesh::init(const TableGeometry& geom, PbrShader& pbr, int quality) {
    shutdown();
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

    // ------------------------------------------------------------------ Cloth (slate + cushions)
    MeshBuilder cloth;
    {
        const Vector3 up{0, 1, 0};
        cloth.triangle({-ohx, 0, -ohz}, {-ohx, 0, ohz}, {ohx, 0, ohz}, up, up, up, {0, 0}, {0, 1}, {1, 1}, kCloth);
        cloth.triangle({-ohx, 0, -ohz}, {ohx, 0, ohz}, {ohx, 0, -ohz}, up, up, up, {0, 0}, {1, 1}, {1, 0}, kCloth);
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
    addBatch(cloth.upload(), ShadingModel::Cloth, Texture2D{}, 0.0f, pbr.shader());

    // ------------------------------------------------------------------ Rail top (ring)
    MeshBuilder rail;
    {
        int midTop = -1;
        for (int i = 0; i < nc; ++i)
            if (std::fabs(contour_[i].x) < 1e-6f && contour_[i].y > 0.0f) midTop = i;
        if (midTop > 0) {
            std::vector<V2> right(contour_.begin(), contour_.begin() + midTop + 1);
            right.insert(right.end(), {{0.0f, ohz}, {ohx, ohz}, {ohx, -ohz}, {0.0f, -ohz}});
            std::vector<V2> left(contour_.begin() + midTop, contour_.end());
            left.push_back(contour_.front());
            left.insert(left.end(), {{0.0f, -ohz}, {-ohx, -ohz}, {-ohx, ohz}, {0.0f, ohz}});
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
    addBatch(rail.upload(), ShadingModel::RailTop, Texture2D{}, 0.0f, pbr.shader());

    // ------------------------------------------------------------------ Black lacquer rail sides
    const float railBottom = -0.035f;
    MeshBuilder lacquer;
    rectBand(lacquer, ohx, ohz, railBottom, top, kLacquer);
    addBatch(lacquer.upload(), ShadingModel::Standard, Texture2D{}, 1.0f, pbr.shader());

    // ------------------------------------------------------------------ Espresso apron
    const float apronTop = -0.045f, apronBottom = -0.235f;
    const float apronOut = 0.004f;
    MeshBuilder wood;
    rectBand(wood, ohx + apronOut, ohz + apronOut, apronBottom, apronTop, kWhite, 1.4f);
    Texture2D woodTex = proctex::upload(proctex::espressoWood(quality >= 2 ? 1024 : 512, quality >= 2 ? 256 : 128));
    textures_.push_back(woodTex);
    addBatch(wood.upload(), ShadingModel::Standard, woodTex, 0.35f, pbr.shader());

    // ------------------------------------------------------------------ Gold, liners, legs, sights
    MeshBuilder misc;
    // Champagne-gold trim bands above and below the apron, with closing rings.
    rectBand(misc, ohx + 0.007f, ohz + 0.007f, apronTop, railBottom, kGold);
    rectRing(misc, ohx + 0.007f, ohz + 0.007f, ohx, ohz, railBottom, kGold);
    rectRing(misc, ohx + 0.007f, ohz + 0.007f, ohx, ohz, apronTop, kGold);
    rectBand(misc, ohx + 0.008f, ohz + 0.008f, apronBottom - 0.009f, apronBottom, kGold);
    rectRing(misc, ohx + 0.008f, ohz + 0.008f, ohx - 0.10f, ohz - 0.10f, apronBottom - 0.009f, kGoldSatin);
    // Underside of the cabinet (hides the inside from low cameras)
    rectRing(misc, ohx - 0.10f, ohz - 0.10f, 0.0f, 0.0f, apronBottom - 0.009f, kUnderside);
    misc.quad({-(ohx - 0.1f), apronBottom - 0.009f, -(ohz - 0.1f)}, {ohx - 0.1f, apronBottom - 0.009f, -(ohz - 0.1f)},
              {ohx - 0.1f, apronBottom - 0.009f, ohz - 0.1f}, {-(ohx - 0.1f), apronBottom - 0.009f, ohz - 0.1f}, kUnderside);

    // Pocket liners (back arcs) and slate drop holes
    for (int i = 0; i < nc; ++i) {
        const int j = (i + 1) % nc;
        if (!(contourIsLiner_[i] && contourIsLiner_[j])) continue;
        const V2 a = contour_[i], b = contour_[j];
        misc.quad({a.x, top, a.y}, {b.x, top, b.y}, {b.x, -0.004f, b.y}, {a.x, -0.004f, a.y}, kLiner);
    }
    for (const auto& pz : geom.pockets()) {
        const Vector3 c{static_cast<float>(pz.dropCenter.x), 0.0f, static_cast<float>(pz.dropCenter.z)};
        const float r = static_cast<float>(pz.dropRadius);
        misc.lathe(c, {{r, -0.035f}, {r, 0.0f}}, latheSegs, kHole);
    }

    // Six diamond-faceted gold legs with flanged feet and levelling rings.
    {
        const std::vector<Vector2> legProfile = {
            {0.000f, 0.000f}, {0.098f, 0.000f}, {0.098f, 0.012f}, {0.082f, 0.020f}, {0.086f, 0.034f},
            {0.074f, 0.048f}, {0.078f, 0.090f}, {0.060f, 0.135f}, {0.052f, 0.200f}, {0.050f, 0.330f},
            {0.056f, 0.390f}, {0.070f, 0.450f}, {0.082f, 0.500f}, {0.088f, 0.540f}, {0.000f, 0.545f}};
        const float legH = (apronBottom - 0.009f) - floorY_;
        std::vector<Vector2> prof;
        for (const auto& p : legProfile) prof.push_back({p.x, p.y / 0.545f * legH});
        const float lx = ohx - 0.15f, lz = ohz - 0.17f;
        const Vector3 legs[6] = {{-lx, floorY_, -lz}, {lx, floorY_, -lz}, {-lx, floorY_, 0.0f},
                                 {lx, floorY_, 0.0f},  {-lx, floorY_, lz}, {lx, floorY_, lz}};
        for (const auto& c : legs) misc.lathe(c, prof, 8, kGold, false, PI / 8.0f, PI / 8.0f + 2.0f * PI);
    }

    // 18 mother-of-pearl diamond sights
    {
        const float y = top + 0.0008f;
        const float railMid = 0.5f * (static_cast<float>(spec.halfWidth()) + 0.05f + ohx);
        const float endMid = 0.5f * (static_cast<float>(spec.halfLength()) + 0.05f + ohz);
        auto diamond = [&](float x, float z, bool alongZ) {
            const float a = 0.012f, b = 0.0055f;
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
    addBatch(misc.upload(), ShadingModel::Standard, Texture2D{}, 0.0f, pbr.shader());

    // ------------------------------------------------------------------ Leather hoods
    MeshBuilder hoods;
    for (const auto& pz : geom.pockets()) {
        const auto& arc = geom.pocketBackArcs()[pz.index];
        const float rin = static_cast<float>(arc.radius);
        const float k = pz.isCorner ? 1.0f : 0.72f;
        // Leather cap: rounded shell over the rail top that wraps down the outer rail face.
        // (radial offset from the liner radius, height above the rail top)
        const std::vector<Vector2> shellBase = {{0.072f, -0.074f}, {0.072f, -0.030f}, {0.070f, -0.012f},
                                                {0.062f, 0.002f},  {0.046f, 0.0075f}, {0.022f, 0.0085f},
                                                {0.004f, 0.0062f}, {0.000f, 0.0035f}};
        std::vector<Vector2> shell;
        for (const auto& p : shellBase) shell.push_back({rin + p.x * k, top + p.y});
        const float yb = shell.front().y;
        const float rOut = shell.front().x;
        const float yTopIn = shell.back().y;
        const Vector3 c{static_cast<float>(pz.dropCenter.x), 0.0f, static_cast<float>(pz.dropCenter.z)};
        const float ao = std::atan2(static_cast<float>(pz.outwardDir.z), static_cast<float>(pz.outwardDir.x));
        const float span = 88.0f * DEG2RAD;
        const int segs = latheSegs / 2;
        hoods.lathe(c, shell, segs, kWhite, true, ao - span, ao + span, false);
        hoods.lathe(c, {{rin, yTopIn}, {rin, yb}}, segs, kLiner, true, ao - span, ao + span, false); // inner wall
        hoods.lathe(c, {{rin, yb}, {rOut, yb}}, segs, kWhite, true, ao - span, ao + span, false);    // underside
        // Close both ends with the profile cross-section (fan from its centroid).
        std::vector<Vector2> section = shell;
        section.push_back({rin, yb});
        Vector2 cen{0, 0};
        for (const auto& p : section) cen = Vector2Add(cen, p);
        cen = Vector2Scale(cen, 1.0f / static_cast<float>(section.size()));
        for (const float ang : {ao - span, ao + span}) {
            auto at = [&](Vector2 rp) {
                return Vector3{c.x + std::cos(ang) * rp.x, rp.y, c.z + std::sin(ang) * rp.x};
            };
            for (std::size_t i = 0; i < section.size(); ++i)
                hoods.triangleFlat(at(cen), at(section[i]), at(section[(i + 1) % section.size()]), kWhite);
        }
    }
    Texture2D leatherTex = proctex::upload(proctex::leather(quality >= 2 ? 256 : 128));
    textures_.push_back(leatherTex);
    addBatch(hoods.upload(), ShadingModel::Standard, leatherTex, 0.0f, pbr.shader());

    // ------------------------------------------------------------------ Woven nets
    MeshBuilder nets;
    for (const auto& pz : geom.pockets()) {
        const float r = static_cast<float>(pz.dropRadius);
        // Keep the bag inside the cabinet: it must not poke through the apron below the rail.
        const float rBag = std::max(r + 0.002f, 0.056f);
        const float lim = 0.012f;
        auto clampAxis = [&](float v, float outer) {
            const float m = outer - lim - rBag;
            return std::clamp(v, -m, m);
        };
        const Vector3 c{clampAxis(static_cast<float>(pz.dropCenter.x), ohx), 0.0f,
                        clampAxis(static_cast<float>(pz.dropCenter.z), ohz)};
        nets.lathe(c, {{0.0f, -0.198f}, {0.028f, -0.19f}, {0.048f, -0.16f}, {0.056f, -0.11f}, {0.050f, -0.06f}, {r + 0.002f, -0.033f}},
                   latheSegs, kNet);
    }
    addBatch(nets.upload(), ShadingModel::Net, Texture2D{}, 0.0f, pbr.shader());

    // ------------------------------------------------------------------ JOY Q8 nameplates
    MeshBuilder plates;
    {
        const float y0 = -0.165f, y1 = -0.110f, hwp = 0.085f, off = 0.0015f;
        const float zf = ohz + apronOut + off, xf = ohx + apronOut + off;
        // Head and foot ends (facing +Z / -Z)
        quadUV(plates, {-hwp, y0, zf}, {hwp, y0, zf}, {hwp, y1, zf}, {-hwp, y1, zf}, {0, 1}, {1, 1}, {1, 0}, {0, 0}, kPlate);
        quadUV(plates, {hwp, y0, -zf}, {-hwp, y0, -zf}, {-hwp, y1, -zf}, {hwp, y1, -zf}, {0, 1}, {1, 1}, {1, 0}, {0, 0}, kPlate);
        // Long sides, toward the head end (facing +X / -X)
        const float zc = hl * 0.5f;
        quadUV(plates, {xf, y0, zc + hwp}, {xf, y0, zc - hwp}, {xf, y1, zc - hwp}, {xf, y1, zc + hwp}, {0, 1}, {1, 1}, {1, 0}, {0, 0}, kPlate);
        quadUV(plates, {-xf, y0, zc - hwp}, {-xf, y0, zc + hwp}, {-xf, y1, zc + hwp}, {-xf, y1, zc - hwp}, {0, 1}, {1, 1}, {1, 0}, {0, 0}, kPlate);
    }
    Texture2D plateTex = proctex::upload(proctex::nameplate("JOY Q8", 512, 166), false);
    textures_.push_back(plateTex);
    addBatch(plates.upload(), ShadingModel::Standard, plateTex, 0.0f, pbr.shader());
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

void TableMesh::draw(PbrShader& shader) const {
    rlDisableBackfaceCulling();
    for (const auto& b : batches_) {
        shader.setModel(b.model);
        shader.setSurfaceOverride(false);
        shader.setClearcoat(b.clearcoat, 0.05f);
        DrawMesh(b.mesh, b.material, MatrixIdentity());
    }
    shader.setClearcoat(0.0f);
    rlEnableBackfaceCulling();
}

} // namespace snooker::renderer
