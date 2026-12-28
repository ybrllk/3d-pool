// Controller: what a pad's sticks, triggers and buttons mean, and the shots they play.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/input/gamepad.hpp"
#include "app/input/pad_play.hpp"
#include "app/input/stroke_controller.hpp"
#include "app/settings_io.hpp"
#include "app/text/language.hpp"
#include "app/ui/hud_layout.hpp"
#include "app/ui/pad_symbols.hpp"
#include "core/table_geometry.hpp"

#include <cmath>
#include <set>
#include <string>

using namespace snooker;
using namespace snooker::input;
using Catch::Approx;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kFrame = 1.0 / 60.0;

PadRaws onePad(const PadRaw& r) {
    PadRaws a{};
    a[0] = r;
    a[0].connected = true;
    return a;
}

struct PadStroke {
    TableGeometry geom{TableSpec::joyQ8Heyball()};
    TableState table{};
    app::AppSettings settings{};
    StrokeController sc{};
    PadStroke() {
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
        step({});
    }
    StrokeResult step(const StrokeInput& in, double dt = kFrame) { return sc.update(in, settings, table, geom, true, dt); }
    static StrokeInput triggers(double pull, double push) {
        StrokeInput in{};
        in.pull = pull;
        in.push = push;
        return in;
    }
    // Squeezes L2 to `pull` and holds it a moment
    void draw(double pull) {
        for (int i = 1; i <= 10; ++i) step(triggers(pull * i / 10.0, 0.0));
        step(triggers(pull, 0.0));
    }
    // Squeezes R2 over `frames` with L2 still held
    std::optional<ShotInput> push(double pull, int frames, double dt = kFrame) {
        for (int i = 1; i <= frames; ++i) {
            auto r = step(triggers(pull, static_cast<double>(i) / frames), dt);
            if (r.shot) return r.shot;
        }
        return std::nullopt;
    }
    double speedOf(double pull) const {
        const double p = (pull - StrokeController::kPullStart) / (1.0 - StrokeController::kPullStart);
        return StrokeController::pullReleaseSpeed(p * StrokeController::kMaxPullBack, geom.spec().maxCueSpeed);
    }
};

} // namespace

TEST_CASE("Sticks: rest is still, a push reaches full travel, up is positive", "[pad]") {
    CHECK(deadZone(0.10f, -0.10f).length() == 0.0);
    CHECK(deadZone(1.0f, 0.0f).x == Approx(1.0));
    CHECK(deadZone(0.0f, -1.0f).y == Approx(1.0)); // The hardware reports up as negative
    CHECK(deadZone(0.97f, 0.0f).x == Approx(1.0)); // A worn stick
    CHECK(deadZone(0.8f, 0.8f).length() <= 1.0 + 1e-9);
    CHECK(deadZone(0.17f, 0.0f).x < 0.03); // No jump where the dead zone ends
    CHECK(stickCurve(-1.0) == Approx(-1.0));
    CHECK(stickCurve(0.5) < 0.25);
    CHECK(stickCurve(0.5) > 0.0);
}

TEST_CASE("Triggers: a plain switch is drawn out over time, a real one is taken as it is", "[pad]") {
    TriggerRamp sw;
    for (int i = 0; i < 48; ++i) sw.update(1.0, kFrame);
    CHECK(sw.isSwitch());
    CHECK(sw.update(1.0, 0.0) == Approx(0.8 / TriggerRamp::kRamp).margin(1e-6));
    CHECK(sw.update(0.0, kFrame) == 0.0);

    TriggerRamp analog;
    CHECK(analog.update(0.4, kFrame) == Approx(0.4));
    CHECK_FALSE(analog.isSwitch());
    CHECK(analog.update(1.0, kFrame) == Approx(1.0)); // Known by now: no waiting
}

TEST_CASE("Pad: presses are seen once, and only from the pad in use", "[pad]") {
    GamepadInput pad;
    PadRaw r{};
    pad.update(onePad(r), kFrame);
    CHECK_FALSE(pad.frame().connected); // Plugged in but never touched: not in use
    r.set(PadButton::A, true);
    CHECK(pad.update(onePad(r), kFrame).wasPressed(PadButton::A));
    CHECK(pad.frame().active);
    CHECK_FALSE(pad.update(onePad(r), kFrame).wasPressed(PadButton::A));
    CHECK(pad.frame().isDown(PadButton::A));
}

