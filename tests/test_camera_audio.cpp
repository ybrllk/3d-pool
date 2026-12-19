// M4: camera damping & modes, stroke controller, settings INI, procedural SFX, window policy.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/audio/sfx_synth.hpp"
#include "app/input/camera_rig.hpp"
#include "app/input/stroke_controller.hpp"
#include "app/settings_io.hpp"
#include "app/window_policy.hpp"
#include "core/table_geometry.hpp"

#include <cmath>
#include <cstdio>

using namespace snooker;
using namespace snooker::input;
using Catch::Approx;

namespace {

constexpr double kPi = 3.14159265358979323846;

CameraContext ctxAt(double aimYaw = 0.0) {
    CameraContext c{};
    c.cueBall = {0.0, 0.028575, 0.6};
    c.aimYaw = aimYaw;
    return c;
}

bool insideRoom(const Vec3& p, const RoomBounds& r) {
    return std::abs(p.x) <= r.halfX && std::abs(p.z) <= r.halfZ && p.y >= r.floorY && p.y <= r.ceilingY;
}

struct StrokeFixture {
    TableGeometry geom{TableSpec::joyQ8Heyball()};
    TableState table{};
    app::AppSettings settings{};
    StrokeController sc{};
    StrokeFixture() {
        table = geom.createStandardRack();
        for (auto& b : table.balls) {
            b.inTable = false;
            b.pocketed = true;
        }
        auto& cue = table.balls[kCueBallId];
        cue.inTable = true;
        cue.pocketed = false;
        cue.pos = {0.0, geom.spec().ballRadius, 0.6};
        cue.pocketIndex = -1;
        sc.resetForNewTurn(0.0);
    }
    StrokeResult step(const StrokeInput& in, double dt = 1.0 / 60.0) {
        return sc.update(in, settings, table, geom, true, dt);
    }
    // Arms with LMB, draws back `pixels` over `frames`, then releases.
    StrokeResult pullAndRelease(double pixels, int frames = 10) {
        StrokeInput press{};
        press.lmbPressed = press.lmbDown = true;
        step(press);
        StrokeInput drag{};
        drag.lmbDown = true;
        drag.mouseDy = pixels / frames;
        for (int i = 0; i < frames; ++i) step(drag);
        StrokeInput rel{};
        rel.lmbReleased = true;
        return step(rel);
    }
};

} // namespace

// ------------------------------------------------------------------ Camera
TEST_CASE("Camera damping is framerate independent", "[camera]") {
    CameraRig a, b;
    a.setMode(CameraMode::FreeOrbit);
    b.setMode(CameraMode::FreeOrbit);
    a.snap(ctxAt());
    b.snap(ctxAt());
    // Switch both to Cue Aim and run one second at 60 Hz vs 240 Hz
    a.setMode(CameraMode::CueAim);
    b.setMode(CameraMode::CueAim);
    for (int i = 0; i < 60; ++i) a.update(ctxAt(), {}, 1.0 / 60.0);
    for (int i = 0; i < 240; ++i) b.update(ctxAt(), {}, 1.0 / 240.0);
    CHECK(a.pose().position.x == Approx(b.pose().position.x).margin(1e-6));
    CHECK(a.pose().position.y == Approx(b.pose().position.y).margin(1e-6));
    CHECK(a.pose().position.z == Approx(b.pose().position.z).margin(1e-6));
    CHECK(CameraRig::dampFactor(10.0, 0.0) == Approx(0.0));
    CHECK(CameraRig::dampFactor(10.0, 10.0) == Approx(1.0).margin(1e-9));
}

TEST_CASE("Camera transition is smooth, not a cut", "[camera]") {
    CameraRig rig;
    rig.setMode(CameraMode::FreeOrbit);
    rig.snap(ctxAt());
    const Vec3 start = rig.pose().position;
    rig.setMode(CameraMode::TopDown);
    rig.update(ctxAt(), {}, 1.0 / 60.0);
    const Vec3 afterOne = rig.pose().position;
    for (int i = 0; i < 600; ++i) rig.update(ctxAt(), {}, 1.0 / 60.0);
    const Vec3 settled = rig.pose().position;
    const double total = (settled - start).length();
    REQUIRE(total > 0.5);
    // One frame covers only a fraction of the move (rate 10/s -> ~15%)
    CHECK((afterOne - start).length() < 0.3 * total);
}

