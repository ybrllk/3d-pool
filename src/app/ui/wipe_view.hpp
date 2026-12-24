#pragma once

// Draws what wipe_model.hpp works out: the picture of the old screen, and the ball or circle that takes it away.

#include "app/ui/imgui_raylib.hpp"
#include "app/ui/wipe_model.hpp"

#include <raylib.h>

#include <array>
#include <future>

namespace snooker::ui {

// A shaded ball with a picture round it (renderer/procedural_textures.hpp), from the front, where its number is. It has
// rolled `turn` radians to the right.
void rollingBall(ImDrawList* dl, unsigned int texture, ImVec2 middle, float radius, float turn);

class WipeView {
public:
    void takePicture(); // Of what has been drawn so far, before it is shown
    bool hasPicture() const { return picture_.id != 0; }
    void draw(ImDrawList* dl, const Wipe& w);
    // A ball painted finely enough to fill the window. 0 is a snooker red.
    unsigned int ball(int number);
    // Every frame: paints the balls one after another on a thread of its own, so that none holds up a match that begins.
    void prepare();
    void shutdown();

private:
    void drop(); // The picture
    static constexpr std::array<int, 4> kBalls{8, 9, 109, 0}; // 109: the nine in gold
    struct Ball {
        Texture2D picture{};
        std::future<Image> coming;
    };
    Texture2D picture_{};
    std::array<Ball, kBalls.size()> balls_{};
};

} // namespace snooker::ui
