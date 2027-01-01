#include "app/ui/board_paint.hpp"

#include "app/ui/fonts_data.hpp"
#include "app/ui/imgui_raylib.hpp"

#include <imgui.h>
#include <imgui_internal.h> // UTF-8

#include <algorithm>
#include <cmath>

namespace snooker::ui {
namespace {

// Letters of its own, as large as the screen needs them, and only those that stand on it
struct Letters {
    ImFontAtlas atlas;
    ImFont* font = nullptr;
    unsigned char* dots = nullptr;
    int wide = 0, high = 0;

    explicit Letters(const std::string& written) {
        ImFontGlyphRangesBuilder b;
        b.AddText(written.c_str());
        b.AddText("0123456789");
        ImVector<ImWchar> ranges;
        b.BuildRanges(&ranges);
        constexpr float kSize = 190.0f;
        ImFontConfig cfg{};
        cfg.OversampleH = cfg.OversampleV = 1;
        font = atlas.AddFontFromMemoryCompressedTTF(fonts::kRubikBlack_compressed_data, static_cast<int>(fonts::kRubikBlack_compressed_size), kSize, &cfg, ranges.Data);
        cfg.MergeMode = true;
        atlas.AddFontFromMemoryCompressedTTF(fonts::kTitleSC_compressed_data, static_cast<int>(fonts::kTitleSC_compressed_size), kSize * 1.1f, &cfg, ranges.Data);
        const bool foreign = std::any_of(written.begin(), written.end(), [](char c) { return static_cast<unsigned char>(c) >= 0x80; });
        const auto others = foreign ? systemFonts() : std::vector<std::vector<char>>{};
        cfg.FontDataOwnedByAtlas = false;
        for (const auto& f : others) atlas.AddFontFromMemoryTTF(const_cast<char*>(f.data()), static_cast<int>(f.size()), kSize * 1.05f, &cfg, ranges.Data);
        atlas.GetTexDataAsAlpha8(&dots, &wide, &high);
    }
    template <typename F> void each(const std::string& s, F f) const {
        for (const char *at = s.c_str(), *end = at + s.size(); at < end;) {
            unsigned int c = 0;
            at += std::max(1, ImTextCharFromUtf8(&c, at, end));
            if (const ImFontGlyph* g = font->FindGlyph(static_cast<ImWchar>(c))) f(*g);
        }
    }
    float width(const std::string& s) const { // At size 1
        float w = 0.0f;
        each(s, [&](const ImFontGlyph& g) { w += g.AdvanceX; });
        return w / font->FontSize;
    }
    float middle() const { // Of the capitals and digits, below the top of the line
        const ImFontGlyph* g = font->FindGlyph('0');
        return 0.5f * (g->Y0 + g->Y1);
    }
};

struct Tone {
    float r, g, b;
};
Tone toneOf(rooms::BoardTone t) {
    switch (t) {
        case rooms::BoardTone::Name: return {226, 228, 232};
        case rooms::BoardTone::Ahead: return {246, 247, 250};
        case rooms::BoardTone::Behind: return {150, 154, 163};
        default: return {140, 144, 153};
    }
}

} // namespace

rooms::Picture paintBoard(const rooms::ScoreBoard& board) {
    constexpr int kW = 1024, kH = 320;
    constexpr float kDot = rooms::kBoardWide / kW; // One dot in the layout's measure
    rooms::Picture p;
    p.w = kW;
    p.h = kH;
    p.rgba.resize(static_cast<std::size_t>(kW * kH * 4));
    const auto mix = [&](int x, int y, Tone t, float a) {
        unsigned char* d = &p.rgba[static_cast<std::size_t>((y * kW + x) * 4)];
        const float over[3] = {t.r, t.g, t.b};
        for (int i = 0; i < 3; ++i) d[i] = static_cast<unsigned char>(static_cast<float>(d[i]) + (over[i] - static_cast<float>(d[i])) * a + 0.5f);
    };
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            p.rgba[static_cast<std::size_t>((y * kW + x) * 4 + 3)] = 255;
            const float k = 1.0f - static_cast<float>(y) / kH;
            mix(x, y, {10.0f + 18.0f * k, 11.0f + 19.0f * k, 14.0f + 22.0f * k}, 1.0f);
        }
    std::string written = board.length + board.names[0] + board.names[1] + "BLACKEIGHT";
    const Letters letters(written);
    const rooms::BoardLayout l = rooms::layOut(board, [&](const std::string& s) { return letters.width(s); });
    const auto bar = [&](float cx, float cy, float hx, float hy, float r, Tone t) { // With round ends
        for (int y = std::max(0, static_cast<int>((cy - hy) / kDot) - 1); y < std::min(kH, static_cast<int>((cy + hy) / kDot) + 2); ++y)
            for (int x = std::max(0, static_cast<int>((cx - hx) / kDot) - 1); x < std::min(kW, static_cast<int>((cx + hx) / kDot) + 2); ++x) {
                const float dx = std::fabs((static_cast<float>(x) + 0.5f) * kDot - cx) - hx + r, dy = std::fabs((static_cast<float>(y) + 0.5f) * kDot - cy) - hy + r;
                const float out = std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - r;
                mix(x, y, t, std::clamp(0.5f - out / kDot, 0.0f, 1.0f));
            }
    };
    if (l.rule) {
        bar(1024.0f, 284.0f, 30.0f, 11.0f, 11.0f, {110, 114, 123});
        bar(1024.0f, 442.0f, 300.0f, 2.0f, 0.0f, {70, 72, 78});
    }
    for (const rooms::BoardText& t : l.texts) {
        const float k = t.size / letters.font->FontSize; // From the letters' dots to the layout's measure
        float pen = t.x - 0.5f * letters.width(t.text) * t.size;
        const float top = t.y - letters.middle() * k;
        const Tone tone = toneOf(t.tone);
        letters.each(t.text, [&](const ImFontGlyph& g) {
            const float x0 = pen + g.X0 * k, y0 = top + g.Y0 * k, x1 = pen + g.X1 * k, y1 = top + g.Y1 * k;
            pen += g.AdvanceX * k;
            if (x1 <= x0 || y1 <= y0) return;
            for (int y = std::max(0, static_cast<int>(y0 / kDot)); y < std::min(kH, static_cast<int>(y1 / kDot) + 1); ++y)
                for (int x = std::max(0, static_cast<int>(x0 / kDot)); x < std::min(kW, static_cast<int>(x1 / kDot) + 1); ++x) {
                    constexpr int kFine = 4;
                    float sum = 0.0f;
                    for (int i = 0; i < kFine * kFine; ++i) {
                        const float sx = (static_cast<float>(x) + (static_cast<float>(i % kFine) + 0.5f) / kFine) * kDot;
                        const float sy = (static_cast<float>(y) + (static_cast<float>(i / kFine) + 0.5f) / kFine) * kDot;
                        const float u = (sx - x0) / (x1 - x0), v = (sy - y0) / (y1 - y0);
                        if (u < 0.0f || u >= 1.0f || v < 0.0f || v >= 1.0f) continue;
                        const int tx = static_cast<int>((g.U0 + (g.U1 - g.U0) * u) * static_cast<float>(letters.wide));
                        const int ty = static_cast<int>((g.V0 + (g.V1 - g.V0) * v) * static_cast<float>(letters.high));
                        sum += letters.dots[std::min(ty, letters.high - 1) * letters.wide + std::min(tx, letters.wide - 1)];
                    }
                    mix(x, y, tone, sum / (255.0f * kFine * kFine));
                }
        });
    }
    return p;
}

} // namespace snooker::ui
