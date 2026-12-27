#pragma once

// The people of the stories: flat, without faces. Each is a colour, an outline and one thing they carry.
// Raylib-free and unit-tested.

#include "app/cues/cue_art.hpp"
#include "app/story/cast.hpp"

namespace snooker::story {

// A person is as wide as kPersonWide of their height. Clear round them, and cut off at the lower edge.
inline constexpr float kPersonWide = 0.68f;
// Painted in parts that lie over each other in the same place, so that the head can move: side by side in one picture
// are the hair behind, the body and the head. The hair and the head turn together about the neck.
inline constexpr int kPersonParts = 3;
inline constexpr float kNeckX = 0.506f, kNeckY = 0.545f; // In shares of the person's width and height
cues::Picture paintPerson(Who who, int height);
cues::Rgb skinOf(Who who);
cues::Rgb shadeOf(Who who);

// The height to paint for one shown `shown` pixels high: a few steps, so that a window being resized does not paint without end.
int personHeight(float shown);

} // namespace snooker::story
