#include "app/ui/card_view.hpp"

#include "app/card/card_motion.hpp"
#include "app/card/rank_art.hpp"
#include "app/renderer/procedural_textures.hpp"
#include "app/text/strings.hpp"
#include "app/ui/rank_view.hpp"
#include "app/ui/theme.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace snooker::ui {

using namespace theme;
using text::tr;

namespace {

constexpr float kPi = 3.14159265f;
constexpr ImU32 kGoldText = rgb(255, 209, 102);
// The card in its own measure (card_art.hpp)
constexpr float kLeft = 36.4f, kRight = card::kWide - 36.4f;

ImU32 colour(card::Rgb c, float a = 1.0f) { return withAlpha(rgb(c.r, c.g, c.b), a); }

Texture2D upload(const card::Picture& p) {
    Image img = GenImageColor(p.w, p.h, BLANK);
    std::copy(p.rgba.begin(), p.rgba.end(), static_cast<unsigned char*>(img.data));
    const Texture2D t = renderer::proctex::upload(img);
    SetTextureWrap(t, TEXTURE_WRAP_CLAMP); // Nothing of the lower edge along the upper one
    return t;
}

ImTextureID id(unsigned int texture) { return static_cast<ImTextureID>(texture); }

// Everything drawn since `from`, moved, turned and faded as one.
template <class Move> void shift(ImDrawList* dl, int from, float alpha, Move move) {
    for (int i = from; i < dl->VtxBuffer.Size; ++i) {
        ImDrawVert& v = dl->VtxBuffer[i];
        v.pos = move(v.pos);
        if (alpha < 1.0f) v.col = withAlpha(v.col, alpha);
    }
}
ImVec2 turned(ImVec2 p, ImVec2 about, float degrees) {
    const float a = degrees * kPi / 180.0f, c = std::cos(a), s = std::sin(a), x = p.x - about.x, y = p.y - about.y;
    return {about.x + c * x - s * y, about.y + s * x + c * y};
}

void shadowed(ImDrawList* dl, ImFont* font, float size, ImVec2 p, float align, ImU32 col, const char* str, float u) {
    theme::text(dl, font, size, ImVec2(p.x, p.y + 3.2f * u), align, withAlpha(kInk, 0.18f), str);
    theme::text(dl, font, size, ImVec2(p.x, p.y + 1.6f * u), align, withAlpha(kInk, 0.42f), str);
    theme::text(dl, font, size, p, align, col, str);
}

void dashed(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col, float width, float dash) {
    const float dx = b.x - a.x, dy = b.y - a.y, length = std::hypot(dx, dy);
    for (float at = 0.0f; at < length; at += 2.0f * dash) {
        const float to = std::min(length, at + dash);
        dl->AddLine(ImVec2(a.x + dx * at / length, a.y + dy * at / length), ImVec2(a.x + dx * to / length, a.y + dy * to / length), col, width);
    }
}

// A band of light across the card, kept inside its frame. t: 0 before the left side, 1 past the right one.
void shine(ImDrawList* dl, const UiRect& r, float u, float t) {
    constexpr int kRows = 36;
    const float rim = card::kRim * u, round = card::kInnerRound * u, half = 0.2f * r.w;
    const float left = r.x + rim, right = r.right() - rim, top = r.y + rim, bottom = r.bottom() - rim;
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    dl->PrimReserve(kRows * 12, (kRows + 1) * 3);
    const auto first = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
    for (int i = 0; i <= kRows; ++i) {
        const float y = top + (bottom - top) * static_cast<float>(i) / kRows;
        const float in = std::max({top + round - y, y - (bottom - round), 0.0f});
        const float cut = round - std::sqrt(std::max(0.0f, round * round - in * in));
        const float middle = r.x - 0.35f * r.w + 1.7f * r.w * t + 0.25f * (r.y + 0.5f * r.h - y);
        for (const float x : {middle - half, middle, middle + half}) {
            const float at = std::clamp(x, left + cut, right - cut);
            const float light = 0.38f * std::max(0.0f, 1.0f - std::fabs(at - middle) / half);
            dl->PrimWriteVtx(ImVec2(at, y), uv, withAlpha(kWhite, light));
        }
    }
    for (int i = 0; i < kRows; ++i)
        for (int k = 0; k < 2; ++k) {
            const int a = i * 3 + k;
            for (const int v : {a, a + 1, a + 4, a, a + 4, a + 3}) dl->PrimWriteIdx(static_cast<ImDrawIdx>(first + v));
        }
}

bool shows(card::Part part, int item) { return item == card::itemIndex(part, "rank"); } // The player's rank
rank::Tier tierOf(const CardFace& f) { return f.rank ? f.rank->tier : rank::Tier::Chalk; }

// Rings of a colour growing out of a round box: a soft shadow, or a light.
void halo(ImDrawList* dl, const UiRect& r, float round, float reach, float down, ImU32 col, float alpha) {
    constexpr int kLayers = 12;
    for (int i = kLayers; i >= 1; --i) {
        const float e = reach * static_cast<float>(i) / kLayers;
        dl->AddRectFilled(ImVec2(r.x - e, r.y - e + down), ImVec2(r.right() + e, r.bottom() + e + down), withAlpha(col, alpha / kLayers), round + e);
    }
}

} // namespace

