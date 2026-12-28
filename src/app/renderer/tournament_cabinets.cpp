#include "app/renderer/tournament_cabinets.hpp"

#include <raymath.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace snooker::renderer {

using V2 = Vector2;

namespace {
const Surface kGoldPaint{{250, 184, 90, 255}, 0.32f, 0.30f}; // Satin paint, not metal: it shows in a dark hall too
const Surface kDarkWood{{44, 16, 16, 255}, 0.34f, 0.0f};
const Surface kRod{{20, 20, 22, 255}, 0.36f, 0.3f};
const Surface kBrass{{205, 160, 80, 255}, 0.30f, 0.9f};
const Surface kThread{{120, 84, 52, 255}, 0.8f, 0.0f};
const Surface kBrushed{{150, 153, 160, 255}, 0.42f, 0.95f};
const Surface kPlain{{255, 255, 255, 255}, 0.9f, 0.0f}; // The rail shader paints it

// Points at these shares of the length of a path
std::vector<V2> walk(const std::vector<V2>& path, const std::vector<float>& shares) {
    std::vector<float> len{0.0f};
    for (std::size_t i = 1; i < path.size(); ++i)
        len.push_back(len.back() + std::hypot(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y));
    std::vector<V2> out;
    std::size_t i = 1;
    for (const float s : shares) {
        const float d = s * len.back();
        while (i + 1 < path.size() && len[i] < d) ++i;
        const float t = std::clamp((d - len[i - 1]) / std::max(1e-6f, len[i] - len[i - 1]), 0.0f, 1.0f);
        out.push_back({path[i - 1].x + (path[i].x - path[i - 1].x) * t, path[i - 1].y + (path[i].y - path[i - 1].y) * t});
    }
    return out;
}

// The edge rolls over from the top of the rail
std::vector<Vector2> rolledEdge(const CabinetSize& c) {
    std::vector<Vector2> edge;
    const float r = c.shape.roll;
    for (int i = 0; i <= 6; ++i) {
        const float a = 0.5f * PI * static_cast<float>(i) / 6.0f;
        edge.push_back({-r + r * std::sin(a), c.top - r + r * std::cos(a)});
    }
    return edge;
}

// Level strip between two outlines
void levelRing(MeshBuilder& mb, const CabinetSize& c, float from, float to, float y, const Surface& s) {
    const auto o = roundedOutline(c.halfX - from, c.halfZ - from, std::max(0.02f, c.shape.round - from), c.segs());
    const auto i = roundedOutline(c.halfX - to, c.halfZ - to, std::max(0.01f, c.shape.round - to), c.segs());
    for (std::size_t k = 0; k < o.size(); ++k) {
        const std::size_t j = (k + 1) % o.size();
        mb.quad({o[k].at.x, y, o[k].at.z}, {o[j].at.x, y, o[j].at.z}, {i[j].at.x, y, i[j].at.z}, {i[k].at.x, y, i[k].at.z}, s);
    }
}
} // namespace

// ---------------------------------------------------------------------- Snooker
void snookerRailEdge(MeshBuilder& mb, const CabinetSize& c) {
    auto edge = rolledEdge(c);
    edge.insert(edge.end(), {{0.0f, 0.031f}, {-0.004f, 0.027f}, {-0.004f, 0.021f}, {-0.009f, 0.017f}, {-0.009f, 0.011f}, {-c.shape.skin, 0.006f}});
    moulding(mb, c.halfX, c.halfZ, c.shape.round, c.segs(), edge, kPlain);
}

void snookerBand(MeshBuilder& mb, const CabinetSize& c) {
    moulding(mb, c.halfX, c.halfZ, c.shape.round, c.segs(), {{-c.shape.skin, 0.006f}, {-c.shape.skin, -0.052f}}, kGoldPaint);
}

