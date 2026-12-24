#include "app/ui/imgui_raylib.hpp"

#include "app/card/card_items.hpp"
#include "app/career/looks.hpp"
#include "app/career/rivals.hpp"
#include "app/story/stories.hpp"
#include "app/text/strings.hpp"
#include "app/ui/fonts_charset.hpp"
#include "app/ui/fonts_data.hpp"
#include "app/ui/home_model.hpp"
#include "app/ui/pad_symbols.hpp"
#include "app/ui/theme.hpp"
#include "app/ui/wipe_model.hpp"

#include <imgui_internal.h> // ImTextCharFromUtf8
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace snooker::ui {

namespace {
ImGuiKey mapRaylibKey(int key) {
    if (key >= KEY_A && key <= KEY_Z) return static_cast<ImGuiKey>(ImGuiKey_A + (key - KEY_A));
    switch (key) {
        case KEY_TAB:           return ImGuiKey_Tab;
        case KEY_LEFT:          return ImGuiKey_LeftArrow;
        case KEY_RIGHT:         return ImGuiKey_RightArrow;
        case KEY_UP:            return ImGuiKey_UpArrow;
        case KEY_DOWN:          return ImGuiKey_DownArrow;
        case KEY_PAGE_UP:       return ImGuiKey_PageUp;
        case KEY_PAGE_DOWN:     return ImGuiKey_PageDown;
        case KEY_HOME:          return ImGuiKey_Home;
        case KEY_END:           return ImGuiKey_End;
        case KEY_INSERT:        return ImGuiKey_Insert;
        case KEY_DELETE:        return ImGuiKey_Delete;
        case KEY_BACKSPACE:     return ImGuiKey_Backspace;
        case KEY_SPACE:         return ImGuiKey_Space;
        case KEY_ENTER:         return ImGuiKey_Enter;
        case KEY_ESCAPE:        return ImGuiKey_Escape;
        case KEY_LEFT_SHIFT:    return ImGuiKey_LeftShift;
        case KEY_RIGHT_SHIFT:   return ImGuiKey_RightShift;
        case KEY_LEFT_CONTROL:  return ImGuiKey_LeftCtrl;
        case KEY_RIGHT_CONTROL: return ImGuiKey_RightCtrl;
        case KEY_LEFT_ALT:      return ImGuiKey_LeftAlt;
        case KEY_RIGHT_ALT:     return ImGuiKey_RightAlt;
        default:                return ImGuiKey_None;
    }
}

ImFont* loadFont(ImGuiIO& io, const unsigned char* data, unsigned int bytes, float size, const ImWchar* ranges = nullptr) {
    ImFontConfig cfg{};
    cfg.OversampleH = 2;
    cfg.OversampleV = 1;
    return io.Fonts->AddFontFromMemoryCompressedTTF(data, static_cast<int>(bytes), std::round(size), &cfg, ranges);
}

// The Chinese characters of a few labels, for the fonts drawn too big to hold all of them.
ImVector<ImWchar> rangesOf(const std::vector<const char*>& labels) {
    ImFontGlyphRangesBuilder b;
    for (const char* l : labels) b.AddText(l);
    for (int c = 0; c < 0x80; ++c) b.UsedChars[c >> 5] &= ~(1u << (c & 31)); // Latin comes from the main font
    ImVector<ImWchar> out;
    b.BuildRanges(&out);
    return out;
}

// Adds Chinese to the font added last. Chinese fonts leave much more air above and below, so for the same `size`
// their characters need a larger one (`grow`) to stand as tall as the Latin capitals.
void addHan(ImGuiIO& io, bool title, float size, float grow, float down, const ImWchar* ranges) {
    if (ranges[0] == 0) return;
    ImFontConfig cfg{};
    cfg.MergeMode = true;
    cfg.OversampleH = 1; // Hundreds of characters
    cfg.GlyphOffset.y = std::round(size * down);
    io.Fonts->AddFontFromMemoryCompressedTTF(title ? fonts::kTitleSC_compressed_data : fonts::kTextSC_compressed_data,
                                             static_cast<int>(title ? fonts::kTitleSC_compressed_size : fonts::kTextSC_compressed_size),
                                             std::round(size * grow), &cfg, ranges);
}
// The controller's buttons are characters of the text font and the bold one: shapes drawn here, with their letters
// cut out of them. Room is kept before the fonts are drawn; the letters come from the drawn bold font.
struct PadGlyphs {
    std::array<int, static_cast<std::size_t>(kPadSymbols * kPadStyles)> rects{};
};
PadGlyphs reservePadGlyphs(ImGuiIO& io, ImFont* font, float size, float scale) {
    PadGlyphs g{};
    const float line = std::round(size * scale), h = std::round(size * 9.0f / 7.0f * scale);
    for (int i = 0; i < kPadSymbols * kPadStyles; ++i) {
        const auto style = static_cast<input::PadStyle>(i / kPadSymbols);
        const auto sym = static_cast<PadSymbol>(i % kPadSymbols);
        const float w = std::round(h * padSymbolWidth(sym, style)), side = std::round(size * scale / 14.0f);
        g.rects[static_cast<std::size_t>(i)] =
            io.Fonts->AddCustomRectFontGlyph(font, static_cast<ImWchar>(padCodepoint(sym, style)), static_cast<int>(w), static_cast<int>(h),
                                             w + side * 2.0f, ImVec2(side, std::round((line - h) * 0.5f)));
    }
    return g;
}
void drawPadGlyphs(ImGuiIO& io, const PadGlyphs& g, ImFont* letters) {
    unsigned char* pixels = nullptr;
    int tw = 0, th = 0;
    io.Fonts->GetTexDataAsAlpha8(&pixels, &tw, &th);
    const auto ink = [&](float u, float v) { // Bilinear, 0..1
        const float x = std::clamp(u * static_cast<float>(tw) - 0.5f, 0.0f, static_cast<float>(tw - 2));
        const float y = std::clamp(v * static_cast<float>(th) - 0.5f, 0.0f, static_cast<float>(th - 2));
        const int xi = static_cast<int>(x), yi = static_cast<int>(y);
        const float fx = x - static_cast<float>(xi), fy = y - static_cast<float>(yi);
        const auto at = [&](int px, int py) { return static_cast<float>(pixels[py * tw + px]) / 255.0f; };
        return (at(xi, yi) * (1.0f - fx) + at(xi + 1, yi) * fx) * (1.0f - fy) + (at(xi, yi + 1) * (1.0f - fx) + at(xi + 1, yi + 1) * fx) * fy;
    };
    const ImFontGlyph* cap = letters->FindGlyph('H');
    const float capTop = cap->Y0, capH = cap->Y1 - cap->Y0;
    constexpr int kSub = 4;
    for (int i = 0; i < kPadSymbols * kPadStyles; ++i) {
        const auto style = static_cast<input::PadStyle>(i / kPadSymbols);
        const auto sym = static_cast<PadSymbol>(i % kPadSymbols);
        const ImFontAtlasCustomRect* r = io.Fonts->GetCustomRectByIndex(g.rects[static_cast<std::size_t>(i)]);
        if (!r->IsPacked()) continue;
        const std::string_view text = padSymbolLetters(sym, style);
        float textW = 0.0f;
        for (const char c : text) textW += letters->FindGlyph(static_cast<ImWchar>(c))->AdvanceX;
        const float w = padSymbolWidth(sym, style);
        const float tall = text.size() > 1 ? 0.46f : (sym == PadSymbol::LeftStick || sym == PadSymbol::RightStick ? 0.42f : 0.54f);
        const float k = capH / tall; // Font units to one height of the symbol
        for (int y = 0; y < r->Height; ++y)
            for (int x = 0; x < r->Width; ++x) {
                float sum = 0.0f;
                for (int s = 0; s < kSub * kSub; ++s) {
                    const float px = (static_cast<float>(x) + (static_cast<float>(s % kSub) + 0.5f) / kSub) / static_cast<float>(r->Width) * w;
                    const float py = (static_cast<float>(y) + (static_cast<float>(s / kSub) + 0.5f) / kSub) / static_cast<float>(r->Height);
                    if (!padSymbolInk(sym, style, px, py)) continue;
                    float letter = 0.0f, pen = (w * 0.5f) * k - textW * 0.5f;
                    const float fx = px * k, fy = (py - 0.5f) * k + capTop + capH * 0.5f;
                    for (const char c : text) {
                        const ImFontGlyph* f = letters->FindGlyph(static_cast<ImWchar>(c));
                        const float gx = fx - pen;
                        if (gx >= f->X0 && gx <= f->X1 && fy >= f->Y0 && fy <= f->Y1)
                            letter = std::max(letter, ink(f->U0 + (gx - f->X0) / (f->X1 - f->X0) * (f->U1 - f->U0),
                                                          f->V0 + (fy - f->Y0) / (f->Y1 - f->Y0) * (f->V1 - f->V0)));
                        pen += f->AdvanceX;
                    }
                    sum += 1.0f - letter;
                }
                pixels[(r->Y + y) * tw + r->X + x] = static_cast<unsigned char>(std::lround(255.0f * sum / (kSub * kSub)));
            }
    }
}

// Fonts that come with the computer, bold ones first as names are, for scripts the game has no letters for
std::vector<std::vector<char>> systemFonts() {
    std::vector<std::filesystem::path> files;
#ifdef _WIN32
    const char* root = std::getenv("SystemRoot");
    const std::filesystem::path dir = std::filesystem::path(root != nullptr ? root : "C:\\Windows") / "Fonts";
    for (const char* f : {"segoeuib.ttf", "msyhbd.ttc", "msyh.ttc", "simhei.ttf", "malgunbd.ttf"}) files.push_back(dir / f);
#else
    for (const char* f : {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc",
                          "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf"})
        files.emplace_back(f);
#endif
    std::vector<std::vector<char>> out;
    for (const auto& f : files) {
        std::ifstream in(f, std::ios::binary);
        std::vector<char> data{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (data.size() > 1024) out.push_back(std::move(data));
    }
    return out;
}

constexpr float kBodyGrow = 1.22f, kBoldGrow = 1.12f, kTitleGrow = 1.04f, kTitleDown = 0.04f;
} // namespace

void ImGuiRaylibBackend::init() {
    if (initialized_) return;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    io.IniFilename = nullptr;
    ImGui::GetPlatformIO().Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text) { SetClipboardText(text); };
    ImGui::GetPlatformIO().Platform_GetClipboardTextFn = [](ImGuiContext*) { return GetClipboardText(); };

    scale_ = uiScale(static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()));
    buildFonts();
    initialized_ = true;
}

