#include "app/opening/opening.hpp"
#include "app/ui/wipe_model.hpp"
#include "core/ruleset.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

using namespace snooker;
using opening::Opening;
using Stage = Opening::Stage;

namespace {

TableGeometry tableFor(GameRulesetType game) {
    return TableGeometry(tableSpecFor(game, game == GameRulesetType::Snooker ? TableSizeOption::WPBSA_12ft : TableSizeOption::JoyQ8_9ft));
}

int moved(const TableState& a, const TableState& b) {
    int n = 0;
    for (std::size_t i = 0; i < a.balls.size(); ++i)
        n += a.balls[i].inTable && b.balls[i].id != kCueBallId && (b.balls[i].pocketed || std::hypot(a.balls[i].pos.x - b.balls[i].pos.x, a.balls[i].pos.z - b.balls[i].pos.z) > 0.03);
    return n;
}

} // namespace

TEST_CASE("Opening: it waits for a press, and the balls lie still", "[opening]") {
    Opening o(tableFor(GameRulesetType::Heyball), GameRulesetType::Heyball, 4);
    const TableState was = o.table();
    for (int i = 0; i < 3600; ++i) o.update(1.0 / 60.0);
    CHECK(o.stage() == Stage::Waiting);
    CHECK(moved(was, o.table()) == 0);
    CHECK(o.events().empty());
    CHECK(o.cover() == 0.0);
}

TEST_CASE("Opening: a press breaks the rack, slowly where it opens, and leads in within two and a half seconds", "[opening]") {
    for (const GameRulesetType game : {GameRulesetType::Heyball, GameRulesetType::Snooker})
        for (const double dt : {1.0 / 240.0, 1.0 / 60.0, 1.0 / 20.0, 0.1}) {
            INFO(static_cast<int>(game) << " " << dt);
            Opening o(tableFor(game), game, 4);
            const TableState was = o.table();
            o.press();
            CHECK(o.stage() == Stage::Breaking);
            double took = 0.0, slowest = 1.0;
            while (o.stage() == Stage::Breaking && took < 10.0) {
                o.update(dt);
                took += dt;
                if (o.sinceHit() >= 0.0) slowest = std::min(slowest, o.speed());
                const input::CamPose v = o.view();
                CHECK(v.position.y > 0.1);
            }
            CHECK(o.stage() == Stage::Over);
            CHECK(o.cover() == 1.0);
            CHECK(took > 1.6);
            CHECK(took < 2.6);
            CHECK(slowest < 0.12);
            CHECK(moved(was, o.table()) >= (game == GameRulesetType::Snooker ? 6 : 10));
            CHECK(o.events().size() > 10);
        }
}

TEST_CASE("Opening: a second press ends it at once", "[opening]") {
    Opening o(tableFor(GameRulesetType::Heyball), GameRulesetType::Heyball, 4);
    o.press();
    o.update(0.1);
    o.press();
    CHECK(o.stage() == Stage::Over);
    CHECK(o.cover() == 1.0);
}

TEST_CASE("Opening: keys that belong to the window do not begin the game", "[opening]") {
    for (const int key : {32, 257, 256, 65, 90, 258, 262, 320}) CHECK(opening::startsGame(key)); // Space, Enter, Esc, letters, Tab, an arrow, a number pad key
    for (const int key : {0, 290, 300, 301, 340, 342, 343, 346, 347, 348, 283, 280}) CHECK_FALSE(opening::startsGame(key));
}

TEST_CASE("Opening: the letters stand until the rack is hit and are gone when it is over", "[opening]") {
    for (int i = 0; i < 10; ++i) {
        const auto still = opening::letterAt(i, 10, -1.0);
        CHECK((still.x == 0.0f && still.y == 0.0f && still.turn == 0.0f && still.alpha == 1.0f));
        CHECK(opening::letterAt(i, 10, opening::kCoverFrom + opening::kCoverFor).alpha == 0.0f);
    }
    CHECK(opening::letterAt(0, 10, 1.0).x < 0.0f);
    CHECK(opening::letterAt(9, 10, 1.0).x > 0.0f);
}

TEST_CASE("Wipe: every game has its ball", "[wipe]") {
    CHECK(ui::wipeBall(GameRulesetType::Heyball) == ui::Wipe::Ball::Eight);
    CHECK(ui::wipeBall(GameRulesetType::NineBall) == ui::Wipe::Ball::Nine);
    CHECK(ui::wipeBall(GameRulesetType::AmericanEightBall) == ui::Wipe::Ball::Eight);
    CHECK(ui::wipeBall(GameRulesetType::ChineseNineBall) == ui::Wipe::Ball::GoldNine);
    CHECK(ui::wipeBall(GameRulesetType::Snooker) == ui::Wipe::Ball::Red);
}

