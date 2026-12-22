#include "app/renderer/procedural_textures.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace snooker::renderer::proctex {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kStrokeHalf = 0.078f; // Glyph stroke half-width (glyph height = 1)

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

// ---------------------------------------------------------------- noise
float hash2(int x, int y) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFFFFu) / static_cast<float>(0xFFFFFF);
}
float vnoise(float x, float y) {
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    const float fx = x - ix, fy = y - iy;
    const float ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
    const float a = hash2(ix, iy), b = hash2(ix + 1, iy), c = hash2(ix, iy + 1), d = hash2(ix + 1, iy + 1);
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
}
float fbm(float x, float y, int oct) {
    float s = 0.0f, amp = 0.5f;
    for (int i = 0; i < oct; ++i) {
        s += amp * vnoise(x, y);
        x *= 2.03f;
        y *= 2.03f;
        amp *= 0.5f;
    }
    return s;
}

Color lerpColor(Color a, Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return Color{static_cast<unsigned char>(a.r + (b.r - a.r) * t),
                 static_cast<unsigned char>(a.g + (b.g - a.g) * t),
                 static_cast<unsigned char>(a.b + (b.b - a.b) * t),
                 static_cast<unsigned char>(a.a + (b.a - a.a) * t)};
}

Image makeImage(int w, int h) { return GenImageColor(w, h, WHITE); }

void setPixel(Image& img, int x, int y, Color c) {
    static_cast<Color*>(img.data)[y * img.width + x] = c;
}

float angleBetween(Vector3 a, Vector3 b) {
    return std::acos(std::clamp(Vector3DotProduct(a, b), -1.0f, 1.0f));
}

} // namespace

Vector3 directionFromUV(float u, float v) {
    const float phi = (u - 0.5f) * 2.0f * kPi;
    const float theta = v * kPi;
    return Vector3{std::sin(theta) * std::cos(phi), std::cos(theta), std::sin(theta) * std::sin(phi)};
}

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

Color poolBallColor(int number) {
    switch ((number - 1) % 8 + 1) {
        case 1: return Color{250, 196, 18, 255};  // Yellow
        case 2: return Color{22, 64, 168, 255};   // Blue
        case 3: return Color{212, 32, 28, 255};   // Red
        case 4: return Color{92, 38, 140, 255};   // Purple
        case 5: return Color{240, 110, 20, 255};  // Orange
        case 6: return Color{18, 122, 62, 255};   // Green
        case 7: return Color{128, 26, 30, 255};   // Maroon
        default: return Color{18, 18, 20, 255};   // Black (8)
    }
}

Image poolBall(int number, int width) {
    const int W = width, H = width / 2;
    Image img = makeImage(W, H);
    const Color base = poolBallColor(number);
    const Color white{246, 244, 236, 255};
    const Color ink{22, 22, 24, 255};
    const bool stripe = number >= 9;
    const float circleR = 0.44f;           // Angular radius of the number disc
    const float stripeHalf = 0.50f;        // |y| below which the stripe band runs
    const float px = kPi / static_cast<float>(H); // Angular size of one texel
    const std::string label = std::to_string(number);
    float labelW = 0.0f;
    textDistance(label, 0.0f, 0.0f, &labelW);
    const float glyphScale = 1.12f;        // Glyph height in disc units (disc radius = 1)
    const float sinR = std::sin(circleR);

    for (int j = 0; j < H; ++j) {
        for (int i = 0; i < W; ++i) {
            const Vector3 d = directionFromUV((i + 0.5f) / W, (j + 0.5f) / H);
            Color c = base;
            if (stripe) {
                // Anti-aliased band edge (in angle from the equator)
                const float lat = std::asin(std::clamp(d.y, -1.0f, 1.0f));
                const float edge = std::asin(stripeHalf);
                const float t = std::clamp((std::fabs(lat) - edge) / px * 0.5f + 0.5f, 0.0f, 1.0f);
                c = lerpColor(base, white, t);
            }
            for (int side = -1; side <= 1; side += 2) {
                const Vector3 axis{static_cast<float>(side), 0.0f, 0.0f};
                const float ang = angleBetween(d, axis);
                if (ang > circleR + 2.0f * px) continue;
                const float cov = std::clamp((circleR - ang) / px * 0.5f + 0.5f, 0.0f, 1.0f);
                Color disc = white;
                const Vector3 right{0.0f, 0.0f, -static_cast<float>(side)};
                const float s = Vector3DotProduct(d, right) / sinR;
                const float t = d.y / sinR;
                const float gx = s / glyphScale + labelW * 0.5f;
                const float gy = t / glyphScale + 0.5f;
                const float dist = textDistance(label, gx, gy) - kStrokeHalf;
                const float pxg = px / sinR / glyphScale;
                const float ink01 = std::clamp(0.5f - dist / (1.5f * pxg), 0.0f, 1.0f);
                disc = lerpColor(white, ink, ink01);
                c = lerpColor(c, disc, cov);
            }
            setPixel(img, i, j, c);
        }
    }
    return img;
}

