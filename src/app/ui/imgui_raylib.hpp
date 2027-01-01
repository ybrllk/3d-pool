#pragma once

#include "app/input/gamepad.hpp"
#include "app/ui/pad_symbols.hpp"

#include <imgui.h>
#include <raylib.h>

#include <array>
#include <string>
#include <vector>

namespace snooker::ui {

// Fonts that come with the computer, for scripts the game has no letters for. Reads them anew each time.
std::vector<std::vector<char>> systemFonts();

// Lightweight, self-contained Dear ImGui <-> Raylib 5.5 (OpenGL 3.3 / rlgl) backend
class ImGuiRaylibBackend {
public:
    void init();
    void shutdown();
    void beginFrame();
    void endFrame();
    void setRising(bool on) { rising_ = on; } // Panels over the game slide in

    bool wantsMouse() const;
    // While the game locks the cursor for mouse-look, ImGui sees no pointer (no hover, no clicks).
    void setMouseCaptured(bool captured) { mouseCaptured_ = captured; }
    // In place of the real mouse, for the E2E suite.
    struct Mouse {
        float x = 0.0f, y = 0.0f;
        bool down = false;
    };
    void scriptMouse(const std::optional<Mouse>& m) { scripted_ = m; }
    void holdKey(ImGuiKey key, bool alt = false) { scriptedKey_ = key, scriptedAlt_ = alt; } // ImGuiKey_None lets it go
    // The controller in use, whose symbols the labels show, and what it does in the menus.
    void setPad(const Pad& pad, const input::PadMenuKeys& keys);
    const Pad& pad() const { return pad_; }
    // For pages about the controller when none has been touched yet
    input::PadStyle padStyle() const { return pad_.value_or(input::PadStyle::Xbox); }
    // Bottom left of a panel's screen: "(A) Choose   (B) Back". Nothing without a controller.
    void padLegend(bool back) const;

    bool wantsKeyboard() const;
    bool wantsTextInput() const;
    bool ready() const { return initialized_; }

    // Names a friend may have written in any script. What the game's own fonts lack comes from the
    // computer's; canShow says whether every character of one was found.
    void setNames(const std::string& names);
    bool canShow(const std::string& name) const;

    ImFont* body() const { return body_; }   // Rubik Medium: labels and sentences
    ImFont* bold() const { return bold_; }   // Rubik Black: names and values
    // Bowlby One: titles, scores, PLAY. Two sizes are drawn, so ask for the one nearest to px.
    ImFont* display(float px) const { return px > 78.0f * scale_ ? displayBig_ : display_; }
    ImFont* medium() const { return medium_; } // Rubik Medium drawn larger: only the titles on a player's card
    ImFont* ballDigits() const { return ballDigits_; } // Only "8" and "9", drawn big for the home screen
    ImFont* hanzi() const { return hanzi_; } // Douyin Sans: only the 9-ball results, 大金 小金 普胜
    // UI scale for the current window (1.0 at 1600x900).
    float scale() const { return scale_; }

private:
    bool mouseCaptured_ = false;
    std::optional<Mouse> scripted_;
    ImGuiKey scriptedKey_ = ImGuiKey_None;
    bool scriptedAlt_ = false;
    bool enterTaken_ = false; // It went down with Alt, which is full screen, and chooses nothing until it is let go
    bool rising_ = false;
    std::array<double, 8> panelFor_{}; // s each of kPanels has been there
    void movePanels(ImDrawData* drawData);
    Pad pad_{};
    input::PadMenuKeys padKeys_{};
    ImFont* body_ = nullptr;
    ImFont* bold_ = nullptr;
    ImFont* display_ = nullptr;
    ImFont* displayBig_ = nullptr;
    ImFont* medium_ = nullptr;
    ImFont* ballDigits_ = nullptr;
    ImFont* hanzi_ = nullptr;
    std::string names_, fontNames_; // Their characters beyond plain letters, and those the glyphs were drawn with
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