void ImGuiRaylibBackend::shutdown() {
    if (!initialized_) return;
    if (fontTexture_.id != 0) {
        UnloadTexture(fontTexture_);
        fontTexture_ = Texture2D{};
    }
    ImGui::DestroyContext();
    initialized_ = false;
}

void ImGuiRaylibBackend::buildFonts() {
    ImGuiIO& io = ImGui::GetIO();
    theme::applyStyle(scale_);
    io.Fonts->Clear();
    // Titles and scores only need plain letters and digits, which keeps the big size cheap
    static const ImWchar kPlain[] = {0x20, 0x7E, 0xB7, 0xB7, 0}; // The dot joins the two halves of a foreign name in Chinese
    static const ImWchar kBallDigits[] = {'8', '9', 0};
    const bool zh = text::chinese();
    const auto name = [](text::Key k) { return text::textOf(k.index(), text::Language::Chinese); };
    std::vector<const char*> big, titles;
    if (zh) {
        for (const text::Key k : text::kBigTitles) big.push_back(name(k));
        titles = big;
        for (const text::Key k : text::kTitles) titles.push_back(name(k));
        for (const auto& r : career::rivals()) titles.push_back(name(r.name));
        for (int p = 0; p < card::kParts; ++p) // On show in the store
            for (const card::Item& i : card::itemsOf(static_cast<card::Part>(p))) titles.push_back(name(i.name));
        for (const career::ClothLook& c : career::cloths()) titles.push_back(name(c.name));
        for (const text::Key k : story::titles()) titles.push_back(name(k));
    }
    // The ranges have to live until the texture is drawn, below
    const ImVector<ImWchar> bigRanges = rangesOf(big), titleRanges = rangesOf(titles), button = rangesOf({text::kChineseName}),
                            results = rangesOf({text::kRackHanzi.begin(), text::kRackHanzi.end()});
    std::vector<const char*> onCards;
    if (zh)
        for (const card::Item& i : card::itemsOf(card::Part::Title)) onCards.push_back(name(i.name));
    const ImVector<ImWchar> cardRanges = rangesOf(onCards);
    const std::vector<const char*> written{names_.c_str()};
    const ImVector<ImWchar> nameRanges = rangesOf(written);
    const std::vector<std::vector<char>> others = names_.empty() ? std::vector<std::vector<char>>{} : systemFonts();
    const auto addNames = [&](bool title, float size, float grow) { // The first font that has a character draws it
        if (nameRanges[0] == 0) return;
        ImFontConfig cfg{};
        cfg.MergeMode = true;
        io.Fonts->AddFontFromMemoryCompressedTTF(fonts::kRubikBlack_compressed_data, static_cast<int>(fonts::kRubikBlack_compressed_size), std::round(size), &cfg, nameRanges.Data);
        addHan(io, title, size, grow, 0.0f, nameRanges.Data);
        for (const auto& f : others) {
            ImFontConfig own{};
            own.MergeMode = true;
            own.FontDataOwnedByAtlas = false;
            io.Fonts->AddFontFromMemoryTTF(const_cast<char*>(f.data()), static_cast<int>(f.size()), std::round(size * 1.1f), &own, nameRanges.Data);
        }
    };
    body_ = loadFont(io, fonts::kRubikMedium_compressed_data, fonts::kRubikMedium_compressed_size, 21.0f * scale_);
    addHan(io, false, 21.0f * scale_, kBodyGrow, 0.0f, zh ? fonts::kHanRanges : button.Data); // The button for it is always there
    addNames(false, 21.0f * scale_, kBodyGrow);
    bold_ = loadFont(io, fonts::kRubikBlack_compressed_data, fonts::kRubikBlack_compressed_size, 34.0f * scale_);
    if (zh) addHan(io, true, 34.0f * scale_, kBoldGrow, 0.0f, fonts::kHanRanges);
    addNames(true, 34.0f * scale_, kBoldGrow);
    display_ = loadFont(io, fonts::kBowlby_compressed_data, fonts::kBowlby_compressed_size, 64.0f * scale_, kPlain);
    addHan(io, true, 64.0f * scale_, kTitleGrow, kTitleDown, titleRanges.Data);
    addNames(true, 64.0f * scale_, kTitleGrow);
    displayBig_ = loadFont(io, fonts::kBowlby_compressed_data, fonts::kBowlby_compressed_size, 124.0f * scale_, kPlain);
    addHan(io, true, 124.0f * scale_, kTitleGrow, kTitleDown, bigRanges.Data);
    medium_ = loadFont(io, fonts::kRubikMedium_compressed_data, fonts::kRubikMedium_compressed_size, 40.0f * scale_, kPlain);
    addHan(io, false, 40.0f * scale_, kBodyGrow, 0.0f, cardRanges.Data);
    ballDigits_ = loadFont(io, fonts::kRubikBlack_compressed_data, fonts::kRubikBlack_compressed_size, 190.0f * scale_, kBallDigits);
    hanzi_ = loadFont(io, fonts::kTitleSC_compressed_data, fonts::kTitleSC_compressed_size, 128.0f * scale_, results.Data);
    fontNames_ = names_;
    const PadGlyphs pads = reservePadGlyphs(io, body_, 21.0f, scale_), boldPads = reservePadGlyphs(io, bold_, 34.0f, scale_);
    fontScale_ = scale_;
    fontChinese_ = zh;

    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    for (const PadGlyphs& p : {pads, boldPads}) drawPadGlyphs(io, p, bold_);
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    Image img{};
    img.data = pixels;
    img.width = width;
    img.height = height;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    if (fontTexture_.id != 0) UnloadTexture(fontTexture_);
    fontTexture_ = LoadTextureFromImage(img);
    SetTextureFilter(fontTexture_, TEXTURE_FILTER_BILINEAR);
    io.Fonts->SetTexID(static_cast<ImTextureID>(static_cast<uintptr_t>(fontTexture_.id)));
}

