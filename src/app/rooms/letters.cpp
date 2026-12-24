#include "app/rooms/letters.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::letters {

namespace {

constexpr float kPi = 3.14159265358979f;

struct V2 {
    float x, y;
};

float segDist(V2 p, V2 a, V2 b) {
    const float px = p.x - a.x, py = p.y - a.y, bx = b.x - a.x, by = b.y - a.y;
    const float h = std::clamp((px * bx + py * by) / (bx * bx + by * by), 0.0f, 1.0f);
    return std::hypot(px - bx * h, py - by * h);
}

// Arc from angle a0 (degrees) sweeping `sweep` degrees (negative = clockwise).
float arcDist(V2 p, V2 c, float r, float a0Deg, float sweepDeg) {
    const float dx = p.x - c.x, dy = p.y - c.y;
    float ang = std::atan2(dy, dx) * 180.0f / kPi;
    const float a0 = a0Deg;
    // Normalised position of `ang` along the sweep
    float rel = ang - a0;
    if (sweepDeg >= 0.0f) {
        while (rel < 0.0f) rel += 360.0f;
        while (rel >= 360.0f) rel -= 360.0f;
        if (rel <= sweepDeg) return std::fabs(std::hypot(dx, dy) - r);
    } else {
        while (rel > 0.0f) rel -= 360.0f;
        while (rel <= -360.0f) rel += 360.0f;
        if (rel >= sweepDeg) return std::fabs(std::hypot(dx, dy) - r);
    }
    const float e0 = a0 * kPi / 180.0f, e1 = (a0 + sweepDeg) * kPi / 180.0f;
    const V2 p0{c.x + r * std::cos(e0), c.y + r * std::sin(e0)};
    const V2 p1{c.x + r * std::cos(e1), c.y + r * std::sin(e1)};
    return std::min(std::hypot(p.x - p0.x, p.y - p0.y), std::hypot(p.x - p1.x, p.y - p1.y));
}

float ringDist(V2 p, V2 c, float r) { return std::fabs(std::hypot(p.x - c.x, p.y - c.y) - r); }

float ellipseDist(V2 p, V2 c, float rx, float ry) {
    const float qx = (p.x - c.x) / rx, qy = (p.y - c.y) / ry;
    return std::fabs(std::hypot(qx, qy) - 1.0f) * std::min(rx, ry);
}

float glyphAdvance(char c) {
    switch (c) {
        case 'O': case 'Q': return 0.66f;
        case 'Y': case 'A': return 0.64f;
        case 'I': return 0.24f;
        case 'L': case 'E': return 0.54f;
        case ' ': return 0.30f;
        case '1': return 0.48f;
        default: return 0.60f;
    }
}

} // namespace

