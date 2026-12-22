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

    ImFont* body() const { return body_; }   // Rubik Medium: labels and sentences
    ImFont* bold() const { return bold_; }   // Rubik Black: names and values
    // Bowlby One: titles, scores, PLAY. Two sizes are drawn, so ask for the one nearest to px.
    ImFont* display(float px) const { return px > 78.0f * scale_ ? displayBig_ : display_; }
    ImFont* ballDigits() const { return ballDigits_; } // Only "8" and "9", drawn big for the home screen
    ImFont* hanzi() const { return hanzi_; } // Douyin Sans: only the 9-ball results, 大金 小金 普胜
    // UI scale for the current window (1.0 at 1600x900).
    float scale() const { return scale_; }

private:
    bool mouseCaptured_ = false;
    ImFont* body_ = nullptr;
    ImFont* bold_ = nullptr;
    ImFont* display_ = nullptr;
    ImFont* displayBig_ = nullptr;
    ImFont* ballDigits_ = nullptr;
    ImFont* hanzi_ = nullptr;
    float scale_ = 1.0f;
    float fontScale_ = 0.0f;    // Scale the glyphs were drawn for
    bool fontChinese_ = false;  // Whether they hold the Chinese characters
    double scaleSettled_ = 0.0; // s since the window size last changed the scale

    Texture2D fontTexture_{};
    bool initialized_ = false;

    void buildFonts(); // Glyphs drawn at the current scale and for the current language
    void updateInput();
    void renderDrawData(ImDrawData* drawData);
};

} // namespace snooker::ui