void ImGuiRaylibBackend::setNames(const std::string& names) {
    names_.clear();
    for (const char c : names)
        if (static_cast<unsigned char>(c) >= 0x80) names_ += c;
}

bool ImGuiRaylibBackend::canShow(const std::string& name) const {
    for (const char* p = name.c_str(); *p != '\0';) {
        unsigned c = 0;
        p += ImTextCharFromUtf8(&c, p, nullptr);
        if (c == 0 || c > IM_UNICODE_CODEPOINT_MAX) return false;
        for (ImFont* f : {body_, bold_, display_})
            if (f->FindGlyphNoFallback(static_cast<ImWchar>(c)) == nullptr) return false;
    }
    return true;
}

void ImGuiRaylibBackend::updateInput() {
    ImGuiIO& io = ImGui::GetIO();

    int w = GetScreenWidth();
    int h = GetScreenHeight();
    io.DisplaySize = ImVec2(static_cast<float>(w), static_cast<float>(h));
    // Raylib 2D coordinates are already in logical screen units (same space as GetScreenWidth/Height)
    io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
    float dt = GetFrameTime();
    const float scale = uiScale(static_cast<float>(w), static_cast<float>(h));
    scaleSettled_ = scale == scale_ ? scaleSettled_ + static_cast<double>(dt) : 0.0;
    scale_ = scale;
    // Dragging the window edge stretches the old glyphs; new ones are drawn once it stops
    if ((scale_ != fontScale_ && scaleSettled_ > 0.2) || text::chinese() != fontChinese_ || names_ != fontNames_) buildFonts();
    io.FontGlobalScale = scale_ / fontScale_;

    io.DeltaTime = menuFrameTime(dt);

    if (scripted_) {
        io.AddMousePosEvent(scripted_->x, scripted_->y);
    } else if (mouseCaptured_) {
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    } else {
        Vector2 mouse = GetMousePosition();
        io.AddMousePosEvent(mouse.x, mouse.y);
    }
    io.AddMouseButtonEvent(0, scripted_ ? scripted_->down : IsMouseButtonDown(MOUSE_BUTTON_LEFT));
    io.AddMouseButtonEvent(1, IsMouseButtonDown(MOUSE_BUTTON_RIGHT));
    io.AddMouseButtonEvent(2, IsMouseButtonDown(MOUSE_BUTTON_MIDDLE));

    Vector2 wheel = GetMouseWheelMoveV();
    if (wheel.x != 0.0f || wheel.y != 0.0f) {
        io.AddMouseWheelEvent(wheel.x, wheel.y);
    }

    io.AddKeyEvent(ImGuiMod_Shift, IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT));
    io.AddKeyEvent(ImGuiMod_Ctrl,  IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL));
    const bool alt = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT) || scriptedAlt_;
    io.AddKeyEvent(ImGuiMod_Alt, alt);
    enterTaken_ = (IsKeyDown(KEY_ENTER) || scriptedKey_ == ImGuiKey_Enter) && (alt || enterTaken_);

    constexpr int kTrackedKeys[] = {
        KEY_TAB, KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_PAGE_UP, KEY_PAGE_DOWN,
        KEY_HOME, KEY_END, KEY_INSERT, KEY_DELETE, KEY_BACKSPACE, KEY_SPACE, KEY_ENTER,
        KEY_ESCAPE, KEY_LEFT_SHIFT, KEY_RIGHT_SHIFT, KEY_LEFT_CONTROL, KEY_RIGHT_CONTROL,
        KEY_LEFT_ALT, KEY_RIGHT_ALT
    };
    const auto pass = [&](int k) {
        if (const ImGuiKey ik = mapRaylibKey(k); ik != ImGuiKey_None) io.AddKeyEvent(ik, (IsKeyDown(k) || ik == scriptedKey_) && !(ik == ImGuiKey_Enter && enterTaken_));
    };
    for (const int k : kTrackedKeys) pass(k);
    for (int k = KEY_A; k <= KEY_Z; ++k) pass(k); // Any page may listen to any letter

    io.AddKeyEvent(ImGuiKey_GamepadDpadUp, padKeys_.up);
    io.AddKeyEvent(ImGuiKey_GamepadDpadDown, padKeys_.down);
    io.AddKeyEvent(ImGuiKey_GamepadDpadLeft, padKeys_.left);
    io.AddKeyEvent(ImGuiKey_GamepadDpadRight, padKeys_.right);
    io.AddKeyEvent(ImGuiKey_GamepadFaceDown, padKeys_.ok);
    io.AddKeyEvent(ImGuiKey_GamepadFaceRight, padKeys_.back);
    io.AddKeyEvent(theme::kPadX, padKeys_.x);
    io.AddKeyEvent(theme::kPadY, padKeys_.y);
    io.AddKeyEvent(ImGuiKey_GamepadL1, padKeys_.previous);
    io.AddKeyEvent(ImGuiKey_GamepadR1, padKeys_.next);
    io.ConfigNavCursorVisibleAlways = pad_.has_value(); // Someone without a pointer has to see where they are

    int ch = GetCharPressed();
    while (ch > 0) {
        io.AddInputCharacter(static_cast<unsigned int>(ch));
        ch = GetCharPressed();
    }
}

