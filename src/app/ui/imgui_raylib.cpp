#include "app/ui/imgui_raylib.hpp"

#include <rlgl.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <initializer_list>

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

ImFont* loadFont(ImGuiIO& io, std::initializer_list<const char*> paths, float size) {
    ImFontConfig cfg{};
    cfg.OversampleH = 3;
    cfg.OversampleV = 2;
    cfg.PixelSnapH = false;
    for (const char* path : paths) {
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) {
            if (ImFont* f = io.Fonts->AddFontFromFileTTF(path, size, &cfg)) return f;
        }
    }
    ImFontConfig def{};
    def.SizePixels = size;
    return io.Fonts->AddFontDefault(&def);
}
} // namespace

void ImGuiRaylibBackend::init() {
    if (initialized_) return;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;

    setupBroadcastStyle();
#ifdef _WIN32
    body_ = loadFont(io, {"C:\\Windows\\Fonts\\segoeui.ttf", "C:\\Windows\\Fonts\\arial.ttf"}, 19.0f);
    display_ = loadFont(io, {"C:\\Windows\\Fonts\\segoeuib.ttf", "C:\\Windows\\Fonts\\arialbd.ttf"}, 34.0f);
#else
    body_ = loadFont(io, {"/usr/share/fonts/opentype/inter/Inter-Regular.otf",
                          "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                          "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"}, 19.0f);
    display_ = loadFont(io, {"/usr/share/fonts/opentype/inter/Inter-Bold.otf",
                             "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                             "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf"}, 34.0f);
#endif

    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    Image img{};
    img.data = pixels;
    img.width = width;
    img.height = height;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    fontTexture_ = LoadTextureFromImage(img);
    SetTextureFilter(fontTexture_, TEXTURE_FILTER_BILINEAR);

    io.Fonts->SetTexID(static_cast<ImTextureID>(static_cast<uintptr_t>(fontTexture_.id)));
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

void ImGuiRaylibBackend::setupBroadcastStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 10.0f;
    style.ChildRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.GrabRounding = 6.0f;
    style.PopupRounding = 8.0f;
    style.TabRounding = 6.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.WindowPadding = ImVec2(16.0f, 14.0f);
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(10.0f, 8.0f);
    style.GrabMinSize = 14.0f;
    style.ScrollbarSize = 12.0f;

    // Broadcast graphics: smoked charcoal glass, champagne-gold accents, baize-green actions
    ImVec4* c = style.Colors;
    c[ImGuiCol_Text]                 = ImVec4(0.95f, 0.95f, 0.93f, 1.00f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.58f, 0.58f, 0.56f, 1.00f);
    c[ImGuiCol_WindowBg]             = ImVec4(0.055f, 0.06f, 0.07f, 0.90f);
    c[ImGuiCol_ChildBg]              = ImVec4(0.09f, 0.10f, 0.11f, 0.70f);
    c[ImGuiCol_PopupBg]              = ImVec4(0.07f, 0.075f, 0.085f, 0.97f);
    c[ImGuiCol_Border]               = ImVec4(0.85f, 0.70f, 0.40f, 0.35f);
    c[ImGuiCol_FrameBg]              = ImVec4(0.16f, 0.17f, 0.19f, 0.95f);
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.22f, 0.23f, 0.26f, 1.00f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.27f, 0.28f, 0.31f, 1.00f);
    c[ImGuiCol_TitleBg]              = ImVec4(0.06f, 0.07f, 0.08f, 1.00f);
    c[ImGuiCol_TitleBgActive]        = ImVec4(0.09f, 0.10f, 0.11f, 1.00f);
    c[ImGuiCol_Button]               = ImVec4(0.11f, 0.42f, 0.27f, 0.95f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.15f, 0.54f, 0.35f, 1.00f);
    c[ImGuiCol_ButtonActive]         = ImVec4(0.19f, 0.64f, 0.42f, 1.00f);
    c[ImGuiCol_Header]               = ImVec4(0.85f, 0.70f, 0.40f, 0.30f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(0.85f, 0.70f, 0.40f, 0.45f);
    c[ImGuiCol_HeaderActive]         = ImVec4(0.85f, 0.70f, 0.40f, 0.60f);
    c[ImGuiCol_CheckMark]            = ImVec4(0.95f, 0.80f, 0.45f, 1.00f);
    c[ImGuiCol_SliderGrab]           = ImVec4(0.90f, 0.75f, 0.42f, 1.00f);
    c[ImGuiCol_SliderGrabActive]     = ImVec4(1.00f, 0.85f, 0.52f, 1.00f);
    c[ImGuiCol_Separator]            = ImVec4(0.85f, 0.70f, 0.40f, 0.30f);
    c[ImGuiCol_Tab]                  = ImVec4(0.12f, 0.13f, 0.15f, 1.00f);
    c[ImGuiCol_TabHovered]           = ImVec4(0.85f, 0.70f, 0.40f, 0.45f);
    c[ImGuiCol_TabSelected]          = ImVec4(0.85f, 0.70f, 0.40f, 0.32f);
    c[ImGuiCol_ModalWindowDimBg]     = ImVec4(0.0f, 0.0f, 0.0f, 0.45f);
}

void ImGuiRaylibBackend::updateInput() {
    ImGuiIO& io = ImGui::GetIO();

    int w = GetScreenWidth();
    int h = GetScreenHeight();
    io.DisplaySize = ImVec2(static_cast<float>(w), static_cast<float>(h));
    // Raylib 2D coordinates are already in logical screen units (same space as GetScreenWidth/Height)
    io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
    scale_ = std::clamp(static_cast<float>(h) / 900.0f, 0.72f, 1.8f);
    io.FontGlobalScale = scale_;

    float dt = GetFrameTime();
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