TEST_CASE("Camera yaw takes the shortest way around", "[camera]") {
    CHECK(CameraRig::angleDelta(kPi - 0.01, -kPi + 0.01) == Approx(0.02).margin(1e-9));
    CHECK(CameraRig::angleDelta(-kPi + 0.01, kPi - 0.01) == Approx(-0.02).margin(1e-9));
    CameraRig rig;
    rig.snap(ctxAt(kPi - 0.05));
    rig.update(ctxAt(-kPi + 0.05), {}, 1.0 / 60.0);
    // Moving 0.1 rad through +-pi, never sweeping the long way (~6.2 rad)
    CHECK(std::abs(CameraRig::angleDelta(rig.yaw(), kPi)) < 0.1);
}

TEST_CASE("Cue Aim camera sits behind the cue ball on the aim line", "[camera]") {
    for (double yaw : {0.0, 0.7, -2.1}) {
        CameraRig rig;
        rig.snap(ctxAt(yaw));
        const auto& p = rig.pose();
        const Vec3 aimDir{std::sin(yaw), 0.0, -std::cos(yaw)};
        const Vec3 toEye = p.position - ctxAt(yaw).cueBall;
        CHECK(toEye.dot(aimDir) < -0.3);                   // Behind the ball
        const Vec3 side{aimDir.z, 0.0, -aimDir.x};
        CHECK(std::abs(toEye.dot(side)) < 1e-9);           // On the line
        CHECK(p.position.y > 0.05);
    }
}

TEST_CASE("Cue Aim holds a steady view while a shot runs", "[camera]") {
    CameraRig rig;
    CameraContext c = ctxAt(0.2);
    rig.snap(c);
    const Vec3 before = rig.pose().position;
    c.simulating = true;
    rig.update(c, {}, 1.0 / 60.0); // The shot frame: aim is still where it was struck
    for (int i = 0; i < 120; ++i) {
        c.cueBall.z -= 0.01; // Cue ball runs away
        c.aimYaw += 0.01;
        rig.update(c, {}, 1.0 / 60.0);
    }
    CHECK((rig.pose().position - before).length() < 1e-6);
}

TEST_CASE("Camera is ray-shortened so it never leaves the room", "[camera]") {
    RoomBounds room{};
    CameraRig rig;
    rig.setMode(CameraMode::FreeOrbit);
    CameraInput far{};
    far.zoom = -40.0;   // Zoom far out
    far.dragDy = -500;  // Low pitch, toward a wall
    for (int i = 0; i < 300; ++i) rig.update(ctxAt(), i == 0 ? far : CameraInput{}, 1.0 / 60.0);
    CHECK(insideRoom(rig.pose().position, room));
    const double d = CameraRig::clampDistanceToRoom({0, 0, 0}, Vec3{0, 0, 1}, 50.0, room);
    CHECK(d == Approx(room.halfZ - 0.05).margin(1e-9));
    CHECK(CameraRig::clampDistanceToRoom({0, 0, 0}, Vec3{0, 0, 1}, 2.0, room) == Approx(2.0));
}

TEST_CASE("Top-down view frames the whole cabinet for the window aspect", "[camera]") {
    for (double aspect : {16.0 / 9.0, 4.0 / 3.0, 21.0 / 9.0}) {
        CameraRig rig;
        rig.setMode(CameraMode::TopDown);
        CameraContext c = ctxAt();
        c.aspect = aspect;
        rig.snap(c);
        const auto& p = rig.pose();
        const Vec3 f = (p.target - p.position).normalized();
        const Vec3 r = f.cross(p.up).normalized();
        const Vec3 u = r.cross(f);
        const double tanV = std::tan(p.fovyDeg * kPi / 360.0), tanH = tanV * aspect;
        for (double sx : {-1.0, 1.0}) {
            for (double sz : {-1.0, 1.0}) {
                const Vec3 corner{sx * c.tableHalfWidth, 0.0, sz * c.tableHalfLength};
                const Vec3 v = corner - p.position;
                const double depth = v.dot(f);
                REQUIRE(depth > 0.0);
                CHECK(std::abs(v.dot(r) / depth) < tanH);
                CHECK(std::abs(v.dot(u) / depth) < tanV);
            }
        }
    }
}