void ImGuiRaylibBackend::beginFrame() {
    if (!initialized_) return;
    updateInput();
    ImGui::NewFrame();
}

void ImGuiRaylibBackend::endFrame() {
    if (!initialized_) return;
    ImGui::Render();
    movePanels(ImGui::GetDrawData());
    renderDrawData(ImGui::GetDrawData());
}

// Only the picture moves: a click goes where the panel will be.
void ImGuiRaylibBackend::movePanels(ImDrawData* drawData) {
    static constexpr std::array<std::string_view, 8> kPanels{"##pause", "##controls", "##positions", "##decision", "##notice", "##storeask", "##training_result", "##replay"};
    std::array<bool, 8> there{};
    for (ImDrawList* list : drawData->CmdLists) {
        const std::string_view name = list->_OwnerName != nullptr ? list->_OwnerName : "";
        for (std::size_t i = 0; i < kPanels.size(); ++i) {
            if (!name.starts_with(kPanels[i]) || (name.size() > kPanels[i].size() && name[kPanels[i].size()] != '/')) continue; // Or what scrolls inside it
            there[i] = true;
            const float left = rising_ ? panelToGo(panelFor_[i]) : 0.0f;
            if (left <= 0.0f) continue;
            const float dx = i == 0 ? left * 260.0f * scale_ : 0.0f, dy = i == 0 ? 0.0f : left * 70.0f * scale_; // The menu comes from its side
            for (ImDrawVert& v : list->VtxBuffer) {
                v.pos.x += dx, v.pos.y += dy;
                const auto alpha = static_cast<ImU32>(static_cast<float>(v.col >> 24) * (1.0f - left));
                v.col = (v.col & 0x00FFFFFFu) | (alpha << 24);
            }
            for (ImDrawCmd& c : list->CmdBuffer) c.ClipRect = ImVec4(c.ClipRect.x + dx, c.ClipRect.y + dy, c.ClipRect.z + dx, c.ClipRect.w + dy);
        }
    }
    for (std::size_t i = 0; i < there.size(); ++i) panelFor_[i] = there[i] ? panelFor_[i] + static_cast<double>(ImGui::GetIO().DeltaTime) : 0.0;
}