TEST_CASE("Pad: a second pad takes over when touched, but not mid-stroke", "[pad]") {
    GamepadInput pad;
    PadRaws two{};
    two[0].connected = two[1].connected = true;
    two[1].style = PadStyle::PlayStation;
    pad.update(two, kFrame); // At rest first, as a pad is when plugged in
    two[0].l2 = 0.6f;
    pad.update(two, kFrame);
    two[1].set(PadButton::A, true);
    pad.update(two, kFrame);
    CHECK(pad.frame().style == PadStyle::Xbox);
    CHECK_FALSE(pad.frame().wasPressed(PadButton::A));
    two[0].l2 = 0.0f;
    two[1].set(PadButton::A, false);
    pad.update(two, kFrame);
    two[1].set(PadButton::A, true);
    pad.update(two, kFrame);
    CHECK(pad.frame().style == PadStyle::PlayStation);
    CHECK(pad.frame().wasPressed(PadButton::A));
}

TEST_CASE("Pad: pulling the plug is reported once, for the pad in use only", "[pad]") {
    GamepadInput pad;
    PadRaws two{};
    two[0].connected = two[1].connected = true;
    two[0].set(PadButton::B, true);
    pad.update(two, kFrame);
    two[1].connected = false;
    CHECK_FALSE(pad.update(two, kFrame).unplugged);
    two[0].connected = false;
    CHECK(pad.update(two, kFrame).unplugged);
    CHECK(pad.frame().pull == 0.0);
    CHECK_FALSE(pad.update(two, kFrame).unplugged);
}

TEST_CASE("Pad: a trigger counts only once it has been seen at rest", "[pad]") {
    // A pad with no triggers, or one that has not reported them yet, reads as half pressed for ever
    GamepadInput in{};
    PadRaw r{};
    r.l2 = r.r2 = 0.5f;
    for (int i = 0; i < 10; ++i) in.update(onePad(r), kFrame);
    CHECK_FALSE(in.frame().active);
    r.set(PadButton::A, true);
    in.update(onePad(r), kFrame);
    CHECK(in.frame().active);
    CHECK(in.frame().pull == 0.0);
    CHECK(in.frame().push == 0.0);
    r.set(PadButton::A, false);
    in.update(onePad(r), kFrame);
    CHECK_FALSE(in.frame().active);
    // Seen at rest, it works
    r.l2 = 0.0f;
    in.update(onePad(r), kFrame);
    for (int i = 0; i < 5; ++i) in.update(onePad([&] { r.l2 = 0.2f * static_cast<float>(i + 1); return r; }()), kFrame);
    CHECK(in.frame().active);
    CHECK(in.frame().pull > 0.5);
    CHECK(in.frame().push == 0.0); // R2 still has not been
    // A new pad in the same place starts again
    in.update(PadRaws{}, kFrame);
    in.update(onePad(r), kFrame);
    CHECK_FALSE(in.frame().active);
}

TEST_CASE("Pad: menus take the D-pad or the stick, one direction at a time", "[pad]") {
    GamepadInput pad;
    PadRaw r{};
    r.leftX = 0.6f;
    r.leftY = -0.9f;
    pad.update(onePad(r), kFrame);
    CHECK(pad.frame().menuUp);
    CHECK_FALSE(pad.frame().menuRight);
    r.leftX = 0.0f;
    r.leftY = -0.5f; // Coming back: still held, so it does not chatter
    CHECK(pad.update(onePad(r), kFrame).menuUp);
    r.leftY = 0.0f;
    CHECK_FALSE(pad.update(onePad(r), kFrame).menuUp);
    r.set(PadButton::Left, true);
    CHECK(pad.update(onePad(r), kFrame).menuLeft);
}

TEST_CASE("Pad: whose symbols", "[pad]") {
    CHECK(padStyleOf("Xbox Controller") == PadStyle::Xbox);
    CHECK(padStyleOf("PS4 Controller") == PadStyle::PlayStation);
    CHECK(padStyleOf("Sony DualSense") == PadStyle::PlayStation);
    CHECK(padStyleOf("Nintendo Switch Pro Controller") == PadStyle::Nintendo);
    CHECK(padStyleOf("") == PadStyle::Xbox);
}