TEST_CASE("Camera modes cycle 1-2-3-4", "[camera]") {
    CameraRig rig;
    CHECK(rig.mode() == CameraMode::CueAim);
    rig.cycleMode();
    CHECK(rig.mode() == CameraMode::FreeOrbit);
    rig.cycleMode();
    CHECK(rig.mode() == CameraMode::TopDown);
    rig.cycleMode();
    CHECK(rig.mode() == CameraMode::ShotFollow);
    rig.cycleMode();
    CHECK(rig.mode() == CameraMode::CueAim);
}

// ------------------------------------------------------------------ Stroke
TEST_CASE("Scroll and arrows micro-aim, even during pull-back", "[stroke]") {
    StrokeFixture f;
    const double step = f.settings.microAimStepDeg * kPi / 180.0;
    StrokeInput s{};
    s.scroll = 2.0;
    f.step(s);
    CHECK(f.sc.aimYaw() == Approx(2.0 * step));

    // Arm and draw back, then scroll again: aim still moves, stroke stays armed
    StrokeInput press{};
    press.lmbPressed = press.lmbDown = true;
    f.step(press);
    StrokeInput drag{};
    drag.lmbDown = true;
    drag.mouseDy = 60;
    f.step(drag);
    REQUIRE(f.sc.strokeArmed());
    REQUIRE(f.sc.pullBack() > 0.0);
    const double before = f.sc.aimYaw();
    StrokeInput adj{};
    adj.lmbDown = true;
    adj.scroll = -1.0;
    f.step(adj);
    CHECK(f.sc.aimYaw() == Approx(before - step));
    StrokeInput arrow{};
    arrow.lmbDown = true;
    arrow.right = true;
    f.step(arrow, 0.5);
    CHECK(f.sc.aimYaw() > before - step);
    CHECK(f.sc.strokeArmed());
}

TEST_CASE("Shift makes arrow aim 0.15x and Shift+Scroll sets elevation", "[stroke]") {
    StrokeFixture f;
    StrokeInput a{};
    a.right = true;
    f.step(a, 1.0);
    const double normal = f.sc.aimYaw();
    f.sc.setAimYaw(0.0);
    a.shift = true;
    f.step(a, 1.0);
    CHECK(f.sc.aimYaw() == Approx(normal * 0.15));

    StrokeInput e{};
    e.shift = true;
    e.scroll = 3.0;
    const double yaw = f.sc.aimYaw();
    f.step(e);
    CHECK(f.sc.manualElevationDeg() == Approx(3.0));
    CHECK(f.sc.aimYaw() == Approx(yaw)); // Shift+Scroll does not aim
    StrokeInput up{};
    up.up = true;
    f.step(up, 1.0);
    CHECK(f.sc.manualElevationDeg() > 3.0);
}

TEST_CASE("Mouse aim is locked once a stroke is armed", "[stroke]") {
    StrokeFixture f;
    StrokeInput m{};
    m.mouseDx = 100;
    f.step(m);
    const double yaw = f.sc.aimYaw();
    CHECK(yaw > 0.0);
    StrokeInput press{};
    press.lmbPressed = press.lmbDown = true;
    f.step(press);
    StrokeInput drag{};
    drag.lmbDown = true;
    drag.mouseDx = 300;
    drag.mouseDy = 20;
    f.step(drag);
    CHECK(f.sc.aimYaw() == Approx(yaw));
}

TEST_CASE("Pull-Back & Release power grows with the draw", "[stroke]") {
    StrokeFixture f;
    auto soft = f.pullAndRelease(60);
    auto hard = f.pullAndRelease(380);
    REQUIRE(soft.shot);
    REQUIRE(hard.shot);
    CHECK(hard.shot->cueSpeed > soft.shot->cueSpeed * 3.0);
    CHECK(hard.shot->cueSpeed <= f.geom.spec().maxCueSpeed);
    CHECK(StrokeController::pullReleaseSpeed(StrokeController::kMaxPullBack, 7.5) == Approx(7.5));
    // A tiny twitch is not a shot
    auto none = f.pullAndRelease(5);
    CHECK_FALSE(none.shot);
    CHECK_FALSE(f.sc.strokeArmed());
}

TEST_CASE("Shot carries aim, elevation and spin", "[stroke]") {
    StrokeFixture f;
    f.sc.setAimYaw(0.4);
    f.sc.setManualElevationDeg(12.0);
    f.sc.setTipOffset(0.3, -0.4);
    auto r = f.pullAndRelease(200);
    REQUIRE(r.shot);
    CHECK(r.shot->aimYaw == Approx(0.4));
    CHECK(r.shot->elevationDeg == Approx(12.0));
    CHECK(r.shot->tipOffsetX == Approx(0.3));
    CHECK(r.shot->tipOffsetY == Approx(-0.4));
    f.sc.setTipOffset(2.0, 0.0);
    CHECK(f.sc.tipOffsetX() == Approx(0.75)); // Miscue limit
}

