#pragma once

#include "app/input/stroke_controller.hpp"

namespace snooker::ui {

// Interactive 2D Cue-Ball tip contact (screw/top/side) & cue elevation widget + stroke gauge
class SpinWidget {
public:
    void draw(input::StrokeController& stroke, bool canEdit);
};

} // namespace snooker::ui