void softLight(ImDrawList* dl, ImVec2 middle, float rx, float ry, ImU32 col) {
    constexpr int kParts = 48;
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    dl->PrimReserve(kParts * 3, kParts + 1);
    const auto first = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
    dl->PrimWriteVtx(middle, uv, col);
    for (int i = 0; i < kParts; ++i) {
        const float a = 2.0f * kPi * static_cast<float>(i) / kParts;
        dl->PrimWriteVtx(ImVec2(middle.x + rx * std::cos(a), middle.y + ry * std::sin(a)), uv, withAlpha(col, 0.0f));
    }
    for (int i = 0; i < kParts; ++i)
        for (const int v : {0, i + 1, (i + 1) % kParts + 1}) dl->PrimWriteIdx(static_cast<ImDrawIdx>(first + v));
}

// ------------------------------------------------------------------------------------------- pictures
CardView::Slot& CardView::slot(Kind kind, int a, int b, int size, rank::Tier tier) {
    if (!((kind == Kind::Face && (shows(card::Part::Frame, a) || shows(card::Part::Background, b))) || (kind == Kind::Frame && shows(card::Part::Frame, a)) || (kind == Kind::Background && shows(card::Part::Background, a)))) tier = {};
    for (const auto& s : slots_)
        if (s->kind == kind && s->a == a && s->b == b && s->size == size && s->tier == tier) {
            s->idle = 0;
            return *s;
        }
    auto fresh = std::make_unique<Slot>();
    fresh->kind = kind, fresh->a = a, fresh->b = b, fresh->size = size, fresh->tier = tier;
    fresh->coming = std::async(std::launch::async, [=] {
        switch (kind) {
            case Kind::Face: return card::paintFace(a, b, size, tier);
            case Kind::Ball: return card::paintBall(a, size);
            case Kind::Cue: return cues::wholeCue(a, static_cast<cues::Type>(b), size);
            case Kind::Frame: return card::paintFrame(a, size, tier);
            case Kind::Background: return card::paintBackground(a, size, tier);
            case Kind::Person: return story::paintPerson(static_cast<story::Who>(a), size);
            case Kind::Emblem: return card::paintEmblem(static_cast<rank::Tier>(a), size);
        }
        return card::Picture{};
    });
    slots_.push_back(std::move(fresh));
    return *slots_.back();
}

unsigned int CardView::now(Kind kind, int a, int b, int size, rank::Tier tier) {
    Slot& s = slot(kind, a, b, size, tier);
    if (s.coming.valid()) s.texture = upload(s.coming.get());
    return s.texture.id;
}

int CardView::faceSize(float width) const { return std::min(low_ ? 640 : 1280, (static_cast<int>(width) + 63) / 64 * 64); }