void snookerFrame(MeshBuilder& mb, const CabinetSize& c) {
    moulding(mb, c.halfX, c.halfZ, c.shape.round, c.segs(),
             {{-0.010f, -0.052f}, {-0.010f, -0.060f}, {-0.016f, -0.064f}, {-0.016f, -0.072f}, {-0.030f, -0.080f}, {-0.052f, -0.084f}}, kPlain);
    moulding(mb, c.halfX - 0.105f, c.halfZ - 0.105f, 0.03f, c.segs(), {{0.0f, -0.084f}, {0.0f, kSnookerFoot - 0.009f}}, kPlain);
}

void snookerLegs(MeshBuilder& mb, const CabinetSize& c) {
    levelRing(mb, c, 0.048f, 0.200f, -0.0835f, kDarkWood); // Under the rail, back to the frame
    // Eight gold legs: a block with a ribbed dark panel, two rings, a fluted vase and a round foot
    const std::vector<Vector2> turned = {
        {0.060f, 0.000f}, {0.074f, 0.010f}, {0.079f, 0.045f}, {0.071f, 0.078f}, {0.060f, 0.094f}, {0.073f, 0.112f}, {0.079f, 0.142f}, {0.071f, 0.172f},
        {0.058f, 0.190f}, {0.068f, 0.215f}, {0.064f, 0.270f}, {0.060f, 0.340f}, {0.061f, 0.420f}, {0.068f, 0.500f}, {0.079f, 0.580f}, {0.089f, 0.650f},
        {0.091f, 0.700f}, {0.084f, 0.722f}, {0.064f, 0.735f}, {0.078f, 0.755f}, {0.088f, 0.795f}, {0.079f, 0.838f}, {0.062f, 0.858f}, {0.074f, 0.880f},
        {0.082f, 0.920f}, {0.074f, 0.962f}, {0.062f, 1.000f}};
    constexpr float kBlockTop = -0.084f, kBlockFoot = -0.245f, kBlock = 0.074f;
    constexpr int kFlutes = 14;
    const bool cutFlutes = c.quality >= 2;
    const int around = cutFlutes ? kFlutes * 5 : 18;
    const float legH = kBlockFoot - c.floor, lx = c.halfX - 0.165f, lz = c.halfZ - 0.170f;
    const auto ribbed = [&](Vector3 foot, Vector3 along, Vector3 out) { // Upright ribs let into the block
        constexpr int kRibs = 7;
        const float hw2 = 0.050f, y0 = kBlockFoot + 0.022f, y1 = kBlockTop - 0.014f;
        const int steps = kRibs * (cutFlutes ? 6 : 2);
        std::vector<std::vector<Vector3>> rows(3);
        for (std::size_t k = 0; k < 3; ++k)
            for (int i = 0; i <= steps; ++i) {
                const float q = static_cast<float>(i) / static_cast<float>(steps), o = kBlock + 0.0010f + 0.0045f * std::fabs(std::sin(PI * kRibs * q));
                Vector3 v = Vector3Add(foot, Vector3Add(Vector3Scale(along, (2.0f * q - 1.0f) * hw2), Vector3Scale(out, o)));
                v.y = y0 + (y1 - y0) * static_cast<float>(k) * 0.5f;
                rows[k].push_back(v);
            }
        skin(mb, rows, kDarkWood, out);
    };
    // Grooved gold board between two blocks, deeper beside them
    const auto board = [&](Vector3 a, Vector3 b, Vector3 out) {
        const float len = Vector3Distance(a, b);
        constexpr int kGrooves = 5;
        const int down = kGrooves * (cutFlutes ? 6 : 2);
        std::vector<float> at{0.0f};
        for (int i = 0; i <= 10; ++i) at.push_back(0.16f + 0.10f * static_cast<float>(i) / 10.0f);
        for (int i = 10; i >= 0; --i) at.push_back(len - 0.16f - 0.10f * static_cast<float>(i) / 10.0f);
        at.push_back(len);
        std::vector<std::vector<Vector3>> rows;
        for (int k = 0; k <= down; ++k) {
            const float v = static_cast<float>(k) / static_cast<float>(down);
            std::vector<Vector3> row;
            for (const float d : at) {
                float q = std::clamp((std::min(d, len - d) - 0.16f) / 0.10f, 0.0f, 1.0f);
                q = q * q * (3.0f - 2.0f * q);
                const float foot = -0.196f + 0.052f * q;
                Vector3 w = Vector3Add(Vector3Lerp(a, b, d / len), Vector3Scale(out, 0.0035f * std::fabs(std::sin(PI * kGrooves * v))));
                w.y = -0.086f + (foot + 0.086f) * v;
                row.push_back(w);
            }
            rows.push_back(row);
        }
        skin(mb, rows, kGoldPaint, out);
    };
    const float face = 0.098f; // How far the boards stand back from the outside
    for (const float sx : {-1.0f, 1.0f}) {
        const float x = sx * lx;
        for (int k = 0; k < 4; ++k) {
            const float z = -lz + 2.0f * lz * static_cast<float>(k) / 3.0f;
            mb.box({x, 0.5f * (kBlockTop + kBlockFoot), z}, {kBlock, 0.5f * (kBlockTop - kBlockFoot), kBlock}, kGoldPaint);
            ribbed({x, 0.0f, z}, {0.0f, 0.0f, 1.0f}, {sx, 0.0f, 0.0f});
            if (k == 0 || k == 3) ribbed({x, 0.0f, z}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, k == 0 ? -1.0f : 1.0f});
            std::vector<std::vector<Vector3>> rows;
            for (std::size_t j = 0; j < turned.size(); ++j) {
                const float h = turned[j].y, in = std::clamp(std::min(h - 0.200f, 0.715f - h) / 0.03f, 0.0f, 1.0f);
                std::vector<Vector3> row;
                for (int i = 0; i <= around; ++i) {
                    const float a = 2.0f * PI * static_cast<float>(i) / static_cast<float>(around);
                    const float cut = cutFlutes ? 0.0110f * in * (1.0f - std::fabs(std::sin(0.5f * kFlutes * a))) : 0.0f;
                    row.push_back({x + (turned[j].x - cut) * std::cos(a), c.floor + h * legH, z + (turned[j].x - cut) * std::sin(a)});
                }
                rows.push_back(row);
            }
            const std::size_t q = static_cast<std::size_t>(around / 2);
            skin(mb, rows, kGoldPaint, Vector3{rows[1][q].x - x, 0.0f, rows[1][q].z - z}, 1.0f, true);
            if (k < 3) board({sx * (c.halfX - face), 0.0f, z + kBlock}, {sx * (c.halfX - face), 0.0f, z + 2.0f * lz / 3.0f - kBlock}, {sx, 0.0f, 0.0f});
        }
        board({-lx + kBlock, 0.0f, sx * (c.halfZ - face)}, {lx - kBlock, 0.0f, sx * (c.halfZ - face)}, {0.0f, 0.0f, sx});
    }
}

