#pragma once

#include "core/types.hpp"

#include <raylib.h>

#include <optional>

namespace snooker::input {

enum class CameraView : uint8_t {
    CueAimPOV = 0, // [1] Low behind cue stick down the line of aim
    FreeOrbit = 1, // [2] 3D walk-around orbit around the 12ft table
    Overhead = 2   // [3] Crisp full-table top-down tactical view
};

class CameraRig {
public:
    CameraRig();

    CameraView view() const { return view_; }
    void setView(CameraView view);
    const Camera3D& camera() const { return camera_; }

    // Updates camera transform (stays steady during simulation shots as requested)
    void update(const TableState& state, double aimYaw, double elevationDeg,
                bool isSimulating, bool strokeActive, bool uiCapturesMouse, float dt);

    // Projects a 2D screen pixel onto the horizontal slate plane (y = planeY)
    std::optional<Vec2> screenToSlateXZ(Vector2 screenPos, double planeY = 0.02625) const;

private:
    CameraView view_ = CameraView::CueAimPOV;
    Camera3D camera_{};

    // Free Orbit parameters
    float orbitYaw_ = 0.45f;
    float orbitPitch_ = 0.58f;
    float orbitDist_ = 3.15f;
    Vector3 orbitTarget_ = {0.0f, 0.05f, 0.0f};

    // Cue POV cached steady pose (freezes during shot simulation)
    bool hasFrozenCuePose_ = false;
    Vector3 frozenPos_{};
    Vector3 frozenTarget_{};
};

} // namespace snooker::input