TEST_CASE("Hints follow the last device; locking the pointer is not a mouse move", "[pad]") {
    DeviceTracker d;
    PadFrame touched{}, still{};
    touched.active = true;
    CHECK_FALSE(d.pad());
    d.update(touched, false, 0.0, false);
    CHECK(d.pad());
    d.update(still, false, 2.0, false); // A nudged desk
    CHECK(d.pad());
    d.update(still, false, 300.0, true); // The pointer was just hidden
    CHECK(d.pad());
    d.update(still, false, 40.0, false);
    CHECK_FALSE(d.pad());
    d.update(touched, true, 40.0, false);
    CHECK(d.pad());
    d.update(still, true, 0.0, false);
    CHECK_FALSE(d.pad());
    d.update(touched, false, 0.0, false);
    PadFrame gone{};
    gone.unplugged = true;
    d.update(gone, false, 0.0, false);
    CHECK_FALSE(d.pad());
}

TEST_CASE("B goes back one step, Menu pauses and resumes", "[pad]") {
    PadBackContext c{};
    CHECK(routePadBack(c, true, true) == PadBack::None); // Home screen
    c.playing = true;
    CHECK(routePadBack(c, false, false) == PadBack::None);
    CHECK(routePadBack(c, true, false) == PadBack::None); // B in a match belongs to the stroke
    CHECK(routePadBack(c, false, true) == PadBack::Pause);
    c.replay = true;
    CHECK(routePadBack(c, true, false) == PadBack::StopReplay);
    c.paused = true;
    CHECK(routePadBack(c, true, false) == PadBack::Resume);
    c.editing = true;
    CHECK(routePadBack(c, true, false) == PadBack::None); // Lets go of the slider first
    c.editing = false;
    c.controlsOpen = true;
    CHECK(routePadBack(c, true, false) == PadBack::CloseControls);
    CHECK(routePadBack(c, false, true) == PadBack::CloseControls);
    PadBackContext career{};
    career.career = true;
    CHECK(routePadBack(career, true, false) == PadBack::GoHome);
}

// ------------------------------------------------------------------ The shot
TEST_CASE("L2 depth is the power and R2 plays it", "[pad][stroke]") {
    PadStroke soft, hard;
    soft.draw(0.4);
    CHECK(soft.sc.strokeArmed());
    CHECK(soft.sc.viaPad());
    const auto a = soft.push(0.4, 6);
    REQUIRE(a);
    CHECK(a->cueSpeed == Approx(soft.speedOf(0.4)));
    CHECK_FALSE(soft.sc.strokeArmed());
    hard.draw(1.0);
    const auto b = hard.push(1.0, 6);
    REQUIRE(b);
    CHECK(b->cueSpeed == Approx(hard.geom.spec().maxCueSpeed));
}

TEST_CASE("Power is locked once R2 moves, even if L2 is let go", "[pad][stroke]") {
    PadStroke f;
    f.draw(0.7);
    f.step(PadStroke::triggers(0.7, 0.10));
    CHECK_FALSE(f.step(PadStroke::triggers(0.3, 0.20)).shot);
    const auto r = f.step(PadStroke::triggers(0.0, 0.60));
    REQUIRE(r.shot);
    CHECK(r.shot->cueSpeed == Approx(f.speedOf(0.7)));
}

TEST_CASE("L2 let go a moment before R2 does not lose the power", "[pad][stroke]") {
    PadStroke f;
    f.draw(0.7);
    f.step(PadStroke::triggers(0.2, 0.0));
    const auto r = f.step(PadStroke::triggers(0.0, 1.0));
    REQUIRE(r.shot);
    CHECK(r.shot->cueSpeed == Approx(f.speedOf(0.7)));
}

TEST_CASE("Letting go of L2, B, or the turn ending cancels", "[pad][stroke]") {
    PadStroke f;
    f.draw(0.8);
    for (int i = 0; i < 12; ++i) CHECK_FALSE(f.step({}).shot);
    CHECK_FALSE(f.sc.strokeArmed());

    f.draw(0.8);
    StrokeInput b = PadStroke::triggers(0.8, 0.0);
    b.padCancel = true;
    f.step(b);
    CHECK_FALSE(f.sc.strokeArmed());
    CHECK_FALSE(f.push(0.8, 6)); // L2 is still down: no new stroke until it comes up
    CHECK_FALSE(f.sc.strokeArmed());
    f.step({});
    f.draw(0.8);
    CHECK(f.sc.strokeArmed());
    f.sc.update(PadStroke::triggers(0.8, 0.0), f.settings, f.table, f.geom, false, kFrame);
    CHECK_FALSE(f.sc.strokeArmed());
}