void snookerFittings(MeshBuilder& mb, const CabinetSize& c, const TableGeometry& geom) {
    // Rails under each pocket for the balls to roll out on, held up at the end by a strap
    const int sides = c.quality >= 2 ? 8 : 5;
    for (const auto& pz : geom.pockets()) {
        const float sx = pz.mouthCenter.x < 0.0 ? -1.0f : 1.0f, sz = pz.mouthCenter.z < 0.0 ? -1.0f : 1.0f;
        const float z0 = pz.isCorner ? sz * (c.halfZ - 0.085f) : 0.0f, go = pz.isCorner ? -sz : 1.0f, x = sx * (c.halfX - 0.056f);
        for (int k = -1; k <= 1; ++k) {
            const float dx = static_cast<float>(k) * 0.024f, low = k == 0 ? 0.012f : 0.0f;
            std::vector<Vector3> path;
            for (int i = 0; i <= 8; ++i) {
                const float a = 0.5f * PI * static_cast<float>(i) / 8.0f;
                path.push_back({x + dx, -0.075f - (0.125f + low) * std::sin(a), z0 - go * 0.045f + go * 0.075f * (1.0f - std::cos(a))});
            }
            path.push_back({x + dx, -0.212f - low, z0 + go * 0.42f});
            path.push_back({x + dx, -0.200f - low, z0 + go * 0.445f});
            mb.tube(path, 0.0042f, sides, kRod);
        }
        mb.tube({{x - 0.032f, -0.196f, z0 + go * 0.445f}, {x + 0.032f, -0.196f, z0 + go * 0.445f}}, 0.0055f, sides, kBrass);
        mb.box({x, -0.140f, z0 + go * 0.445f}, {0.011f, 0.058f, 0.0016f}, kTanLeather);
    }
    // A rest on two hooks along each side
    for (const float s : {-1.0f, 1.0f}) {
        const float x = s * (c.halfX - 0.022f), y = -0.176f, za = s * -0.98f, zb = s * -0.30f; // Hooks
        for (const float z : {za, zb}) {
            std::vector<Vector3> hook{{s * (c.halfX - 0.060f), -0.080f, z}, {s * (c.halfX - 0.058f), -0.130f, z}};
            for (int i = 0; i <= 10; ++i) {
                const float a = PI * (1.0f + static_cast<float>(i) / 10.0f);
                hook.push_back({x + s * 0.018f * std::cos(a), y + 0.002f + 0.016f * std::sin(a), z});
            }
            mb.tube(hook, 0.0028f, sides, kBrass);
        }
        const float z0 = s * -1.34f, z1 = s * -0.10f;
        mb.tube({{x, y, z0}, {x, y, z1}}, 0.0085f, sides + 4, {{226, 190, 132, 255}, 0.38f, 0.0f});
        mb.tube({{x, y, z0}, {x, y, z0 + s * 0.05f}}, 0.0095f, sides + 4, kBrass);
        mb.tube({{x, y, z1 - s * 0.03f}, {x, y, z1}, {x, y, z1 + s * 0.0005f}}, 0.0095f, sides + 4, kRod);
        mb.box({x, y, z1 - s * 0.004f}, {0.0062f, 0.0062f, 0.004f}, kRod);
        mb.box({x, y, z0}, {0.011f, 0.011f, 0.006f}, kBrass);
        for (const float a : {0.25f, 0.75f})
            mb.tube({{x - 0.036f * std::cos(PI * a), y - 0.036f * std::sin(PI * a), z0}, {x + 0.036f * std::cos(PI * a), y + 0.036f * std::sin(PI * a), z0}}, 0.0042f, sides, kBrass);
    }
}