float glyphDistance(char c, float x, float y) {
    const V2 p{x, y};
    float d = 1e9f;
    auto seg = [&](float ax, float ay, float bx, float by) { d = std::min(d, segDist(p, {ax, ay}, {bx, by})); };
    auto arc = [&](float cx, float cy, float r, float a0, float sw) { d = std::min(d, arcDist(p, {cx, cy}, r, a0, sw)); };
    auto ring = [&](float cx, float cy, float r) { d = std::min(d, ringDist(p, {cx, cy}, r)); };
    auto ell = [&](float cx, float cy, float rx, float ry) { d = std::min(d, ellipseDist(p, {cx, cy}, rx, ry)); };
    switch (c) {
        case '0': ell(0.30f, 0.50f, 0.22f, 0.40f); break;
        case '1': seg(0.30f, 0.0f, 0.30f, 1.0f); seg(0.30f, 1.0f, 0.10f, 0.82f); break;
        case '2':
            arc(0.30f, 0.71f, 0.22f, 165.0f, -205.0f);
            seg(0.4685f, 0.5686f, 0.07f, 0.0f);
            seg(0.07f, 0.0f, 0.55f, 0.0f);
            break;
        case '3':
            arc(0.29f, 0.76f, 0.20f, 160.0f, -250.0f);
            arc(0.29f, 0.29f, 0.27f, 90.0f, -255.0f);
            break;
        case '4': seg(0.44f, 0.0f, 0.44f, 1.0f); seg(0.44f, 1.0f, 0.04f, 0.33f); seg(0.04f, 0.33f, 0.58f, 0.33f); break;
        case '5':
            seg(0.52f, 1.0f, 0.13f, 1.0f);
            seg(0.13f, 1.0f, 0.10f, 0.55f);
            arc(0.30f, 0.32f, 0.26f, 128.0f, -275.0f);
            break;
        case '6': ring(0.30f, 0.29f, 0.25f); seg(0.47f, 0.99f, 0.07f, 0.36f); break;
        case '7': seg(0.05f, 1.0f, 0.56f, 1.0f); seg(0.56f, 1.0f, 0.20f, 0.0f); break;
        case '8': ring(0.30f, 0.77f, 0.20f); ring(0.30f, 0.29f, 0.25f); break;
        case '9': ring(0.30f, 0.71f, 0.25f); seg(0.53f, 0.64f, 0.13f, 0.01f); break;
        case 'A': seg(0.04f, 0.0f, 0.32f, 1.0f); seg(0.60f, 0.0f, 0.32f, 1.0f); seg(0.15f, 0.36f, 0.49f, 0.36f); break;
        case 'B':
            seg(0.08f, 0.0f, 0.08f, 1.0f);
            seg(0.08f, 1.0f, 0.30f, 1.0f);
            seg(0.08f, 0.54f, 0.30f, 0.54f);
            seg(0.08f, 0.0f, 0.30f, 0.0f);
            arc(0.30f, 0.77f, 0.23f, 90.0f, -180.0f);
            arc(0.30f, 0.27f, 0.27f, 90.0f, -180.0f);
            break;
        case 'C': case 'G':
            arc(0.31f, 0.74f, 0.26f, 180.0f, -145.0f);
            seg(0.05f, 0.74f, 0.05f, 0.26f);
            arc(0.31f, 0.26f, 0.26f, 180.0f, c == 'G' ? 180.0f : 145.0f);
            if (c == 'G') {
                seg(0.57f, 0.26f, 0.57f, 0.46f);
                seg(0.57f, 0.46f, 0.36f, 0.46f);
            }
            break;
        case 'E':
            seg(0.08f, 0.0f, 0.08f, 1.0f);
            seg(0.08f, 1.0f, 0.50f, 1.0f);
            seg(0.08f, 0.52f, 0.44f, 0.52f);
            seg(0.08f, 0.0f, 0.50f, 0.0f);
            break;
        case 'H': seg(0.08f, 0.0f, 0.08f, 1.0f); seg(0.52f, 0.0f, 0.52f, 1.0f); seg(0.08f, 0.52f, 0.52f, 0.52f); break;
        case 'I': seg(0.12f, 0.0f, 0.12f, 1.0f); break;
        case 'K': seg(0.08f, 0.0f, 0.08f, 1.0f); seg(0.54f, 1.0f, 0.08f, 0.38f); seg(0.24f, 0.60f, 0.57f, 0.0f); break;
        case 'L': seg(0.08f, 0.0f, 0.08f, 1.0f); seg(0.08f, 0.0f, 0.50f, 0.0f); break;
        case 'T': seg(0.30f, 0.0f, 0.30f, 1.0f); seg(0.03f, 1.0f, 0.57f, 1.0f); break;
        case 'J':
            seg(0.46f, 1.0f, 0.46f, 0.28f);
            arc(0.27f, 0.28f, 0.19f, 0.0f, -180.0f);
            seg(0.24f, 1.0f, 0.58f, 1.0f);
            break;
        case 'O': ell(0.33f, 0.50f, 0.26f, 0.40f); break;
        case 'Q': ell(0.33f, 0.50f, 0.26f, 0.40f); seg(0.38f, 0.22f, 0.62f, -0.06f); break;
        case 'Y': seg(0.04f, 1.0f, 0.32f, 0.50f); seg(0.60f, 1.0f, 0.32f, 0.50f); seg(0.32f, 0.50f, 0.32f, 0.0f); break;
        default: break;
    }
    return d;
}

float textDistance(const std::string& text, float x, float y, float* totalWidth) {
    constexpr float kGap = 0.10f;
    float w = 0.0f;
    for (std::size_t i = 0; i < text.size(); ++i) w += glyphAdvance(text[i]) + (i + 1 < text.size() ? kGap : 0.0f);
    if (totalWidth) *totalWidth = w;
    float d = 1e9f, pen = 0.0f;
    for (char c : text) {
        const float adv = glyphAdvance(c);
        if (x > pen - 0.3f && x < pen + adv + 0.3f) d = std::min(d, glyphDistance(c, x - pen, y));
        pen += adv + kGap;
    }
    return d;
}

} // namespace snooker::letters
