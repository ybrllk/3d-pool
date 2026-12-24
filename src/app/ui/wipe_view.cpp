#include "app/ui/wipe_view.hpp"

#include "app/renderer/procedural_textures.hpp"
#include "app/ui/theme.hpp"

#include <rlgl.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

// raylib keeps its OpenGL functions to itself; this is the loader inside it (see renderer/scene_target.cpp).
extern "C" {
using PoolCopyTexSubImage2D = void (*)(unsigned int, int, int, int, int, int, int, int);
extern PoolCopyTexSubImage2D glad_glCopyTexSubImage2D;
}

namespace snooker::ui {

using namespace theme;

namespace {

constexpr float kPi = 3.14159265f;

struct V3 {
    float x, y, z;
};

// The bands of colour behind each ball, from the top down.
std::array<ImU32, 6> bands(Wipe::Ball b) {
    switch (b) {
        case Wipe::Ball::Nine: return {rgb(242, 183, 28), kWhite, kOrange, rgb(242, 183, 28), kInk, rgb(255, 214, 92)};
        case Wipe::Ball::GoldNine: return {rgb(217, 170, 76), kRed, rgb(255, 226, 150), kInk, rgb(217, 170, 76), rgb(140, 20, 28)};
        case Wipe::Ball::Red:
            return {snookerBallColor(BallColor::Yellow), snookerBallColor(BallColor::Green), snookerBallColor(BallColor::Brown),
                    snookerBallColor(BallColor::Blue),   snookerBallColor(BallColor::Pink),  snookerBallColor(BallColor::Black)};
        case Wipe::Ball::Eight: break;
    }
    return {kInk, kWhite, kSlate, kInk, kBlue, kInkHover};
}

constexpr int kGoldNine = 109;
// The nine of the tournament game, which counts double: its band in red and the rest in gold.
Image goldNine(int width) {
    Image img = renderer::proctex::poolBall(9, width);
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    auto* px = static_cast<Color*>(img.data);
    const auto mix = [](float a, float b, float t) { return static_cast<unsigned char>(a + (b - a) * t); };
    for (int j = 0; j < img.height; ++j) {
        const bool band = std::abs(std::cos(kPi * (static_cast<float>(j) + 0.5f) / static_cast<float>(img.height))) < 0.52f;
        for (int i = 0; i < img.width; ++i) {
            Color& c = px[j * img.width + i];
            if (c.r < 200) continue; // The number
            const float white = std::clamp((static_cast<float>(c.b) - 28.0f) / 208.0f, 0.0f, 1.0f); // How much of it is not yellow
            c = band ? Color{mix(150, 250, white), mix(18, 240, white), mix(28, 214, white), 255} : Color{mix(150, 226, white), mix(18, 178, white), mix(28, 78, white), 255};
        }
    }
    return img;
}

Image paintBall(int number) {
    constexpr int kWidth = 2048;
    if (number == 0) return GenImageColor(4, 4, Color{196, 24, 32, 255});
    return number == kGoldNine ? goldNine(kWidth) : renderer::proctex::poolBall(number, kWidth);
}

} // namespace

void rollingBall(ImDrawList* dl, unsigned int texture, ImVec2 c, float r, float turn) {
    constexpr int kRings = 18, kParts = 56;
    // It rolls to the right and a little towards the player, who looks down on it
    const float tilt = 0.45f, ct = std::cos(turn), st = std::sin(turn);
    const V3 axis{0.0f, std::cos(tilt), -std::sin(tilt)}; // Screen: right, up, towards the player
    const auto unrolled = [&](V3 p) { // Where that point was before it rolled
        const float dot = p.x * axis.x + p.y * axis.y + p.z * axis.z;
        const V3 cross{axis.y * p.z - axis.z * p.y, axis.z * p.x - axis.x * p.z, axis.x * p.y - axis.y * p.x};
        return V3{p.x * ct - cross.x * st + axis.x * dot * (1 - ct), p.y * ct - cross.y * st + axis.y * dot * (1 - ct), p.z * ct - cross.z * st + axis.z * dot * (1 - ct)};
    };
    struct Corner {
        ImVec2 at, uv;
        ImU32 col;
    };
    const auto corner = [&](int ring, int part) {
        const float share = std::sin(0.5f * kPi * static_cast<float>(ring) / kRings), a = 2.0f * kPi * static_cast<float>(part) / kParts;
        const V3 n{share * std::cos(a), share * std::sin(a), std::sqrt(std::max(0.0f, 1.0f - share * share))};
        const V3 d = unrolled(n);
        // The ball's own directions: +x out of its number, y up, and z to the left of someone reading it
        const float u = std::atan2(-d.x, d.z) / (2.0f * kPi) + 0.5f, v = std::acos(std::clamp(d.y, -1.0f, 1.0f)) / kPi;
        const float lit = std::max(0.0f, -0.42f * n.x + 0.62f * n.y + 0.66f * n.z), rim = std::pow(1.0f - n.z, 3.0f);
        const int grey = static_cast<int>(255.0f * std::clamp(0.34f + 0.72f * lit - 0.30f * rim, 0.0f, 1.0f));
        return Corner{ImVec2(c.x + r * n.x, c.y - r * n.y), ImVec2(u, v), rgb(grey, grey, grey)};
    };
    const auto triangle = [&](Corner a, Corner b, Corner d) {
        for (Corner* k : {&b, &d}) { // Across the edge of the picture
            if (k->uv.x - a.uv.x > 0.5f) k->uv.x -= 1.0f;
            if (a.uv.x - k->uv.x > 0.5f) k->uv.x += 1.0f;
        }
        const auto first = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
        for (const Corner& k : {a, b, d}) dl->PrimWriteVtx(k.at, k.uv, k.col);
        for (int i = 0; i < 3; ++i) dl->PrimWriteIdx(static_cast<ImDrawIdx>(first + i));
    };
    dl->AddCircleFilled(c, r + 1.0f, rgb(20, 20, 24), kParts * 2);
    dl->PushTextureID(static_cast<ImTextureID>(texture));
    dl->PrimReserve(kRings * kParts * 6, kRings * kParts * 6);
    for (int ring = 0; ring < kRings; ++ring)
        for (int part = 0; part < kParts; ++part) {
            triangle(corner(ring, part), corner(ring + 1, part), corner(ring + 1, part + 1));
            triangle(corner(ring, part), corner(ring + 1, part + 1), corner(ring, part + 1));
        }
    dl->PopTextureID();
    // The lamp in it
    const ImVec2 lamp[4] = {{c.x - 0.52f * r, c.y - 0.60f * r}, {c.x - 0.16f * r, c.y - 0.72f * r}, {c.x - 0.12f * r, c.y - 0.61f * r}, {c.x - 0.47f * r, c.y - 0.48f * r}};
    dl->AddConvexPolyFilled(lamp, 4, withAlpha(kWhite, 0.6f));
}

void WipeView::takePicture() {
    const int w = GetRenderWidth(), h = GetRenderHeight();
    if (w <= 0 || h <= 0) return;
    if (picture_.width != w || picture_.height != h) {
        drop();
        picture_.id = rlLoadTexture(nullptr, w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8, 1);
        picture_.width = w, picture_.height = h, picture_.mipmaps = 1, picture_.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8;
        SetTextureFilter(picture_, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(picture_, TEXTURE_WRAP_CLAMP);
    }
    if (glad_glCopyTexSubImage2D == nullptr) return drop();
    rlDrawRenderBatchActive();
    rlEnableTexture(picture_.id);
    glad_glCopyTexSubImage2D(0x0DE1 /* GL_TEXTURE_2D */, 0, 0, 0, 0, 0, w, h);
    rlDisableTexture();
}

void WipeView::drop() {
    if (picture_.id != 0) UnloadTexture(picture_);
    picture_ = {};
}

void WipeView::shutdown() {
    drop();
    for (Ball& b : balls_) {
        if (b.coming.valid()) UnloadImage(b.coming.get());
        if (b.picture.id != 0) UnloadTexture(b.picture);
        b = Ball{};
    }
}

unsigned int WipeView::ball(int number) {
    const auto at = std::find(kBalls.begin(), kBalls.end(), number);
    if (at == kBalls.end()) return 0;
    Ball& b = balls_[static_cast<std::size_t>(at - kBalls.begin())];
    if (b.picture.id == 0) b.picture = renderer::proctex::upload(b.coming.valid() ? b.coming.get() : paintBall(number));
    return b.picture.id;
}

void WipeView::prepare() {
    for (std::size_t i = 0; i < kBalls.size(); ++i) {
        Ball& b = balls_[i];
        if (b.picture.id != 0) continue;
        if (!b.coming.valid()) b.coming = std::async(std::launch::async, paintBall, kBalls[i]);
        else if (b.coming.wait_for(std::chrono::seconds(0)) == std::future_status::ready) ball(kBalls[i]);
        return; // One at a time
    }
}

void WipeView::draw(ImDrawList* dl, const Wipe& w) {
    if (!w.on() || picture_.id == 0) return;
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const auto picture = static_cast<ImTextureID>(picture_.id);
    if (w.kind == Wipe::Kind::Ball) {
        const BallWipe b = ballWipeAt(w, size.x, size.y);
        if (b.x < size.x) {
            const float x = std::max(0.0f, b.x);
            dl->AddImage(picture, ImVec2(x, 0.0f), size, ImVec2(x / size.x, 1.0f), ImVec2(1.0f, 0.0f));
        }
        const auto colours = bands(w.ball);
        const float high = size.y / static_cast<float>(colours.size());
        for (std::size_t i = 0; i < colours.size(); ++i) {
            const float y = high * static_cast<float>(i), left = b.x - b.tail[i];
            dl->AddRectFilled(ImVec2(left, y - 0.5f), ImVec2(b.x, y + high + 0.5f), colours[i], 0.5f * high, ImDrawFlags_RoundCornersLeft);
        }
        dl->AddCircleFilled(ImVec2(b.x + 0.03f * b.r, b.y), b.r * 1.03f, withAlpha(rgb(0, 0, 0), 0.25f), 96);
        rollingBall(dl, ball(w.ball == Wipe::Ball::Eight ? 8 : w.ball == Wipe::Ball::Red ? 0 : w.ball == Wipe::Ball::GoldNine ? kGoldNine : 9), ImVec2(b.x, b.y), b.r, b.turn);
        return;
    }
    const float r = circleWipeAt(w, size.x, size.y), rim = rimWidth(w, size.y), reach = 2.0f * (size.x + size.y);
    const ImVec2 c(w.x * size.x, w.y * size.y);
    constexpr int kParts = 96;
    const bool outside = w.kind == Wipe::Kind::Open; // The old picture is
    const auto at = [&](int i, float radius) {
        const float a = 2.0f * kPi * static_cast<float>(i) / kParts;
        return ImVec2(c.x + radius * std::cos(a), c.y + radius * std::sin(a));
    };
    dl->PushTextureID(picture);
    dl->PrimReserve(kParts * 6, (kParts + 1) * 2);
    const auto first = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
    for (int i = 0; i <= kParts; ++i)
        for (const ImVec2 p : {at(i, outside ? r : 0.0f), at(i, outside ? reach : r)}) dl->PrimWriteVtx(p, ImVec2(p.x / size.x, 1.0f - p.y / size.y), kWhite);
    for (int i = 0; i < kParts; ++i)
        for (const int v : {0, 1, 3, 0, 3, 2}) dl->PrimWriteIdx(static_cast<ImDrawIdx>(first + 2 * i + v));
    dl->PopTextureID();
    const ImU32 colour = w.rim == 0 ? kWhite : poolBallColor(w.rim);
    if (r > 0.0f) dl->AddCircle(c, r, colour, kParts, rim);
}

} // namespace snooker::ui
