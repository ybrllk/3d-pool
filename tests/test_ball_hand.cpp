// Practice: arranging the balls with a pointer, whatever moves it.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/input/ball_hand.hpp"
#include "app/input/esc_router.hpp"
#include "app/input/pad_play.hpp"
#include "app/ui/hud_layout.hpp"
#include "core/match_controller.hpp"

using namespace snooker;
using namespace snooker::input;
using Catch::Approx;

namespace {

struct Table {
    MatchController mc;
    BallHand hand;
    PlacementBounds bounds{};
    double R = 0.0;

    explicit Table(GameRulesetType type = GameRulesetType::Heyball) {
        MatchConfig c{};
        c.ruleset = type;
        c.playMode = PlayMode::FreePractice;
        mc.startMatch(c);
        const TableSpec& s = mc.geometry().spec();
        R = s.ballRadius;
        bounds = {s.halfWidth(), s.halfLength(), R};
    }
    Vec2 where(int id) const {
        const Vec3& p = mc.table().balls[static_cast<std::size_t>(id)].pos;
        return {p.x, p.z};
    }
    // The controller's right stick for a while, as the game reads it
    void stick(double x, double y, double seconds) {
        PadFrame f{};
        f.connected = true;
        f.right = {x, y};
        for (int i = 0; i < static_cast<int>(seconds * 60.0); ++i) {
            PlacementInput in{};
            in.dt = 1.0 / 60.0;
            padPlacement(f, in);
            const Vec2 to = hand.move(in, bounds);
            if (hand.held() >= 0) mc.moveBallInPractice(hand.held(), to);
        }
    }
};

} // namespace

TEST_CASE("Moving balls: a stick picks up a ball, carries it and puts it down", "[practice][hand]") {
    Table t;
    const Vec2 from = t.where(9);
    t.hand.begin({from.x + 1.5 * t.R, from.z}); // Beside it, but near enough
    REQUIRE(t.hand.active());
    const int id = t.hand.over(t.mc.table(), t.R);
    REQUIRE(id >= 0);
    REQUIRE(t.hand.pickUp(t.mc.table(), t.R));
    CHECK(t.hand.held() == id);
    CHECK(t.hand.at().x == Approx(t.where(id).x)); // No jump: it starts from where the ball is
    t.stick(0.0, -1.0, 0.8);
    const Vec2 now = t.where(id);
    CHECK((now - t.hand.home()).length() > 0.2);
    t.hand.putDown(t.mc.table());
    CHECK(t.hand.held() == -1);
    CHECK(t.hand.active()); // Ready for the next ball
    CHECK(t.hand.over(t.mc.table(), t.R) == id);
}

TEST_CASE("Moving balls: nothing near, nothing picked up", "[practice][hand]") {
    Table t;
    t.hand.begin({0.3, 0.3});
    CHECK(t.hand.over(t.mc.table(), t.R) == -1);
    CHECK_FALSE(t.hand.pickUp(t.mc.table(), t.R));
    CHECK(t.hand.held() == -1);
    t.mc.moveBallInPractice(3, {0.3, 0.3});
    CHECK(t.hand.over(t.mc.table(), t.R) == 3);
    t.hand.end();
    CHECK_FALSE(t.hand.active());
}

TEST_CASE("Moving balls: over another ball it waits at the last free spot", "[practice][hand]") {
    Table t;
    REQUIRE(t.mc.moveBallInPractice(1, {0.0, 0.3}));
    REQUIRE(t.mc.moveBallInPractice(2, {0.2, 0.3}));
    t.hand.begin({0.0, 0.3});
    REQUIRE(t.hand.pickUp(t.mc.table(), t.R));
    REQUIRE(t.hand.held() == 1);
    for (int i = 0; i < 400 && t.hand.at().x < 0.2; ++i) t.stick(0.5, 0.0, 0.02);
    const double gap = (t.where(1) - t.where(2)).length();
    CHECK(gap >= 2.0 * t.R - 1e-9);
    CHECK(gap < 2.0 * t.R + 0.02);
    for (int i = 0; i < 400 && t.hand.at().x < 0.4; ++i) t.stick(0.5, 0.0, 0.02);
    CHECK(t.where(1).x > 0.35); // And on past it
}

TEST_CASE("Moving balls: any ball goes back to where it came from, even into the rack", "[practice][hand]") {
    for (const auto type : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::Snooker}) {
        Table t(type);
        for (const BallState& b : t.mc.table().balls) {
            if (!pool::isOnTable(b) || b.id == kCueBallId) continue;
            CAPTURE(static_cast<int>(type), b.id);
            const Vec2 home = t.where(b.id);
            t.hand.begin(home);
            REQUIRE(t.hand.pickUp(t.mc.table(), t.R));
            REQUIRE(t.hand.held() == b.id);
            REQUIRE(t.mc.moveBallInPractice(b.id, {0.41, 0.37}));
            CHECK(t.mc.moveBallInPractice(b.id, t.hand.home()));
            CHECK((t.where(b.id) - home).length() < 1e-12);
        }
    }
}

TEST_CASE("Moving balls: Esc belongs to it, and the hints name the buttons", "[practice][hand][ui]") {
    EscContext c{};
    c.playing = true;
    c.movingBalls = true;
    CHECK(routeEscape(c) == EscAction::StopMoving);
    c.paused = true;
    CHECK(routeEscape(c) == EscAction::Resume);
    c.controlsOpen = true;
    CHECK(routeEscape(c) == EscAction::CloseControls);

    CHECK(ui::movingHint(ui::Moving::Off).empty());
    CHECK(ui::movingHint(ui::Moving::Point).find("Esc") != std::string::npos);
    CHECK(ui::movingHint(ui::Moving::Over).find("Click") == 0);
    CHECK(ui::movingHint(ui::Moving::Held, PadStyle::Xbox).find("Esc") == std::string::npos);
    CHECK(ui::movingHint(ui::Moving::Held, PadStyle::Xbox).find(ui::padText(ui::PadSymbol::B, PadStyle::Xbox)) != std::string::npos);
    CHECK_FALSE(ui::movingHint(ui::Moving::NoRoom).empty());
}