void pocketLeather(MeshBuilder& mb, const CabinetSize& c, float clothX, float clothZ, const std::vector<Vector2>& cut, bool corner, bool white) {
    const Surface& leather = white ? kWhiteLeather : kTanLeather;
    const auto pastCloth = [&](V2 p) { return std::max(std::fabs(p.x) - clothX, std::fabs(p.y) - clothZ); };
    int f = 0, l = static_cast<int>(cut.size()) - 1;
    while (f < l && pastCloth(cut[f]) < 0.0f) ++f;
    while (l > f && pastCloth(cut[l]) < 0.0f) --l;
    if (l - f < 4) return;
    constexpr float kSpare = 0.016f;
    const V2 mid = cut[(f + l) / 2];
    const float sx = mid.x < 0.0f ? -1.0f : 1.0f, sz = mid.y < 0.0f ? -1.0f : 1.0f;
    const auto onLong = [&](V2 p) { return std::fabs(p.x) - clothX > std::fabs(p.y) - clothZ; };
    // The straight edge against the wood: square to the rail, a little past the cut
    const auto edgeAt = [&](V2 p, V2 other, bool outer) {
        if (onLong(p)) {
            const float z = p.y + (p.y > other.y ? kSpare : -kSpare);
            return V2{sx * (outer ? c.halfX : clothX), corner ? sz * std::min(std::fabs(p.y) - kSpare, c.halfZ - c.shape.round) : z};
        }
        return V2{sx * std::min(std::fabs(p.x) - kSpare, c.halfX - c.shape.round), sz * (outer ? c.halfZ : clothZ)};
    };
    const V2 a = cut[f], b = cut[l];
    std::vector<V2> in{edgeAt(a, b, false)}, out{edgeAt(a, b, true)};
    in.insert(in.end(), cut.begin() + f, cut.begin() + l + 1);
    in.push_back(edgeAt(b, a, false));
    if (corner) {
        std::vector<V2> arc;
        for (int i = 0; i <= 24; ++i) {
            const float q = 0.5f * PI * static_cast<float>(i) / 24.0f;
            arc.push_back({sx * (c.halfX - c.shape.round + c.shape.round * std::cos(q)), sz * (c.halfZ - c.shape.round + c.shape.round * std::sin(q))});
        }
        if (!onLong(a)) std::reverse(arc.begin(), arc.end());
        out.insert(out.end(), arc.begin(), arc.end());
    }
    out.push_back(edgeAt(b, a, true));
    std::vector<float> shares{0.0f, 0.006f, 0.02f};
    const int m = c.quality >= 2 ? 56 : 28;
    for (int i = 2; i < m - 1; ++i) shares.push_back(static_cast<float>(i) / static_cast<float>(m));
    shares.insert(shares.end(), {0.98f, 0.994f, 1.0f});
    const auto pi = walk(in, shares), po = walk(out, shares);
    const auto outward2 = [&](V2 p) { // Out of the table at a point of its outline
        const V2 q{std::fabs(p.x) - (c.halfX - c.shape.round), std::fabs(p.y) - (c.halfZ - c.shape.round)};
        if (!corner || q.y <= 0.0f) return V2{sx, 0.0f};
        if (q.x <= 0.0f) return V2{0.0f, sz};
        const float n = std::hypot(q.x, q.y);
        return V2{sx * q.x / n, sz * q.y / n};
    };
    // (share of the way out, height over the rail); a little over the edge of the cut, in front of its lining
    const std::vector<Vector2> dome = {{-0.012f, -0.014f}, {-0.010f, -0.002f}, {0.02f, 0.0035f}, {0.07f, 0.0070f}, {0.18f, 0.0090f}, {0.45f, 0.0095f}, {0.72f, 0.0085f}, {0.88f, 0.0060f}};
    std::vector<std::vector<Vector3>> rows;
    const std::size_t n = shares.size();
    const auto low = [&](std::size_t i) { return i == 0 || i + 1 == n ? 0.0f : i == 1 || i + 2 == n ? 0.65f : 1.0f; };
    for (const auto& d : dome) {
        std::vector<Vector3> row;
        for (std::size_t i = 0; i < n; ++i)
            row.push_back({pi[i].x + (po[i].x - pi[i].x) * d.x, c.top + (d.y > 0.0f ? d.y * low(i) : d.y), pi[i].y + (po[i].y - pi[i].y) * d.x});
        rows.push_back(row);
    }
    for (const Vector2 d : {Vector2{0.001f, 0.0015f}, Vector2{0.0045f, -0.004f}, Vector2{0.006f, -0.012f}, Vector2{0.005f, -0.020f}}) { // Over the outside
        std::vector<Vector3> row;
        for (std::size_t i = 0; i < n; ++i) {
            const V2 o = outward2(po[i]);
            row.push_back({po[i].x + o.x * d.x * low(i), c.top + d.y, po[i].y + o.y * d.x * low(i)});
        }
        rows.push_back(row);
    }
    skin(mb, rows, leather, {0.0f, 1.0f, 0.0f}, 11.0f);
    // Skirt: hangs from the roll, its lower edge cut in scallops
    const int fine = c.quality >= 2 ? 144 : 72, scallops = corner ? 12 : 5;
    std::vector<float> even;
    for (int i = 0; i <= fine; ++i) even.push_back(0.015f + 0.97f * static_cast<float>(i) / static_cast<float>(fine));
    const auto ps = walk(out, even);
    std::vector<std::vector<Vector3>> hang;
    for (int k = 0; k <= 4; ++k) {
        std::vector<Vector3> row;
        for (int i = 0; i <= fine; ++i) {
            const V2 o = outward2(ps[static_cast<std::size_t>(i)]);
            const float along = PI * static_cast<float>(i) / static_cast<float>(fine), t = static_cast<float>(k) / 4.0f;
            const float y0 = c.top - 0.016f, y1 = white ? -0.052f - (corner ? 0.034f : 0.018f) * std::sin(along)
                                                        : -0.072f - 0.004f * std::sqrt(std::fabs(std::sin(static_cast<float>(scallops) * along)));
            row.push_back({ps[static_cast<std::size_t>(i)].x + o.x * (0.0035f + 0.012f * t * t), y0 + (y1 - y0) * t, ps[static_cast<std::size_t>(i)].y + o.y * (0.0035f + 0.012f * t * t)});
        }
        hang.push_back(row);
    }
    const V2 o = outward2(ps[static_cast<std::size_t>(fine / 2)]);
    skin(mb, hang, leather, {o.x, 0.0f, o.y}, 11.0f);
    for (int i = 2; i + 2 < fine; i += 3) { // Stitches under the roll
        const V2 p = ps[static_cast<std::size_t>(i)], q = ps[static_cast<std::size_t>(i + 2)], o = outward2(p), o2 = outward2(q);
        const float e = 0.0048f, y = c.top - 0.0265f, h = 0.0009f;
        mb.quad({p.x + o.x * e, y - h, p.y + o.y * e}, {q.x + o2.x * e, y - h, q.y + o2.y * e}, {q.x + o2.x * e, y + h, q.y + o2.y * e}, {p.x + o.x * e, y + h, p.y + o.y * e}, kThread);
    }
}