Image cueBall(int width) {
    const int W = width, H = width / 2;
    Image img = makeImage(W, H);
    const Color white{248, 246, 240, 255};
    const Color red{196, 22, 34, 255};
    const float dotR = 0.13f;
    const float px = kPi / static_cast<float>(H);
    const Vector3 axes[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (int j = 0; j < H; ++j) {
        for (int i = 0; i < W; ++i) {
            const Vector3 d = directionFromUV((i + 0.5f) / W, (j + 0.5f) / H);
            Color c = white;
            for (const auto& a : axes) {
                const float ang = angleBetween(d, a);
                if (ang < dotR + 2.0f * px) {
                    c = lerpColor(c, red, std::clamp((dotR - ang) / px * 0.5f + 0.5f, 0.0f, 1.0f));
                }
            }
            setPixel(img, i, j, c);
        }
    }
    return img;
}

Image plainBall(Color c, int width) { return GenImageColor(width, width / 2, c); }

Image espressoWood(int width, int height) {
    Image img = makeImage(width, height);
    const Color dark{30, 17, 11, 255}, mid{54, 31, 20, 255}, light{78, 47, 30, 255};
    for (int j = 0; j < height; ++j) {
        for (int i = 0; i < width; ++i) {
            const float x = static_cast<float>(i) / width, y = static_cast<float>(j) / height;
            const float warp = fbm(x * 3.0f, y * 1.5f, 4) * 6.0f;
            const float grain = 0.5f + 0.5f * std::sin((y * 38.0f + warp) * kPi);
            const float fine = fbm(x * 220.0f, y * 14.0f, 3);
            Color c = lerpColor(dark, mid, grain * 0.8f + fine * 0.3f);
            c = lerpColor(c, light, std::pow(std::max(0.0f, grain - 0.75f) * 4.0f, 2.0f) * 0.35f);
            setPixel(img, i, j, c);
        }
    }
    return img;
}

Image nameplate(const std::string& text, int width, int height) {
    Image img = makeImage(width, height);
    const Color gold{214, 178, 104, 255}, goldDark{168, 132, 70, 255}, ink{30, 24, 18, 255};
    float textW = 0.0f;
    textDistance(text, 0.0f, 0.0f, &textW);
    const float aspect = static_cast<float>(width) / height;
    // Text height as a fraction of the plate, shrunk so a long name clears the border
    const float glyphH = std::min(0.56f, (aspect - 0.42f) / std::max(textW, 0.1f));
    const float pxg = 1.0f / (height * glyphH);          // One texel in glyph units
    for (int j = 0; j < height; ++j) {
        for (int i = 0; i < width; ++i) {
            const float u = (i + 0.5f) / width, v = (j + 0.5f) / height;
            const float brushed = fbm(u * 2.0f, v * 90.0f, 3);
            Color c = lerpColor(goldDark, gold, 0.55f + 0.45f * brushed);
            // Engraved double border
            const float ex = std::min(u, 1.0f - u) * aspect, ey = std::min(v, 1.0f - v);
            const float edge = std::min(ex, ey);
            const float bpx = 1.0f / height;
            if (std::fabs(edge - 0.07f) < 0.012f + bpx) c = lerpColor(c, ink, 0.85f);
            if (edge < 0.025f) c = lerpColor(c, goldDark, 0.6f);
            // Lettering, centred; image row 0 is the top of the plate
            const float gx = (u - 0.5f) * aspect / glyphH + textW * 0.5f;
            const float gy = (0.5f - v) / glyphH + 0.5f;
            const float dist = textDistance(text, gx, gy) - 0.068f;
            const float a = std::clamp(0.5f - dist / (1.5f * pxg), 0.0f, 1.0f);
            c = lerpColor(c, ink, a);
            setPixel(img, i, j, c);
        }
    }
    return img;
}

Image leather(int size) {
    Image img = makeImage(size, size);
    const Color cream{232, 219, 192, 255}, shade{204, 188, 158, 255};
    for (int j = 0; j < size; ++j) {
        for (int i = 0; i < size; ++i) {
            const float x = static_cast<float>(i) / size, y = static_cast<float>(j) / size;
            const float n = fbm(x * 40.0f, y * 40.0f, 4);
            setPixel(img, i, j, lerpColor(shade, cream, 0.35f + 0.65f * n));
        }
    }
    return img;
}

Texture2D upload(Image img, bool repeatU) {
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    if (t.id == 0) return t;
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_8X);
    SetTextureWrap(t, repeatU ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
    return t;
}

} // namespace snooker::renderer::proctex
