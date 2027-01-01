// M4: camera damping & modes, stroke controller, settings INI, procedural SFX, window policy.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/audio/dsp.hpp"
#include "app/audio/mixer.hpp"
#include "app/audio/sfx_synth.hpp"
#include "app/input/aim_helper.hpp"
#include "app/input/camera_rig.hpp"
#include "app/rooms/room_looks.hpp"
#include "app/renderer/ball_detail.hpp"
#include "app/input/cursor_policy.hpp"
#include "app/input/esc_router.hpp"
#include "app/input/placement_drag.hpp"
#include "app/ball_trails.hpp"
#include "app/perf_stats.hpp"
#include "app/input/stroke_controller.hpp"
#include "app/launch_options.hpp"
#include "app/match_seed.hpp"
#include "app/settings_io.hpp"
#include "app/user_files.hpp"
#include "app/ui/toast_queue.hpp"
#include "app/ui/home_model.hpp"
#include "app/ui/hud_layout.hpp"
#include "app/window_policy.hpp"
#include "core/miscue.hpp"
#include "core/ruleset.hpp"
#include "core/table_geometry.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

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

TEST_CASE("Cue Aim turns with the player's hand, not after it", "[camera]") {
    StrokeFixture f;
    CameraRig rig;
    const Vec3 ball = f.table.balls[kCueBallId].pos;
    const auto ctx = [&] {
        CameraContext c = ctxAt(f.sc.aimYaw());
        c.cueBall = ball;
        return c;
    };
    // The way the picture looks, and how far the cue ball is to the side of its middle
    const auto behind = [&] {
        const CamPose& p = rig.pose();
        return std::abs(std::remainder(f.sc.aimYaw() - std::atan2(p.target.x - p.position.x, p.position.z - p.target.z), 2.0 * kPi));
    };
    const auto aside = [&] {
        const Vec3 at = ball - rig.pose().position;
        return std::abs(at.x * std::cos(f.sc.aimYaw()) + at.z * std::sin(f.sc.aimYaw()));
    };
    const auto turn = [&](const StrokeInput& in, double dt) {
        CameraInput hand{};
        hand.turn = f.step(in, dt).turned;
        rig.update(ctx(), hand, dt);
    };
    rig.snap(ctx());
    for (const double dt : {1.0 / 144.0, 1.0 / 60.0, 1.0 / 25.0}) {
        for (int i = 0; i < 20; ++i) {
            StrokeInput mouse{};
            mouse.mouseAim = true;
            mouse.mouseDx = i % 7 * 6.0;
            turn(mouse, dt);
            CHECK(behind() < 1e-9);
            CHECK(aside() < 1e-9);
        }
        for (int i = 0; i < 5; ++i) { // The other ways to turn it
            StrokeInput keys{}, stick{}, wheel{};
            keys.left = true;
            stick.aimStick = 0.8;
            wheel.scroll = 1.0;
            for (const StrokeInput& in : {keys, stick, wheel}) {
                turn(in, dt);
                CHECK(behind() < 1e-9);
            }
        }
    }
    // What the game turns itself still glides
    f.sc.setAimYaw(f.sc.aimYaw() + 1.0);
    turn({}, 1.0 / 60.0);
    CHECK(behind() > 0.5);
    for (int i = 0; i < 240; ++i) turn({}, 1.0 / 60.0);
    CHECK(behind() < 1e-6);
}

TEST_CASE("Turning the aim while the picture glides back takes it along", "[camera]") {
    const auto after = [](double turned) {
        CameraRig rig;
        rig.setMode(CameraMode::TopDown);
        rig.snap(ctxAt());
        rig.setMode(CameraMode::CueAim);
        double yaw = 0.0;
        for (int i = 0; i < 12; ++i) {
            CameraInput hand{};
            hand.turn = turned / 12.0;
            rig.update(ctxAt(yaw += hand.turn), hand, 1.0 / 60.0);
        }
        return rig.pose();
    };
    // Turned back round the cue ball by as much, it is the picture without the turn
    const double t = 0.4;
    const CamPose still = after(0.0), moved = after(t);
    const Vec3 ball = ctxAt().cueBall, d = moved.position - ball;
    CHECK(ball.x + d.x * std::cos(t) + d.z * std::sin(t) == Approx(still.position.x).margin(0.02));
    CHECK(ball.z - d.x * std::sin(t) + d.z * std::cos(t) == Approx(still.position.z).margin(0.02));
}

TEST_CASE("The hand does not turn a picture that is not the aiming view", "[camera]") {
    CameraInput hand{};
    hand.turn = 0.3;
    for (const CameraMode m : {CameraMode::FreeOrbit, CameraMode::TopDown}) {
        CameraRig rig;
        rig.setMode(m);
        rig.snap(ctxAt());
        const Vec3 at = rig.pose().position;
        rig.update(ctxAt(0.3), hand, 1.0 / 60.0);
        CHECK((rig.pose().position - at).length() < 1e-9);
    }
    CameraRig tv; // The TV camera's picture while the balls roll
    tv.setTvCamera(true);
    CameraContext c = ctxAt();
    c.simulating = true;
    tv.snap(c);
    for (int i = 0; i < 60; ++i) tv.update(c, {}, 1.0 / 60.0);
    const Vec3 at = tv.pose().position;
    tv.update(c, hand, 1.0 / 60.0);
    CHECK((tv.pose().position - at).length() < 1e-9);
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

TEST_CASE("Long camera swings ease over time and never whip", "[camera]") {
    // Free Orbit on the far side, then Top-Down: a big yaw + pitch + dolly swing
    auto run = [](double dt, double seconds, double* maxStepPerSixtieth) {
        CameraRig rig;
        rig.setMode(CameraMode::FreeOrbit);
        rig.update(ctxAt(), CameraInput{620.0, 0.0, -3.0}, 1.0 / 60.0); // swing round, pull back
        rig.snap(ctxAt());
        rig.setMode(CameraMode::TopDown);
        REQUIRE(rig.transitioning());
        Vec3 prev = rig.pose().position;
        const int n = static_cast<int>(std::lround(seconds / dt));
        double maxStep = 0.0;
        for (int i = 0; i < n; ++i) {
            rig.update(ctxAt(), {}, dt);
            maxStep = std::max(maxStep, (rig.pose().position - prev).length());
            prev = rig.pose().position;
        }
        if (maxStepPerSixtieth) *maxStepPerSixtieth = maxStep * (1.0 / 60.0) / dt;
        return rig;
    };
    double step60 = 0.0;
    const CameraRig a = run(1.0 / 60.0, 0.7, &step60);
    const CameraRig b = run(1.0 / 240.0, 0.7, nullptr);
    CHECK(step60 < 0.35);                       // Peak eye speed stays under ~21 m/s
    CHECK(a.pose().position.x == Approx(b.pose().position.x).margin(1e-6));
    CHECK(a.pose().position.y == Approx(b.pose().position.y).margin(1e-6));
    CHECK(a.pose().position.z == Approx(b.pose().position.z).margin(1e-6));
    const CameraRig done = run(1.0 / 60.0, 1.5, nullptr);
    CHECK_FALSE(done.transitioning());
    CHECK(done.pitch() == Approx(89.0 * kPi / 180.0).margin(1e-9));
    // Switching to the mode already active starts nothing
    CameraRig same;
    same.snap(ctxAt());
    same.setMode(same.mode());
    CHECK_FALSE(same.transitioning());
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

TEST_CASE("With the cue raised Cue Aim still shows the balls below the score bar", "[camera][ui]") {
    // Where a point is on the screen, 0 at the top and 1 at the bottom
    const auto down = [](const CamPose& p, const Vec3& at) {
        const Vec3 f = (p.target - p.position).normalized(), u = f.cross(p.up).normalized().cross(f), v = at - p.position;
        REQUIRE(v.dot(f) > 0.0);
        return 0.5 - 0.5 * v.dot(u) / (v.dot(f) * std::tan(p.fovyDeg * kPi / 360.0));
    };
    for (const auto& [w, h] : {std::pair{1280.0f, 720.0f}, {1024.0f, 768.0f}, {1920.0f, 1200.0f}, {2560.0f, 1080.0f}}) {
        const double top = ui::aimTop(w, h);
        // Under the bar, its line and the prompt
        const float s = ui::uiScale(w, h);
        CHECK(top * h >= ui::promptTop(ui::scoreBarLayout(w, s, 2, true), s, false) + ui::ScoreBarLayout::kPromptHeight * s - 0.01);
        for (const bool big : {false, true})
            for (const double from : {-1.0, 0.0, 1.0})
                for (const double yaw : {0.0, 0.5, -1.2, kPi})
                    for (double raised = 0.0; raised <= 60.0; raised += 5.0) {
                        CameraContext c = ctxAt(yaw);
                        c.aimTop = top;
                        if (big) c.clothHalfLength = 1.7845, c.clothHalfWidth = 0.889;
                        c.cueBall = {0.9 * from * c.clothHalfWidth, 0.028575, from == 0.0 ? 0.6 : 0.97 * c.clothHalfLength};
                        c.elevationDeg = raised;
                        CAPTURE(w, h, big, from, yaw, raised);
                        CameraRig rig;
                        rig.snap(c);
                        // The cushion the aim line runs to, with a ball against it
                        const Vec3 aim{std::sin(yaw), 0.0, -std::cos(yaw)};
                        const double x = std::abs(aim.x) < 1e-9 ? 1e9 : (std::copysign(c.clothHalfWidth, aim.x) - c.cueBall.x) / aim.x;
                        const double z = std::abs(aim.z) < 1e-9 ? 1e9 : (std::copysign(c.clothHalfLength, aim.z) - c.cueBall.z) / aim.z;
                        const Vec3 last = c.cueBall + aim * std::min(x, z) + Vec3{0.0, 0.028575, 0.0};
                        CHECK(down(rig.pose(), last) >= top - 1e-3);
                        CHECK(down(rig.pose(), c.cueBall) <= 0.90);
                        CHECK(down(rig.pose(), c.cueBall) > down(rig.pose(), last));
                        // The eye is over the cue, or the cue would hide the line it is aimed along
                        const Vec3 eye = rig.pose().position - c.cueBall;
                        CHECK(std::atan2(eye.y, -eye.dot(aim)) * 180.0 / kPi > raised);
                    }
    }
    // A level cue is seen as ever
    CameraContext c = ctxAt();
    c.elevationDeg = 3.0;
    CameraRig rig, any;
    rig.snap(c);
    c.aimTop = 0.0;
    any.snap(c);
    CHECK((rig.pose().position - any.pose().position).length() < 1e-9);
    CHECK((rig.pose().target - any.pose().target).length() < 1e-9);
}

TEST_CASE("Cue Aim glides as the cue rises", "[camera]") { // No jump where the view starts to step back
    CameraContext c = ctxAt();
    c.cueBall.z = 1.2;
    Vec3 before{};
    for (double raised = 0.0; raised <= 60.0; raised += 0.25) {
        c.elevationDeg = raised;
        CameraRig rig;
        rig.snap(c);
        if (raised > 0.0) CHECK((rig.pose().position - before).length() < 0.05);
        before = rig.pose().position;
    }
}

TEST_CASE("Cue Aim holds a steady view while a shot runs", "[camera]") {
    CameraRig rig;
    rig.setShotOverview(false); // "Stay" option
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

TEST_CASE("After the shot Cue Aim pulls back over the whole table, then returns", "[camera]") {
    CameraRig rig;
    REQUIRE(rig.shotOverview()); // On by default
    CameraContext c = ctxAt(0.2);
    c.tableHalfLength = 1.41;
    c.tableHalfWidth = 0.77;
    c.aspect = 16.0 / 9.0;
    rig.snap(c);
    const CamPose aim = rig.pose();
    c.simulating = true;
    double maxStep = 0.0;
    Vec3 prev = rig.pose().position;
    for (int i = 0; i < 180; ++i) { // 3 s of shot
        c.cueBall.z -= 0.01;
        rig.update(c, {}, 1.0 / 60.0);
        maxStep = std::max(maxStep, (rig.pose().position - prev).length());
        prev = rig.pose().position;
    }
    const CamPose over = rig.pose();
    CHECK_FALSE(rig.transitioning());
    CHECK(maxStep < 0.12);                          // A glide, never a cut
    CHECK(over.position.y > aim.position.y + 1.0);  // Up over the table
    CHECK(rig.pitch() == Approx(CameraRig::kOverviewPitch));
    CHECK(CameraRig::angleDelta(rig.yaw(), 0.2) == Approx(0.0).margin(1e-9)); // Still down the shot line
    // Every cabinet corner is on screen with room for the HUD
    const Vec3 fwd = (over.target - over.position).normalized();
    const Vec3 right = fwd.cross(Vec3{0, 1, 0}).normalized();
    const Vec3 up = right.cross(fwd);
    const double tanV = std::tan(over.fovyDeg * kPi / 360.0);
    CHECK(over.fovyDeg >= 45.0); // Widened only if the ceiling stops the dolly
    for (double sx : {-1.0, 1.0})
        for (double sz : {-1.0, 1.0}) {
            const Vec3 rel = Vec3{sx * 0.77, 0.05, sz * 1.41} - over.position;
            const double z = rel.dot(fwd);
            REQUIRE(z > 0.0);
            CHECK(std::abs(rel.dot(right) / z) <= tanV * c.aspect * 0.9001);
            CHECK(std::abs(rel.dot(up) / z) <= tanV * 0.7801);
        }
    // Steady while the balls run: the moving cue ball does not drag the view
    for (int i = 0; i < 30; ++i) {
        c.cueBall.x += 0.01;
        rig.update(c, {}, 1.0 / 60.0);
    }
    CHECK((rig.pose().position - over.position).length() < 1e-9);
    // Balls at rest: glide back to aiming at the cue ball's new spot
    c.simulating = false;
    rig.update(c, {}, 1.0 / 60.0);
    CHECK(rig.transitioning());
    for (int i = 0; i < 120; ++i) rig.update(c, {}, 1.0 / 60.0);
    CHECK_FALSE(rig.transitioning());
    CameraRig fresh;
    fresh.setShotOverview(true);
    fresh.snap(c);
    CHECK((rig.pose().position - fresh.pose().position).length() < 0.02);
}

TEST_CASE("A ball is built as finely as its size on the screen needs", "[quality]") {
    using namespace renderer;
    int before = 0;
    for (double px = 1.0; px < 400.0; px += 0.5) {
        const int i = ballDetail(px, 2);
        CHECK(i >= before); // Never coarser from nearer by
        before = i;
        if (i < 2) CHECK(ballOutlineError(kBallRings[static_cast<std::size_t>(i)], px) <= 0.125); // An eighth of a pixel
        CHECK(ballDetail(px, 0) == 0); // Low has only the coarse one
        CHECK(ballDetail(px, 1) <= 1);
    }
    CHECK(ballDetail(8.0, 2) == 0);   // At the far end of the table
    CHECK(ballDetail(120.0, 2) == 2); // In front of the cue
}

TEST_CASE("The TV camera cuts in after the hit and hands back when it is the player's turn", "[camera][tv]") {
    CameraRig rig;
    CHECK_FALSE(rig.onTv());
    rig.setTvCamera(true);
    CameraContext c = ctxAt(0.2);
    c.aimTop = 0.28;
    rig.snap(c);
    const Vec3 aiming = rig.pose().position;
    const auto run = [&](double seconds) {
        for (int i = 0; i < static_cast<int>(std::lround(seconds * 60.0)); ++i) rig.update(c, {}, 1.0 / 60.0);
    };
    // The hit itself is seen from behind the cue
    c.simulating = true;
    run(0.2);
    CHECK_FALSE(rig.onTv());
    CHECK((rig.pose().position - aiming).length() < 1e-6);
    run(0.25);
    REQUIRE(rig.onTv());
    CHECK_FALSE(rig.transitioning()); // A cut, not a flight
    const CamPose tv = rig.pose();
    CHECK(std::abs(tv.position.x) < 0.02); // Behind the middle of one end, high up
    CHECK(tv.position.z > c.tableHalfLength + 1.0);
    CHECK(tv.position.y > 2.0);
    CHECK(tv.fovyDeg < 45.0); // A long lens from far away
    // Nothing the balls do moves it, nor whose turn it is while somebody else plays
    c.cueBall.x += 0.3;
    c.aimYaw += 1.4;
    run(3.0);
    c.simulating = false;
    c.opponentTurn = true;
    run(2.0);
    c.opponentCue = true;
    run(1.5);
    c.opponentCue = false;
    c.simulating = true;
    run(2.0);
    CHECK(rig.onTv());
    CHECK((rig.pose().position - tv.position).length() < 1e-6);
    // A result is read from the same place
    c.simulating = c.opponentTurn = false;
    c.rackOver = true;
    run(2.0);
    CHECK(rig.onTv());
    // The player's turn: a moment on the balls, then behind the cue at once
    c.rackOver = false;
    run(0.3);
    CHECK(rig.onTv());
    run(0.4);
    CHECK_FALSE(rig.onTv());
    CHECK_FALSE(rig.transitioning());
    CameraRig fresh;
    fresh.snap(c);
    CHECK((rig.pose().position - fresh.pose().position).length() < 0.02);

    // A match the opponent starts begins there; a question about the balls is asked there
    c.opponentTurn = true;
    rig.snap(c);
    CHECK(rig.onTv());
    c.opponentTurn = false;
    c.question = true;
    run(1.0);
    CHECK(rig.onTv());
    c.question = false;
    run(1.0);
    CHECK_FALSE(rig.onTv());

    // Snooker is shown from the other end, over the black
    c.simulating = true;
    c.tvYaw = kPi;
    rig.snap(c);
    CHECK(rig.pose().position.z < -c.tableHalfLength - 1.0);
}

TEST_CASE("The TV camera belongs to the cue view and can be switched off", "[camera][tv]") {
    CameraContext c = ctxAt(0.2);
    const auto run = [&](CameraRig& rig, double seconds) {
        for (int i = 0; i < static_cast<int>(std::lround(seconds * 60.0)); ++i) rig.update(c, {}, 1.0 / 60.0);
    };
    for (const CameraMode m : {CameraMode::FreeOrbit, CameraMode::TopDown, CameraMode::ShotFollow}) { // The view they chose stays theirs
        CameraRig rig;
        rig.setTvCamera(true);
        rig.setMode(m);
        c.simulating = false;
        rig.snap(c);
        c.simulating = true;
        run(rig, 2.0);
        CHECK_FALSE(rig.onTv());
    }
    // Another view chosen while it is on, and back: glides, as between any two views
    CameraRig rig;
    rig.setTvCamera(true);
    rig.snap(c);
    REQUIRE(rig.onTv());
    const Vec3 tv = rig.pose().position;
    for (const CameraMode m : {CameraMode::TopDown, CameraMode::CueAim}) {
        rig.setMode(m);
        const Vec3 before = rig.pose().position;
        run(rig, 1.0 / 60.0);
        CHECK((rig.pose().position - before).length() < 0.1);
        CHECK(rig.onTv() == (m == CameraMode::CueAim));
        run(rig, 2.0);
    }
    CHECK((rig.pose().position - tv).length() < 1e-6);
    // Switched off during the opponent's turn: beside its cue, as without it
    c.simulating = false;
    c.opponentTurn = c.opponentCue = true;
    run(rig, 1.0);
    CHECK(rig.onTv());
    rig.setTvCamera(false);
    run(rig, 2.0);
    CHECK_FALSE(rig.onTv());
    const double off = CameraRig::angleDelta(rig.yaw(), c.aimYaw);
    CHECK((off > 0.25 && off < 0.8));
}

TEST_CASE("The lamp canopy is hidden only when it blocks the view of the table", "[camera]") {
    const CanopyBox lamp{}; // Hangs 1.05 m over the slate
    CameraRig rig;
    CameraContext c = ctxAt(0.2);
    rig.snap(c);
    CHECK_FALSE(canopyBlocksView(rig.pose(), lamp)); // The aiming view sits under the lamp
    c.simulating = true; // The after-shot overview rises above it and looks down through it
    for (int i = 0; i < 180; ++i) rig.update(c, {}, 1.0 / 60.0);
    REQUIRE(rig.pose().position.y > lamp.topY);
    CHECK(canopyBlocksView(rig.pose(), lamp));
    // A high view from far off to the side looks under the canopy's edge, not through it
    CamPose side{};
    side.position = {4.0, 1.4, 0.0};
    side.target = {0.0, 0.0, 0.0};
    CHECK_FALSE(canopyBlocksView(side, lamp));
    // Straight down from above the lamp
    CamPose top{};
    top.position = {0.0, 3.0, 0.01};
    CHECK(canopyBlocksView(top, lamp));
    // Rising toward the overview: the centre is still clear but the lamp hangs over the far rail
    CamPose rising{};
    rising.position = {0.0, 1.6, 2.4};
    rising.target = {0.0, 0.0, 0.0};
    REQUIRE_FALSE(canopyBlocksView(rising, lamp));
    CHECK(canopyBlocksTable(rising, lamp, 0.635, 1.27));
    // Every frame of the rise hides it once it covers the table
    rig.snap(ctxAt(0.2));
    CameraContext c2 = ctxAt(0.2);
    c2.simulating = true;
    for (int i = 0; i < 180; ++i) {
        rig.update(c2, {}, 1.0 / 60.0);
        const CamPose& p = rig.pose();
        if (p.position.y > lamp.underY) CHECK(canopyBlocksTable(p, lamp, 0.635, 1.27));
    }
    CHECK_FALSE(canopyBlocksTable(side, lamp, 0.635, 1.27)); // Far off to the side: under the edge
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
                // Rails stay clear of the HUD bands (top banner, scoreboard, side panel)
                CHECK(std::abs(v.dot(r) / depth) < 0.82 * tanH);
                CHECK(std::abs(v.dot(u) / depth) < 0.78 * tanV);
            }
        }
    }
}