// ---------------------------------------------------------------------- Chinese tournament
namespace {
const Surface kSilver{{206, 204, 198, 255}, 0.46f, 0.0f};
const Surface kInk{{16, 16, 20, 255}, 0.30f, 0.0f};
const Surface kUnder{{2, 2, 2, 255}, 1.0f, 0.0f};
const Surface kCherry{{140, 14, 22, 255}, 0.24f, 0.0f};
} // namespace

void tourRailEdge(MeshBuilder& mb, const CabinetSize& c) {
    auto edge = rolledEdge(c);
    edge.insert(edge.end(), {{0.0f, 0.020f}, {-0.004f, 0.015f}, {-0.012f, 0.014f}});
    moulding(mb, c.halfX, c.halfZ, c.shape.round, c.segs(), edge, kPlain);
}

void tourBody(MeshBuilder& mb, const CabinetSize& c) {
    const auto ring = [&](const std::vector<Vector2>& p, const Surface& s) { moulding(mb, c.halfX, c.halfZ, c.shape.round, c.segs(), p, s); };
    ring({{-0.012f, 0.014f}, {-0.012f, 0.007f}, {-0.005f, 0.007f}}, kInk);            // A dark groove under the wood
    ring({{-0.005f, 0.007f}, {-c.shape.skin, 0.003f}, {-c.shape.skin, -0.053f}, {-0.005f, -0.057f}}, kSilver); // The wide silver band
    ring({{-0.005f, -0.057f}, {0.001f, -0.060f}, {0.001f, -0.070f}, {-0.006f, -0.076f}, {-0.030f, -0.078f}}, kInk);
    levelRing(mb, c, 0.028f, 0.130f, -0.0775f, kUnder); // Under it, back to the body. Seen through the pockets too: no shine
    const auto in = [&](const std::vector<Vector2>& p, const Surface& s) { moulding(mb, c.halfX - 0.100f, c.halfZ - 0.100f, 0.03f, c.segs(), p, s); };
    in({{0.008f, -0.182f}, {0.014f, -0.186f}, {0.014f, -0.212f}, {0.006f, kTourFoot + 0.004f}, {0.0f, kTourFoot - 0.009f}}, kGoldPaint);
}

