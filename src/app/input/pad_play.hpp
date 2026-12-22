#pragma once
// The controller layout during a match: what each stick and button does to the shot, the camera
// and the cue ball in hand. Sticks move things at a speed, so all of it is per second.

#include "app/input/camera_rig.hpp"
#include "app/input/gamepad.hpp"
#include "app/input/placement_drag.hpp"
#include "app/input/stroke_controller.hpp"

namespace snooker::input {

// `placing`: the right stick and the D-pad belong to the cue ball.
void padStroke(const PadFrame& pad, bool placing, StrokeInput& in);
// Left stick: height and zoom while aiming; round the table in the free view, zoom with L1 held.
CameraInput padCamera(const PadFrame& pad, CameraMode mode, double dt);
void padPlacement(const PadFrame& pad, PlacementInput& in);

// X and View have more than one job; the most urgent one that applies wins.
enum class PadX : uint8_t { None, PushOut, CallPocket, Undo };
PadX padXJob(bool canPushOut, bool canCall, bool practice);
enum class PadView : uint8_t { None, ExtraTime, Retry, Replay };
PadView padViewJob(bool canExtend, bool practice, bool hasReplay);

} // namespace snooker::input
