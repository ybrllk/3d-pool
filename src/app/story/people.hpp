#pragma once

// The people of the stories: flat, without faces. Each is a colour, an outline and one thing they carry.
// Raylib-free and unit-tested.

#include "app/cues/cue_art.hpp"
#include "app/story/cast.hpp"

namespace snooker::story {

// Their picture is as wide as kPersonWide of its height. Clear round the person, who is cut off at the lower edge.
inline constexpr float kPersonWide = 0.68f;
cues::Picture paintPerson(Who who, int height);
cues::Rgb skinOf(Who who);
cues::Rgb shadeOf(Who who);

// The height to paint for one shown `shown` pixels high: a few steps, so that a window being resized does not paint without end.
int personHeight(float shown);

} // namespace snooker::story
