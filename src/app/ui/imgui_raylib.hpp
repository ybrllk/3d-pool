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
    bool wantsKeyboard() const;

private:
    Texture2D fontTexture_{};
    bool initialized_ = false;

    void setupClassicClubStyle();
    void updateInput();
    void renderDrawData(ImDrawData* drawData);
};

} // namespace snooker::ui