void tourPanel(MeshBuilder& mb, const CabinetSize& c) {
    moulding(mb, c.halfX - 0.100f, c.halfZ - 0.100f, 0.03f, c.segs(), {{0.0f, -0.077f}, {0.0f, -0.182f}, {0.008f, -0.182f}}, kCherry);
}

void tourLegs(MeshBuilder& mb, const CabinetSize& c) {
    // Six eight-sided legs under a square post: a collar, a deep urn, a waist, a long panel and a stepped foot
    const std::vector<Vector2> legProfile = {
        {0.000f, 0.000f}, {0.090f, 0.000f}, {0.090f, 0.030f}, {0.078f, 0.050f}, {0.084f, 0.075f}, {0.076f, 0.105f}, {0.066f, 0.125f}, {0.078f, 0.300f},
        {0.074f, 0.330f}, {0.054f, 0.365f}, {0.050f, 0.420f}, {0.058f, 0.450f}, {0.076f, 0.560f}, {0.094f, 0.690f}, {0.098f, 0.760f}, {0.090f, 0.815f},
        {0.066f, 0.850f}, {0.066f, 0.875f}, {0.088f, 0.900f}, {0.088f, 0.950f}, {0.070f, 0.975f}, {0.070f, 1.000f}};
    constexpr float kPost = 0.078f, kPostFoot = -0.236f;
    const float legH = kPostFoot - c.floor, lx = c.halfX - 0.172f, lz = c.halfZ - 0.175f;
    std::vector<Vector2> prof;
    for (const auto& p : legProfile) prof.push_back({p.x, p.y * legH});
    for (const float sx : {-1.0f, 1.0f})
        for (const float z : {-lz, 0.0f, lz}) {
            mb.box({sx * lx, 0.5f * (kPostFoot - 0.078f), z}, {kPost, 0.5f * (-0.078f - kPostFoot), kPost}, kGoldPaint);
            mb.box({sx * (lx + kPost), -0.130f, z}, {0.003f, 0.036f, 0.050f}, kCherry);
            if (z != 0.0f) mb.box({sx * lx, -0.130f, z + (z > 0.0f ? kPost : -kPost)}, {0.050f, 0.036f, 0.003f}, kCherry);
            mb.lathe({sx * lx, c.floor, z}, prof, 8, kGoldPaint, false, PI / 8.0f, PI / 8.0f + 2.0f * PI);
        }
}

