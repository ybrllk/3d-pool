#include "app/renderer/procedural_textures.hpp"

#include "app/rooms/letters.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace snooker::renderer::proctex {

using letters::textDistance;

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kStrokeHalf = 0.078f; // Glyph stroke half-width (glyph height = 1)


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
    // Across the band (down the picture) it runs from the lip in the pocket to the outer edge, with a row of stitches
    // beside each; along it one picture is about 55 mm.
    Image img = makeImage(size, size);
    const Color cream{232, 220, 196, 255}, shade{190, 172, 142, 255}, thread{246, 238, 218, 255}, dark{96, 78, 54, 255};
    constexpr int kStitches = 7;
    for (int j = 0; j < size; ++j) {
        for (int i = 0; i < size; ++i) {
            const float x = static_cast<float>(i) / static_cast<float>(size), y = static_cast<float>(j) / static_cast<float>(size);
            // Pebbled: cells with dark creases between them. The noise is folded so that the picture repeats along the band.
            const float fold = std::fabs(x * 2.0f - 1.0f);
            const float n = fbm(fold * 14.0f, y * 28.0f, 3), crease = std::fabs(fbm(fold * 22.0f + 9.0f, y * 44.0f, 3) - 0.44f);
            Color c = lerpColor(shade, cream, 0.45f + 0.75f * n);
            c = lerpColor(c, shade, std::clamp(1.0f - crease * 16.0f, 0.0f, 1.0f) * 0.55f);
            for (const float row : {0.60f, 0.82f}) {
                const float off = std::fabs(y - row);
                c = lerpColor(c, dark, std::clamp(1.0f - off / 0.030f, 0.0f, 1.0f) * 0.45f); // The groove they lie in
                const float along = std::fabs(x * kStitches - std::floor(x * kStitches) - 0.5f);
                if (along < 0.33f && off < 0.014f) c = lerpColor(c, thread, 0.9f);
                else if (along >= 0.33f && along < 0.42f && off < 0.014f) c = lerpColor(c, dark, 0.8f); // Where the thread goes in
            }
            c = lerpColor(c, dark, std::clamp((y - 0.90f) / 0.10f, 0.0f, 1.0f) * 0.6f);
            setPixel(img, i, j, c);
        }
    }
    return img;
}

Image softGlow(int size) {
    Image img = makeImage(size, size);
    auto* px = static_cast<Color*>(img.data);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size) * 2.0f - 1.0f, v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size) * 2.0f - 1.0f;
            const float in = std::max(0.0f, 1.0f - u * u - v * v), light = in * in * 255.0f;
            const float grain = (hash2(x, y) - 0.5f) * 8.0f * std::min(1.0f, light / 8.0f); // Or its few shades show as rings
            px[y * size + x].a = static_cast<unsigned char>(std::clamp(light + grain, 0.0f, 255.0f));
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