TEST_CASE("Velocity Push-Through speed follows the stroke speed", "[stroke]") {
    auto strike = [](double pushPixelsPerFrame) {
        StrokeFixture f;
        f.settings.stroke = app::StrokeStyle::VelocityPushThrough;
        StrokeInput press{};
        press.lmbPressed = press.lmbDown = true;
        f.step(press);
        StrokeInput back{};
        back.lmbDown = true;
        back.mouseDy = 20;
        for (int i = 0; i < 10; ++i) f.step(back); // 200 px back
        StrokeInput fwd{};
        fwd.lmbDown = true;
        fwd.mouseDy = -pushPixelsPerFrame;
        for (int i = 0; i < 200; ++i) {
            auto r = f.step(fwd);
            if (r.shot) return r.shot->cueSpeed;
        }
        return -1.0;
    };
    const double slow = strike(8.0);
    const double fast = strike(40.0);
    REQUIRE(slow > 0.0);
    REQUIRE(fast > 0.0);
    CHECK(fast > slow * 3.0);
}

TEST_CASE("Push-Through: releasing without striking cancels", "[stroke]") {
    StrokeFixture f;
    f.settings.stroke = app::StrokeStyle::VelocityPushThrough;
    StrokeInput press{};
    press.lmbPressed = press.lmbDown = true;
    f.step(press);
    StrokeInput back{};
    back.lmbDown = true;
    back.mouseDy = 30;
    f.step(back);
    StrokeInput rel{};
    rel.lmbReleased = true;
    auto r = f.step(rel);
    CHECK_FALSE(r.shot);
    CHECK_FALSE(f.sc.strokeArmed());
}

TEST_CASE("Space toggles the stroke for touchpads", "[stroke]") {
    StrokeFixture f;
    StrokeInput sp{};
    sp.spacePressed = true;
    f.step(sp);
    REQUIRE(f.sc.strokeArmed());
    CHECK(f.sc.viaSpaceToggle());
    StrokeInput drag{};
    drag.mouseDy = 25; // No button held: touchpad glide
    for (int i = 0; i < 8; ++i) CHECK_FALSE(f.step(drag).shot);
    auto r = f.step(sp);
    REQUIRE(r.shot);
    CHECK(r.shot->cueSpeed > 0.5);
    CHECK_FALSE(f.sc.strokeArmed());
}

TEST_CASE("RMB / Esc cancel an armed stroke and are consumed; idle RMB is free", "[stroke]") {
    StrokeFixture f;
    StrokeInput idleRmb{};
    idleRmb.rmbPressed = true;
    auto r0 = f.step(idleRmb);
    CHECK_FALSE(r0.consumedRmb); // Camera may use RMB when no stroke is armed

    StrokeInput press{};
    press.lmbPressed = press.lmbDown = true;
    f.step(press);
    StrokeInput drag{};
    drag.lmbDown = true;
    drag.mouseDy = 100;
    f.step(drag);
    StrokeInput rmb{};
    rmb.lmbDown = true;
    rmb.rmbPressed = true;
    auto r1 = f.step(rmb);
    CHECK(r1.consumedRmb);
    CHECK_FALSE(r1.shot);
    CHECK_FALSE(f.sc.strokeArmed());
    // Releasing the left button afterwards fires nothing
    StrokeInput rel{};
    rel.lmbReleased = true;
    CHECK_FALSE(f.step(rel).shot);

    StrokeInput sp{};
    sp.spacePressed = true;
    f.step(sp);
    StrokeInput esc{};
    esc.escPressed = true;
    auto r2 = f.step(esc);
    CHECK(r2.consumedEsc);
    CHECK_FALSE(f.sc.strokeArmed());
    // Esc with nothing armed belongs to the pause drawer
    CHECK_FALSE(f.step(esc).consumedEsc);
}

TEST_CASE("No stroke while shooting is not allowed", "[stroke]") {
    StrokeFixture f;
    StrokeInput press{};
    press.lmbPressed = press.lmbDown = true;
    f.step(press);
    REQUIRE(f.sc.strokeArmed());
    f.sc.update(StrokeInput{}, f.settings, f.table, f.geom, false, 1.0 / 60.0);
    CHECK_FALSE(f.sc.strokeArmed());
}