void ImGuiRaylibBackend::renderDrawData(ImDrawData* drawData) {
    if (!drawData || drawData->CmdListsCount == 0) return;

    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlDisableDepthTest();

    const ImVec2 clipOff = drawData->DisplayPos;

    for (int n = 0; n < drawData->CmdListsCount; ++n) {
        const ImDrawList* cmdList = drawData->CmdLists[n];
        const ImDrawVert* vtxBuf = cmdList->VtxBuffer.Data;
        const ImDrawIdx* idxBuf = cmdList->IdxBuffer.Data;

        for (int cmdI = 0; cmdI < cmdList->CmdBuffer.Size; ++cmdI) {
            const ImDrawCmd* pcmd = &cmdList->CmdBuffer[cmdI];
            if (pcmd->UserCallback) {
                pcmd->UserCallback(cmdList, pcmd);
                continue;
            }

            const float clipX1 = pcmd->ClipRect.x - clipOff.x;
            const float clipY1 = pcmd->ClipRect.y - clipOff.y;
            const float clipX2 = pcmd->ClipRect.z - clipOff.x;
            const float clipY2 = pcmd->ClipRect.w - clipOff.y;
            if (clipX2 <= clipX1 || clipY2 <= clipY1) continue;

            BeginScissorMode(
                static_cast<int>(std::floor(clipX1)),
                static_cast<int>(std::floor(clipY1)),
                static_cast<int>(std::ceil(clipX2 - clipX1)),
                static_cast<int>(std::ceil(clipY2 - clipY1))
            );

            unsigned int texId = static_cast<unsigned int>(pcmd->GetTexID());
            if (texId == 0) texId = fontTexture_.id;

            rlSetTexture(texId);
            // NOTE: In Raylib's rlgl, rlSetTexture() ONLY applies to RL_QUADS batches!
            // Emit each ImGui triangle as a degenerate quad (v0, v1, v2, v2) so the font texture binds.
            rlBegin(RL_QUADS);
            for (unsigned int i = 0; i < pcmd->ElemCount; i += 3) {
                if (rlCheckRenderBatchLimit(4)) {
                    rlSetTexture(texId);
                }
                const int corners[4] = {0, 1, 2, 2};
                for (int c = 0; c < 4; ++c) {
                    const ImDrawVert& v = vtxBuf[idxBuf[pcmd->IdxOffset + i + corners[c]]];
                    uint8_t r = static_cast<uint8_t>((v.col >> 0) & 0xFF);
                    uint8_t g = static_cast<uint8_t>((v.col >> 8) & 0xFF);
                    uint8_t b = static_cast<uint8_t>((v.col >> 16) & 0xFF);
                    uint8_t a = static_cast<uint8_t>((v.col >> 24) & 0xFF);
                    rlColor4ub(r, g, b, a);
                    rlTexCoord2f(v.uv.x, v.uv.y);
                    rlVertex2f(v.pos.x, v.pos.y);
                }
            }
            rlEnd();
            rlDrawRenderBatchActive();
            rlSetTexture(0);
            EndScissorMode();
        }
    }

    rlDrawRenderBatchActive();
    rlEnableDepthTest();
    rlEnableBackfaceCulling();
}

