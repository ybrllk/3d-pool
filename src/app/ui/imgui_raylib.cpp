#include "app/ui/imgui_raylib.hpp"

#include "app/career/rivals.hpp"
#include "app/text/strings.hpp"
#include "app/ui/fonts_charset.hpp"
#include "app/ui/fonts_data.hpp"
#include "app/ui/home_model.hpp"
#include "app/ui/theme.hpp"

#include <rlgl.h>

#include <cfloat>
#include <cmath>
#include <cstdint>
#include <vector>

namespace snooker::ui {

namespace {
ImGuiKey mapRaylibKey(int key) {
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
        case KEY_A:             return ImGuiKey_A;
        case KEY_C:             return ImGuiKey_C;
        case KEY_V:             return ImGuiKey_V;
        case KEY_X:             return ImGuiKey_X;
        case KEY_Y:             return ImGuiKey_Y;
        case KEY_Z:             return ImGuiKey_Z;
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
constexpr float kBodyGrow = 1.22f, kBoldGrow = 1.12f, kTitleGrow = 1.04f, kTitleDown = 0.04f;
} // namespace

void ImGuiRaylibBackend::init() {
    if (initialized_) return;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;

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
    }
    // The ranges have to live until the texture is drawn, below
    const ImVector<ImWchar> bigRanges = rangesOf(big), titleRanges = rangesOf(titles), button = rangesOf({text::kChineseName}),
                            results = rangesOf({text::kRackHanzi.begin(), text::kRackHanzi.end()});
    body_ = loadFont(io, fonts::kRubikMedium_compressed_data, fonts::kRubikMedium_compressed_size, 21.0f * scale_);
    addHan(io, false, 21.0f * scale_, kBodyGrow, 0.0f, zh ? fonts::kHanRanges : button.Data); // The button for it is always there
    bold_ = loadFont(io, fonts::kRubikBlack_compressed_data, fonts::kRubikBlack_compressed_size, 34.0f * scale_);
    if (zh) addHan(io, true, 34.0f * scale_, kBoldGrow, 0.0f, fonts::kHanRanges);
    display_ = loadFont(io, fonts::kBowlby_compressed_data, fonts::kBowlby_compressed_size, 64.0f * scale_, kPlain);
    addHan(io, true, 64.0f * scale_, kTitleGrow, kTitleDown, titleRanges.Data);
    displayBig_ = loadFont(io, fonts::kBowlby_compressed_data, fonts::kBowlby_compressed_size, 124.0f * scale_, kPlain);
    addHan(io, true, 124.0f * scale_, kTitleGrow, kTitleDown, bigRanges.Data);
    ballDigits_ = loadFont(io, fonts::kRubikBlack_compressed_data, fonts::kRubikBlack_compressed_size, 190.0f * scale_, kBallDigits);
    hanzi_ = loadFont(io, fonts::kTitleSC_compressed_data, fonts::kTitleSC_compressed_size, 128.0f * scale_, results.Data);
    fontScale_ = scale_;
    fontChinese_ = zh;

    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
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
    if ((scale_ != fontScale_ && scaleSettled_ > 0.2) || text::chinese() != fontChinese_) buildFonts();
    io.FontGlobalScale = scale_ / fontScale_;

    io.DeltaTime = (dt > 0.0f && dt < 0.25f) ? dt : (1.0f / 60.0f);

    if (mouseCaptured_) {
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    } else {
        Vector2 mouse = GetMousePosition();
        io.AddMousePosEvent(mouse.x, mouse.y);
    }
    io.AddMouseButtonEvent(0, IsMouseButtonDown(MOUSE_BUTTON_LEFT));
    io.AddMouseButtonEvent(1, IsMouseButtonDown(MOUSE_BUTTON_RIGHT));
    io.AddMouseButtonEvent(2, IsMouseButtonDown(MOUSE_BUTTON_MIDDLE));

    Vector2 wheel = GetMouseWheelMoveV();
    if (wheel.x != 0.0f || wheel.y != 0.0f) {
        io.AddMouseWheelEvent(wheel.x, wheel.y);
    }

    io.AddKeyEvent(ImGuiMod_Shift, IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT));
    io.AddKeyEvent(ImGuiMod_Ctrl,  IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL));
    io.AddKeyEvent(ImGuiMod_Alt,   IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT));

    constexpr int kTrackedKeys[] = {
        KEY_TAB, KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_PAGE_UP, KEY_PAGE_DOWN,
        KEY_HOME, KEY_END, KEY_INSERT, KEY_DELETE, KEY_BACKSPACE, KEY_SPACE, KEY_ENTER,
        KEY_ESCAPE, KEY_LEFT_SHIFT, KEY_RIGHT_SHIFT, KEY_LEFT_CONTROL, KEY_RIGHT_CONTROL,
        KEY_LEFT_ALT, KEY_RIGHT_ALT, KEY_A, KEY_C, KEY_V, KEY_X, KEY_Y, KEY_Z
    };
    for (int k : kTrackedKeys) {
        ImGuiKey ik = mapRaylibKey(k);
        if (ik != ImGuiKey_None) {
            io.AddKeyEvent(ik, IsKeyDown(k));
        }
    }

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
    renderDrawData(ImGui::GetDrawData());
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