TEST_CASE("Point-and-click aim faces the clicked point", "[stroke]") {
    StrokeFixture f;
    f.sc.setAimTowards({0.0, 0.6}, {0.0, -1.0});
    CHECK(f.sc.aimYaw() == Approx(0.0).margin(1e-12));
    f.sc.setAimTowards({0.0, 0.0}, {1.0, 0.0});
    CHECK(f.sc.aimYaw() == Approx(kPi / 2));
}

// ------------------------------------------------------------------ Settings INI
TEST_CASE("Settings round-trip through INI", "[settings]") {
    app::AppSettings s{};
    s.quality = app::GraphicsQuality::Ultra;
    s.display = app::DisplayMode::BorderlessFullscreen;
    s.fpsCap = app::FpsCapMode::Cap144;
    s.aimAssist = app::AimAssistMode::Off;
    s.stroke = app::StrokeStyle::VelocityPushThrough;
    s.strokeSensitivity = 1.75f;
    s.muted = true;
    s.masterVolume = 0.25f;
    s.shotClock = true;
    s.aiLevel = 2;
    s.snooker12ft = true;
    s.defaultCamera = 3;
    const app::AppSettings r = app::parseSettings(app::serializeSettings(s));
    CHECK(r.quality == s.quality);
    CHECK(r.display == s.display);
    CHECK(r.fpsCap == s.fpsCap);
    CHECK(r.aimAssist == s.aimAssist);
    CHECK(r.stroke == s.stroke);
    CHECK(r.strokeSensitivity == Approx(1.75f));
    CHECK(r.muted);
    CHECK(r.masterVolume == Approx(0.25f));
    CHECK(r.shotClock);
    CHECK(r.aiLevel == 2);
    CHECK(r.snooker12ft);
    CHECK(r.defaultCamera == 3);
}

TEST_CASE("Defaults match the locked decisions", "[settings]") {
    const app::AppSettings d{};
    CHECK(d.quality == app::GraphicsQuality::High);
    CHECK(d.stroke == app::StrokeStyle::PullBackRelease);
    CHECK(d.precisionFactor == Approx(0.15f));
    CHECK_FALSE(app::presetFor(app::GraphicsQuality::High).hdrBloom);
    CHECK(app::presetFor(app::GraphicsQuality::Ultra).hdrBloom);
}

TEST_CASE("Bad INI values fall back or clamp; unknown keys are ignored", "[settings]") {
    std::vector<std::string> warnings;
    const auto s = app::parseSettings("[graphics]\nquality = Potato\n[controls]\nstroke_sensitivity=99\n"
                                      "aim_sensitivity=abc\nmystery=1\n[audio]\nvolume=-3\nmuted=yes\n"
                                      "garbage line\n",
                                      &warnings);
    CHECK(s.quality == app::GraphicsQuality::High);
    CHECK(s.strokeSensitivity == Approx(2.5f));
    CHECK(s.aimSensitivity == Approx(1.0f));
    CHECK(s.masterVolume == Approx(0.0f));
    CHECK(s.muted);
    CHECK(warnings.size() >= 4);
}

TEST_CASE("Settings save and load from disk", "[settings]") {
    const std::string path = "test_settings_roundtrip.ini";
    app::AppSettings s{};
    s.quality = app::GraphicsQuality::Low;
    s.fieldOfView = 55.0f;
    REQUIRE(app::saveSettings(s, path));
    bool existed = false;
    const auto r = app::loadSettings(path, &existed);
    CHECK(existed);
    CHECK(r.quality == app::GraphicsQuality::Low);
    CHECK(r.fieldOfView == Approx(55.0f));
    REQUIRE(app::saveSettings(r, path)); // Overwrite works (Windows rename semantics)
    std::remove(path.c_str());
    const auto missing = app::loadSettings("does_not_exist_3dpool.ini", &existed);
    CHECK_FALSE(existed);
    CHECK(missing.quality == app::GraphicsQuality::High);
}

