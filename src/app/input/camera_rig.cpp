#include "app/input/camera_rig.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::input {

namespace {
constexpr float kPi = 3.1415926535f;
} // namespace

CameraRig::CameraRig() {
    camera_.position = {0.0f, 0.45f, 2.5f};
    camera_.target = {0.0f, 0.03f, 0.0f};
    camera_.up = {0.0f, 1.0f, 0.0f};
    camera_.fovy = 44.0f;
    camera_.projection = CAMERA_PERSPECTIVE;
}

void CameraRig::setView(CameraView view) {
    view_ = view;
    hasFrozenCuePose_ = false;
}

void CameraRig::update(const TableState& state, double aimYaw, double elevationDeg,
                       bool isSimulating, bool strokeActive, bool uiCapturesMouse, float dt) {
    if (view_ == CameraView::Overhead) {
        camera_.position = {0.0f, 5.75f, -0.22f};
        camera_.target = {0.0f, 0.0f, -0.222f};
        camera_.up = {0.0f, 0.0f, -1.0f};
        camera_.fovy = 44.0f;
        hasFrozenCuePose_ = false;
        return;
    }

    camera_.up = {0.0f, 1.0f, 0.0f};
    camera_.fovy = 45.0f;

    if (view_ == CameraView::FreeOrbit) {
        hasFrozenCuePose_ = false;
        if (!uiCapturesMouse && !strokeActive) {
            if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
                Vector2 delta = GetMouseDelta();
                orbitYaw_ += delta.x * 0.0065f;
                orbitPitch_ = std::clamp(orbitPitch_ + delta.y * 0.0055f, 0.14f, 1.42f);
            }
            bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
            float wheel = GetMouseWheelMove();
            if (ctrl && std::abs(wheel) > 0.001f) {
                orbitDist_ = std::clamp(orbitDist_ - wheel * 0.25f, 1.1f, 5.4f);
            }
            if (IsKeyDown(KEY_EQUAL) || IsKeyDown(KEY_KP_ADD)) {
                orbitDist_ = std::clamp(orbitDist_ - 1.8f * dt, 1.1f, 5.4f);
            }
            if (IsKeyDown(KEY_MINUS) || IsKeyDown(KEY_KP_SUBTRACT)) {
                orbitDist_ = std::clamp(orbitDist_ + 1.8f * dt, 1.1f, 5.4f);
            }
            if (!IsKeyDown(KEY_LEFT_ALT) && !IsKeyDown(KEY_RIGHT_ALT)) {
                float panSpeed = 1.4f * dt;
                float sinY = std::sin(orbitYaw_);
                float cosY = std::cos(orbitYaw_);
                if (IsKeyDown(KEY_W)) { orbitTarget_.x -= sinY * panSpeed; orbitTarget_.z -= cosY * panSpeed; }
                if (IsKeyDown(KEY_S)) { orbitTarget_.x += sinY * panSpeed; orbitTarget_.z += cosY * panSpeed; }
                if (IsKeyDown(KEY_A)) { orbitTarget_.x -= cosY * panSpeed; orbitTarget_.z += sinY * panSpeed; }
                if (IsKeyDown(KEY_D)) { orbitTarget_.x += cosY * panSpeed; orbitTarget_.z -= sinY * panSpeed; }
                orbitTarget_.x = std::clamp(orbitTarget_.x, -1.1f, 1.1f);
                orbitTarget_.z = std::clamp(orbitTarget_.z, -2.0f, 2.0f);
            }
        }

        float horiz = orbitDist_ * std::cos(orbitPitch_);
        camera_.position = {
            orbitTarget_.x + horiz * std::sin(orbitYaw_),
            orbitTarget_.y + orbitDist_ * std::sin(orbitPitch_),
            orbitTarget_.z + horiz * std::cos(orbitYaw_)
        };
        camera_.target = orbitTarget_;
        return;
    }

    // -----------------------------------------------------------------------
    // View == CueAimPOV: Clear, unobstructed sightline even near rails or at high elevation!
    // -----------------------------------------------------------------------
    if (isSimulating && hasFrozenCuePose_) {
        camera_.position = frozenPos_;
        camera_.target = frozenTarget_;
        return;
    }

    // Allow player to smoothly raise/lower head height (RMB drag up/down) and zoom back/in (W/S)
    if (!uiCapturesMouse && !strokeActive) {
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            Vector2 delta = GetMouseDelta();
            // Dragging mouse down raises camera view taller to inspect the pot; up crouches lower
            cueEyeHeightOffset_ = std::clamp(cueEyeHeightOffset_ + delta.y * 0.0028f, -0.06f, 0.72f);
        }
        bool altDown = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
        if (!altDown) {
            if (IsKeyDown(KEY_W)) cueBackDist_ = std::clamp(cueBackDist_ - 1.1f * dt, 0.88f, 2.15f);
            if (IsKeyDown(KEY_S)) cueBackDist_ = std::clamp(cueBackDist_ + 1.1f * dt, 0.88f, 2.15f);
            // Reset Cue POV height & zoom to default with Home or Tab
            if (IsKeyPressed(KEY_HOME)) {
                cueEyeHeightOffset_ = 0.0f;
                cueBackDist_ = 1.24f;
            }
        }
    }

    const auto& cue = state.cueBall();
    const float cx = static_cast<float>(cue.pos.x);
    const float cy = static_cast<float>(cue.pos.y);
    const float cz = static_cast<float>(cue.pos.z);

    const float dirX = static_cast<float>(std::sin(aimYaw));
    const float dirZ = static_cast<float>(-std::cos(aimYaw));

    const float elevRad = static_cast<float>(std::clamp(elevationDeg, 0.0, 60.0) * (kPi / 180.0));
    const float elevFactor = static_cast<float>(std::clamp(elevationDeg / 60.0, 0.0, 1.0));

    // Step slightly back when cue is steeply elevated so the player sees the cue ball AND distant pot clearly
    const float backDist = cueBackDist_ + 0.30f * elevFactor;

    // CRITICAL FIX: Compute the exact height of the elevated cue shaft at camera distance (up to cue length 1.45 m)
    // and ensure the camera eye ALWAYS sits comfortably ABOVE the cue shaft (+0.22 m clearance) so the
    // cue butt NEVER blocks the lens when near a side cushion or at high elevation!
    const float cueLenAtCam = std::min(backDist, 1.35f);
    const float cueShaftYAtCam = cy + cueLenAtCam * std::sin(elevRad);
    const float baseEyeY = cy + 0.34f + cueEyeHeightOffset_;
    const float minClearEyeY = cueShaftYAtCam + 0.22f;
    const float eyeY = std::clamp(std::max(baseEyeY, minClearEyeY), cy + 0.22f, 1.65f);

    // Clamp camera inside the Classic Snooker Club room walls so side-rail shots never clip through walls
    float camX = std::clamp(cx - dirX * backDist, -3.55f, 3.55f);
    float camZ = std::clamp(cz - dirZ * backDist, -4.45f, 4.45f);

    // Look well down the shot line (1.50 m ahead of cue ball) so both the cue ball AND target pocket stay framed
    const float lookAhead = 1.50f;
    Vector3 desiredPos{camX, eyeY, camZ};
    Vector3 desiredTarget{cx + dirX * lookAhead, cy + 0.015f, cz + dirZ * lookAhead};

    if (!hasFrozenCuePose_) {
        camera_.position = desiredPos;
        camera_.target = desiredTarget;
        hasFrozenCuePose_ = true;
    } else {
        float alpha = std::clamp(1.0f - std::exp(-24.0f * dt), 0.0f, 1.0f);
        camera_.position.x += (desiredPos.x - camera_.position.x) * alpha;
        camera_.position.y += (desiredPos.y - camera_.position.y) * alpha;
        camera_.position.z += (desiredPos.z - camera_.position.z) * alpha;
        camera_.target.x += (desiredTarget.x - camera_.target.x) * alpha;
        camera_.target.y += (desiredTarget.y - camera_.target.y) * alpha;
        camera_.target.z += (desiredTarget.z - camera_.target.z) * alpha;
    }

    frozenPos_ = camera_.position;
    frozenTarget_ = camera_.target;
}

std::optional<Vec2> CameraRig::screenToSlateXZ(Vector2 screenPos, double planeY) const {
    Ray ray = GetScreenToWorldRay(screenPos, camera_);
    if (std::abs(ray.direction.y) < 1e-6f) return std::nullopt;
    float t = (static_cast<float>(planeY) - ray.position.y) / ray.direction.y;
    if (t <= 0.0f) return std::nullopt;
    return Vec2{
        static_cast<double>(ray.position.x + ray.direction.x * t),
        static_cast<double>(ray.position.z + ray.direction.z * t)
    };
}

} // namespace snooker::input
