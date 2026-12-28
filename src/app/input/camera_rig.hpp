#pragma once

// Framerate-independent, polar-damped 4-mode camera. Pure C++ (no Raylib) so the
// damping, transitions and wall clamp are unit-tested headless.
//
//   [1] CueAim      - behind the cue ball along the aim line, adjustable eye height / zoom
//   [2] FreeOrbit   - drag to orbit, plain scroll zooms
//   [3] TopDown     - full-table tactical view, framed for the window aspect
//   [4] ShotFollow  - tracks the moving balls while a shot plays out

#include "core/types.hpp"

#include <cstdint>

namespace snooker::input {

enum class CameraMode : uint8_t { CueAim = 0, FreeOrbit = 1, TopDown = 2, ShotFollow = 3 };

const char* cameraModeName(CameraMode m);

struct CamPose {
    Vec3 position{0.0, 1.0, 2.0};
    Vec3 target{0.0, 0.0, 0.0};
    Vec3 up{0.0, 1.0, 0.0};
    double fovyDeg = 45.0;
};

// Table direction (x/z, unit) that points "up the screen", away from the viewer: the view
// direction for a low camera, the screen's up for one looking straight down.
Vec2 screenFarDirection(const CamPose& pose);

// The lamp canopy over the table (its lit underside, roof, and frame rim).
struct CanopyBox {
    double underY = 1.05;
    double topY = 1.16;
    double halfX = 0.60;
    double halfZ = 1.30;
};

// True when the canopy sits on the line of sight from the eye to the view target. Views from
// above (the after-shot overview, top-down, high orbits) then look through it: the renderer
// hides it instead of showing its roof over the table.
bool canopyBlocksView(const CamPose& pose, const CanopyBox& canopy);

// True when the canopy hides any part of the playing surface (half extents in metres): the
// centre, the four corners or the middle of each rail. Covers views rising toward the
// overview, where the canopy hangs over the far half of the table while the centre is clear.
bool canopyBlocksTable(const CamPose& pose, const CanopyBox& canopy, double halfWidth, double halfLength);

// The room the camera must stay inside (walls, floor, ceiling) with a margin.
struct RoomBounds {
    double halfX = 7.3;
    double halfZ = 8.8;
    double floorY = -0.62;
    double ceilingY = 3.55;
};

// Screen edges covered by the interface, as fractions of the window. Views of the whole table
// frame it inside what is left.
struct ViewInsets {
    double left = 0.095;
    double top = 0.115;
    double right = 0.095;
    double bottom = 0.115;
};

// Per-frame scene facts the rig follows.
struct CameraContext {
    Vec3 cueBall{0.0, 0.0, 0.0};
    double aimYaw = 0.0;          // Same convention as ShotInput: dir = (sin, 0, -cos)
    double elevationDeg = 0.0;
    bool simulating = false;      // A shot is playing out
    bool opponentTurn = false;    // The computer is at the table...
    bool opponentCue = false;     // ... with its cue out, along aimYaw
    bool question = false;        // The player has to decide something about the balls as they lie
    bool rackOver = false;        // The result is up and nobody aims
    bool anyMoving = false;
    Vec3 motionFocus{0.0, 0.0, 0.0}; // Weighted centre of moving balls (ShotFollow)
    double tableHalfLength = 1.41;   // Outer cabinet half extents (TopDown framing)
    double tableHalfWidth = 0.77;
    double clothHalfLength = 1.27;   // Cushion to cushion (CueAim: how far the aim line can run)
    double clothHalfWidth = 0.635;
    double tvYaw = 0.0;              // The end the TV camera stands behind: 0 the head of the table, pi the foot
    double aimTop = 0.28;            // CueAim and TV: what the score bar covers from the top, as a fraction of the window
    double aspect = 16.0 / 9.0;
    ViewInsets insets{};
};

// Per-frame user input aimed at the camera (already filtered for UI capture).
struct CameraInput {
    double dragDx = 0.0;  // Pixels, while the orbit / look drag is held
    double dragDy = 0.0;
    double zoom = 0.0;    // Scroll notches (+ = closer)
    double turn = 0.0;    // How far the player turned the aim (rad)
};

class CameraRig {
public:
    CameraRig();

    CameraMode mode() const { return mode_; }
    void setMode(CameraMode m);
    // Cycles CueAim -> FreeOrbit -> TopDown -> ShotFollow.
    void cycleMode();