TEST_CASE("L2 still held after a shot does not start the next one", "[pad][stroke]") {
    PadStroke f;
    f.draw(0.8);
    REQUIRE(f.push(0.8, 6));
    for (int i = 0; i < 30; ++i) f.step(PadStroke::triggers(0.8, 1.0));
    CHECK_FALSE(f.sc.strokeArmed());
    f.step({});
    f.draw(0.5);
    CHECK(f.sc.strokeArmed());
}

TEST_CASE("R2 already held when L2 is pulled does not shoot by itself", "[pad][stroke]") {
    PadStroke f;
    f.step(PadStroke::triggers(0.0, 1.0));
    for (int i = 1; i <= 20; ++i) CHECK_FALSE(f.step(PadStroke::triggers(i / 20.0, 1.0)).shot);
    f.step(PadStroke::triggers(1.0, 0.0));
    CHECK(f.push(1.0, 6));
}

TEST_CASE("R2 or A alone does nothing", "[pad][stroke]") {
    PadStroke f;
    CHECK_FALSE(f.push(0.0, 6));
    StrokeInput a{};
    a.padShoot = true;
    CHECK_FALSE(f.step(a).shot);
}

TEST_CASE("A shoots while L2 is held, in both stroke styles", "[pad][stroke]") {
    for (const auto style : {app::StrokeStyle::PullBackRelease, app::StrokeStyle::VelocityPushThrough}) {
        PadStroke f;
        f.settings.stroke = style;
        f.draw(0.6);
        StrokeInput a = PadStroke::triggers(0.6, 0.0);
        a.padShoot = true;
        const auto r = f.step(a);
        REQUIRE(r.shot);
        CHECK(r.shot->cueSpeed == Approx(f.speedOf(0.6)));
    }
}

TEST_CASE("Push-Through: the speed of the R2 squeeze is the power, at any frame rate", "[pad][stroke]") {
    const auto strike = [](int frames, double dt) {
        PadStroke f;
        f.settings.stroke = app::StrokeStyle::VelocityPushThrough;
        f.draw(0.8);
        const auto s = f.push(0.8, frames, dt);
        REQUIRE(s);
        return s->cueSpeed;
    };
    const double slow = strike(24, 1.0 / 60.0), quick = strike(6, 1.0 / 60.0);
    CHECK(quick > slow * 3.0);
    CHECK(strike(12, 1.0 / 120.0) == Approx(quick).epsilon(0.02));
    CHECK(strike(1, 1.0 / 60.0) == Approx(PadStroke{}.geom.spec().maxCueSpeed)); // A slap

    // A switch has no speed, so the pull decides
    PadStroke f;
    f.settings.stroke = app::StrokeStyle::VelocityPushThrough;
    f.draw(0.5);
    StrokeInput in = PadStroke::triggers(0.5, 1.0);
    in.pushIsSwitch = true;
    const auto r = f.step(in);
    REQUIRE(r.shot);
    CHECK(r.shot->cueSpeed == Approx(f.speedOf(0.5)));
}

TEST_CASE("Right stick aims; L1 and a drawn cue slow it down", "[pad][stroke]") {
    const auto turned = [](bool precise, bool drawn, float speed) {
        PadStroke f;
        f.settings.padAimSpeed = speed;
        if (drawn) f.draw(0.5);
        StrokeInput in = PadStroke::triggers(drawn ? 0.5 : 0.0, 0.0);
        in.aimStick = 1.0;
        in.precise = precise;
        for (int i = 0; i < 30; ++i) f.step(in);
        return f.sc.aimYaw() * 180.0 / kPi;
    };
    const double free = turned(false, false, 1.0f);
    CHECK(free == Approx(StrokeController::kStickAimDegPerSec * 0.5));
    CHECK(turned(true, false, 1.0f) == Approx(free * 0.15).epsilon(1e-4));
    CHECK(turned(false, true, 1.0f) == Approx(free * StrokeController::kArmedStick));
    CHECK(turned(false, false, 0.5f) == Approx(free * 0.5));
}

