#pragma once

// Draws what wipe_model.hpp works out: the picture of the old screen, and the ball or circle that takes it away.

#include "app/ui/imgui_raylib.hpp"
#include "app/ui/wipe_model.hpp"

#include <raylib.h>

namespace snooker::ui {

// A shaded ball with a picture round it (renderer/procedural_textures.hpp), from the front, where its number is. It has
// rolled `turn` radians to the right.
void rollingBall(ImDrawList* dl, unsigned int texture, ImVec2 middle, float radius, float turn);

class WipeView {
public:
    void takePicture(); // Of what has been drawn so far, before it is shown
    bool hasPicture() const { return picture_.id != 0; }
    void draw(ImDrawList* dl, const Wipe& w);
    // A ball painted finely enough to fill the window. 0 is a snooker red. One at a time is kept.
    unsigned int ball(int number);
    void shutdown();

private:
    void drop(); // The picture
    Texture2D picture_{}, ball_{};
    int ballNumber_ = -1;
};

} // namespace snooker::ui