// ------------------------------------------------------------------ Audio synthesis
TEST_CASE("SFX synthesis is deterministic and never clips", "[audio]") {
    using namespace snooker::audio;
    for (int t = 0; t < kSfxCount; ++t) {
        const auto type = static_cast<Sfx>(t);
        const PcmBuffer a = synthesize(type, 0.8, 3);
        const PcmBuffer b = synthesize(type, 0.8, 3);
        REQUIRE(a.samples.size() == b.samples.size());
        CHECK(a.samples == b.samples);
        CHECK(peakAbs(a) <= 1.0);
        CHECK(rms(a) > 0.005);
        CHECK(a.durationSeconds() > 0.02);
        CHECK(a.durationSeconds() < 0.6);
        // The tail fades out: no click at the end
        CHECK(std::abs(a.samples.back()) < 1e-3);
    }
}

TEST_CASE("SFX loudness scales with impact intensity", "[audio]") {
    using namespace snooker::audio;
    for (Sfx s : {Sfx::CueStrike, Sfx::BallClack, Sfx::RailThump}) {
        const double soft = peakAbs(synthesize(s, 0.1, 1));
        const double hard = peakAbs(synthesize(s, 1.0, 1));
        CHECK(hard > soft * 2.0);
    }
    // Different seeds give a natural variation, not a copy
    CHECK(synthesize(Sfx::BallClack, 0.5, 1).samples != synthesize(Sfx::BallClack, 0.5, 2).samples);
}

TEST_CASE("Impact gain curve is monotonic and clamped", "[audio]") {
    using namespace snooker::audio;
    double last = -1.0;
    for (double imp = 0.0; imp <= 3.0; imp += 0.05) {
        const double g = impactGain(ImpactType::BallBall, imp);
        CHECK(g >= last);
        CHECK(g >= 0.0);
        CHECK(g <= 1.0);
        last = g;
    }
    CHECK(impactGain(ImpactType::BallBall, 0.0) == Approx(0.0));
    CHECK(impactGain(ImpactType::BallCushion, 50.0) == Approx(1.0));
    CHECK(sfxForImpact(ImpactType::BallPocketed) == Sfx::PocketDrop);
}

TEST_CASE("Pan law keeps constant power; Raylib pan is mirrored", "[audio]") {
    using namespace snooker::audio;
    for (double p = -1.0; p <= 1.0; p += 0.25) {
        const auto g = panLaw(p);
        CHECK(g.left * g.left + g.right * g.right == Approx(1.0));
    }
    CHECK(panLaw(-1.0).right == Approx(0.0).margin(1e-12));
    CHECK(toRaylibPan(-1.0) == Approx(1.0)); // Raylib: 1.0 = full left
    CHECK(toRaylibPan(1.0) == Approx(0.0));
    CHECK(toRaylibPan(0.0) == Approx(0.5));
    const auto pcm = toPcm16(synthesize(Sfx::BallClack, 1.0, 1));
    CHECK_FALSE(pcm.empty());
}

// ------------------------------------------------------------------ Window policy
TEST_CASE("Focus loss cancels the stroke and suppresses the mouse jump", "[window]") {
    app::WindowPolicy p;
    app::WindowEvents ev{};
    CHECK_FALSE(p.update(ev, true).cancelStroke);
    ev.focused = false;
    const auto lost = p.update(ev, true);
    CHECK(lost.cancelStroke);
    CHECK(lost.suppressMouse);
    CHECK(lost.dropTopmost);
    ev.focused = true;
    int suppressed = 0;
    for (int i = 0; i < 10; ++i)
        if (p.update(ev, true).suppressMouse) ++suppressed;
    CHECK(suppressed == app::WindowPolicy::kSuppressFramesAfterFocus - 1);
}

TEST_CASE("Minimize skips rendering and resyncs targets on restore", "[window]") {
    app::WindowPolicy p;
    app::WindowEvents ev{};
    ev.minimized = true;
    const auto m = p.update(ev, false);
    CHECK(m.skipRender);
    CHECK(m.cancelStroke);
    ev.minimized = false;
    CHECK(p.update(ev, false).resizeTargets);
}

TEST_CASE("F11 + Alt+Enter in one press toggle once", "[window]") {
    app::WindowPolicy p;
    app::WindowEvents ev{};
    ev.toggleRequested = true;
    CHECK(p.update(ev, false).toggleDisplay);
    CHECK_FALSE(p.update(ev, true).toggleDisplay); // Same burst
    ev.toggleRequested = false;
    for (int i = 0; i < app::WindowPolicy::kToggleCooldownFrames; ++i) p.update(ev, true);
    ev.toggleRequested = true;
    CHECK(p.update(ev, true).toggleDisplay);
}
