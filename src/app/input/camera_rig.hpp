#pragma once

#include "core/types.hpp"

#include <raylib.h>

#include <optional>

namespace snooker::input {

enum class CameraView : uint8_t {
    CueAimPOV = 0, // [1] Sightline behind cue with adjustable standing/crouched pitch & zoom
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

    // Cue POV user-adjustable height/pitch & distance (RMB drag up/down, W/S zoom)
    float cueEyeHeightOffset_ = 0.0f; // Added to base eye height (-0.08 .. +0.65 m)
    float cueBackDist_ = 1.24f;       // Distance behind cue ball (0.90 .. 2.10 m)

    // Free Orbit parameters
    float orbitYaw_ = 0.52f;
    float orbitPitch_ = 0.56f;
    float orbitDist_ = 3.20f;
    Vector3 orbitTarget_ = {0.0f, 0.05f, 0.0f};

    // Cue POV cached steady pose (freezes during shot simulation)
    bool hasFrozenCuePose_ = false;
    Vector3 frozenPos_{};
    Vector3 frozenTarget_{};
};

} // namespace snooker::input
