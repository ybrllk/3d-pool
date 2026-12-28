#include "core/ruleset.hpp"

#include "core/american_eightball_rules.hpp"
#include "core/chinese_nineball_rules.hpp"
#include "core/drill_rules.hpp"
#include "core/heyball_rules.hpp"
#include "core/nineball_rules.hpp"
#include "core/snooker_ruleset.hpp"

#include <algorithm>

namespace snooker {

std::unique_ptr<IRuleset> makeRuleset(GameRulesetType type, const TableGeometry& geometry) {
    switch (type) {
        case GameRulesetType::Heyball:  return std::make_unique<HeyballRules>(geometry);
        case GameRulesetType::NineBall: return std::make_unique<NineBallRules>(geometry);
        case GameRulesetType::Snooker:  return std::make_unique<SnookerRuleset>(geometry);
        case GameRulesetType::ChineseNineBall: return std::make_unique<ChineseNineBallRules>(geometry);
        case GameRulesetType::AmericanEightBall: return std::make_unique<AmericanEightBallRules>(geometry);
    }
    return std::make_unique<HeyballRules>(geometry);
}

std::unique_ptr<IRuleset> makeDrillRuleset(GameRulesetType type, const TableGeometry& geometry) {
    if (type == GameRulesetType::Snooker) return std::make_unique<SnookerRuleset>(geometry);
    return std::make_unique<DrillRules>(type, geometry);
}

void IRuleset::startDrill(RulesState& rules, const TableState&) const {
    const ShotClockState clock = rules.shotClock;
    rules = RulesState{};
    rules.shotClock = clock;
    rules.ruleset = type();
    rules.phase = TurnPhase::Aiming;
    rules.isBreakShot = false;
}

namespace {
// Club / Standard pocket cut for a 57.15 mm ball (scaled for others). Standard is the WPA
// pool specification; Club sits between it and the tight JOY tournament cut.
constexpr double kPoolBallDiameter = 0.05715;
constexpr double kClubCorner = 0.100, kClubMiddle = 0.108;
constexpr double kWpaCorner = 0.1143, kWpaMiddle = 0.1270;   // 4.5 in / 5 in
constexpr double kAmericanProCorner = 0.1016, kAmericanProMiddle = 0.1143;   // 4 in / 4.5 in
constexpr double kAmericanClubCorner = 0.1080, kAmericanClubMiddle = 0.1207; // 4.25 in / 4.75 in
constexpr double kWpaCornerNose = 0.010, kWpaMiddleNose = 0.008;
constexpr double kWpaCornerFlareDeg = -7.0;                   // 142 deg corner cut
constexpr double kWpaMiddleFlareDeg = -14.0;                  // 104 deg side cut
constexpr double kWpaCornerShelf = 0.028, kWpaMiddleShelf = 0.006; // WPA 1-2.25 in / 0-0.375 in
} // namespace

TableSpec withPocketSize(TableSpec spec, PocketSize pockets) {
    if (spec.kind == TableKind::American) {
        // The same straight cut in every size. Pro is as narrow as the tightest tournaments play it.
        if (pockets == PocketSize::Pro) spec.cornerMouthWidth = kAmericanProCorner, spec.middleMouthWidth = kAmericanProMiddle;
        if (pockets == PocketSize::Club) spec.cornerMouthWidth = kAmericanClubCorner, spec.middleMouthWidth = kAmericanClubMiddle;
        return spec;
    }
    if (pockets == PocketSize::Pro) return spec;
    const double scale = (2.0 * spec.ballRadius) / kPoolBallDiameter;
    const bool club = pockets == PocketSize::Club;
    spec.cornerMouthWidth = std::max(spec.cornerMouthWidth, (club ? kClubCorner : kWpaCorner) * scale);
    spec.middleMouthWidth = std::max(spec.middleMouthWidth, (club ? kClubMiddle : kWpaMiddle) * scale);
    // WPA pool cut: straight facings narrowing into the pocket, a small rounded nose at each
    // jaw tip, and the hole right behind the jaws.
    spec.cornerKnuckleRadius = kWpaCornerNose * scale;
    spec.middleKnuckleRadius = kWpaMiddleNose * scale;
    spec.cornerJawFlareDeg = kWpaCornerFlareDeg;
    spec.middleJawFlareDeg = kWpaMiddleFlareDeg;
    spec.cornerShelf = kWpaCornerShelf * scale;
    spec.middleShelf = kWpaMiddleShelf * scale;
    return spec;
}

TableSpec tableSpecFor(GameRulesetType type, TableSizeOption size, PocketSize pockets) {
    TableSpec spec = TableSpec::joyQ8Heyball();
    switch (type) {
        case GameRulesetType::Heyball:  spec = TableSpec::joyQ8Heyball(); break;
        case GameRulesetType::AmericanEightBall:
        case GameRulesetType::NineBall: spec = TableSpec::americanNineFoot(); break;
        case GameRulesetType::ChineseNineBall:
            spec = TableSpec::joyQ8NineBall();
            spec.breakBoxSideGap = ChineseNineBallRules::kBreakBoxSideGap;
            break;
        case GameRulesetType::Snooker:
            spec = size == TableSizeOption::WPBSA_12ft ? TableSpec::wpbsa12ftSnooker()
                                                      : TableSpec::joyQ8Snooker();
            break;
    }
    return withPocketSize(spec, pockets);
}

namespace pool {

int countBits(uint32_t mask) {
    int n = 0;
    while (mask) {
        mask &= mask - 1;
        ++n;
    }
    return n;
}

bool isOnTable(const BallState& b) { return b.inTable && !b.pocketed; }

int countOnTable(const TableState& table, BallGroup group) {
    int n = 0;
    for (const auto& b : table.balls) {
        if (b.id != kCueBallId && isOnTable(b) && b.group == group) ++n;
    }
    return n;
}

void restoreToSlate(BallState& b, const Vec2& pos, double radius) {
    b.pos = {pos.x, radius, pos.z};
    b.vel = {0.0, 0.0, 0.0};
    b.angVel = {0.0, 0.0, 0.0};
    b.pocketed = false;
    b.inTable = true;
    b.pocketIndex = -1;
    b.dropAnim = 0.0;
    b.pocketEntryVel = {0.0, 0.0, 0.0};
}

void spotBall(const TableGeometry& geom, TableState& table, int ballId) {
    const TableSpec& s = geom.spec();
    const double R = s.ballRadius;
    const double step = 0.25 * R;
    // Behind the foot spot toward the foot cushion first, then in front of it.
    for (int dir : {-1, +1}) {
        for (double d = 0.0; d < s.playLength; d += step) {
            const Vec2 p{0.0, s.footSpotZ + dir * d};
            if (std::abs(p.z) > s.halfLength() - R - 0.002) break;
            if (geom.isValidTablePosition(p) && geom.isPositionFree(table, p, ballId)) {
                restoreToSlate(table.balls[ballId], p, R);
                return;
            }
        }
    }
    restoreToSlate(table.balls[ballId], {0.0, s.footSpotZ}, R); // Unreachable on a sane table
}

void returnCueBallForPlacement(const TableGeometry& geom, TableState& table, bool kitchenOnly) {
    BallState& cue = table.cueBall();
    if (isOnTable(cue)) return;
    const Vec2 spot = geom.findValidCueBallSpot(kitchenOnly, false, table);
    restoreToSlate(cue, spot, geom.spec().ballRadius);
}

void awardBallInHand(const TableGeometry& geom, RulesState& rules, TableState& table,
                     FoulCause cause, bool kitchenOnly) {
    const int offender = rules.activePlayer;
    rules.calledPocket = -1; // The turn changes hands: no call carries over
    rules.lastFoul.occurred = true;
    rules.lastFoul.offender = offender;
    rules.lastFoul.penaltyPoints = 0;
    rules.lastFoul.cause = cause;
    rules.activePlayer = 1 - offender;
    returnCueBallForPlacement(geom, table, kitchenOnly);
    rules.phase = kitchenOnly ? TurnPhase::BallInHandBehindHeadString : TurnPhase::BallInHandAnywhere;
    rules.notice = {.id = NoticeId::BallInHand, .player = rules.activePlayer, .foul = cause, .kitchen = kitchenOnly};
}

} // namespace pool

} // namespace snooker