TEST_CASE("D-pad: a tap is one small step, holding turns slowly", "[pad][stroke]") {
    PadStroke f;
    StrokeInput tap{};
    tap.nudgeRight = true;
    f.step(tap);
    f.step({});
    const double one = f.sc.aimYaw() * 180.0 / kPi;
    CHECK(one == Approx(f.settings.microAimStepDeg));
    for (int i = 0; i < 60; ++i) f.step(tap);
    const double held = f.sc.aimYaw() * 180.0 / kPi;
    CHECK(held > one * 5.0);
    CHECK(held < 2.0);
}

TEST_CASE("Spin on the stick stops at the edge and one click centres it", "[pad][stroke]") {
    PadStroke f;
    StrokeInput in{};
    in.spinStickX = 1.0;
    in.spinStickY = 1.0;
    for (int i = 0; i < 120; ++i) f.step(in);
    CHECK(std::hypot(f.sc.tipOffsetX(), f.sc.tipOffsetY()) == Approx(0.75));
    StrokeInput centre{};
    centre.spinCentre = true;
    f.step(centre);
    CHECK(f.sc.tipOffsetX() == 0.0);
    CHECK(f.sc.tipOffsetY() == 0.0);
}

TEST_CASE("The stick's aim speed is kept and held within reason", "[pad][settings]") {
    app::AppSettings s{};
    s.padAimSpeed = 1.4f;
    CHECK(app::parseSettings(app::serializeSettings(s)).padAimSpeed == Approx(1.4f));
    CHECK(app::parseSettings("[controls]\npad_aim_speed=9\n").padAimSpeed == Approx(2.0f));
}

TEST_CASE("L2 held while waiting for the turn has to come up first", "[pad][stroke]") {
    PadStroke f;
    const auto held = PadStroke::triggers(0.9, 0.0);
    for (int i = 0; i < 5; ++i) f.sc.update(held, f.settings, f.table, f.geom, false, kFrame);
    for (int i = 0; i < 5; ++i) f.step(held);
    CHECK_FALSE(f.sc.strokeArmed());
    f.step({});
    f.step(held);
    CHECK(f.sc.strokeArmed());
}

// ------------------------------------------------------------------ Layout
TEST_CASE("Layout: the right stick aims, spins with R1, and moves the ball in hand", "[pad]") {
    PadFrame p{};
    p.right = {1.0, 0.5};
    StrokeInput in{};
    padStroke(p, false, in);
    CHECK(in.aimStick == Approx(1.0));
    CHECK(in.spinStickX == 0.0);

    p.down[static_cast<std::size_t>(PadButton::R1)] = true;
    in = {};
    padStroke(p, false, in);
    CHECK(in.aimStick == 0.0);
    CHECK(in.spinStickX == Approx(1.0));
    CHECK(in.spinStickY > 0.0); // Up on the stick is follow

    p.down = {};
    in = {};
    padStroke(p, true, in);
    CHECK(in.aimStick == 0.0);
    PlacementInput place{};
    padPlacement(p, place);
    CHECK(place.keyX > 1.0);
    CHECK(place.keyY > 0.0);
}

TEST_CASE("Layout: the D-pad lifts the cue and nudges, L1 is precise", "[pad]") {
    PadFrame p{};
    p.down[static_cast<std::size_t>(PadButton::Up)] = p.down[static_cast<std::size_t>(PadButton::Left)] = true;
    p.down[static_cast<std::size_t>(PadButton::L1)] = true;
    StrokeInput in{};
    padStroke(p, false, in);
    CHECK(in.up);
    CHECK(in.nudgeLeft);
    CHECK(in.precise);
    CHECK_FALSE(in.left); // The arrow keys turn at once; the D-pad steps
}