TEST_CASE("The view stays over the table for a question and a result, then goes back to aiming", "[camera]") {
    for (const bool overview : {true, false}) {
        CAPTURE(overview);
        CameraRig rig;
        rig.setShotOverview(overview);
        CameraContext c = ctxAt();
        rig.snap(c);
        const double aiming = rig.pitch();
        const auto run = [&](double seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60.0); ++i) rig.update(c, {}, 1.0 / 60.0);
        };
        c.simulating = true;
        run(4.0);
        c.simulating = false;
        c.question = true;
        const double shotYaw = rig.yaw();
        c.aimYaw += 1.0; // The next player's aim is another one: the view does not swing to it yet
        run(4.0);
        CHECK(rig.pitch() == Approx(CameraRig::kOverviewPitch));
        CHECK(rig.yaw() == Approx(shotYaw));
        c.question = false;
        run(5.0);
        CHECK(rig.pitch() == Approx(aiming).margin(1e-3));
        CHECK(rig.yaw() == Approx(c.aimYaw).margin(1e-3));

        c.simulating = true;
        run(4.0);
        const double after = rig.pitch();
        c.simulating = false;
        c.rackOver = true;
        run(4.0);
        CHECK(rig.pitch() == Approx(after).margin(1e-3));
        c.rackOver = false;
        run(5.0);
        CHECK(rig.pitch() == Approx(aiming).margin(1e-3));
    }
}

TEST_CASE("Whole-table views keep every corner clear of the match HUD", "[camera][ui]") {
    struct Size {
        float w, h;
    };
    struct Table {
        double halfLength, halfWidth;
    };
    for (const rooms::Room room : {rooms::Room::Club, rooms::Room::Arena}) // The arena keeps the camera out of its stands
    for (const Size sz : {Size{1024, 768}, Size{1280, 720}, Size{1600, 900}, Size{1920, 1200}, Size{2560, 1080}, Size{3840, 2160}}) {
        const ui::HudInsets hud = ui::hudInsets(sz.w, sz.h);
        // The insets really cover the HUD: the bar and its line on top, the gauge on the right
        const float s = ui::uiScale(sz.w, sz.h);
        CHECK(hud.top * sz.h >= ui::scoreBarLayout(sz.w, s, 2, true).bottom + ui::ScoreBarLayout::kInfoHeight * s);
        CHECK(hud.right * sz.w >= (ui::kGaugeSize + ui::kGaugeEdge) * s);
        CHECK(hud.bottom * sz.h >= 73.0f * s); // The control hint
        // A prompt stays above the table too: "Ball in hand" is up until the ball is placed
        const ui::ScoreBarLayout bar = ui::scoreBarLayout(sz.w, s, 2, true);
        CHECK(ui::promptTop(bar, s, true) + ui::ScoreBarLayout::kPromptHeight * s <= hud.top * sz.h);
        CHECK(ui::promptTop(bar, s, false) >= bar.bottom + ui::ScoreBarLayout::kInfoHeight * s);
        for (const Table t : {Table{1.41, 0.77}, Table{3.909 * 0.5, 2.118 * 0.5}}) { // 9-ft, 12-ft
            const RoomBounds bounds = rooms::cameraRoom(room);
            CameraContext c = ctxAt();
            c.aspect = static_cast<double>(sz.w) / sz.h;
            c.tableHalfLength = t.halfLength;
            c.tableHalfWidth = t.halfWidth;
            c.insets = {hud.left, hud.top, hud.right, hud.bottom};
            const auto check = [&](const CamPose& p) {
                const Vec3 f = (p.target - p.position).normalized();
                const Vec3 r = f.cross(p.up).normalized();
                const Vec3 u = r.cross(f);
                const double tanV = std::tan(p.fovyDeg * kPi / 360.0), tanH = tanV * c.aspect;
                double widest = 0.0;
                for (double sx : {-1.0, 1.0})
                    for (double sz2 : {-1.0, 1.0}) {
                        const Vec3 v = Vec3{sx * c.tableHalfWidth, 0.0, sz2 * c.tableHalfLength} - p.position;
                        const double depth = v.dot(f);
                        REQUIRE(depth > 0.0);
                        const double x = 0.5 + 0.5 * v.dot(r) / (depth * tanH), y = 0.5 - 0.5 * v.dot(u) / (depth * tanV);
                        CHECK(x >= hud.left - 0.004);
                        CHECK(x <= 1.0 - hud.right + 0.004);
                        CHECK(y >= hud.top - 0.004);
                        CHECK(y <= 1.0 - hud.bottom + 0.004);
                        widest = std::max({widest, std::abs(x - 0.5), std::abs(y - 0.5)});
                    }
                CHECK(widest > 0.2); // And the table still fills what is left
            };
            CAPTURE(sz.w, sz.h, t.halfLength);
            CameraRig top; top.setRoom(bounds);
            top.setMode(CameraMode::TopDown);
            top.snap(c);
            check(top.pose());
            // The TV camera, from either end: below the prompts too, and as big as that leaves it
            for (const double end : {0.0, kPi}) {
                CAPTURE(end);
                CameraContext shown = c;
                shown.aimTop = ui::aimTop(sz.w, sz.h);
                shown.tvYaw = end;
                shown.simulating = true;
                CameraRig tv; tv.setRoom(bounds);
                tv.setTvCamera(true);
                tv.snap(shown);
                REQUIRE(tv.onTv());
                const CamPose& p = tv.pose();
                const Vec3 f = (p.target - p.position).normalized();
                const Vec3 r = f.cross(p.up).normalized();
                const Vec3 u = r.cross(f);
                const double tanV = std::tan(p.fovyDeg * kPi / 360.0), tanH = tanV * c.aspect;
                double top = 1.0, bottom = 0.0, left = 1.0, right = 0.0;
                for (double sx : {-1.0, 1.0})
                    for (double sz2 : {-1.0, 1.0}) {
                        const Vec3 v = Vec3{sx * c.tableHalfWidth, 0.0, sz2 * c.tableHalfLength} - p.position;
                        const double x = 0.5 + 0.5 * v.dot(r) / (v.dot(f) * tanH), y = 0.5 - 0.5 * v.dot(u) / (v.dot(f) * tanV);
                        top = std::min(top, y), bottom = std::max(bottom, y), left = std::min(left, x), right = std::max(right, x);
                    }
                CHECK(top >= shown.aimTop - 0.004);
                CHECK(bottom <= 1.0);
                CHECK(right <= 1.0 - (ui::kGaugeSize + ui::kGaugeEdge) * s / sz.w + 0.004); // The opponent's dial
                CHECK(left >= 0.0);
                CHECK((bottom - top > 0.55 || right - left > 0.55)); // And it fills what is left
            }
            // A question about the balls: the table beside its panel, whichever way the shot went
            for (const double yaw : {0.0, 0.7, 1.57, -2.0}) {
                CAPTURE(yaw);
                const ui::HudInsets beside = ui::hudInsets(sz.w, sz.h, false, true);
                CHECK(beside.left * sz.w >= (ui::kQuestionLeft + ui::kQuestionWidth) * s);
                CameraContext q = c;
                q.aimYaw = yaw;
                q.insets = {beside.left, beside.top, beside.right, beside.bottom};
                CameraRig rig; rig.setRoom(bounds);
                rig.snap(q);
                q.question = true;
                for (int i = 0; i < 240; ++i) rig.update(q, {}, 1.0 / 60.0);
                const CamPose& p = rig.pose();
                const Vec3 f = (p.target - p.position).normalized();
                const Vec3 r = f.cross(p.up).normalized();
                const double tanH = std::tan(p.fovyDeg * kPi / 360.0) * q.aspect;
                for (double sx : {-1.0, 1.0})
                    for (double sz2 : {-1.0, 1.0}) {
                        const Vec3 v = Vec3{sx * q.tableHalfWidth, 0.0, sz2 * q.tableHalfLength} - p.position;
                        const double x = 0.5 + 0.5 * v.dot(r) / (v.dot(f) * tanH);
                        CHECK(x * sz.w >= (ui::kQuestionLeft + ui::kQuestionWidth) * s); // Nothing under the panel
                        CHECK(x <= 1.0 - beside.right + 0.02);
                    }
            }
            // The pull-back after a shot, whichever way it was played
            for (const double yaw : {0.0, 0.7, 1.57, 2.6, -2.0}) {
                CAPTURE(yaw);
                CameraRig rig; rig.setRoom(bounds);
                c.aimYaw = yaw;
                c.simulating = false;
                rig.snap(c);
                c.simulating = true;
                for (int i = 0; i < 240; ++i) rig.update(c, {}, 1.0 / 60.0);
                check(rig.pose());
            }
        }
    }
}