// ---------------------------------------------------------------------- American
float americanRailFoot(const CabinetSize& c) { return c.top - 0.034f; }

void americanRailEdge(MeshBuilder& mb, const CabinetSize& c) {
    auto edge = rolledEdge(c);
    edge.insert(edge.end(), {{0.001f, c.top - 0.020f}, {-0.001f, c.top - 0.030f}, {-c.shape.skin, americanRailFoot(c)}});
    moulding(mb, c.halfX, c.halfZ, c.shape.round, c.segs(), edge, kPlain);
}

void americanBody(MeshBuilder& mb, const CabinetSize& c) {
    moulding(mb, c.halfX, c.halfZ, c.shape.round, c.segs(),
             {{-0.006f, americanRailFoot(c)}, {-0.006f, kAmericanFoot + 0.055f}, {-0.012f, kAmericanFoot + 0.030f}, {-0.050f, kAmericanFoot}}, kBlackSatin);
    // A thin bright line along each side that steps down towards the corners
    for (int side = 0; side < 4; ++side) {
        const bool along = side < 2;
        const float s = side % 2 == 0 ? 1.0f : -1.0f;
        const float reach = (along ? c.halfZ : c.halfX) - c.shape.round - 0.02f, face = (along ? c.halfX : c.halfZ) - 0.0045f;
        const auto at = [&](float q, float y) { return along ? Vector3{s * face, y, q} : Vector3{q, y, s * face}; };
        const float hi = -0.075f, lo = -0.150f, w = 0.0035f, mid = reach - (along ? 0.42f : 0.20f), step = 0.075f;
        const auto line = [&](float q0, float y0, float q1, float y1, float h) { mb.quad(at(q0, y0 - h), at(q1, y1 - h), at(q1, y1 + h), at(q0, y0 + h), kBrushed); };
        line(-mid, hi, mid, hi, w);
        for (const float e : {-1.0f, 1.0f}) {
            line(e * mid, hi, e * (mid + step), lo, w * 1.4f);
            line(e * (mid + step), lo, e * reach, lo, w);
            line(e * (mid + step + 0.05f), lo + 0.016f, e * reach, lo + 0.016f, w * 0.45f);
        }
    }
}