unsigned int CardView::small(card::Part part, int item) {
    Slot& s = part == card::Part::Frame ? slot(Kind::Frame, item, 0, 512, tier_) : part == card::Part::Background ? slot(Kind::Background, item, 0, 256, tier_) : slot(Kind::Ball, item, 0, 128);
    if (s.coming.valid() && wait_) s.texture = upload(s.coming.get());
    if (s.coming.valid() && !smallMade_ && s.coming.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { // One a frame
        s.texture = upload(s.coming.get());
        smallMade_ = true;
    }
    return s.texture.id;
}

unsigned int CardView::cue(const cues::Choice& cue) {
    Slot& s = slot(Kind::Cue, cue.style, static_cast<int>(cue.type), low_ ? 640 : 1024);
    if (s.coming.valid() && (wait_ || s.coming.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) s.texture = upload(s.coming.get());
    return s.texture.id;
}

unsigned int CardView::person(story::Who who, float shown) {
    const int size = story::personHeight(low_ ? shown * 0.6f : shown);
    Slot& s = slot(Kind::Person, static_cast<int>(who), 0, size);
    if (s.coming.valid() && (wait_ || s.coming.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) s.texture = upload(s.coming.get());
    if (s.texture.id != 0) return s.texture.id;
    for (const auto& other : slots_) // Of another size, while the window changes
        if (other->kind == Kind::Person && other->a == static_cast<int>(who) && other->texture.id != 0) {
            other->idle = 0;
            return other->texture.id;
        }
    return 0;
}

unsigned int CardView::emblem(rank::Tier tier, float shown) {
    const int size = shown <= 120.0f ? 192 : shown <= 300.0f && !low_ ? 384 : low_ ? 384 : 768; // Few sizes, so that a growing one is not painted anew
    Slot& s = slot(Kind::Emblem, static_cast<int>(tier), 0, size);
    if (s.coming.valid() && (wait_ || s.coming.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) s.texture = upload(s.coming.get());
    if (s.texture.id != 0) return s.texture.id;
    for (const auto& other : slots_)
        if (other->kind == Kind::Emblem && other->a == static_cast<int>(tier) && other->texture.id != 0) {
            other->idle = 0;
            return other->texture.id;
        }
    return 0;
}

bool CardView::ready(const CardFace& f, float width) {
    bool all = true;
    const auto want = [&](Kind kind, int a, int b, int size) {
        const Slot& s = slot(kind, a, b, size, tierOf(f));
        all = all && (wait_ || !s.coming.valid() || s.coming.wait_for(std::chrono::seconds(0)) == std::future_status::ready);
    };
    want(Kind::Face, f.look[0], f.look[1], faceSize(width));
    want(Kind::Cue, f.cue.style, static_cast<int>(f.cue.type), low_ ? 640 : 1024);
    want(Kind::Ball, f.look[3], 0, 256);
    for (const double t : {0.3, 0.8, 1.5}) {
        const card::Extras in = card::entranceExtras(f.look[4], t), win = card::winExtras(f.look[4], t);
        for (const auto& extras : {in.list(), win.list()})
            for (const card::Extra& x : extras)
                if (x.kind == card::Extra::Kind::Ball && x.look != 0) want(Kind::Ball, card::itemIndex(card::Part::Ball, std::to_string(x.look)), 0, 128);
    }
    return all;
}

void CardView::next(bool low, bool wait) {
    low_ = low;
    wait_ = wait;
    smallMade_ = false;
    std::erase_if(slots_, [this](const std::unique_ptr<Slot>& s) {
        if (++s->idle < 300 || (s->coming.valid() && s->coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready)) return false;
        for (unsigned int& last : last_)
            if (last == s->texture.id) last = 0; // The number may be given to another picture
        if (s->texture.id != 0) UnloadTexture(s->texture);
        return true;
    });
}

void CardView::shutdown() {
    for (const auto& s : slots_) {
        if (s->coming.valid()) s->coming.wait();
        if (s->texture.id != 0) UnloadTexture(s->texture);
    }
    slots_.clear();
    last_ = {};
}

// ------------------------------------------------------------------------------------------- the card
void CardView::ball(ImDrawList* dl, const ImGuiRaylibBackend& gui, int item, ImVec2 c, float across, bool large) {
    const float r = 0.5f * across;
    dl->AddImage(id(now(Kind::Ball, item, 0, large ? 256 : 128)), ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r));
    if (const int n = card::ballNumber(item); n > 0) {
        const float size = across * (n > 9 ? 0.27f : 0.35f);
        theme::text(dl, gui.display(size), size, ImVec2(c.x, c.y - 0.01f * across), 0.5f, kInk, std::to_string(n).c_str());
    }
}

void CardView::front(ImDrawList* dl, const ImGuiRaylibBackend& gui, const CardFace& f, const UiRect& r, float u) {
    const auto at = [&](float x, float y) { return ImVec2(r.x + x * u, r.y + y * u); };
    const bool large = !f.figures.has_value();

    // The cue, from the lower left up to the right
    const ImVec2 middle = at(266.0f, 166.0f);
    const float halfW = 227.4f * u, halfH = halfW / 32.0f;
    const unsigned int cue = now(Kind::Cue, f.cue.style, static_cast<int>(f.cue.type), low_ ? 640 : 1024);
    const auto lay = [&](float down, ImU32 col) {
        ImVec2 p[4] = {{middle.x - halfW, middle.y - halfH}, {middle.x + halfW, middle.y - halfH}, {middle.x + halfW, middle.y + halfH}, {middle.x - halfW, middle.y + halfH}};
        for (ImVec2& v : p) {
            v = turned(v, middle, -10.0f);
            v.y += down * u;
        }
        dl->AddImageQuad(id(cue), p[0], p[1], p[2], p[3], ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1), col);
    };
    lay(7.0f, withAlpha(rgb(0, 0, 0), 0.16f));
    lay(4.0f, withAlpha(rgb(0, 0, 0), 0.30f));
    lay(0.0f, kWhite);

    // Title and ball
    const float across = (large ? 89.6f : 76.2f), ballX = kRight - 0.5f * across, ballY = 30.8f + 0.5f * across;
    softLight(dl, at(ballX, ballY + 9.0f), 0.60f * across * u, 0.60f * across * u, withAlpha(rgb(0, 0, 0), 0.75f));
    ball(dl, gui, f.look[3], at(ballX, ballY), across * u, true);
    const std::string title = card::itemName(card::Part::Title, f.look[2]);
    const float titleX = f.rank ? kLeft + 0.80f * across : kLeft; // Beside the emblem
    if (f.rank) rankEmblem(dl, gui, *this, *f.rank, at(kLeft + 0.30f * across, ballY), 1.12f * across * u, f.time, {.pips = true});
    const float titleRoom = (ballX - 0.5f * across - 14.0f - titleX) * u, titleSize = (large ? 29.1f : 23.5f) * u;
    shadowed(dl, gui.medium(), fitSize(gui.medium(), titleSize, titleRoom, title.c_str()), at(titleX, ballY), 0.0f, card::isSkill(f.look[2]) ? kGoldText : kWhite, title.c_str(), u);

    // Figures, from the right
    float x = kRight;
    if (f.figures) {
        const std::array<std::pair<const std::string*, const char*>, 3> all{{{&f.figures->highBreak, tr("card|high break")}, {&f.figures->bestRun, tr("card|best run")}, {&f.figures->won, tr("card|won")}}};
        for (const auto& [value, label] : all) {
            const float vs = 26.9f * u, ls = 15.6f * u;
            const float w = std::max(textWidth(gui.bold(), vs, value->c_str()), textWidth(gui.body(), ls, label)) / u;
            const float c = x - 0.5f * w;
            shadowed(dl, gui.bold(), vs, at(c, 286.0f), 0.5f, kWhite, value->c_str(), 0.6f * u);
            shadowed(dl, gui.body(), ls, at(c, 311.0f), 0.5f, withAlpha(kWhite, 0.88f), label, 0.6f * u);
            x -= w + 18.0f;
        }
    }
    const float room = (x - kLeft - (f.figures ? 4.0f : 0.0f)) * u, want = (large ? 47.0f : 33.6f) * u;
    ImFont* font = gui.display(want);
    const float size = f.name.empty() ? want : fitSize(font, want, room, f.name.c_str());
    const ImVec2 p = at(kLeft, large ? 293.0f : 301.0f);
    nameSize_ = size / u;
    if (!f.name.empty()) shadowed(dl, font, size, p, 0.0f, kWhite, f.name.c_str(), u);
    if (f.caret) {
        const float ex = p.x + (f.name.empty() ? 0.0f : textWidth(font, size, f.name.c_str())) + 3.0f * u;
        dl->AddRectFilled(ImVec2(ex, p.y - 15.0f * u), ImVec2(ex + 2.4f * u, p.y + 15.0f * u), kAmber);
    }
}

void CardView::back(ImDrawList* dl, const ImGuiRaylibBackend& gui, const CardFace& f, const UiRect& r, float u) {
    const auto at = [&](float x, float y) { return ImVec2(r.x + x * u, r.y + y * u); };
    dl->AddRectFilled(at(card::kRim, card::kRim), at(card::kWide - card::kRim, card::kHigh - card::kRim), rgb(12, 6, 12, 150), card::kInnerRound * u);

    // How they play: six sides, each from nothing in the middle to everything at the rim
    const auto corner = [&](int i, float share) {
        const float a = kPi / 3.0f * static_cast<float>(i);
        return at(172.0f + 88.0f * share * std::sin(a), 183.0f - 88.0f * share * std::cos(a));
    };
    const auto ring = [&](float share) {
        std::array<ImVec2, card::kSides> p{};
        for (int i = 0; i < card::kSides; ++i) p[static_cast<std::size_t>(i)] = corner(i, share);
        return p;
    };
    const auto whole = ring(1.0f);
    dl->AddConvexPolyFilled(whole.data(), card::kSides, withAlpha(kWhite, 0.10f));
    for (const float share : {1.0f, 0.66f, 0.33f}) {
        const auto p = ring(share);
        dl->AddPolyline(p.data(), card::kSides, withAlpha(kWhite, 0.30f), ImDrawFlags_Closed, 1.0f * u);
    }
    const auto share = [&](int i) { return 0.01f * static_cast<float>(std::max(4, f.sides[static_cast<std::size_t>(i)].value)); };
    const auto known = [&](int i) { return f.sides[static_cast<std::size_t>(i)].known(); };
    int unknown = 0;
    for (int i = 0; i < card::kSides; ++i) {
        const int j = (i + 1) % card::kSides;
        if (known(i) && known(j)) dl->AddTriangleFilled(at(172.0f, 183.0f), corner(i, share(i)), corner(j, share(j)), withAlpha(kGoldText, 0.62f));
    }
    for (int i = 0; i < card::kSides; ++i) {
        const int j = (i + 1) % card::kSides;
        if (known(i) && known(j)) dl->AddLine(corner(i, share(i)), corner(j, share(j)), kGoldText, 2.4f * u);
        if (known(i)) dl->AddCircleFilled(corner(i, share(i)), 2.6f * u, kGoldText);
        else dashed(dl, at(172.0f, 183.0f), corner(i, 1.0f), withAlpha(kWhite, 0.5f), 1.2f * u, 4.0f * u), ++unknown;
        const ImVec2 p = corner(i, 1.0f);
        const float down = i == 0 ? -18.0f : i == 3 ? 19.0f : i == 1 || i == 5 ? -8.0f : 8.0f, side = i == 0 || i == 3 ? 0.0f : i < 3 ? 9.0f : -9.0f;
        theme::text(dl, gui.body(), 14.0f * u, ImVec2(p.x + side * u, p.y + down * u), i == 0 || i == 3 ? 0.5f : i < 3 ? 0.0f : 1.0f, known(i) ? kWhite : withAlpha(kWhite, 0.62f), card::sideName(static_cast<card::Side>(i)));
    }

    const float x = 336.0f, room = (kRight - x) * u;
    const char* title = tr("How you play");
    ImFont* font = gui.display(27.0f * u);
    theme::text(dl, font, fitSize(font, 27.0f * u, room, title), at(x, 54.0f), 0.0f, kWhite, title);
    const char* about = unknown == card::kSides ? tr("Play some matches, and this fills in.") : tr("Worked out from your last 200 shots. It moves when you do.");
    theme::paragraph(dl, gui.body(), 13.4f * u, at(x, 76.0f), room, rgb(248, 215, 166), about);
    if (!f.figures) return;
    const std::array<std::pair<const std::string*, const char*>, 4> all{{{&f.figures->matches, tr("card|matches")}, {&f.figures->matchesWon, tr("card|matches won")},
                                                                       {&f.figures->cleared, tr("card|racks cleared")}, {&f.figures->highBreak, tr("card|high break")}}};
    for (std::size_t i = 0; i < all.size(); ++i) {
        const float cx = x + (i % 2 == 0 ? 0.0f : 98.0f), cy = i < 2 ? 172.0f : 238.0f, one = (i % 2 == 0 ? 92.0f : kRight - x - 98.0f) * u;
        theme::text(dl, gui.bold(), 27.0f * u, at(cx, cy), 0.0f, kWhite, all[i].first->c_str());
        theme::text(dl, gui.body(), fitSize(gui.body(), 13.6f * u, one, all[i].second), at(cx, cy + 22.0f), 0.0f, rgb(248, 215, 166), all[i].second);
    }
}

void CardView::extra(ImDrawList* dl, const ImGuiRaylibBackend& gui, const CardFace& f, const card::Extra& x, const UiRect& r) {
    using Kind_ = card::Extra::Kind;
    const ImVec2 c(r.x + x.x * r.w, r.y + x.y * r.h);
    const float size = x.size * r.w;
    const int from = dl->VtxBuffer.Size;
    switch (x.kind) {
        case Kind_::Ball: ball(dl, gui, x.look == 0 ? f.look[3] : card::itemIndex(card::Part::Ball, std::to_string(x.look)), c, size, x.look == 0); break;
        case Kind_::Puff: dl->AddCircleFilled(c, 0.5f * size, x.look == 0 ? rgb(158, 208, 255) : rgb(79, 147, 214)); break;
        case Kind_::Ray: {
            const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
            const float w = 0.025f * r.w, h = 0.5f * size;
            dl->PrimReserve(12, 6);
            const auto first = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
            for (const float y : {-h, 0.0f, h})
                for (const float side : {-w, w}) dl->PrimWriteVtx(ImVec2(c.x + side, c.y + y), uv, withAlpha(kGoldText, y == 0.0f ? 1.0f : 0.0f));
            for (const int v : {0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4}) dl->PrimWriteIdx(static_cast<ImDrawIdx>(first + v));
            break;
        }
        case Kind_::Lantern: {
            const float k = size / 72.0f; // 72 wide, 150 high
            const auto p = [&](float px, float py) { return ImVec2(c.x + px * k, c.y + (py - 75.0f) * k); };
            const ImU32 brass = rgb(215, 169, 60);
            dl->AddLine(p(0, -500), p(0, 60), rgb(244, 213, 138), 2.0f * k);
            dl->AddEllipseFilled(p(0, 88), ImVec2(34.0f * k, 27.0f * k), x.look == 0 ? rgb(232, 38, 47) : rgb(255, 138, 42));
            for (const float rx : {11.0f, 23.0f}) dl->AddEllipse(p(0, 88), ImVec2(rx * k, 27.0f * k), rgb(0, 0, 0, 50), 0.0f, 0, 1.6f * k);
            dl->AddRectFilled(p(-14, 58), p(14, 65), brass);
            dl->AddRectFilled(p(-14, 111), p(14, 118), brass);
            dl->AddLine(p(0, 118), p(0, 144), brass, 3.0f * k);
            break;
        }
    }
    const ImVec2 about = x.kind == Kind_::Lantern ? ImVec2(c.x, c.y - size) : c; // It hangs
    shift(dl, from, x.alpha, [&](ImVec2 p) { return turned(p, about, x.turn); });
}

// What moves over the painting, under the writing. It stands still while the switch for animations is off.
void CardView::motion(ImDrawList* dl, const CardFace& f, const UiRect& r, float u, float bright) {
    const card::Motion m = card::motionOf(f.look, tierOf(f), f.time);
    for (const card::Glint& g : m.list()) {
        const ImVec2 at(r.x + g.x * u, r.y + g.y * u);
        const float a = g.alpha * bright;
        using Glint = card::Glint::Kind;
        const auto mote = [&](Mote::Kind kind) { drawMote(dl, {kind, 0.0f, 0.0f, g.size / card::kWide, a, g.turn}, at, r.w, colour(g.colour), colour(g.core)); };
        switch (g.kind) {
            case Glint::Dust: mote(Mote::Kind::Dust); break;
            case Glint::Spark: mote(Mote::Kind::Spark); break;
            case Glint::Star: mote(Mote::Kind::Star); break;
            case Glint::Petal: mote(Mote::Kind::Petal); break;
            case Glint::Ring: dl->AddEllipse(at, ImVec2(0.5f * g.size * u, 0.31f * g.size * u), colour(g.colour, a), 0.0f, 0, std::max(1.0f, 1.2f * u)); break;
            case Glint::Light: softLight(dl, at, 0.5f * g.size * u, 0.5f * g.size * u, colour(g.colour, a)); break;
            case Glint::Streak: { // Bright in front, gone at its end; no longer than the card has room for
                const float turn = g.turn * kPi / 180.0f, dx = std::cos(turn), dy = std::sin(turn);
                float length = g.size;
                if (std::fabs(dx) > 0.01f) length = std::min(length, dx > 0.0f ? (g.x - card::kRim) / dx : (g.x - card::kWide + card::kRim) / dx);
                if (std::fabs(dy) > 0.01f) length = std::min(length, dy > 0.0f ? (g.y - card::kRim) / dy : (g.y - card::kHigh + card::kRim) / dy);
                constexpr int kParts = 8;
                for (int i = 0; i < kParts && length > 1.0f; ++i) {
                    const float from = length * static_cast<float>(i) / kParts, to = length * static_cast<float>(i + 1) / kParts, left = 1.0f - static_cast<float>(i) / kParts;
                    dl->AddLine(ImVec2(at.x - dx * from * u, at.y - dy * from * u), ImVec2(at.x - dx * to * u, at.y - dy * to * u), colour(i < 2 ? g.core : g.colour, a * left * left), std::max(1.0f, 0.022f * g.size * left * u + 0.7f * u));
                }
                break;
            }
        }
    }
    if (m.flash > 0.01f) dl->AddRectFilled(ImVec2(r.x + card::kRim * u, r.y + card::kRim * u), ImVec2(r.right() - card::kRim * u, r.bottom() - card::kRim * u), colour({214, 200, 255}, 0.42f * m.flash * bright), card::kInnerRound * u);
    if (m.gleam >= 0.0f)
        for (const float also : {0.0f, 0.5f}) { // Two lights chase each other round the frame
            constexpr int kParts = 30;
            const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
            dl->PrimReserve(kParts * 12, (kParts + 1) * 3);
            const auto first = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
            for (int i = 0; i <= kParts; ++i) {
                const float left = 1.0f - static_cast<float>(i) / kParts;
                for (const float across : {-1.0f, 0.0f, 1.0f}) {
                    const auto p = card::onRim(m.gleam + also - 0.11f * static_cast<float>(i) / kParts, across * (0.35f + 0.6f * left));
                    dl->PrimWriteVtx(ImVec2(r.x + p.x * u, r.y + p.y * u), uv, colour(m.gleamColour, across == 0.0f ? 0.95f * left * left : 0.0f));
                }
            }
            for (int i = 0; i < kParts; ++i)
                for (int k = 0; k < 2; ++k) {
                    const int a = i * 3 + k;
                    for (const int v : {a, a + 1, a + 4, a, a + 4, a + 3}) dl->PrimWriteIdx(static_cast<ImDrawIdx>(first + v));
                }
        }
}

void CardView::draw(ImDrawList* dl, const ImGuiRaylibBackend& gui, const CardFace& f, const UiRect& r, const CardMove& m, int key) {
    const float u = r.w / card::kWide;
    for (const card::Extra& x : m.extras)
        if (x.behind) extra(dl, gui, f, x, r);

    if (m.pose.alpha > 0.0f && m.pose.scale > 0.001f && m.pose.reveal > 0.0f) {
        const bool cut = m.pose.reveal < 1.0f;
        if (cut) dl->PushClipRect(ImVec2(r.x - 0.1f * r.w, r.y - 0.2f * r.h), ImVec2(r.x - 0.1f * r.w + 1.2f * r.w * m.pose.reveal, r.bottom() + 0.2f * r.h), true);
        const int from = dl->VtxBuffer.Size;
        halo(dl, r, card::kOuterRound * u, 26.0f * u, 12.0f * u, rgb(0, 0, 0), 0.55f);
        if (m.glow > 0.0f) halo(dl, r, card::kOuterRound * u, 34.0f * u, 0.0f, colour(card::frameColour(f.look[0], tierOf(f))), 0.9f * m.glow);

        // The old picture stays until the new one is painted
        const int size = faceSize(r.w);
        unsigned int& last = last_[static_cast<std::size_t>(std::clamp(key, 0, 1))];
        Slot& wanted = slot(Kind::Face, f.look[0], f.look[1], size, tierOf(f));
        const auto old = std::find_if(slots_.begin(), slots_.end(), [&](const auto& s) { return last != 0 && s->texture.id == last; });
        if (!wait_ && wanted.coming.valid() && old != slots_.end() && wanted.coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready) (*old)->idle = 0;
        else last = now(Kind::Face, f.look[0], f.look[1], size, tierOf(f));
        dl->AddImage(id(last), ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()));

        motion(dl, f, r, u, m.turned < 0.5f ? 1.0f : 0.35f);
        m.turned < 0.5f ? front(dl, gui, f, r, u) : back(dl, gui, f, r, u);
        if (m.pose.shine > 0.0f && m.pose.shine < 1.0f) shine(dl, r, u, m.pose.shine);

        const ImVec2 c(r.x + 0.5f * r.w, r.y + 0.5f * r.h);
        const float narrow = std::fabs(std::cos(kPi * m.turned)) * m.pose.scale;
        shift(dl, from, m.pose.alpha, [&](ImVec2 p) {
            p = turned(ImVec2(c.x + (p.x - c.x) * narrow, c.y + (p.y - c.y) * m.pose.scale), c, m.pose.tilt + m.tilt);
            return ImVec2(p.x + m.pose.x * r.w, p.y + m.pose.y * r.w);
        });
        if (cut) dl->PopClipRect();
    }

    for (const card::Extra& x : m.extras)
        if (!x.behind) extra(dl, gui, f, x, r);
}

// ------------------------------------------------------------------------------------------- signs
void entranceSign(ImDrawList* dl, int entrance, const UiRect& r) {
    const std::string_view name = card::itemsOf(card::Part::Entrance)[static_cast<std::size_t>(entrance)].id;
    const ImVec2 c(r.x + 0.5f * r.w, r.y + 0.5f * r.h);
    const float k = r.h / 90.0f; // Drawn 142 wide and 90 high
    const auto p = [&](float x, float y) { return ImVec2(c.x + x * k, c.y + y * k); };
    const auto cardAt = [&](float x, float y, ImU32 col) { dl->AddRectFilled(p(x - 28, y - 18), p(x + 28, y + 18), col, 5.0f * k); };
    dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), kInk, 12.0f * k);
    if (name == "ballfirst") {
        cardAt(-12, 0, rgb(179, 38, 47));
        dl->AddCircleFilled(p(34, 0), 15.0f * k, kInkHover);
        dl->AddCircleFilled(p(34, 0), 6.5f * k, kWhite);
    } else if (name == "chalkcloud") {
        for (const auto& [x, y, rad] : {std::array{-34.0f, 8.0f, 14.0f}, {-14.0f, -8.0f, 19.0f}, {12.0f, -10.0f, 17.0f}, {32.0f, 6.0f, 15.0f}, {0.0f, 12.0f, 18.0f}})
            dl->AddCircleFilled(p(x, y), rad * k, x == -14.0f || x == 32.0f ? rgb(79, 147, 214) : rgb(158, 208, 255));
    } else if (name == "thebreak") {
        for (int i = 0; i < 8; ++i) {
            const float a = kPi / 4.0f * static_cast<float>(i) + 0.2f;
            dl->AddLine(p(12.0f * std::cos(a), 12.0f * std::sin(a)), p(22.0f * std::cos(a), 19.0f * std::sin(a)), withAlpha(kWhite, 0.5f), 2.0f * k);
            dl->AddCircleFilled(p(42.0f * std::cos(a), 29.0f * std::sin(a)), 7.5f * k, poolBallColor(i + 1 == 8 ? 9 : i + 1));
        }
        dl->AddCircleFilled(p(0, 0), 8.0f * k, kWhite);
    } else if (name == "crowned") {
        const ImVec2 crown[7] = {p(-30, 20), p(-34, -14), p(-15, 2), p(0, -24), p(15, 2), p(34, -14), p(30, 20)};
        dl->AddConcavePolyFilled(crown, 7, kGoldText);
        dl->AddRectFilled(p(-30, 23), p(30, 29), rgb(201, 138, 28));
    } else if (name == "neon") {
        constexpr std::array<std::pair<float, float>, 3> kGlow{{{12.0f, 0.14f}, {7.0f, 0.3f}, {2.6f, 1.0f}}};
        for (const auto& [w, a] : kGlow) {
            dl->AddRect(p(-36, -23), p(36, 23), withAlpha(rgb(255, 63, 164), a), 9.0f * k, 0, w * k);
            dl->AddLine(p(-16, 0), p(16, 0), withAlpha(rgb(25, 200, 255), a), w * k);
        }
    } else if (name == "lanterns") {
        for (const auto& [x, y] : {std::pair{-32.0f, -2.0f}, {0.0f, 10.0f}, {32.0f, -6.0f}}) {
            dl->AddLine(p(x, -45), p(x, y - 12), rgb(244, 213, 138), 1.6f * k);
            dl->AddEllipseFilled(p(x, y), ImVec2(14.0f * k, 11.5f * k), x == 0.0f ? rgb(255, 138, 42) : rgb(232, 38, 47));
            dl->AddLine(p(x, y + 12), p(x, y + 21), rgb(215, 169, 60), 2.0f * k);
        }
    } else {
        cardAt(0, 0, rgb(179, 38, 47));
        const ImVec2 light[4] = {p(4, -18), p(16, -18), p(4, 18), p(-8, 18)};
        dl->AddConvexPolyFilled(light, 4, withAlpha(kWhite, 0.65f));
    }
}

} // namespace snooker::ui