TEST_CASE("Top-down frames the 12-ft table below the ceiling", "[camera]") {
    for (double aspect : {16.0 / 9.0, 16.0 / 10.0}) {
        CameraRig rig;
        rig.setMode(CameraMode::TopDown);
        CameraContext c = ctxAt();
        c.tableHalfLength = 3.909 * 0.5;
        c.tableHalfWidth = 2.118 * 0.5;
        c.aspect = aspect;
        rig.snap(c);
        const RoomBounds room{};
        // Not ray-shortened by the ceiling: the full fit distance is used
        CHECK(rig.pose().position.y < room.ceilingY - 0.05);
        CHECK((rig.pose().position - rig.pose().target).length() == Approx(rig.distance()).margin(1e-9));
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
    // Real speed bands (tip speed, pool max 10.5 m/s): a third of a pull is a slow shot, half is
    // medium-firm, and break speed needs nearly the full backswing.
    const double maxPull = StrokeController::kMaxPullBack;
    CHECK(StrokeController::pullReleaseSpeed(maxPull / 3.0, 10.5) < 0.8);
    CHECK(StrokeController::pullReleaseSpeed(maxPull * 0.5, 10.5) < 2.2);
    CHECK(StrokeController::pullReleaseSpeed(maxPull * 0.5, 10.5) > 1.2);
    CHECK(StrokeController::pullReleaseSpeed(maxPull * 0.8, 10.5) < 6.5);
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
    CHECK(f.sc.tipOffsetX() == Approx(0.75)); // As far as the tip can be aimed
}

TEST_CASE("The dial's safe circle shrinks as the cue is drawn back", "[stroke][miscue]") {
    StrokeFixture f;
    f.sc.setTipOffset(0.0, -0.55);
    CHECK(f.sc.safeTip() == Approx(0.60));
    CHECK(ui::tipRisk(0.0, -0.55, f.sc.safeTip()) != ui::TipRisk::Slips);
    StrokeInput press{};
    press.lmbPressed = press.lmbDown = true;
    f.step(press);
    StrokeInput drag{};
    drag.lmbDown = true;
    drag.mouseDy = 60;
    double last = f.sc.safeTip();
    for (int i = 0; i < 12; ++i) {
        f.step(drag);
        CHECK(f.sc.safeTip() <= last);
        last = f.sc.safeTip();
    }
    REQUIRE(f.sc.powerPreview() == Approx(1.0));
    CHECK(f.sc.safeTip() == Approx(0.50));
    CHECK(ui::tipRisk(0.0, -0.55, f.sc.safeTip()) == ui::TipRisk::Slips);
    // What the dial said is what the shot does
    StrokeInput up{};
    up.lmbReleased = true;
    const auto r = f.step(up);
    REQUIRE(r.shot);
    CHECK(isMiscue(*r.shot, f.geom.spec().maxCueSpeed));
}

TEST_CASE("With miscues off no stroke can slip and the dial stops at the edge", "[stroke][miscue]") {
    for (const auto style : {app::StrokeStyle::PullBackRelease, app::StrokeStyle::VelocityPushThrough}) {
        StrokeFixture f;
        f.settings.stroke = style;
        f.sc.setTipOffset(0.0, -0.75);
        f.step({});
        CHECK(f.sc.tipOffsetY() == Approx(-0.75));
        f.settings.miscues = false;
        f.step({}); // Turned off mid-turn: the tip comes back inside
        CHECK(f.sc.tipOffsetY() == Approx(-0.60));
        const ShotInput shown = f.sc.previewShot();
        CHECK(ui::tipRisk(shown.tipOffsetX, shown.tipOffsetY, f.sc.safeTip()) != ui::TipRisk::Slips);
    }
    StrokeFixture f;
    f.settings.miscues = false;
    f.sc.setTipOffset(0.5, -0.5);
    for (const int pull : {60, 200, 380, 700}) {
        const auto r = f.pullAndRelease(pull);
        REQUIRE(r.shot);
        CHECK_FALSE(isMiscue(*r.shot, f.geom.spec().maxCueSpeed));
        CHECK(r.shot->tipOffsetX == Approx(-r.shot->tipOffsetY));
        f.sc.setTipOffset(0.5, -0.5);
    }
}

TEST_CASE("Pushing the cue through shows the circle that holds at any speed", "[stroke][miscue]") {
    StrokeFixture f;
    f.settings.stroke = app::StrokeStyle::VelocityPushThrough;
    f.step({});
    CHECK(f.sc.safeTip() == Approx(0.50));
}

TEST_CASE("A miscue says which way the tip was off and whether power was the reason", "[ui][miscue]") {
    CHECK(ui::miscueReason(0.0, -0.55) == "Too low for that much power");
    CHECK(ui::miscueReason(0.1, 0.55) == "Too high for that much power");
    CHECK(ui::miscueReason(-0.55, 0.1) == "Too far left for that much power");
    CHECK(ui::miscueReason(0.55, 0.0) == "Too far right for that much power");
    CHECK(ui::miscueReason(0.0, -0.7) == "Too low on the ball"); // No power would have held
    CHECK(ui::miscueReason(0.0, 0.7) == "Too high on the ball");
    CHECK(ui::miscueReason(-0.7, 0.0) == "Too far left on the ball");
    CHECK(ui::miscueReason(0.7, 0.0) == "Too far right on the ball");
}

TEST_CASE("The miscue note shows only after a miscue and fades by itself", "[ui][miscue]") {
    ui::MiscueNote n;
    const double dt = 1.0 / 60.0;
    n.update(false, false, 0, 0, 0, dt);
    CHECK_FALSE(n.visible());
    n.update(true, false, 0.0, -0.3, 0.55, dt); // An ordinary shot, missed or not: nothing
    CHECK_FALSE(n.visible());
    n.update(false, false, 0.0, -0.3, 0.55, dt);
    n.update(true, true, 0.0, -0.7, 0.55, dt);
    CHECK(n.alpha() == 1.0f);
    CHECK(n.tipY() == -0.7);
    CHECK(n.safe() == 0.55);
    for (int i = 0; i < 60 * 4; ++i) n.update(i < 100, true, 0.0, -0.7, 0.55, dt); // Balls stop part way through
    CHECK(n.alpha() == 1.0f);
    for (int i = 0; i < 90; ++i) n.update(false, true, 0.0, -0.7, 0.55, dt);
    CHECK_FALSE(n.visible());
    n.update(true, true, 0.7, 0.0, 0.5, dt); // The next one replaces it, and a good shot clears it
    CHECK(n.visible());
    n.update(false, true, 0.7, 0.0, 0.5, dt);
    n.update(true, false, 0.0, 0.0, 0.5, dt);
    CHECK_FALSE(n.visible());
}

TEST_CASE("The aim line stays still while the cue is pulled back", "[stroke][aim]") {
    for (const bool miscues : {true, false}) {
        StrokeFixture f;
        f.settings.miscues = miscues;
        f.sc.setAimYaw(0.25);
        f.sc.setTipOffset(0.3, -0.4);
        f.step({});
        const ShotInput before = f.sc.aimLineShot();
        StrokeInput press{};
        press.lmbPressed = press.lmbDown = true;
        f.step(press);
        StrokeInput drag{};
        drag.lmbDown = true;
        drag.mouseDx = 9; // The hand drifts sideways as it pulls
        drag.mouseDy = 25;
        for (int i = 0; i < 30; ++i) {
            f.step(drag);
            const ShotInput now = f.sc.aimLineShot();
            REQUIRE(now.aimYaw == before.aimYaw);
            REQUIRE(now.cueSpeed == before.cueSpeed);
            REQUIRE(now.elevationDeg == before.elevationDeg);
            REQUIRE(now.tipOffsetX == before.tipOffsetX);
            REQUIRE(now.tipOffsetY == before.tipOffsetY);
        }
        CHECK(f.sc.previewShot().cueSpeed > 1.5 * before.cueSpeed);
        // Aim and spin changed on purpose mid-stroke still move it
        StrokeInput tweak{};
        tweak.lmbDown = tweak.right = tweak.spinLeft = true;
        f.step(tweak);
        CHECK(f.sc.aimLineShot().aimYaw > before.aimYaw);
        CHECK(f.sc.aimLineShot().tipOffsetX < before.tipOffsetX);
    }
}

TEST_CASE("The previewed shot is the one the stroke would play now", "[stroke]") {
    StrokeFixture f;
    f.sc.setAimYaw(0.25);
    f.sc.setTipOffset(-0.3, 0.2);
    // Before the stroke is armed: a medium pace with the current aim and spin
    ShotInput idle = f.sc.previewShot();
    CHECK(idle.cueSpeed == Approx(StrokeController::kPreviewSpeed));
    CHECK(idle.aimYaw == Approx(0.25));
    CHECK(idle.tipOffsetX == Approx(-0.3));
    CHECK(idle.tipOffsetY == Approx(0.2));
    // During the backswing: the speed a release would play
    StrokeInput press{};
    press.lmbPressed = press.lmbDown = true;
    f.step(press);
    StrokeInput drag{};
    drag.lmbDown = true;
    drag.mouseDy = 300;
    f.step(drag);
    REQUIRE(f.sc.strokeArmed());
    CHECK(f.sc.previewShot().cueSpeed ==
          Approx(StrokeController::pullReleaseSpeed(f.sc.pullBack(), f.geom.spec().maxCueSpeed)));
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
    s.roomVolume = 0.5f;
    s.musicVolume = 0.75f;
    s.shotClock = true;
    s.aiLevel = 2;
    CHECK(app::parseSettings("[match]\nsnooker_12ft=0\nsnooker_full_size=0\nai_level=2\n").aiLevel == 2); // From when snooker had a choice of tables
    CHECK(app::serializeSettings(s).find("snooker_") == std::string::npos);
    s.pockets = PocketSize::Club;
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
    CHECK(r.roomVolume == Approx(0.5f));
    CHECK(r.musicVolume == Approx(0.75f));
    CHECK(r.shotClock);
    CHECK(r.aiLevel == 2);
    CHECK(r.pockets == PocketSize::Club);
    CHECK(r.defaultCamera == 3);
    CHECK_FALSE(r.chineseNine);
    CHECK_FALSE(r.americanEight);
    CHECK(r.targetPoints == 30);
    app::AppSettings cn{};
    cn.chineseNine = cn.americanEight = true;
    cn.targetPoints = 100;
    const app::AppSettings back = app::parseSettings(app::serializeSettings(cn));
    CHECK(back.chineseNine);
    CHECK(back.americanEight);
    CHECK(back.targetPoints == 100);
    CHECK(app::parseSettings("[match]\ntarget_points=7\nnine_ball_rules=Martian\n").targetPoints == 30);
}

TEST_CASE("Defaults match the locked decisions", "[settings]") {
    const app::AppSettings d{};
    CHECK(d.quality == app::GraphicsQuality::High);
    CHECK(d.stroke == app::StrokeStyle::PullBackRelease);
    CHECK(d.precisionFactor == Approx(0.15f));
    CHECK((d.roomVolume == 0.0f && d.musicVolume == 0.0f)); // Off until the owner has heard them
    CHECK(d.pockets == PocketSize::Standard); // Playable WPA pockets unless the player picks Pro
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
    CHECK(s.shotOverview); // The after-shot camera and trails are on by default
    CHECK(s.tvCamera);
    CHECK(s.ballTrails);
    CHECK(s.miscues);
    s.tvCamera = false;
    s.shotOverview = false;
    s.ballTrails = false;
    s.miscues = false;
    REQUIRE(app::saveSettings(s, path));
    bool existed = false;
    const auto r = app::loadSettings(path, &existed);
    CHECK(existed);
    CHECK(r.quality == app::GraphicsQuality::Low);
    CHECK(r.fieldOfView == Approx(55.0f));
    CHECK_FALSE(r.shotOverview);
    CHECK_FALSE(r.tvCamera);
    CHECK_FALSE(r.ballTrails);
    CHECK_FALSE(r.miscues);
    REQUIRE(app::saveSettings(r, path)); // Overwrite works (Windows rename semantics)
    std::remove(path.c_str());
    std::remove((path + ".bak").c_str());
    const auto missing = app::loadSettings("does_not_exist_3dpool.ini", &existed);
    CHECK_FALSE(existed);
    CHECK(missing.quality == app::GraphicsQuality::High);
}

namespace {

// A folder of its own per test, removed at the end
struct ScratchDir {
    std::filesystem::path dir;
    explicit ScratchDir(const char* name) : dir(std::filesystem::path("scratch_test_files") / name) {
        std::filesystem::remove_all(dir);
    }
    ~ScratchDir() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

void writeRaw(const std::filesystem::path& p, const std::string& text) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

} // namespace

TEST_CASE("Player files live in the per-user folder", "[settings][files]") {
    namespace fs = std::filesystem;
    CHECK(app::userDataDirFrom("AppData", "cfg", "home") == fs::path("AppData") / "3d-pool");
    CHECK(app::userDataDirFrom({}, "cfg", "home") == fs::path("cfg") / "3d-pool");
    CHECK(app::userDataDirFrom({}, {}, "home") == fs::path("home") / ".config" / "3d-pool");
    CHECK(app::userDataDirFrom({}, {}, {}).empty());
    CHECK(app::settingsFile("", "user") == fs::path("user") / "settings.ini");
    CHECK(app::settingsFile("mine.ini", "user") == fs::path("mine.ini")); // --settings wins
    CHECK(app::settingsFile("", {}) == fs::path("3d-pool.ini"));
}

TEST_CASE("Safe writes create folders, replace the file and keep a backup", "[settings][files]") {
    const ScratchDir scratch("safe_write");
    // A Chinese user name in the path must work
    const auto path = scratch.dir / std::filesystem::path(u8"\u5C0F\u660E") / "save.txt";
    auto any = [](const std::string& t) { return !t.empty(); };
    CHECK_FALSE(app::readFileOrBackup(path, any).has_value());
    REQUIRE(app::writeFileSafely(path, "one"));
    REQUIRE(app::writeFileSafely(path, "two"));
    CHECK(app::readFileOrBackup(path, any) == "two");

    writeRaw(path, ""); // Cut off by a power cut
    CHECK(app::readFileOrBackup(path, any) == "one");
    std::filesystem::remove(path);
    CHECK(app::readFileOrBackup(path, any) == "one");

    // A folder in the way: the save fails and says so
    std::filesystem::create_directories(scratch.dir / "blocked");
    writeRaw(scratch.dir / "blocked" / "x", "x");
    CHECK_FALSE(app::writeFileSafely(scratch.dir / "blocked", "text"));
    CHECK_FALSE(app::writeFileSafely(scratch.dir / "blocked" / "x" / "inside.txt", "text"));
}

TEST_CASE("Settings survive a damaged file and move from the old location", "[settings][files]") {
    const ScratchDir scratch("settings");
    const auto path = scratch.dir / "user" / "settings.ini";
    const auto legacy = scratch.dir / "3d-pool.ini";
    app::AppSettings old{};
    old.fieldOfView = 61.0f;
    REQUIRE(app::saveSettings(old, legacy));
    CHECK(app::loadSettingsOrLegacy(path, legacy).fieldOfView == Approx(61.0f)); // First run after the update

    app::AppSettings s{};
    s.fieldOfView = 50.0f;
    REQUIRE(app::saveSettings(s, path));
    CHECK(app::loadSettingsOrLegacy(path, legacy).fieldOfView == Approx(50.0f)); // The new file wins
    s.fieldOfView = 52.0f;
    REQUIRE(app::saveSettings(s, path));
    writeRaw(path, "");
    CHECK(app::loadSettings(path).fieldOfView == Approx(50.0f)); // The backup
}

TEST_CASE("Every match gets its own racks unless a seed is asked for", "[settings][seed]") {
    std::set<uint64_t> seeds;
    for (int i = 0; i < 64; ++i) seeds.insert(app::chooseMatchSeed(0));
    CHECK(seeds.size() == 64);
    CHECK(seeds.count(0) == 0);
    CHECK(app::chooseMatchSeed(77) == 77);

    const TableGeometry geom(TableSpec::joyQ8Heyball());
    auto order = [&](uint64_t seed) {
        std::vector<double> x;
        for (const auto& b : geom.createHeyballRack(seed).balls) x.push_back(b.pos.x);
        return x;
    };
    CHECK(order(1) == order(1));
    CHECK(order(1) != order(2));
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

TEST_CASE("Impact loudness is monotonic and clamped", "[audio]") {
    using namespace snooker::audio;
    double last = -1.0;
    for (double imp = 0.0; imp <= 3.0; imp += 0.05) {
        const double g = hardnessGain(impactHardness(ImpactType::BallBall, imp));
        CHECK(g >= last);
        CHECK(g >= 0.0);
        CHECK(g <= 1.0);
        last = g;
    }
    CHECK(impactHardness(ImpactType::BallBall, 0.0) == Approx(0.0));
    CHECK(impactHardness(ImpactType::BallCushion, 50.0) == Approx(1.0));
    CHECK(sfxForImpact(ImpactType::BallPocketed) == Sfx::PocketDrop);
}

TEST_CASE("Pan law keeps constant power", "[audio]") {
    using namespace snooker::audio;
    for (double p = -1.0; p <= 1.0; p += 0.25) {
        const auto g = panLaw(p);
        CHECK(g.left * g.left + g.right * g.right == Approx(1.0));
    }
    CHECK(panLaw(-1.0).right == Approx(0.0).margin(1e-12));
}

namespace {
// Energy above and below about 3 kHz: how bright a sound is
double brightness(const std::vector<float>& s) {
    double high = 0.0, all = 1e-12;
    for (std::size_t i = 1; i < s.size(); ++i) {
        high += std::pow(s[i] - s[i - 1], 2);
        all += s[i] * s[i];
    }
    return high / all;
}
std::vector<float> rendered(audio::Mixer& m, double seconds) {
    std::vector<float> out(static_cast<std::size_t>(seconds * audio::kSampleRate) * 2);
    m.render(out.data(), out.size() / 2);
    return out;
}
double loudest(const std::vector<float>& s) {
    double m = 0.0;
    for (float v : s) m = std::max(m, static_cast<double>(std::abs(v)));
    return m;
}
std::size_t firstSound(const std::vector<float>& s) {
    for (std::size_t i = 0; i < s.size(); ++i)
        if (std::abs(s[i]) > 1e-4f) return i / 2;
    return s.size();
}
} // namespace

TEST_CASE("Hard hits are brighter, not only louder", "[audio]") {
    using namespace snooker::audio;
    double last = 0.0;
    for (const double h : {0.03, 0.15, 0.5, 1.0}) {
        const double b = brightness(synthesize(Sfx::BallClack, h, 3).samples);
        CHECK(b > last);
        last = b;
    }
    CHECK(last > 1.5 * brightness(synthesize(Sfx::BallClack, 0.03, 3).samples));
    // Each part has its own place: the cue and the cushion are far duller than the balls
    CHECK(brightness(synthesize(Sfx::CueStrike, 0.5, 3).samples) < 0.3 * last);
    CHECK(brightness(synthesize(Sfx::RailThump, 0.5, 3).samples) < brightness(synthesize(Sfx::CueStrike, 0.5, 3).samples));
}

namespace {
// The middle of a sound's pitches from 150 Hz up, in Hz
double pitchCentre(const std::vector<float>& s, std::size_t length) {
    double sum = 0.0, all = 1e-12;
    for (double f = 150.0; f < 12000.0; f += 50.0) {
        double re = 0.0, im = 0.0;
        for (std::size_t i = 0; i < std::min(length, s.size()); ++i) {
            const double a = 2.0 * 3.14159265358979 * f * static_cast<double>(i) / audio::kSampleRate;
            re += s[i] * std::cos(a);
            im += s[i] * std::sin(a);
        }
        sum += f * (re * re + im * im);
        all += re * re + im * im;
    }
    return sum / all;
}
double loudestBetween(const std::vector<float>& s, double from, double to) {
    double m = 0.0;
    for (auto i = static_cast<std::size_t>(from * audio::kSampleRate); i < std::min(s.size(), static_cast<std::size_t>(to * audio::kSampleRate)); ++i)
        m = std::max(m, static_cast<double>(std::abs(s[i])));
    return m;
}
} // namespace

// The figures come from recordings of a real table
TEST_CASE("Balls click low and round, as on a real table", "[audio]") {
    using namespace snooker::audio;
    for (const uint32_t seed : {1u, 2u, 3u, 9u}) {
        CAPTURE(seed);
        const double usual = pitchCentre(synthesize(Sfx::BallClack, 0.25, seed).samples, 1440);
        CHECK(usual > 2000.0);
        CHECK(usual < 2900.0);
        CHECK(pitchCentre(synthesize(Sfx::BallClack, 1.0, seed).samples, 1440) < 3500.0); // Even a break is not shrill
    }
}

TEST_CASE("The cue is a short tock that does not ring on", "[audio]") {
    using namespace snooker::audio;
    for (const uint32_t seed : {1u, 8u, 15u}) {
        CAPTURE(seed);
        const PcmBuffer cue = synthesize(Sfx::CueStrike, 0.5, seed);
        double late = 0.0, all = 1e-12;
        for (std::size_t i = 0; i < cue.samples.size(); ++i) {
            const double e = cue.samples[i] * cue.samples[i];
            all += e;
            if (i > 240) late += e; // After 5 ms
        }
        CHECK(late < 0.15 * all);
        const double centre = pitchCentre(cue.samples, 1440);
        CHECK(centre > 600.0);
        CHECK(centre < 1200.0);
    }
}

TEST_CASE("A pocketed ball knocks sharply, then settles against the others", "[audio]") {
    using namespace snooker::audio;
    for (const uint32_t seed : {1u, 8u, 15u, 22u, 29u}) {
        CAPTURE(seed);
        const PcmBuffer drop = synthesize(Sfx::PocketDrop, 1.0, seed);
        CHECK(loudestBetween(drop.samples, 0.0, 0.010) == Approx(peakAbs(drop))); // The knock comes first
        CHECK(pitchCentre(drop.samples, 960) > 1200.0);                          // And is no dull thud
        const double first = loudestBetween(drop.samples, 0.085, 0.15), later = loudestBetween(drop.samples, 0.28, 0.45);
        CHECK(first > 0.15 * peakAbs(drop));
        CHECK(later < 0.5 * first);
    }
}

TEST_CASE("The mixer is silent until something happens, then plays it at its moment", "[audio]") {
    using namespace snooker::audio;
    Mixer m;
    CHECK(loudest(rendered(m, 0.2)) == 0.0);
    m.play({Sfx::BallClack, 0.5, 0.0, 0.0, 0.010});
    const auto out = rendered(m, 1.5);
    const std::size_t at = static_cast<std::size_t>(0.010 * kSampleRate) + Limiter::kAhead;
    CHECK(firstSound(out) >= at);
    CHECK(firstSound(out) < at + 24); // Half a millisecond
    CHECK(loudest(out) > 0.2);
    CHECK(loudest(rendered(m, 0.2)) == 0.0); // And over
    // A ball on the left is louder on the left
    m.play({Sfx::BallClack, 0.5, -1.0, 0.0, 0.0});
    const auto side = rendered(m, 0.1);
    double left = 0.0, right = 0.0;
    for (std::size_t i = 0; i < side.size(); i += 2) {
        left += std::abs(side[i]);
        right += std::abs(side[i + 1]);
    }
    CHECK(left > 2.0 * right);
}

TEST_CASE("Forty hits at once do not distort", "[audio]") {
    using namespace snooker::audio;
    Mixer m;
    for (int i = 0; i < 40; ++i) m.play({Sfx::BallClack, 1.0, 0.0, 1.0, 0.0});
    const auto out = rendered(m, 2.0);
    CHECK(loudest(out) <= Limiter::kTop + 0.03); // Turned down in time, so nothing is cut off
    CHECK(loudest(out) > 0.5);
    // More hits than there are voices or room in the queue is no trouble either
    for (int k = 0; k < 20; ++k) {
        for (int i = 0; i < 100; ++i) m.play({Sfx::BallClack, 0.3, 0.0, 1.0, 0.0});
        CHECK(loudest(rendered(m, 0.01)) <= 1.0);
    }
    for (int i = 0; i < 1000; ++i) m.play({Sfx::RailThump, 0.3, 0.0, 0.5, 0.0});
    CHECK(loudest(rendered(m, 0.5)) <= 1.0);
}

TEST_CASE("The sound does not depend on how much the sound card asks for at a time", "[audio]") {
    using namespace snooker::audio;
    Mixer a, b;
    for (Mixer* m : {&a, &b}) {
        m->play({Sfx::CueStrike, 0.6, 0.0, 0.8, 0.0});
        m->play({Sfx::BallClack, 0.6, 0.3, 1.0, 0.1});
    }
    const auto whole = rendered(a, 0.5);
    std::vector<float> parts(whole.size());
    std::size_t at = 0;
    for (std::size_t n = 1; at < parts.size() / 2; n = n * 7 % 611 + 1) {
        const std::size_t k = std::min(n, parts.size() / 2 - at);
        b.render(parts.data() + at * 2, k);
        at += k;
    }
    CHECK(whole == parts);
}

TEST_CASE("The room's echo is worked out exactly and dies away", "[audio]") {
    using namespace snooker::audio;
    const RoomEcho echo = roomEcho();
    Reverb r(echo);
    Rng rng(5);
    std::vector<float> in(Reverb::kBlock * 40), left(in.size()), right(in.size());
    for (std::size_t i = 0; i < 700; ++i) in[i] = static_cast<float>(rng.bip());
    for (std::size_t i = 0; i < in.size(); i += Reverb::kBlock) r.process(&in[i], &left[i], &right[i]);
    for (const std::size_t i : {std::size_t{0}, std::size_t{201}, std::size_t{700}, std::size_t{1999}, in.size() - 1}) {
        double l = 0.0, q = 0.0;
        for (std::size_t k = 0; k <= i && k < 700; ++k) {
            l += in[k] * echo.left[i - k];
            q += in[k] * echo.right[i - k];
        }
        CAPTURE(i);
        CHECK(left[i] == Approx(l).margin(2e-4));
        CHECK(right[i] == Approx(q).margin(2e-4));
    }
    double early = 0.0, late = 0.0;
    for (std::size_t i = 0; i < echo.left.size(); ++i) (i < echo.left.size() / 2 ? early : late) += std::pow(echo.left[i], 2);
    CHECK(late < early * 0.01);
}

TEST_CASE("Mute silences what is playing and what comes next", "[audio]") {
    using namespace snooker::audio;
    Mixer m;
    m.play({Sfx::PocketDrop, 1.0, 0.0, 1.0, 0.0});
    CHECK(loudest(rendered(m, 0.02)) > 0.0);
    m.setMuted(true);
    rendered(m, 0.02);
    m.play({Sfx::BallClack, 1.0, 0.0, 1.0, 0.0});
    CHECK(loudest(rendered(m, 0.1)) == 0.0);
    m.setMuted(false);
    rendered(m, 1.5);
    m.play({Sfx::BallClack, 1.0, 0.0, 1.0, 0.0});
    CHECK(loudest(rendered(m, 0.1)) > 0.2);
}

TEST_CASE("Rolling is quiet, grows with speed and stops when the game does", "[audio]") {
    using namespace snooker::audio;
    const auto level = [](double speed, int balls) {
        RollingGain g{};
        for (int i = 0; i < balls; ++i) addRolling(g, {speed, 0.0});
        return rollingLevel(g).lowLeft;
    };
    CHECK(level(0.0, 1) == 0.0);
    CHECK(level(2.0, 1) > level(0.5, 1));
    CHECK(level(1.0, 4) == Approx(2.0 * level(1.0, 1)));
    Mixer m;
    RollingGain g{};
    addRolling(g, {1.5, 0.0});
    for (int i = 0; i < 30; ++i) {
        m.setRolling(rollingLevel(g));
        rendered(m, 1.0 / 60.0);
    }
    const double rolling = loudest(rendered(m, 0.1));
    CHECK(rolling > 0.001);
    CHECK(rolling < 0.05); // Far below any hit
    rendered(m, 0.8);      // The window is being dragged: no news from the game
    CHECK(loudest(rendered(m, 0.1)) == 0.0);
}

TEST_CASE("The sounds of a break run through the rack instead of all at once", "[audio]") {
    using namespace snooker::audio;
    std::vector<ImpactEvent> ev{{ImpactType::CueStrike, 0.0, 0, -1, 1.7, {0.0, 0.0, 0.8}},
                                {ImpactType::BallBall, 0.12, 0, 1, 1.5, {0.0, 0.0, -0.6}},
                                {ImpactType::BallBall, 0.12, 5, 6, 0.4, {0.0, 0.0, -0.86}},
                                {ImpactType::BallBall, 0.30, 5, 7, 0.4, {0.0, 0.0, -0.86}},
                                {ImpactType::BallCushion, 0.40, 5, 2, 0.001, {0.0, 0.0, -1.2}},
                                {ImpactType::BallPocketed, 0.50, 5, 2, 0.001, {0.0, 0.0, -1.2}}};
    CHECK(cuesFor(ev, 0, 0.0).cue[0].sfx == Sfx::CueStrike);
    const auto first = cuesFor(ev, 1, 0.0);
    REQUIRE(first.count == 2);
    CHECK(first.cue[0].sfx == Sfx::TableThump); // Only under a hard break
    CHECK(first.cue[1].delay == Approx(0.0));
    CHECK(cuesFor(ev, 2, 0.0).cue[0].delay == Approx(0.002)); // 26 cm further on
    CHECK(cuesFor(ev, 2, 0.0).count == 1);
    CHECK(cuesFor(ev, 3, 0.0).cue[0].delay == Approx(0.0)); // An ordinary later hit
    CHECK(cuesFor(ev, 4, 0.0).count == 0);                  // Too faint to hear
    CHECK(cuesFor(ev, 5, 0.0).count == 1);                  // A slow pot still drops
    CHECK(first.cue[1].echo > cuesFor(ev, 2, 0.0).cue[0].echo);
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

TEST_CASE("A window cannot be made too small for the menus", "[window]") {
    const app::WindowSize usual = app::smallestWindow(1920, 1080);
    CHECK(usual.w == 1024);
    CHECK(usual.h == 576);
    // The writing stops shrinking a little above that, by a tenth at most
    CHECK(ui::uiScale(static_cast<float>(usual.w), static_cast<float>(usual.h)) <= 1.13f * static_cast<float>(usual.h) / 900.0f);
    const app::WindowSize small = app::smallestWindow(800, 480); // Never larger than the monitor
    CHECK(small.w == 800);
    CHECK(small.h == 480);
    CHECK(app::smallestWindow(0, 0).w == 1024); // Unknown
}

TEST_CASE("Frame rate drops only while nobody is playing", "[window][pace]") {
    using app::Activity;
    using app::FpsCapMode;
    CHECK(app::activityOf(true, false, false, 60.0) == Activity::Playing); // Thinking about a shot is playing
    CHECK(app::activityOf(true, false, true, 0.5) == Activity::Menu);
    CHECK(app::activityOf(true, false, true, 5.0) == Activity::Resting);
    CHECK(app::activityOf(true, true, false, 0.5) == Activity::Menu);
    CHECK(app::activityOf(true, true, false, 60.0) == Activity::Resting); // The home screen holds still too
    CHECK(app::activityOf(false, false, false, 0.0) == Activity::Background);

    // In play: exactly what the player chose
    CHECK(app::frameRateLimit(FpsCapMode::Uncapped, Activity::Playing, 144) == 0);
    CHECK(app::frameRateLimit(FpsCapMode::VSync, Activity::Playing, 144) == 0);
    CHECK(app::frameRateLimit(FpsCapMode::Cap120, Activity::Playing, 60) == 120);
    // Otherwise less, whatever the cap
    for (const auto cap : {FpsCapMode::VSync, FpsCapMode::Cap60, FpsCapMode::Cap144, FpsCapMode::Uncapped}) {
        CHECK(app::frameRateLimit(cap, Activity::Menu, 144) == 60);
        CHECK(app::frameRateLimit(cap, Activity::Resting, 144) == 30);
        CHECK(app::frameRateLimit(cap, Activity::Background, 144) == 30);
    }
    // VSync at 60 Hz already holds 60: a second limit would only make frames uneven
    CHECK(app::frameRateLimit(FpsCapMode::VSync, Activity::Menu, 60) == 0);
    CHECK(app::frameRateLimit(FpsCapMode::VSync, Activity::Background, 60) == 30);
}

TEST_CASE("Low draws a smaller scene without edge smoothing; High is full size", "[settings]") {
    const auto low = app::presetFor(app::GraphicsQuality::Low);
    const auto high = app::presetFor(app::GraphicsQuality::High);
    CHECK(low.samples == 0);
    CHECK(high.samples == 4);
    const auto a = app::sceneSize(low, 1920, 1080), b = app::sceneSize(high, 1920, 1080);
    CHECK(a.width == 1440);
    CHECK(a.height == 810);
    CHECK(b.width == 1920);
    CHECK(b.height == 1080);
    CHECK(app::sceneSize(low, 1, 1).width == 1);
}

// ------------------------------------------------------------------ Toasts
TEST_CASE("Toasts fade in, expire and never stack duplicates", "[ui]") {
    ui::ToastQueue q;
    q.push("Foul: cue ball potted", ui::ToastKind::Foul, 2.0);
    REQUIRE(q.toasts().size() == 1);
    CHECK(ui::ToastQueue::alpha(q.toasts()[0]) == Approx(0.0));
    q.update(0.09);
    CHECK(ui::ToastQueue::alpha(q.toasts()[0]) == Approx(0.5));
    q.update(0.5);
    CHECK(ui::ToastQueue::alpha(q.toasts()[0]) == Approx(1.0));
    CHECK(ui::ToastQueue::slide(q.toasts()[0]) == Approx(1.0));
    q.push("Foul: cue ball potted", ui::ToastKind::Foul, 2.0); // refresh, not a copy
    CHECK(q.toasts().size() == 1);
    q.update(1.8);
    CHECK(ui::ToastQueue::alpha(q.toasts()[0]) < 1.0);
    q.update(1.0);
    CHECK(q.toasts().empty());
    for (int i = 0; i < 6; ++i) q.push("toast " + std::to_string(i));
    CHECK(q.toasts().size() == ui::ToastQueue::kMaxVisible);
    CHECK(q.toasts().back().text == "toast 5");
    q.push("");
    CHECK(q.toasts().size() == ui::ToastQueue::kMaxVisible);
}

TEST_CASE("On a very slow computer one press still moves a menu once", "[ui]") {
    CHECK(ui::menuFrameTime(1.0f / 144.0f) == Approx(1.0f / 144.0f));
    CHECK(ui::menuFrameTime(1.0f / 20.0f) == Approx(1.0f / 20.0f));
    // Two frames of a press together stay under the 0.198 s after which a held button repeats
    for (const float slow : {0.12f, 0.22f, 0.249f, 0.3f, 5.0f}) CHECK(2.0f * ui::menuFrameTime(slow) < 0.198f);
    // The menu library needs a time above zero
    for (const float none : {0.0f, -1.0f}) CHECK(ui::menuFrameTime(none) == Approx(1.0f / 60.0f));
}

TEST_CASE("Home screen: columns, options and PLAY fit at common sizes", "[ui]") {
    struct Size {
        float w, h;
    };
    for (const Size sz : {Size{1024, 768}, Size{1280, 720}, Size{1366, 768}, Size{1600, 900}, Size{1920, 1080},
                          Size{2560, 1080}, Size{2560, 1440}, Size{3840, 2160}}) {
        CAPTURE(sz.w, sz.h);
        const float s = ui::uiScale(sz.w, sz.h);
        for (std::size_t chosen = 0; chosen < 3; ++chosen) {
            std::array<float, 3> grow{1.0f, 1.0f, 1.0f};
            grow[chosen] = ui::kColumnWide;
            const ui::HomeLayout l = ui::homeLayout(sz.w, sz.h, s, grow, ui::kHomeOptions, static_cast<int>(chosen));
            float x = 0.0f;
            for (std::size_t i = 0; i < 3; ++i) { // Edge to edge, no gaps
                CHECK(l.columns[i].x == Approx(x).margin(0.01));
                CHECK(l.columns[i].bottom() == Approx(l.bar.y));
                CHECK(l.columns[i].w >= 200.0f * s);
                if (i != chosen) CHECK(l.columns[i].w < l.columns[chosen].w);
                x += l.columns[i].w;
            }
            CHECK(x == Approx(sz.w).margin(0.1));
            CHECK(l.bar.bottom() == Approx(sz.h));
            // The name and blurb sit under the big ball
            CHECK(l.ball - 60.0f * s <= l.bar.y - 212.0f * s);
            for (std::size_t i = 0; i < l.tiles.size(); ++i) {
                CHECK(l.tiles[i].w >= 150.0f * s);
                CHECK(l.tiles[i].h >= 56.0f * s); // Comfortably clickable
                CHECK(l.tiles[i].y >= l.bar.y);
                CHECK(l.tiles[i].bottom() <= sz.h);
                CHECK(l.tiles[i].right() < (i + 1 < l.tiles.size() ? l.tiles[i + 1].x : l.play.x));
            }
            CHECK(l.tiles.back().right() < l.training.x);
            CHECK(l.training.w >= 150.0f * s);
            CHECK(l.training.right() < l.career.x);
            { // The card stands in the chosen column, clear of its title
                CHECK(l.offer.x >= l.columns[chosen].x + 300.0f * s);
                CHECK(l.offer.right() < l.columns[chosen].right());
                CHECK(l.offer.bottom() < l.bar.y);
                CHECK(l.offerStart.right() < l.offerSkip.x);
                CHECK(l.offerSkip.right() < l.offer.right());
                CHECK(l.offerSkip.bottom() < l.offer.bottom());
            }
            CHECK(l.career.right() < l.online.x);
            CHECK(l.online.right() < l.play.x);
            CHECK(l.online.w >= 150.0f * s);
            CHECK(l.career.w >= 150.0f * s);
            CHECK(l.play.right() < sz.w);
            CHECK(l.play.bottom() <= sz.h);
        }
    }
    CHECK(ui::uiScale(1600, 900) == Approx(1.0f));
    CHECK(ui::uiScale(900, 1600) < 1.0f); // A tall window is limited by its width
    CHECK(std::string(rulesetDisplayName(GameRulesetType::Heyball)) == "Chinese 8-Ball"); // The column's title
    CHECK(std::string(ui::modeBlurb(GameRulesetType::Heyball)).find("call the 8") != std::string::npos);
    CHECK(std::string(ui::modeBlurb(GameRulesetType::NineBall)) != ui::modeBlurb(GameRulesetType::Snooker));
}

TEST_CASE("Home screen: every option can be reached by clicking through its tile", "[ui]") {
    ui::StartChoice c{};
    const auto walk = [&](int tile) {
        std::vector<std::string> seen;
        const int n = ui::homeOption(c, tile).count;
        for (int i = 0; i < n; ++i) {
            CHECK(ui::homeOption(c, tile).index == i);
            seen.push_back(ui::homeOption(c, tile).value);
            ui::stepHomeOption(c, tile, 1);
        }
        return seen;
    };
    using V = std::vector<std::string>;
    CHECK(walk(0) == V{"2 players", "Easy AI", "Medium AI", "Pro AI", "Ranked", "Practice"});
    CHECK(c.play == PlayMode::Local2Player); // Wrapped round
    c.bestOf = 1;
    CHECK(walk(1) == V{"1 frame", "Best of 3", "Best of 5", "Best of 9"});
    c.pockets = PocketSize::Pro;
    CHECK(walk(2) == V{"Pro", "Club", "Standard"});
    CHECK(walk(3) == V{"Off", "45 s"});

    // Backwards wraps too, and the choice behind the words is right
    ui::stepHomeOption(c, 0, -1);
    CHECK(c.play == PlayMode::FreePractice);
    ui::stepHomeOption(c, 0, -1);
    CHECK((c.play == PlayMode::VsAI && c.ranked));
    CHECK(ui::homeOption(c, 0).label == "Against the computer"); // Said where it is chosen
    ui::stepHomeOption(c, 0, -1);
    CHECK((c.play == PlayMode::VsAI && !c.ranked));
    CHECK(c.ai == AIDifficulty::Pro);
    c.pockets = PocketSize::Standard;
    CHECK(ui::homeOption(c, 2).label == "Pockets");

    // Practice has no match length or clock: the tiles say so and do nothing
    c.play = PlayMode::FreePractice;
    c.bestOf = 5;
    CHECK_FALSE(ui::homeOption(c, 1).enabled);
    CHECK_FALSE(ui::homeOption(c, 3).enabled);
    ui::stepHomeOption(c, 1, 1);
    ui::stepHomeOption(c, 3, 1);
    CHECK(c.bestOf == 5);
    CHECK_FALSE(c.shotClock);

    // Snooker has one table, the full-size one, and no clock
    ui::stepHomeMode(c, -1);
    CHECK(c.mode == GameRulesetType::Snooker);
    CHECK(ui::matchConfig(c, 1).tableSize == TableSizeOption::WPBSA_12ft);
    for (const PlayMode play : {PlayMode::Local2Player, PlayMode::VsAI, PlayMode::FreePractice}) {
        ui::StartChoice other = c;
        other.play = play;
        other.shotClock = true; // Chosen for another game
        const ui::HomeOption clock = ui::homeOption(other, 3);
        CHECK(clock.label == "Shot clock");
        CHECK(clock.value == "Off");
        CHECK_FALSE(clock.enabled);
        ui::stepHomeOption(other, 3, 1);
        CHECK(other.shotClock);
        CHECK(ui::matchConfig(other, 1).tableSize == TableSizeOption::WPBSA_12ft);
        CHECK_FALSE(ui::matchConfig(other, 1).shotClockEnabled);
    }
    CHECK(ui::homeOption(c, 2).label == "Pockets"); // The pool sizes do not apply
    ui::stepHomeMode(c, 1);
    CHECK(c.mode == GameRulesetType::Heyball);

    c.play = PlayMode::Local2Player;
    c.bestOf = 7; // From the command line: shown as it is, and a click still moves on
    CHECK(ui::homeOption(c, 1).value == "Best of 7");
    ui::stepHomeOption(c, 1, 1);
    CHECK(c.bestOf == 1);
}

TEST_CASE("Home screen: 9-Ball adds a Rules tile, and Chinese rules play to a score", "[ui][chinese9]") {
    ui::StartChoice c{};
    c.chineseNine = true; // Remembered from last time: only 9-Ball listens
    CHECK(ui::playedMode(c) == GameRulesetType::Heyball);
    c.mode = GameRulesetType::Snooker;
    CHECK(ui::playedMode(c) == GameRulesetType::Snooker);
    CHECK(ui::homeTiles(c) == std::vector<int>{0, 1, 2, 3});
    CHECK(ui::homeOption(c, 1).value == "Best of 3");
    c.mode = GameRulesetType::NineBall;
    CHECK(ui::playedMode(c) == GameRulesetType::ChineseNineBall);
    CHECK(ui::homeTiles(c) == std::vector<int>{ui::kRulesTile, 0, 1, 2, 3});
    CHECK(ui::homeOption(c, ui::kRulesTile).value == "Chinese");
    c.target = 20;
    std::vector<std::string> seen;
    for (int i = 0; i < 4; ++i) {
        CHECK(ui::homeOption(c, 1).index == i);
        seen.push_back(ui::homeOption(c, 1).value);
        ui::stepHomeOption(c, 1, 1);
    }
    CHECK(seen == std::vector<std::string>{"First to 20", "First to 30", "First to 50", "First to 100"});
    CHECK(c.target == 20);
    CHECK(c.bestOf == 3); // Its own setting is left alone
    ui::stepHomeOption(c, ui::kRulesTile, 1);
    CHECK(ui::homeOption(c, ui::kRulesTile).value == "American");
    CHECK(ui::playedMode(c) == GameRulesetType::NineBall);
    CHECK(ui::homeOption(c, 1).value == "Best of 3");
    CHECK(std::string(ui::modeBlurb(GameRulesetType::ChineseNineBall)) != ui::modeBlurb(GameRulesetType::NineBall));
    c.chineseNine = true;
    c.play = PlayMode::FreePractice;
    CHECK_FALSE(ui::homeOption(c, 1).enabled);

    // Five tiles still fit beside Training, Career, Online and Play
    for (const auto& [w, h] : {std::pair{1024.0f, 768.0f}, {1280.0f, 720.0f}, {1600.0f, 900.0f}, {1920.0f, 1080.0f}, {3840.0f, 2160.0f}}) {
        CAPTURE(w, h);
        const float s = ui::uiScale(w, h);
        const ui::HomeLayout l = ui::homeLayout(w, h, s, {1.0f, ui::kColumnWide, 1.0f}, 5);
        REQUIRE(l.tiles.size() == 5);
        for (std::size_t i = 0; i < 5; ++i) {
            CHECK(l.tiles[i].w >= 120.0f * s);
            CHECK(l.tiles[i].right() < (i < 4 ? l.tiles[i + 1].x : l.training.x));
        }
    }
}

TEST_CASE("Home screen: 8-Ball is Chinese unless the American rules are picked", "[ui][american8]") {
    ui::StartChoice c{};
    CHECK(ui::homeTiles(c) == std::vector<int>{ui::kRulesTile, 0, 1, 2, 3});
    CHECK(ui::homeOption(c, ui::kRulesTile).value == "Chinese");
    CHECK(ui::playedMode(c) == GameRulesetType::Heyball);
    ui::stepHomeOption(c, ui::kRulesTile, 1);
    CHECK(ui::homeOption(c, ui::kRulesTile).value == "American");
    CHECK(ui::playedMode(c) == GameRulesetType::AmericanEightBall);
    CHECK_FALSE(c.chineseNine); // The two games keep their own answer
    CHECK(ui::matchConfig(c, 1).ruleset == GameRulesetType::AmericanEightBall);
    CHECK(ui::homeOption(c, 1).value == "Best of 3");
    c.mode = GameRulesetType::NineBall;
    CHECK(ui::playedMode(c) == GameRulesetType::NineBall);
    c.mode = GameRulesetType::Heyball;
    c.play = PlayMode::VsAI, c.ranked = true;
    CHECK(ui::matchConfig(c, 1).ruleset == GameRulesetType::AmericanEightBall);
    ui::stepHomeOption(c, ui::kRulesTile, 1);
    CHECK(ui::playedMode(c) == GameRulesetType::Heyball);
    CHECK(std::string(ui::modeBlurb(GameRulesetType::AmericanEightBall)) != ui::modeBlurb(GameRulesetType::Heyball));
    CHECK(ui::shortBreakReason(3) == "Only 3 of the 4 balls needed reached a cushion.");
    CHECK(ui::shortBreakReason(0) == "No ball reached a cushion, and 4 are needed.");
}

TEST_CASE("Match HUD: Chinese 9-ball words", "[ui][chinese9]") {
    CHECK(ui::matchHeader(GameRulesetType::ChineseNineBall, PlayMode::VsAI, 3, BallOn{BallOnKind::Lowest, 3}, 30) ==
          "Chinese 9-Ball  ·  First to 30  ·  On the 3");
    CHECK(ui::matchHeader(GameRulesetType::ChineseNineBall, PlayMode::FreePractice, 1, BallOn{BallOnKind::Break}) ==
          "Chinese 9-Ball  ·  Practice  ·  Break");
    CHECK(ui::pillScore(GameRulesetType::ChineseNineBall, PlayMode::VsAI, 17, 2) == 17);
    CHECK(ui::foulCountTag(0).empty());
    CHECK(ui::foulCountTag(2) == "2 OF 3 FOULS");
    CHECK(std::string(ui::rackResultText(RackResult::BigGold).hanzi) == "大金");
    CHECK(std::string(ui::rackResultText(RackResult::SmallGold).hanzi) == "小金");
    CHECK(std::string(ui::rackResultText(RackResult::Win).hanzi) == "普胜");
    CHECK(ui::rackResultText(RackResult::ThreeFouls).hanzi == nullptr);
    CHECK(std::string(ui::rackResultText(RackResult::Conceded).name) == "Conceded");
    CHECK(ui::breakChoiceLabel(BreakChoice::Play, "Player 1") == "I play on");
    CHECK(ui::breakChoiceLabel(BreakChoice::MakeBreakerPlay, "Player 1") == "Player 1 plays on");
    CHECK(ui::breakChoiceLabel(BreakChoice::Rebreak, "Player 1") == "I break again");
    CHECK(ui::breakChoiceLabel(BreakChoice::MakeBreakerRebreak, "Player 1") == "Player 1 breaks again");
    CHECK(ui::weakBreakReason(2) == "Only 2 of the 3 needed.");
    CHECK(ui::weakBreakReason(0) == "None of the 3 needed.");
    CHECK(ui::foulPointsText(1, "Player 2") == "1 point to Player 2");
    CHECK(ui::foulPointsText(2, "You") == "2 points to you");
}

TEST_CASE("Match HUD: the score bar is centred and clear of the menu button", "[ui]") {
    for (const auto& [w, h] : {std::pair{1024.0f, 768.0f}, {1280.0f, 720.0f}, {1600.0f, 900.0f}, {2560.0f, 1080.0f},
                               {3840.0f, 2160.0f}}) {
        CAPTURE(w, h);
        const float s = ui::uiScale(w, h);
        for (const bool disc : {false, true}) {
            const auto l = ui::scoreBarLayout(w, s, 2, disc);
            CHECK(l.pill[0].x + l.pill[1].right() == Approx(w).margin(0.01)); // Mirrored about the middle
            CHECK(l.pill[1].right() <= w - 110.0f * s);
            CHECK(l.pill[0].right() < l.discX - l.discR);
            CHECK(l.pill[1].x > l.discX + l.discR);
            CHECK(l.bottom > l.pill[0].bottom());
            // A full tray, the score and a readable name fit in one pill
            const float tray = 7.0f * ui::trayBallDiameter(7, s) + 6.0f * 4.0f * s;
            CHECK(l.pill[0].w - tray - 120.0f * s >= 90.0f * s);
        }
        const auto one = ui::scoreBarLayout(w, s, 1, true);
        CHECK(one.pill[0].x + one.pill[0].w * 0.5f == Approx(w * 0.5f));
        CHECK(one.discR == 0.0f);
    }

    // Pool shows frames won, snooker its points, practice the balls potted
    CHECK(ui::pillScore(GameRulesetType::Heyball, PlayMode::VsAI, 4, 1) == 1);
    CHECK(ui::pillScore(GameRulesetType::Snooker, PlayMode::VsAI, 47, 1) == 47);
    CHECK(ui::pillScore(GameRulesetType::NineBall, PlayMode::FreePractice, 4, 0) == 4);

}

TEST_CASE("Match HUD: match line, frame pips and the stroke hint", "[ui]") {
    using namespace snooker::ui;
    CHECK(matchHeader(GameRulesetType::Heyball, PlayMode::Local2Player, 3, BallOn{BallOnKind::OpenTable}) ==
          "Chinese 8-Ball  ·  Best of 3  ·  Open table");
    CHECK(matchHeader(GameRulesetType::Heyball, PlayMode::VsAI, 3, BallOn{BallOnKind::Break}) == "Chinese 8-Ball  ·  Best of 3  ·  Break");
    CHECK(matchHeader(GameRulesetType::Heyball, PlayMode::Local2Player, 1, BallOn{BallOnKind::Solids}) ==
          "Chinese 8-Ball  ·  Single frame  ·  On solids");
    CHECK(matchHeader(GameRulesetType::NineBall, PlayMode::Local2Player, 5, BallOn{BallOnKind::Lowest, 3}) ==
          "9-Ball  ·  Best of 5  ·  On the 3");
    CHECK(matchHeader(GameRulesetType::Snooker, PlayMode::FreePractice, 3, BallOn{BallOnKind::Colour, static_cast<int>(BallColor::Red)}) == "Snooker  ·  Practice  ·  On red");
    CHECK(matchHeader(GameRulesetType::Snooker, PlayMode::VsAI, 3, BallOn{BallOnKind::FreeBall}) == "Snooker  ·  Best of 3  ·  Free ball");
    CHECK(matchHeader(GameRulesetType::NineBall, PlayMode::Local2Player, 3, BallOn{}) == "9-Ball  ·  Best of 3");
    CHECK(snookerLine(12, 135) == "Break 12  ·  135 remaining");

    // Pips: frames needed to win, filled by frames won
    CHECK(framePips(PlayMode::Local2Player, 3, 1).total == 2);
    CHECK(framePips(PlayMode::Local2Player, 3, 1).filled == 1);
    CHECK(framePips(PlayMode::Local2Player, 7, 9).filled == 4); // Clamped
    CHECK(framePips(PlayMode::Local2Player, 1, 0).total == 0);  // Single frame: none
    CHECK(framePips(PlayMode::FreePractice, 5, 0).total == 0);

    CHECK(strokeHint(false, true) == "Hold the left button, pull back, release  ·  Alt: cursor  ·  H: controls");
    CHECK(strokeHint(true, false) == "Hold the left button, pull back, push through  ·  H: controls");

    // The cue's angle, only while there is a shot to play: not over rolling balls or on the opponent's turn
    CHECK(cueRaisedText(true, 5.4, 5.4) == "Cue raised 5.4° (min 5.4°)");
    CHECK(cueRaisedText(true, 30.0, 0.0) == "Cue raised 30.0°");
    CHECK(cueRaisedText(true, 0.2, 0.0).empty());
    CHECK(cueRaisedText(false, 5.4, 5.4).empty());
    CHECK(cueRaisedText(false, 30.0, 0.0).empty());

    CHECK(powerBand(0.30) == 0);
    CHECK(powerBand(0.60) == 1);
    CHECK(powerBand(0.90) == 2);
}

TEST_CASE("Match HUD: the hint fades after the first shots, banners after a few seconds", "[ui]") {
    using namespace snooker::ui;
    HintFader hint;
    for (int shots = 0; shots < HintFader::kShots; ++shots) {
        hint.update(shots, 5.0);
        CHECK(hint.alpha() == 1.0f); // However long the player takes
    }
    hint.update(HintFader::kShots, HintFader::kFade * 0.5);
    CHECK(hint.alpha() == Approx(0.5f));
    hint.update(HintFader::kShots, HintFader::kFade);
    CHECK_FALSE(hint.visible());

    BannerFader b;
    CHECK(b.alpha() == 0.0f); // Nothing to show
    b.update("Player 1 to break", true, 0.0);
    CHECK(b.alpha() == 1.0f);
    b.update("Player 1 to break", true, BannerFader::kHold - 0.1);
    CHECK(b.alpha() == 1.0f);
    b.update("Player 1 to break", true, 0.1 + BannerFader::kFade * 0.5);
    CHECK(b.alpha() == Approx(0.5f).margin(1e-6));
    b.update("Player 1 to break", true, BannerFader::kFade);
    CHECK(b.alpha() == 0.0f);
    // A new banner raised mid-shot keeps its full time until it can be seen
    b.update("Foul - Player 2 to shoot", false, 10.0);
    CHECK(b.text() == "Foul - Player 2 to shoot");
    CHECK(b.alpha() == 1.0f);
    b.update("Foul - Player 2 to shoot", true, BannerFader::kHold);
    CHECK(b.alpha() == 1.0f);
    b.update("Foul - Player 2 to shoot", true, BannerFader::kFade + 0.01);
    CHECK(b.alpha() == 0.0f);
}

TEST_CASE("Opening aim finds a ball the cue ball can reach first", "[aim]") {
    using snooker::input::firstContact;
    using snooker::input::openingAimPoint;
    auto dirTo = [](const TableState& t, Vec2 p) {
        const Vec3& c = t.balls[kCueBallId].pos;
        const double l = std::hypot(p.x - c.x, p.z - c.z);
        return Vec2{(p.x - c.x) / l, (p.z - c.z) / l};
    };
    {   // Heyball: straight at the apex ball on the foot spot
        const TableGeometry g(TableSpec::joyQ8Heyball());
        TableState t = g.createHeyballRack(7);
        t.balls[kCueBallId].pos = {0.12, g.spec().ballRadius, g.spec().headStringZ + 0.2};
        t.balls[kCueBallId].inTable = true;
        t.balls[kCueBallId].pocketed = false;
        const Vec2 spot{0.0, g.spec().footSpotZ};
        const auto aim = openingAimPoint(t, g.spec().ballRadius, spot, false);
        REQUIRE(aim.has_value());
        CHECK(std::hypot(aim->x - spot.x, aim->z - spot.z) < 1e-9);
        const int hit = firstContact(t, g.spec().ballRadius, dirTo(t, *aim));
        REQUIRE(hit > 0);
        CHECK(std::hypot(t.balls[static_cast<std::size_t>(hit)].pos.x - spot.x,
                         t.balls[static_cast<std::size_t>(hit)].pos.z - spot.z) < 1e-3);
    }
    for (const TableSpec& spec : {TableSpec::joyQ8Snooker(), TableSpec::wpbsa12ftSnooker()}) {
        // Break-off from the D: pink and blue cover the pack, so this is a cut on a red
        const TableGeometry g(spec);
        TableState t = g.createSnookerRack();
        const Vec2 cue = g.findValidCueBallSpot(false, true, t);
        t.balls[kCueBallId].pos = {cue.x, spec.ballRadius, cue.z};
        t.balls[kCueBallId].inTable = true;
        t.balls[kCueBallId].pocketed = false;
        const Vec2 pink = g.spotForColor(BallColor::Pink);
        CHECK(t.balls[static_cast<std::size_t>(firstContact(t, spec.ballRadius, dirTo(t, pink)))].color != BallColor::Red);
        const auto aim = openingAimPoint(t, spec.ballRadius, pink, true);
        REQUIRE(aim.has_value());
        const int hit = firstContact(t, spec.ballRadius, dirTo(t, *aim));
        REQUIRE(hit > 0);
        CHECK(t.balls[static_cast<std::size_t>(hit)].color == BallColor::Red);
    }
    TableState empty;
    CHECK_FALSE(openingAimPoint(empty, 0.028, {0.0, 0.0}, false).has_value());
}

TEST_CASE("A turn starts facing a ball that may be hit", "[aim]") {
    using snooker::input::facingAim;
    const TableGeometry g(TableSpec::joyQ8Heyball());
    const double R = g.spec().ballRadius;
    TableState t = g.createHeyballRack(7);
    for (BallState& b : t.balls) b.pocketed = b.id != kCueBallId;
    const auto put = [&](int id, double x, double z) {
        BallState& b = t.balls[static_cast<std::size_t>(id)];
        b.pos = {x, R, z};
        b.inTable = true;
        b.pocketed = false;
    };
    const auto isAt = [&](const std::optional<Vec2>& p, int id) {
        REQUIRE(p);
        CHECK(p->x == t.balls[static_cast<std::size_t>(id)].pos.x);
        CHECK(p->z == t.balls[static_cast<std::size_t>(id)].pos.z);
    };
    constexpr double kPi = 3.14159265358979;
    put(kCueBallId, 0.0, 0.0);
    put(1, 0.0, 0.8);   // Behind a player who looks up the table (yaw 0, towards -z)
    put(2, 0.1, -0.8);  // Nearly straight ahead
    put(3, 0.5, 0.0);   // To the right
    isAt(facingAim(t, R, {1}, 0.0), 1); // The only one allowed, wherever it is
    isAt(facingAim(t, R, {1, 2, 3}, 0.0), 2);
    isAt(facingAim(t, R, {1, 3}, 0.0), 3);
    isAt(facingAim(t, R, {1, 2, 3}, kPi), 1); // Looking the other way
    put(4, 0.05, -0.4); // In front of the 2
    isAt(facingAim(t, R, {1, 2, 3}, 0.0), 3);
    isAt(facingAim(t, R, {2}, 0.0), 2); // Snookered: at least it is in view
    t.balls[1].pocketed = true;
    CHECK_FALSE(facingAim(t, R, {1}, 0.0));
    CHECK_FALSE(facingAim(t, R, {}, 0.0));
    CHECK_FALSE(facingAim({}, R, {1}, 0.0));
}

TEST_CASE("Messages stay clear of the lesson card", "[ui]") {
    using snooker::ui::centreClearOf;
    CHECK(centreClearOf(0.0f, 1600.0f, 300.0f) == 800.0f);
    CHECK(centreClearOf(500.0f, 1600.0f, 300.0f) == 800.0f);  // Fits in the middle
    CHECK(centreClearOf(450.0f, 960.0f, 200.0f) == 550.0f);   // Small window: beside it
}

TEST_CASE("Command line follows the E2E / preview contract", "[cli]") {
    using snooker::app::LaunchOptions;
    using snooker::app::parseLaunchOptions;
    auto parse = [](std::vector<std::string> args, LaunchOptions& o) {
        args.insert(args.begin(), "3d-pool");
        std::vector<char*> argv;
        for (auto& a : args) argv.push_back(a.data());
        return parseLaunchOptions(static_cast<int>(argv.size()), argv.data(), o);
    };
    {
        LaunchOptions o;
        CHECK(parse({}, o).empty());
        CHECK(o.mode == "8ball");
        CHECK(o.width == 1280);
        CHECK(o.height == 760);
        CHECK_FALSE(o.noMenu);
    }
    {
        LaunchOptions o;
        CHECK(parse({"--nomenu", "--no-audio", "--e2e-suite", "--width", "1440", "--height", "900", "--telemetry-out",
                     "t.json"},
                    o)
                  .empty());
        CHECK(o.noMenu);
        CHECK(o.noAudio);
        CHECK(o.e2eSuite);
        CHECK(o.width == 1440);
        CHECK(o.height == 900);
        CHECK(o.telemetryOut == "t.json");
    }
    {
        LaunchOptions o;
        CHECK(parse({"--mode", "9-Ball", "--play", "ai", "--ai", "pro", "--quality", "ultra",
                     "--view", "side_elevated", "--screenshot", "out.png", "--overlay", "pause", "--cue", "jade:jump", "--e2e-stages", "cues,online"},
                    o)
                  .empty());
        CHECK(o.mode == "9ball");
        CHECK(o.cue == "jade:jump");
        CHECK(o.e2eStages == "cues,online");
        CHECK(o.play == "ai");
        CHECK(o.ai == "pro");
        CHECK(o.quality == "ultra");
        CHECK(o.view == "side_elevated");
        CHECK(o.screenshot == "out.png");
        CHECK(o.overlay == "pause");
    }
    {
        LaunchOptions o;
        CHECK_FALSE(o.modeGiven);
        CHECK(parse({"--mode", "8ball-us"}, o).empty());
        CHECK((o.mode == "8ball-us" && o.modeGiven));
        CHECK(parse({"--mode", "9ball-cn"}, o).empty());
        CHECK(o.mode == "9ball-cn");
        CHECK(o.lang.empty()); // Settings file, then the system
        CHECK(parse({"--lang", "ZH"}, o).empty());
        CHECK(o.lang == "zh");
        CHECK_FALSE(parse({"--lang", "fr"}, o).empty());
        CHECK_FALSE(parse({"--lang"}, o).empty());
        CHECK(o.pad.empty()); // Whatever is plugged in
        CHECK(parse({"--pad", "Shapes"}, o).empty());
        CHECK(o.pad == "shapes");
        CHECK_FALSE(parse({"--pad", "wheel"}, o).empty());
    }
    {
        LaunchOptions o;
        CHECK(parse({"--overlay", "perf", "--view", "side_pocket"}, o).empty());
        CHECK(o.view == "side_pocket");
        CHECK(o.overlay == "perf");
        CHECK(o.tableStyle.empty()); // The red tournament table unless asked
    }
    {
        LaunchOptions o;
        CHECK(parse({"--table-style", "XFrame"}, o).empty());
        CHECK(o.tableStyle == "xframe");
    }
    {
        LaunchOptions o;
        CHECK(o.pockets.empty()); // Settings file decides
        CHECK(parse({"--pockets", "PRO"}, o).empty());
        CHECK(o.pockets == "pro");
        CHECK(parse({"--pockets", "standard"}, o).empty());
        CHECK(o.pockets == "standard");
    }
    for (const char* spelling : {"8ball", "8-Ball", "heyball"}) { // The old name still works in scripts
        LaunchOptions o;
        o.mode = "snooker";
        CHECK(parse({"--mode", spelling}, o).empty());
        CHECK(o.mode == "8ball");
    }
    {
        LaunchOptions o;
        CHECK(o.seed == 0); // A new match every time
        CHECK(o.settingsPath.empty());
        CHECK(parse({"--seed", "1234"}, o).empty());
        CHECK(o.seed == 1234);
    }
    LaunchOptions bad;
    for (const char* v : {"0", "-3", "abc", "12x"}) CHECK_FALSE(parse({"--seed", v}, bad).empty());
    CHECK_FALSE(parse({"--seed"}, bad).empty());
    CHECK_FALSE(parse({"--table", "9ft"}, bad).empty()); // Each game has its one table
    CHECK_FALSE(parse({"--table-style", "joy"}, bad).empty());
    CHECK_FALSE(parse({"--pockets", "huge"}, bad).empty());
    CHECK_FALSE(parse({"--pockets"}, bad).empty());
    CHECK_FALSE(parse({"--table-style", "duya"}, bad).empty());
    CHECK_FALSE(parse({"--table-style"}, bad).empty());
    CHECK_FALSE(parse({"--overlay", "debug"}, bad).empty());
    CHECK_FALSE(parse({"--mode", "carom"}, bad).empty());
    CHECK_FALSE(parse({"--width"}, bad).empty());
    CHECK_FALSE(parse({"--width", "12px"}, bad).empty());
    CHECK_FALSE(parse({"--height", "20"}, bad).empty());
    CHECK_FALSE(parse({"--quality", "insane"}, bad).empty());
    CHECK_FALSE(parse({"--frobnicate"}, bad).empty());
    CHECK(parse({"--help"}, bad) == "help");
}

TEST_CASE("Alt hands the mouse to the spin dial and leaves the aim alone", "[cursor]") {
    using snooker::input::CursorContext;
    using snooker::input::CursorPolicy;
    using snooker::input::PointerMove;
    CursorContext aim{};
    aim.playing = aim.canAim = aim.dial = true;
    CursorContext alt = aim;
    alt.freeHeld = true;
    for (const bool lookView : {true, false}) { // Cue Aim, where the cursor is locked, and Top-Down, where it points at the table
        CAPTURE(lookView);
        aim.mouseLookView = alt.mouseLookView = lookView;
        CursorPolicy p;
        CHECK(p.update(aim).pointer == PointerMove::None);
        CHECK_FALSE(p.pointing()); // The mouse aims

        auto d = p.update(alt);
        CHECK(p.pointing());
        CHECK_FALSE(d.locked);
        CHECK(d.pointer == PointerMove::ToDial);
        CHECK(d.suppressDelta);
        d = p.update(alt);
        CHECK(p.pointing());
        CHECK(d.pointer == PointerMove::None); // Once: from there on the player moves it

        // Alt let go in the middle of a drag: the dial keeps the mouse until the button is up
        CursorContext drag = aim;
        drag.buttonDown = true;
        d = p.update(drag);
        CHECK(p.pointing());
        CHECK_FALSE(d.locked);

        d = p.update(aim);
        CHECK_FALSE(p.pointing());
        CHECK(d.locked == lookView);
        CHECK(d.suppressDelta); // The way back does not turn the aim
        CHECK(d.pointer == (lookView ? PointerMove::None : PointerMove::Back));
        // A button alone never takes the mouse from the aim
        p.update(drag);
        CHECK_FALSE(p.pointing());
    }

    aim.mouseLookView = alt.mouseLookView = true;
    { // Alt in the middle of a stroke changes nothing
        CursorPolicy p;
        aim.strokeArmed = alt.strokeArmed = true;
        p.update(aim);
        const auto d = p.update(alt);
        CHECK_FALSE(p.pointing());
        CHECK(d.locked);
        CHECK(d.pointer == PointerMove::None);
        aim.strokeArmed = alt.strokeArmed = false;
    }
    { // No dial to set (the opponent's turn): the cursor stays where it is
        CursorPolicy p;
        alt.canAim = alt.dial = false;
        CHECK(p.update(alt).pointer == PointerMove::None);
        alt.canAim = alt.dial = true;
    }
    for (const bool left : {true, false}) { // The menu opened, or Alt+Tab to another window: the cursor is not pulled back
        CursorPolicy p;
        aim.mouseLookView = alt.mouseLookView = false;
        p.update(aim);
        p.update(alt);
        CursorContext gone = aim;
        if (left) gone.focused = false;
        else gone.overlayOpen = true;
        CHECK(p.update(gone).pointer == PointerMove::None);
        CHECK_FALSE(p.pointing());
    }
}

TEST_CASE("The spin dial's middle is on the screen, in the corner", "[cursor][ui]") {
    for (const auto& [w, h] : {std::pair{1280.0f, 720.0f}, {1024.0f, 768.0f}, {3840.0f, 2160.0f}}) {
        const auto [x, y] = ui::dialCentre(w, h);
        const float edge = (ui::kGaugeEdge + ui::kGaugeSize * 0.5f) * ui::uiScale(w, h);
        CHECK(w - x == Approx(edge));
        CHECK(h - y == Approx(edge));
    }
}

TEST_CASE("Cursor locks for mouse-look aiming and frees for pointing", "[cursor]") {
    using snooker::input::CursorContext;
    using snooker::input::CursorPolicy;
    CursorContext aim{};
    aim.playing = true;
    aim.mouseLookView = true;
    aim.canAim = true;
    CHECK(CursorPolicy::wantsLock(aim)); // Cue Aim: unlimited turning, no screen edge

    auto with = [&](auto edit) {
        CursorContext c = aim;
        edit(c);
        return CursorPolicy::wantsLock(c);
    };
    CHECK_FALSE(with([](CursorContext& c) { c.freeHeld = true; }));     // Alt: use the HUD
    CHECK_FALSE(with([](CursorContext& c) { c.overlayOpen = true; }));  // Pause / dialogs
    CHECK_FALSE(with([](CursorContext& c) { c.focused = false; }));     // Alt-tab
    CHECK_FALSE(with([](CursorContext& c) { c.playing = false; }));     // Start menu
    CHECK_FALSE(with([](CursorContext& c) { c.automated = true; }));    // E2E / screenshots
    CHECK_FALSE(with([](CursorContext& c) { c.mouseLookView = false; })); // Orbit / Top-Down point-aim
    CHECK_FALSE(with([](CursorContext& c) { c.canAim = false; }));      // Shot running / AI turn
    CHECK(with([](CursorContext& c) {
        c.canAim = false;
        c.mouseLookView = false;
        c.placing = true;
    })); // Ball in hand moves by relative motion in every view: no screen edge
    CHECK_FALSE(with([](CursorContext& c) {
        c.canAim = false;
        c.placing = true;
        c.freeHeld = true;
    })); // Alt still frees the cursor for the HUD
    // Mid-stroke the lock holds even if Alt is pressed
    CHECK(with([](CursorContext& c) {
        c.strokeArmed = true;
        c.freeHeld = true;
    }));
    // A camera drag locks in any view, but not over a menu
    CHECK(with([](CursorContext& c) {
        c.mouseLookView = false;
        c.canAim = false;
        c.cameraDrag = true;
    }));
    CHECK_FALSE(with([](CursorContext& c) {
        c.cameraDrag = true;
        c.overlayOpen = true;
    }));

    // Flips are reported once and motion is ignored while the cursor re-centres
    CursorPolicy p;
    auto d = p.update(aim);
    CHECK(d.locked);
    CHECK(d.changed);
    CHECK(d.suppressDelta);
    d = p.update(aim);
    CHECK_FALSE(d.changed);
    CHECK(d.suppressDelta);
    d = p.update(aim);
    CHECK_FALSE(d.suppressDelta);
    CursorContext paused = aim;
    paused.overlayOpen = true;
    d = p.update(paused);
    CHECK_FALSE(d.locked);
    CHECK(d.changed);
}

TEST_CASE("Perf stats average a rolling window and name the bottleneck", "[perf]") {
    using namespace snooker::app;
    PerfStats ps;
    CHECK(ps.summary().samples == 0);
    CHECK(classify(ps.summary(), true) == Bottleneck::None);

    // GPU-bound: 25 ms frames, 20 ms of it on the GPU scene.
    for (int i = 0; i < 10; ++i) ps.add({25.0, 0.5, 1.5, 1.0, 22.0, 20.0});
    PerfSummary s = ps.summary();
    CHECK(s.samples == 10);
    CHECK(s.avg.frameMs == Catch::Approx(25.0));
    CHECK(s.fps == Catch::Approx(40.0));
    CHECK(s.hasGpu);
    CHECK(s.avg.gpuSceneMs == Catch::Approx(20.0));
    CHECK(classify(s, true) == Bottleneck::Gpu);

    // The window rolls: after kWindow light frames the heavy ones are gone.
    for (std::size_t i = 0; i < PerfStats::kWindow; ++i) ps.add({16.7, 0.5, 1.5, 1.0, 13.7, 3.0});
    s = ps.summary();
    CHECK(s.samples == PerfStats::kWindow);
    CHECK(s.worstFrameMs == Catch::Approx(16.7));
    CHECK(classify(s, true) == Bottleneck::VSync);
    CHECK(classify(s, false) == Bottleneck::Cpu);

    // CPU-bound: logic + submit + UI fill the frame.
    ps.clear();
    for (int i = 0; i < 5; ++i) ps.add({30.0, 12.0, 8.0, 4.0, 6.0, 4.0});
    CHECK(classify(ps.summary(), true) == Bottleneck::Cpu);

    // A frame with no GPU result does not drag the GPU average down.
    ps.clear();
    ps.add({20.0, 1.0, 1.0, 1.0, 17.0, 10.0});
    ps.add({20.0, 1.0, 1.0, 1.0, 17.0, -1.0});
    CHECK(ps.summary().avg.gpuSceneMs == Catch::Approx(10.0));
    // No GPU timer at all and no VSync: time spent in present means the GPU is the limit.
    ps.clear();
    ps.add({40.0, 1.0, 2.0, 1.0, 36.0, -1.0});
    CHECK_FALSE(ps.summary().hasGpu);
    CHECK(classify(ps.summary(), false) == Bottleneck::Gpu);
}

TEST_CASE("VSync uses adaptive swap when the driver supports tearing", "[perf]") {
    CHECK(snooker::app::vsyncSwapInterval(true) == -1);
    CHECK(snooker::app::vsyncSwapInterval(false) == 1);
}

static TableState tableWithCueOnly(const TableGeometry& geom) {
    TableState t{};
    for (std::size_t i = 0; i < t.balls.size(); ++i) {
        t.balls[i].id = static_cast<int>(i);
        t.balls[i].inTable = false;
    }
    t.cueBall().inTable = true;
    t.cueBall().pocketed = false;
    t.cueBall().pos = {0.0, geom.spec().ballRadius, 0.0};
    return t;
}

TEST_CASE("The drawn cue passes over the rails, never through them", "[aim][cue]") {
    using namespace snooker::input;
    constexpr double kPi = 3.14159265358979323846;
    for (const auto mode : {GameRulesetType::Heyball, GameRulesetType::Snooker}) {
        for (const auto size : {TableSizeOption::JoyQ8_9ft, TableSizeOption::WPBSA_12ft}) {
            const TableSpec spec = tableSpecFor(mode, size, PocketSize::Standard);
            TableState t = tableWithCueOnly(TableGeometry(spec));
            const double hw = spec.halfWidth(), hl = spec.halfLength();
            int raised = 0, checked = 0;
            for (double x = -0.95; x <= 0.96; x += 0.19) {
                for (double z = -0.95; z <= 0.96; z += 0.19) {
                    for (int a = 0; a < 24; ++a) {
                        for (const double oy : {-0.5, 0.0, 0.5}) {
                            const Vec2 ball{x * (hw - 0.05), z * (hl - 0.05)};
                            const double yaw = a * kPi / 12.0 + 0.01, played = a % 3 == 0 ? 4.0 : 0.0;
                            t.cueBall().pos.x = ball.x, t.cueBall().pos.z = ball.z;
                            const double deg = drawnCueElevationDeg(spec, t, yaw, 0.0, oy, played);
                            CHECK(deg >= played);
                            CHECK(deg <= 60.0);
                            ++checked;
                            if (deg > 1.5) ++raised;
                            if (deg > 59.9) continue; // As steep as it goes: the ball is all but frozen
                            // Walk along the cue: over the wood and cushions its underside stays clear
                            const double e = deg * kPi / 180.0;
                            const double depth = spec.ballRadius * std::sqrt(1.0 - oy * oy);
                            for (double s = 0.0; s <= kDrawnCueLength; s += 0.01) {
                                const double flat = (depth + s) * std::cos(e) - oy * spec.ballRadius * std::sin(e);
                                const double px = ball.x - std::sin(yaw) * flat, pz = ball.z + std::cos(yaw) * flat;
                                if (std::abs(px) <= hw && std::abs(pz) <= hl) continue;
                                const double under = spec.ballRadius * (1.0 + oy * std::cos(e)) + (depth + s) * std::sin(e) - drawnCueRadius(s) / std::cos(e);
                                if (under < spec.railTopY) {
                                    CAPTURE(ball.x, ball.z, yaw, oy, deg, s, under);
                                    FAIL("the cue is inside the rail");
                                }
                            }
                        }
                    }
                }
            }
            CHECK(raised > checked / 4);
        }
    }
    // In the middle of a big table, pointing down its length, nothing is in the way
    const TableSpec big = tableSpecFor(GameRulesetType::Snooker, TableSizeOption::WPBSA_12ft, PocketSize::Standard);
    const TableState middle = tableWithCueOnly(TableGeometry(big));
    CHECK(drawnCueElevationDeg(big, middle, 0.0, 0.0, 0.0, 0.0) == Approx(1.5));
    CHECK(drawnCueElevationDeg(big, middle, 0.0, 0.0, 0.0, 45.0) == Approx(45.0)); // A jump shot is drawn as played
}

TEST_CASE("The drawn cue passes over the balls behind the cue ball, never through them", "[aim][cue]") {
    using namespace snooker::input;
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    const double R = geom.spec().ballRadius;
    int raised = 0, low = 0;
    for (const double yaw : {0.0, 0.8, 2.9}) {
        const Vec3 aim{std::sin(yaw), 0.0, -std::cos(yaw)}, right{std::cos(yaw), 0.0, std::sin(yaw)}, up{0.0, 1.0, 0.0};
        for (const double behind : {2.0 * R + 0.0005, 0.07, 0.1, 0.2, 0.5, 0.89, 0.95, 1.3, 1.6}) {
            for (double side = -0.044; side <= 0.0441; side += 0.004) {
                for (const auto& [ox, oy] : {std::pair{0.0, 0.0}, {0.5, 0.0}, {-0.35, 0.35}, {0.0, -0.5}}) {
                    TableState t = tableWithCueOnly(geom);
                    const Vec3 from = t.cueBall().pos;
                    t.balls[1].inTable = true;
                    t.balls[1].pocketed = false;
                    t.balls[1].pos = from - aim * behind + right * side;
                    const double played = geom.computeMinCueElevationDeg(t, yaw);
                    const double deg = drawnCueElevationDeg(geom.spec(), t, yaw, ox, oy, played);
                    CHECK(deg >= played);
                    if (deg > played + 0.01 && deg > 1.6) ++raised;
                    if (deg >= 59.9) { // All but touching, and struck low: no cue gets in there
                        CHECK(behind < 0.08);
                        ++low;
                        continue;
                    }
                    const double e = deg * 3.14159265358979323846 / 180.0;
                    const Vec3 fwd = aim * std::cos(e) - up * std::sin(e), up2 = right.cross(fwd);
                    const Vec3 tip = from - fwd * (R * std::sqrt(1.0 - ox * ox - oy * oy)) + right * (ox * R) + up2 * (oy * R);
                    double nearest = 1.0;
                    for (const double drawn : {0.006, 0.12, 0.258})
                        for (double l = 0.0; l <= kDrawnCueLength; l += 0.004)
                            nearest = std::min(nearest, (tip - fwd * (drawn + l) - t.balls[1].pos).length() - R - drawnCueRadius(l));
                    CAPTURE(yaw, behind, side, ox, oy, deg);
                    CHECK(nearest > 0.0);
                }
            }
        }
    }
    CHECK(raised > 100);
    CHECK(low < 40);
    // Nothing behind, a ball ahead or one well to the side: left alone
    TableState t = tableWithCueOnly(geom);
    const double bare = drawnCueElevationDeg(geom.spec(), t, 0.0, 0.0, 0.0, 0.0);
    CHECK(bare < 2.0); // Over the far rail, just
    t.balls[1].inTable = true;
    t.balls[1].pocketed = false;
    t.balls[1].pos = {0.0, R, -0.3};
    CHECK(drawnCueElevationDeg(geom.spec(), t, 0.0, 0.0, 0.0, 0.0) == bare);
    t.balls[1].pos = {0.06, R, 0.3};
    CHECK(drawnCueElevationDeg(geom.spec(), t, 0.0, 0.0, 0.0, 0.0) == bare);
}

TEST_CASE("Esc has exactly one owner each press", "[esc]") {
    EscContext c{};
    c.playing = true;
    // Aiming: Esc opens the pause drawer.
    CHECK(routeEscape(c) == EscAction::Pause);
    // The drawer is open: the next press resumes (never pause and resume on one press).
    c.paused = true;
    CHECK(routeEscape(c) == EscAction::Resume);
    // Controls sheet over the drawer closes first.
    c.controlsOpen = true;
    CHECK(routeEscape(c) == EscAction::CloseControls);
    // An armed stroke is cancelled rather than pausing.
    c = EscContext{};
    c.playing = true;
    c.strokeArmed = true;
    CHECK(routeEscape(c) == EscAction::CancelStroke);
    // Start screen: nothing.
    c = EscContext{};
    CHECK(routeEscape(c) == EscAction::None);
    // Career: back to the start screen, once the controls sheet is closed.
    c.career = true;
    CHECK(routeEscape(c) == EscAction::GoHome);
    c.controlsOpen = true;
    CHECK(routeEscape(c) == EscAction::CloseControls);

    // Press, press, press from aiming: pause, resume, pause.
    c = EscContext{};
    c.playing = true;
    for (int i = 0; i < 4; ++i) {
        const EscAction a = routeEscape(c);
        CHECK(a == (i % 2 == 0 ? EscAction::Pause : EscAction::Resume));
        c.paused = a == EscAction::Pause;
    }
}

TEST_CASE("Ball in hand moves by a fixed distance per pixel, whatever the view", "[placement]") {
    using snooker::input::PlacementBounds;
    using snooker::input::PlacementDrag;
    using snooker::input::PlacementInput;
    const PlacementBounds b{0.63, 1.27, 0.028575};
    PlacementDrag d;
    d.begin({0.0, 0.5});

    // Camera looking down the table (-z): mouse right moves +x, mouse up moves -z.
    PlacementInput in{};
    in.viewportH = 1000.0;
    in.cameraForward = {0.0, -1.0};
    in.mouseDx = 100.0;
    Vec2 t = d.update(in, b);
    CHECK(t.x == Approx(100.0 * PlacementDrag::kMetersPerScreen / 1000.0));
    CHECK(t.z == Approx(0.5));
    in.mouseDx = 0.0;
    in.mouseDy = -100.0;
    t = d.update(in, b);
    CHECK(t.z == Approx(0.5 - 0.055));

    // One pixel is well under a millimetre at 1080p: no more jumps from low views.
    d.begin({0.0, 0.0});
    in = PlacementInput{};
    in.viewportH = 1080.0;
    in.mouseDx = 1.0;
    CHECK(d.update(in, b).x < 0.001);

    // Shift: 0.15x
    d.begin({0.0, 0.0});
    in.mouseDx = 200.0;
    const double coarse = d.update(in, b).x;
    d.begin({0.0, 0.0});
    in.precise = true;
    CHECK(d.update(in, b).x == Approx(coarse * PlacementDrag::kPrecise));

    // Camera-relative: looking along +x, mouse up moves +x and mouse right moves +z.
    d.begin({0.0, 0.0});
    in = PlacementInput{};
    in.viewportH = 1000.0;
    in.cameraForward = {3.0, 0.0}; // Not normalised on purpose
    in.mouseDy = -100.0;
    in.mouseDx = 50.0;
    t = d.update(in, b);
    CHECK(t.x == Approx(0.055));
    CHECK(t.z == Approx(0.0275));

    // Arrow keys nudge at a fixed speed
    d.begin({0.0, 0.0});
    in = PlacementInput{};
    in.cameraForward = {0.0, -1.0};
    in.keyX = 1.0;
    in.dt = 0.5;
    CHECK(d.update(in, b).x == Approx(PlacementDrag::kKeySpeed * 0.5));

    // Never past the cushions, and following a rules clamp resets the target
    d.begin({0.6, 1.2});
    in = PlacementInput{};
    in.viewportH = 1000.0;
    in.mouseDx = 5000.0;
    in.mouseDy = -50000.0;
    in.cameraForward = {0.0, 1.0};
    t = d.update(in, b);
    CHECK(t.x == Approx(-(0.63 - 0.028575))); // Looking +z, screen right is -x
    CHECK(t.z == Approx(1.27 - 0.028575));
    d.follow({0.1, 0.9});
    CHECK(d.target().x == Approx(0.1));
    CHECK(d.target().z == Approx(0.9));
}

TEST_CASE("Ball trails record each ball's path during a shot and fade after rest", "[trails]") {
    using snooker::app::BallTrails;
    TableState t{};
    for (int i = 0; i < kMaxBalls; ++i) {
        t.balls[static_cast<std::size_t>(i)].id = i;
        t.balls[static_cast<std::size_t>(i)].inTable = i < 3;
        t.balls[static_cast<std::size_t>(i)].pos = {0.1 * i, 0.028575, 0.0};
    }
    BallTrails tr;
    CHECK_FALSE(tr.visible()); // Nothing before the first shot

    // Shot starts: every ball's trail begins where it sits
    tr.update(t, true, 1.0 / 60.0);
    CHECK(tr.trail(0).count == 1);
    CHECK(tr.trail(1).count == 1);
    CHECK(tr.trail(5).count == 0); // Not on the table
    CHECK(tr.opacity() == Approx(1.0));

    // The cue ball runs 0.6 m along -z; ball 1 stays still
    for (int i = 0; i < 60; ++i) {
        t.balls[0].pos.z -= 0.01;
        tr.update(t, true, 1.0 / 60.0);
    }
    const auto& cue = tr.trail(0);
    CHECK(cue.count > 30);
    CHECK(cue.count <= 61);
    CHECK(cue.at(0).z == Approx(0.0));
    CHECK(cue.at(cue.count - 1).z < -0.55);
    for (int i = 1; i < cue.count; ++i) CHECK((cue.at(i) - cue.at(i - 1)).length() >= BallTrails::kSpacing - 1e-9);
    CHECK(tr.trail(1).count == 1);

    // A long run keeps only the newest kMaxPoints points (ring buffer, no growth)
    for (int i = 0; i < 4000; ++i) {
        t.balls[0].pos.x = 0.5 * std::sin(i * 0.05);
        t.balls[0].pos.z = 0.5 * std::cos(i * 0.05);
        tr.update(t, true, 1.0 / 240.0);
    }
    CHECK(tr.trail(0).count == BallTrails::kMaxPoints);
    const Vec2 newest = tr.trail(0).at(BallTrails::kMaxPoints - 1);
    CHECK((newest - Vec2{t.balls[0].pos.x, t.balls[0].pos.z}).length() < 0.02);

    // At rest: full strength for kHold, then a fade to nothing
    tr.update(t, false, BallTrails::kHold - 0.1);
    CHECK(tr.opacity() == Approx(1.0));
    tr.update(t, false, 0.6);
    CHECK(tr.opacity() > 0.0);
    CHECK(tr.opacity() < 1.0);
    tr.update(t, false, 1.0);
    CHECK_FALSE(tr.visible());

    // The next shot starts fresh trails
    tr.update(t, true, 1.0 / 60.0);
    CHECK(tr.trail(0).count == 1);
    CHECK(tr.visible());
}

TEST_CASE("Called pocket: the object ball's line picks the pocket it heads for", "[app][called]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    for (const auto& p : geom.pockets()) {
        const Vec2 inward{-p.outwardDir.x, -p.outwardDir.z};
        const Vec2 ball = p.mouthCenter + inward * 0.4;
        CHECK(input::pocketAlongLine(geom, ball, p.outwardDir) == p.index);
        CHECK(input::nearestPocket(geom, p.mouthCenter + inward * 0.1) == p.index);
    }
    // Rolling away from every pocket at a steep angle: nothing is called from the line.
    const Vec2 centre{0.0, 0.0};
    CHECK(input::pocketAlongLine(geom, centre, {0.0, 1.0}, 0.2) == -1);
    CHECK(input::pocketAlongLine(geom, centre, {0.0, 0.0}) == -1);
}

TEST_CASE("Called pocket: Q cycles clockwise through all six and back", "[app][called]") {
    int p = 0;
    std::array<int, 6> seen{};
    for (int i = 0; i < 6; ++i) {
        ++seen[static_cast<std::size_t>(p)];
        const int next = input::cyclePocket(p, 1);
        CHECK(input::cyclePocket(next, -1) == p);
        p = next;
    }
    CHECK(p == 0);
    for (int n : seen) CHECK(n == 1);
    CHECK(input::cyclePocket(0, 1) == 1); // Top-left -> top-right
    CHECK(input::cyclePocket(1, 1) == 3); // -> right side
}

TEST_CASE("Called pocket follows the aim until picked by hand, then clears with the turn",
          "[app][called]") {
    input::PocketCaller c;
    c.update(false, 2, 0);
    CHECK(c.pocket() == -1);
    c.update(true, -1, 4); // Not aimed at the 8 yet: the pocket nearest it
    CHECK(c.pocket() == 4);
    c.update(true, 1, 4);
    CHECK(c.pocket() == 1);
    c.update(true, -1, 4); // Aim drifted off the 8: keep the last call
    CHECK(c.pocket() == 1);
    c.cycle(1);
    CHECK(c.manual());
    CHECK(c.pocket() == 3);
    c.update(true, 5, 4); // A hand-picked call stays put
    CHECK(c.pocket() == 3);
    c.update(false, 5, 4); // Shot played / turn over
    CHECK(c.pocket() == -1);
    CHECK_FALSE(c.manual());
    c.update(true, 5, 4);
    CHECK(c.pocket() == 5);
}

TEST_CASE("Called pocket HUD line", "[app][called][hud]") {
    CHECK(ui::calledPocketLine("Right side", true) == "8-ball called: Right side  ·  Q to change");
    CHECK(ui::calledPocketLine("Top-left corner", false) == "8-ball called: Top-left corner");
    CHECK(std::string(TableGeometry::pocketName(3)) == "Right side");
    CHECK(std::string(TableGeometry::pocketName(-1)) == "No pocket");
}

TEST_CASE("Called pocket names follow the pocket index order", "[app][called]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    for (const auto& p : geom.pockets()) {
        const std::string n = TableGeometry::pocketName(p.index);
        CHECK((n.find("Top") == 0) == (p.mouthCenter.z < -0.5));    // Top = rack end (-z)
        CHECK((n.find("Bottom") == 0) == (p.mouthCenter.z > 0.5));
        CHECK((n.find("left") != std::string::npos || n.find("Left") != std::string::npos) ==
              (p.mouthCenter.x < 0.0));
        CHECK((n.find("side") != std::string::npos) == !p.isCorner);
    }
}

TEST_CASE("Group toast reads right for 'You'", "[app][hud]") {
    CHECK(ui::groupAssignedText("You", true) == "You are on solids");
    CHECK(ui::groupAssignedText("Player 2", false) == "Player 2 is on stripes");
}

TEST_CASE("Called pocket is named from where the player looks", "[app][called]") {
    const TableGeometry geom(TableSpec::joyQ8Heyball());
    // Facing the rack end (-z), as from the break
    const Vec2 up{0.0, -1.0};
    CHECK(input::pocketNameFacing(geom, 0, up) == "Far-left corner");
    CHECK(input::pocketNameFacing(geom, 1, up) == "Far-right corner");
    CHECK(input::pocketNameFacing(geom, 2, up) == "Left side");
    CHECK(input::pocketNameFacing(geom, 5, up) == "Near-right corner");
    // Turned round, left and right swap with near and far
    const Vec2 down{0.0, 1.0};
    CHECK(input::pocketNameFacing(geom, 0, down) == "Near-right corner");
    CHECK(input::pocketNameFacing(geom, 3, down) == "Left side");
    // Looking across the table at the right side pocket
    CHECK(input::pocketNameFacing(geom, 3, {1.0, 0.0}) == "Far side");
    CHECK(input::pocketNameFacing(geom, 2, {1.0, 0.0}) == "Near side");
    CHECK(input::pocketNameFacing(geom, 9, up) == "No pocket");
    // Looking diagonally: still six different names
    const Vec2 diag{0.59, -0.81};
    CHECK(input::pocketNameFacing(geom, 1, diag) == "Far-right corner");
    CHECK(input::pocketNameFacing(geom, 0, diag) == "Far-left corner");
    for (const Vec2 d : {up, down, diag, Vec2{1.0, 0.0}, Vec2{-0.7, 0.71}}) {
        std::array<std::string, 6> names;
        for (int i = 0; i < 6; ++i) names[static_cast<std::size_t>(i)] = input::pocketNameFacing(geom, i, d);
        for (int i = 0; i < 6; ++i)
            for (int j = i + 1; j < 6; ++j) CHECK(names[static_cast<std::size_t>(i)] != names[static_cast<std::size_t>(j)]);
    }

    CamPose low{};
    low.position = {0.0, 0.3, 1.0};
    low.target = {0.0, 0.0, -1.0};
    const Vec2 a = screenFarDirection(low);
    CHECK(a.z == Catch::Approx(-1.0).margin(1e-9));
    CamPose top{};
    top.position = {0.0, 3.0, 0.0};
    top.target = {0.0, 0.0, 0.0};
    top.up = {1.0, 0.0, 0.0}; // Screen up is +x: the table lies sideways on screen
    const Vec2 b = screenFarDirection(top);
    CHECK(b.x == Catch::Approx(1.0).margin(1e-9));
}

TEST_CASE("Result: the last figures give way when the panel would not fit the window", "[ui]") {
    CHECK(ui::figuresThatFit(400.0f, 38.0f, 5) == 5);
    CHECK(ui::figuresThatFit(5.0f * 38.0f, 38.0f, 5) == 5);
    CHECK(ui::figuresThatFit(150.0f, 38.0f, 5) == 3);
    CHECK(ui::figuresThatFit(-50.0f, 38.0f, 5) == 2); // The first two always show
    CHECK(ui::figuresThatFit(400.0f, 38.0f, 1) == 1);
}