TEST_CASE("Layout: the left stick lifts the camera, zooms, and goes round the table", "[pad][camera]") {
    CameraContext ctx{};
    ctx.cueBall = {0.0, 0.028, 0.6};
    const auto run = [&](CameraMode mode, Stick stick, bool l1) {
        CameraRig rig;
        rig.setMode(mode);
        rig.snap(ctx);
        PadFrame p{};
        p.left = stick;
        p.down[static_cast<std::size_t>(PadButton::L1)] = l1;
        for (int i = 0; i < 40; ++i) rig.update(ctx, padCamera(p, mode, kFrame), kFrame);
        return rig.pose();
    };
    const auto dist = [](const CamPose& p) { return (p.position - p.target).length(); };
    const auto cue = run(CameraMode::CueAim, {}, false);
    CHECK(run(CameraMode::CueAim, {0.0, 1.0}, false).position.y > cue.position.y + 0.1);
    CHECK(dist(run(CameraMode::CueAim, {1.0, 0.0}, false)) < dist(cue) * 0.9);

    const auto orbit = run(CameraMode::FreeOrbit, {}, false);
    const Vec3 forward = (orbit.target - orbit.position).normalized();
    const Vec3 right = forward.cross(Vec3{0.0, 1.0, 0.0}).normalized();
    CHECK((run(CameraMode::FreeOrbit, {1.0, 0.0}, false).position - orbit.position).dot(right) > 0.2);
    CHECK(run(CameraMode::FreeOrbit, {0.0, 1.0}, false).position.y > orbit.position.y + 0.1);
    CHECK(dist(run(CameraMode::FreeOrbit, {0.0, 1.0}, true)) < dist(orbit) * 0.9);
}

TEST_CASE("X and View do the most urgent of their jobs", "[pad]") {
    CHECK(padXJob(true, true, true) == PadX::PushOut);
    CHECK(padXJob(false, true, true) == PadX::CallPocket);
    CHECK(padXJob(false, false, true) == PadX::Undo);
    CHECK(padXJob(false, false, false) == PadX::None);
    CHECK(padViewJob(true, false, true) == PadView::ExtraTime);
    CHECK(padViewJob(false, true, true) == PadView::Retry);
    CHECK(padViewJob(false, false, true) == PadView::Replay);
    CHECK(padViewJob(false, false, false) == PadView::None);
}

TEST_CASE("A button held since before a panel opened does not answer it", "[pad]") {
    PadMenuGate gate;
    PadFrame held{}, none{};
    held.down[static_cast<std::size_t>(PadButton::A)] = held.menuDown = true;
    CHECK_FALSE(gate.update(held, false).ok); // Playing: menus get nothing
    CHECK_FALSE(gate.update(held, true).ok);
    CHECK_FALSE(gate.update(held, true).down);
    CHECK_FALSE(gate.update(none, true).ok);
    CHECK(gate.update(held, true).ok);
    CHECK(gate.update(held, true).down);
    PadFrame more{};
    more.down[static_cast<std::size_t>(PadButton::X)] = more.down[static_cast<std::size_t>(PadButton::Y)] = true;
    CHECK_FALSE((gate.update(more, false).x || gate.update(more, true).y));
    CHECK_FALSE((gate.update(none, true).x || gate.update(none, true).y));
    CHECK((gate.update(more, true).x && gate.update(more, true).y));
}

// ------------------------------------------------------------------ Symbols and wording
TEST_CASE("Every button has its own character and something to draw", "[pad][ui]") {
    using namespace snooker::ui;
    std::set<uint32_t> seen;
    for (int st = 0; st < kPadStyles; ++st)
        for (int i = 0; i < kPadSymbols; ++i) {
            const auto style = static_cast<PadStyle>(st);
            const auto sym = static_cast<PadSymbol>(i);
            CHECK(seen.insert(padCodepoint(sym, style)).second);
            CHECK(padText(sym, style).size() == 3);
            const float w = padSymbolWidth(sym, style);
            int ink = 0, holes = 0;
            for (int y = 0; y < 40; ++y)
                for (int x = 0; x < 40; ++x) {
                    const float px = (static_cast<float>(x) + 0.5f) / 40.0f * w, py = (static_cast<float>(y) + 0.5f) / 40.0f;
                    const bool on = padSymbolInk(sym, style, px, py);
                    ink += on ? 1 : 0;
                    const float cx = px - w * 0.5f, cy = py - 0.5f;
                    if (!on && cx * cx + cy * cy < 0.16f) ++holes;
                }
            CHECK(ink > 300);
            if (padSymbolLetters(sym, style).empty()) CHECK(holes > 20); // A shape is cut out of it
        }
    CHECK(padSymbolLetters(PadSymbol::A, PadStyle::Nintendo) == "B"); // The lowest button there
    CHECK(padText(PadSymbol::A, PadStyle::Xbox) == "\xEE\x84\x80");
}