void americanLegs(MeshBuilder& mb, const CabinetSize& c) {
    levelRing(mb, c, 0.050f, 0.120f, kAmericanFoot, kBlackSatin); // Under the body
    // Four slabs that lean out to the corners, each on a metal shoe, with a beam between them
    const float under = kAmericanFoot - 0.002f;
    const float tx = c.halfX - 0.27f, tz = c.halfZ - 0.43f, fx = c.halfX - 0.19f, fz = c.halfZ - 0.24f;
    for (const float sx : {-1.0f, 1.0f})
        for (const float sz : {-1.0f, 1.0f}) {
            const auto ring = [&](float t, float grow) { // t: 0 at the floor, 1 under the cabinet
                const float cx = sx * (fx + (tx - fx) * t), cz = sz * (fz + (tz - fz) * t);
                const float hx = 0.052f + 0.030f * t + grow, hz = 0.062f + 0.085f * t + grow, y = c.floor + (under - c.floor) * t;
                return std::array<Vector3, 4>{{{cx - hx, y, cz - hz}, {cx + hx, y, cz - hz}, {cx + hx, y, cz + hz}, {cx - hx, y, cz + hz}}};
            };
            const auto part = [&](float t0, float t1, float grow, const Surface& s) {
                const auto lo = ring(t0, grow), hi = ring(t1, grow);
                for (std::size_t i = 0; i < 4; ++i) mb.quad(lo[(i + 1) % 4], lo[i], hi[i], hi[(i + 1) % 4], s);
                mb.quad(hi[0], hi[1], hi[2], hi[3], s);
            };
            part(0.0f, 0.02f, -0.012f, kPocketRubber);
            part(0.02f, 0.13f, 0.003f, kBrushed);
            part(0.13f, 1.0f, 0.0f, kBlackSatin);
            // A bright edge up the outer face
            const auto lo = ring(0.13f, 0.0015f), hi = ring(1.0f, 0.0015f);
            const std::size_t p = sx > 0.0f ? 1 : 0, q = sx > 0.0f ? 2 : 3;
            const float e0 = sz > 0.0f ? 0.80f : 0.12f, e1 = e0 + 0.08f;
            mb.quad(Vector3Lerp(lo[p], lo[q], e0), Vector3Lerp(lo[p], lo[q], e1), Vector3Lerp(hi[p], hi[q], e1), Vector3Lerp(hi[p], hi[q], e0), kBrushed);
        }
    for (const float s : {-1.0f, 1.0f}) mb.box({0.0f, under - 0.05f, s * tz}, {tx, 0.05f, 0.05f}, kBlackSatin);
    mb.box({0.0f, under - 0.05f, 0.0f}, {0.06f, 0.05f, tz}, kBlackSatin);
}

} // namespace snooker::renderer