void ImGuiRaylibBackend::setPad(const Pad& pad, const input::PadMenuKeys& keys) {
    pad_ = pad;
    padKeys_ = pad ? keys : input::PadMenuKeys{};
}

void ImGuiRaylibBackend::padLegend(bool back) const {
    if (!pad_) return;
    const bool editing = ImGui::IsAnyItemActive() && !ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown); // A slider has the D-pad
    std::string s = editing ? padText(PadSymbol::DpadSides, *pad_) + " " + text::tr("Change") : padText(PadSymbol::A, *pad_) + " " + text::tr("Choose");
    if (back || editing) s += "    " + padText(PadSymbol::B, *pad_) + " " + text::tr("Back");
    theme::chip(ImGui::GetForegroundDrawList(), body_, 20.0f * scale_, ImVec2(36.0f * scale_, ImGui::GetIO().DisplaySize.y - 54.0f * scale_), 0.0f,
                theme::withAlpha(theme::kInk, 0.92f), theme::kWhite, s.c_str());
}

bool ImGuiRaylibBackend::wantsMouse() const {
    return initialized_ && ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiRaylibBackend::wantsKeyboard() const {
    return initialized_ && ImGui::GetIO().WantCaptureKeyboard;
}

bool ImGuiRaylibBackend::wantsTextInput() const {
    return initialized_ && ImGui::GetIO().WantTextInput;
}

} // namespace snooker::ui
