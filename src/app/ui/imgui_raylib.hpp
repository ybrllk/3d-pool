#pragma once

#include <imgui.h>
#include <raylib.h>

namespace snooker::ui {

// Lightweight, self-contained Dear ImGui <-> Raylib 5.5 (OpenGL 3.3 / rlgl) backend
class ImGuiRaylibBackend {
public:
    void init();
    void shutdown();
    void beginFrame();
    void endFrame();

    bool wantsMouse() const;
    // While the game locks the cursor for mouse-look, ImGui sees no pointer (no hover, no clicks).
    void setMouseCaptured(bool captured) { mouseCaptured_ = captured; }
    bool wantsKeyboard() const;
    bool wantsTextInput() const;
    bool ready() const { return initialized_; }

    // Regular body font and a large display font for the scoreboard.
    ImFont* body() const { return body_; }
    ImFont* display() const { return display_; }
    // UI scale for the current window height (1.0 at 900 px).
    float scale() const { return scale_; }

private:
    bool mouseCaptured_ = false;
    ImFont* body_ = nullptr;
    ImFont* display_ = nullptr;
    float scale_ = 1.0f;

    Texture2D fontTexture_{};
    bool initialized_ = false;

    void setupBroadcastStyle();
    void updateInput();
    void renderDrawData(ImDrawData* drawData);
};

} // namespace snooker::ui