TEST_CASE("Wipe: the ball hides the seam from top to bottom, starts and ends out of sight, and goes one way", "[wipe]") {
    for (const auto& [w, h] : {std::pair{1024.0f, 576.0f}, {1280.0f, 1024.0f}, {1920.0f, 1080.0f}, {3840.0f, 1080.0f}}) {
        INFO(w << " x " << h);
        ui::Wipe wipe = ui::ballWipe(GameRulesetType::NineBall);
        CHECK(ui::ballWipeAt(wipe, w, h).x + ui::ballWipeAt(wipe, w, h).r <= 0.0f);
        float last = -1e9f;
        for (wipe.at = 0.0; wipe.at <= ui::kBallWipe; wipe.at += 0.01) {
            const ui::BallWipe b = ui::ballWipeAt(wipe, w, h);
            CHECK(b.r > 0.5f * h);
            CHECK(b.x > last);
            last = b.x;
        }
        wipe.at = ui::kBallWipe;
        const ui::BallWipe end = ui::ballWipeAt(wipe, w, h);
        CHECK(end.x - end.r >= w);
        for (const float t : end.tail) CHECK(end.x - t >= w); // The colours too
    }
}

TEST_CASE("Wipe: a circle ends with the whole window in it, wherever it opens", "[wipe]") {
    for (const auto& [x, y] : {std::pair{0.5f, 0.5f}, {0.0f, 0.0f}, {1.0f, 0.2f}}) {
        ui::Wipe wipe{};
        wipe.x = x, wipe.y = y;
        wipe.kind = ui::Wipe::Kind::Open;
        CHECK(ui::circleWipeAt(wipe, 1600, 900) == 0.0f);
        wipe.at = ui::kCircleWipe;
        const float far = std::hypot(std::max(x, 1.0f - x) * 1600.0f, std::max(y, 1.0f - y) * 900.0f);
        CHECK(ui::circleWipeAt(wipe, 1600, 900) >= far);
        wipe.kind = ui::Wipe::Kind::Close;
        CHECK(ui::circleWipeAt(wipe, 1600, 900) == 0.0f);
        wipe.at = 0.0;
        CHECK(ui::circleWipeAt(wipe, 1600, 900) >= far);
    }
}

TEST_CASE("Wipe: a frame that took long does not swallow it, and it ends", "[wipe]") {
    ui::Wipe w = ui::ballWipe(GameRulesetType::Heyball);
    ui::advance(w, 2.5);
    CHECK(w.on());
    CHECK(w.at < 0.04);
    for (int i = 0; i < 60; ++i) ui::advance(w, 1.0 / 60.0);
    CHECK_FALSE(w.on());
    ui::advance(w, 1.0);
    CHECK_FALSE(w.on());
}

TEST_CASE("Wipe: which one belongs between two pictures", "[wipe]") {
    using Kind = ui::Wipe::Kind;
    constexpr int kTable = ui::Shown::kTable;
    const ui::Shown home{0, 0, 3, false}, store{1, 4, 3, false}, career{1, 1, 3, false}, story{2, 6, 3, false}, match{kTable, 9, 4, false}, lag{kTable, 9, 4, true};
    CHECK(ui::wipeBetween(home, home) == Kind::None);
    CHECK(ui::wipeBetween(home, store) == Kind::Open);
    CHECK(ui::wipeBetween(store, home) == Kind::Close);
    CHECK(ui::wipeBetween(career, story) == Kind::Open);
    CHECK(ui::wipeBetween(story, career) == Kind::Close);
    CHECK(ui::wipeBetween(home, match) == Kind::Ball);
    CHECK(ui::wipeBetween(home, lag) == Kind::Ball);
    CHECK(ui::wipeBetween(match, home) == Kind::Close);
    ui::Shown next = match;
    next.match = 5;
    CHECK(ui::wipeBetween(match, next) == Kind::Ball); // Another match
    CHECK(ui::wipeBetween(lag, next) == Kind::None);   // The one the lag was for
    ui::Shown behind = store;
    behind.match = 4;
    CHECK(ui::wipeBetween(match, behind) == Kind::Close); // To the store and back to the same match
    CHECK(ui::wipeBetween(behind, match) == Kind::Open);
    ui::Shown laid = story;
    laid.match = 7;
    CHECK(ui::wipeBetween(story, laid) == Kind::None); // Another table behind the same story
}

TEST_CASE("Panels: they come to rest quickly and never go past their place", "[wipe]") {
    CHECK(ui::panelToGo(0.0) == 1.0f);
    CHECK(ui::panelToGo(-1.0) == 1.0f);
    CHECK(ui::panelToGo(ui::kPanelRise) == 0.0f);
    CHECK(ui::panelToGo(9.0) == 0.0f);
    for (double t = 0.0; t < ui::kPanelRise; t += 0.01) CHECK(ui::panelToGo(t + 0.01) < ui::panelToGo(t));
}