TEST_CASE("Labels swap the key for the button", "[pad][ui]") {
    using namespace snooker::ui;
    CHECK(keyLabel("Undo  (U)", false) == "Undo  (U)");
    CHECK(keyLabel("Undo  (U)", true) == "Undo");
    CHECK(keyLabel("推球  (P)", true, "#") == "推球  #");
    CHECK(keyLabel("Stop", true, "#") == "Stop  #");
    const Pad xbox = PadStyle::Xbox;
    const std::string l2 = padText(PadSymbol::L2, *xbox);
    CHECK(strokeHint(false, true, xbox).find("Hold " + l2 + " to pull back") == 0);
    CHECK(strokeHint(true, true, xbox) != strokeHint(false, true, xbox));
    CHECK(strokeHint(false, true, xbox).find("button") == std::string::npos);
    CHECK(placeHint().find("mouse") != std::string::npos);
    CHECK(placeHint(xbox).find("mouse") == std::string::npos);
    CHECK(calledPocketLine("Left side", true, xbox).find("Q") == std::string::npos);
}

TEST_CASE("Home screen: every row and chip can be reached without a mouse", "[pad][ui]") {
    using namespace snooker::ui;
    CHECK(stepHomeFocus(kFocusNone, 1, 4) == kFocusGames);
    CHECK(stepHomeFocus(kFocusNone, -1, 4) == kFocusGames);
    int f = kFocusGames;
    for (int i = 0; i < 10; ++i) f = stepHomeFocus(f, 1, 4);
    CHECK(f == 8); // Four tiles, Training, Career, Online, Play
    for (int i = 0; i < 10; ++i) f = stepHomeFocus(f, -1, 4);
    CHECK(f == kFocusControls);
    CHECK(stepHomeChip(f, 1) == kFocusQuit);
    CHECK(stepHomeChip(kFocusQuit, 1) == kFocusQuit);
    CHECK(stepHomeChip(kFocusControls, -1) == kFocusCues);
    CHECK(stepHomeChip(kFocusCues, -1) == kFocusCard);
    CHECK(stepHomeChip(kFocusCard, -1) == kFocusStore);
    CHECK(stepHomeChip(kFocusStore, -1) == kFocusLanguage);
    CHECK(stepHomeFocus(kFocusCard, 1, 4) == kFocusGames);
    CHECK(stepHomeFocus(f, 1, 4) == kFocusGames);

    // The "New here?" card sits between the chips and the games, and is what a new player lands on
    f = stepHomeFocus(kFocusNone, 1, 4, true);
    CHECK(f == kFocusOfferStart);
    CHECK(stepHomeChip(f, 1) == kFocusOfferSkip);
    CHECK(stepHomeChip(kFocusOfferSkip, 1) == kFocusOfferSkip);
    CHECK(stepHomeChip(kFocusOfferSkip, -1) == kFocusOfferStart);
    CHECK(stepHomeChip(kFocusOfferStart, 1, 1) == kFocusOfferStart); // The unfinished match has one button
    CHECK(stepHomeFocus(kFocusOfferSkip, 1, 4, true) == kFocusGames);
    CHECK(stepHomeFocus(kFocusGames, -1, 4, true) == kFocusOfferStart);
    CHECK(stepHomeFocus(kFocusOfferStart, -1, 4, true) == kFocusControls);
    CHECK(stepHomeFocus(kFocusControls, 1, 4, true) == kFocusOfferStart);
    CHECK(stepHomeChip(kFocusLanguage, -1) == kFocusLanguage);

    // The newer version, beside the name: only while there is one
    CHECK(stepHomeChip(kFocusLanguage, -1, 2, true) == kFocusUpdate);
    CHECK(stepHomeChip(kFocusUpdate, -1, 2, true) == kFocusUpdate);
    CHECK(stepHomeChip(kFocusUpdate, 1, 2, true) == kFocusLanguage);
    CHECK(stepHomeChip(kFocusOfferStart, -1, 2, true) == kFocusOfferStart);
    CHECK(stepHomeFocus(kFocusUpdate, 1, 4) == kFocusGames);
    CHECK(stepHomeFocus(kFocusUpdate, 1, 4, true) == kFocusOfferStart);
    CHECK(stepHomeFocus(kFocusUpdate, -1, 4) == kFocusUpdate);
}