    void setDampingRate(double perSecond) { damping_ = perSecond; }
    // Cue Aim: rise and pull back over the whole table while a shot plays out (else hold the
    // aiming view), then glide back to aiming once the balls stop.
    void setShotOverview(bool on) { shotOverview_ = on; }
    bool shotOverview() const { return shotOverview_; }
    // Cue Aim: a shot, an opponent's whole turn, a question and a result are shown as on television instead, by a
    // cut to a high camera behind one end that never moves, and a cut back when it is the player's turn.
    void setTvCamera(bool on) { tvCamera_ = on; }
    bool onTv() const { return tv_; }
    void setFieldOfView(double deg) { baseFov_ = deg; }
    void setRoom(const RoomBounds& r) { room_ = r; }

    void update(const CameraContext& ctx, const CameraInput& in, double dt);
    // Jumps straight to the current goal (no transition), e.g. on a new frame.
    void snap(const CameraContext& ctx);

    const CamPose& pose() const { return pose_; }

    bool transitioning() const { return transT_ >= 0.0; }
    // Exposed for tests / HUD.
    double yaw() const { return cur_.yaw; }
    double pitch() const { return cur_.pitch; }
    double distance() const { return cur_.dist; }

    static constexpr double kOverviewPitch = 0.95; // ~54 degrees above the cloth
    // Longest distance along (target -> dir) that keeps the eye inside the room.
    static double clampDistanceToRoom(const Vec3& target, const Vec3& dirUnit, double dist, const RoomBounds& room);
    // Exponential smoothing factor for a rate over dt (framerate independent).
    static double dampFactor(double rate, double dt);
    // Shortest signed angular difference b - a, wrapped to (-pi, pi].
    static double angleDelta(double a, double b);

private:
    struct Polar {
        Vec3 target{0.0, 0.0, 0.0};
        double yaw = 0.0;   // Eye sits at target + (-sin yaw cos p, sin p, cos yaw cos p) * dist
        double pitch = 0.4;
        double dist = 2.5;
        double fov = 45.0;
    };

    Polar goalFor(const CameraContext& ctx) const;
    // The raised cue lifts the eye, which looks down the more. Looks further up the table, and from further back with a
    // wider lens where that is not enough, until all of the aim line is on the screen below the score bar.
    void keepLineInView(Polar& g, const CameraContext& ctx) const;
    double aimPitch(const CameraContext& ctx, double extra) const;
    // Beside and behind the cue of an opponent, so that its stroke can be watched.
    Polar watchGoal(const CameraContext& ctx) const;
    // Raised view down the shot line, dollied out until the whole cabinet fits on screen.
    Polar overviewGoal(const CameraContext& ctx) const;
    Polar tvGoal(const CameraContext& ctx) const;
    bool wantsTv(const CameraContext& ctx) const;
    // Which picture is on. True on the frame of a cut.
    bool switchTv(const CameraContext& ctx, double dt);
    // Picks g's distance and target (and a wider lens under a low ceiling) so that every cabinet
    // corner sits inside the insets, as large as possible and no further off centre than needed.
    void frameTable(Polar& g, const CameraContext& ctx) const;
    void startTransition(double duration = 0.0);
    void applyInput(const CameraInput& in, const CameraContext& ctx);
    // The aiming view turns round the cue ball at once with the player's hand. Smoothing it as well leaves the picture
    // behind the aim, and still moving after the hand has stopped.
    void turnWithHand(double turn, const Vec3& cueBall);
    void buildPose(const CameraContext& ctx);

    CameraMode mode_ = CameraMode::CueAim;
    double damping_ = 10.0;
    double baseFov_ = 45.0;
    RoomBounds room_{};

    // User adjustments per mode
    double cueEye_ = 0.0;      // Extra pitch (rad) in CueAim: crouched (<0) .. standing (>0)
    double cueDist_ = 1.05;    // CueAim eye distance behind the cue ball
    double orbitYaw_ = 0.6;
    double orbitPitch_ = 0.42;
    double orbitDist_ = 3.4;

    // Mode switches ease along a time-based smootherstep (framerate independent) whose length
    // grows with the distance travelled, so a long swing never whips the camera.
    Polar transFrom_{};
    double transT_ = -1.0;   // < 0: no transition running
    double transDur_ = 0.0;  // 0: not yet measured

    // CueAim holds its pose while a shot runs (steady view of the outcome)
    bool cueFrozen_ = false;
    bool asked_ = false;    // ... or over the whole table for a question
    bool watching_ = false; // ... or stands beside the opponent's cue
    Polar cueFrozenGoal_{};
    bool shotOverview_ = true;

    bool tvCamera_ = false;
    bool tv_ = false;                          // Its picture is on
    double tvWait_ = 0.0;                      // s since it should have changed
    CameraMode tvMode_ = CameraMode::CueAim;   // The mode of the last frame

    Polar cur_{};
    bool initialised_ = false;
    CamPose pose_{};
};

} // namespace snooker::input
