#include "core/snooker_rules.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace snooker {

namespace {
constexpr double kTouchingMargin = 0.0008; // 0.8 mm touching ball tolerance

BallColor nextClearanceColor(const TableState& table) {
    constexpr std::array<std::pair<int, BallColor>, 6> kOrder = {{
        {kYellowId, BallColor::Yellow},
        {kGreenId,  BallColor::Green},
        {kBrownId,  BallColor::Brown},
        {kBlueId,   BallColor::Blue},
        {kPinkId,   BallColor::Pink},
        {kBlackId,  BallColor::Black}
    }};
    for (const auto& [id, col] : kOrder) {
        if (table.balls[id].inTable && !table.balls[id].pocketed) {
            return col;
        }
    }
    return BallColor::Black;
}

bool segmentIntersectsCircle(const Vec2& a, const Vec2& b, const Vec2& c, double radius) {
    const Vec2 ab = b - a;
    const double lenSq = ab.lengthSq();
    if (lenSq < 1e-12) return (c - a).lengthSq() < radius * radius;
    double t = (c - a).dot(ab) / lenSq;
    t = std::clamp(t, 0.0, 1.0);
    Vec2 closest = a + ab * t;
    return (c - closest).lengthSq() < radius * radius;
}
} // namespace

SnookerRules::SnookerRules(const TableGeometry& geometry) : geom_(geometry) {}

void SnookerRules::startNewFrame(FrameState& frame, TableState& table, int breakerPlayer) const {
    table = geom_.createStandardRack();
    frame = FrameState{};
    frame.activePlayer = breakerPlayer;
    frame.ballOn = BallOnType::Red;
    frame.specificColorOn = BallColor::Yellow;
    frame.nominatedColor = BallColor::Black;
    frame.phase = TurnPhase::PlaceCueInD;
    frame.isBreakOffShot = true;
    frame.statusBanner = "Place cue ball in the D to break off";
    updatePreShotState(frame, table);
}

void SnookerRules::startPracticeDrill(FrameState& frame, TableState& table, PracticeDrill drill) const {
    table = geom_.createPracticeDrill(drill);
    frame = FrameState{};
    frame.activePlayer = 0;

    if (drill == PracticeDrill::ColorsClearance) {
        frame.ballOn = BallOnType::SpecificColor;
        frame.specificColorOn = BallColor::Yellow;
        frame.phase = TurnPhase::PlaceCueInD;
        frame.isBreakOffShot = false;
        frame.statusBanner = "Colors Clearance Drill - Place cue ball in D (Yellow on)";
    } else if (drill == PracticeDrill::LineUpDrill) {
        frame.ballOn = BallOnType::Red;
        frame.phase = TurnPhase::Aiming;
        frame.isBreakOffShot = false;
        frame.statusBanner = "Line-Up Drill - Pot Red, then nominate a Color";
    } else {
        frame.ballOn = BallOnType::Red;
        frame.phase = TurnPhase::PlaceCueInD;
        frame.isBreakOffShot = true;
        frame.statusBanner = "Solo Practice - Place cue ball in the D";
    }
    updatePreShotState(frame, table);
}

int SnookerRules::remainingReds(const TableState& table) const {
    int count = 0;
    for (int id = kFirstRedId; id <= kLastRedId; ++id) {
        if (table.balls[id].inTable && !table.balls[id].pocketed) {
            ++count;
        }
    }
    return count;
}

int SnookerRules::currentBallOnValue(const FrameState& frame) const {
    switch (frame.ballOn) {
        case BallOnType::Red:           return 1;
        case BallOnType::AnyColor:      return ballPointValue(frame.nominatedColor);
        case BallOnType::SpecificColor: return ballPointValue(frame.specificColorOn);
    }
    return 1;
}

int SnookerRules::pointsRemainingOnTable(const FrameState& frame, const TableState& table) const {
    int reds = remainingReds(table);
    int pts = reds * 8; // Each remaining red can be followed by a black (1 + 7)

    // If player is currently on AnyColor (just potted a red), an extra 7 pts (Black) is available
    if (frame.ballOn == BallOnType::AnyColor) {
        pts += 7;
    }

    // Add remaining clearance colors on table (Yellow=2..Black=7 => sum 27)
    for (int id = kYellowId; id <= kBlackId; ++id) {
        if (table.balls[id].inTable && !table.balls[id].pocketed) {
            pts += ballPointValue(table.balls[id].color);
        }
    }

    if (frame.isRespottedBlack) {
        return 7;
    }
    return pts;
}

bool SnookerRules::isBallOn(const FrameState& frame, const BallState& ball) const {
    if (!ball.inTable || ball.pocketed || ball.id == kCueBallId) return false;
    if (frame.freeBallActive && frame.freeBallNominatedId == ball.id) return true;

    switch (frame.ballOn) {
        case BallOnType::Red:
            return ball.color == BallColor::Red;
        case BallOnType::AnyColor:
            if (frame.manualNomination) {
                return ball.color == frame.nominatedColor;
            }
            return isColorBall(ball.color);
        case BallOnType::SpecificColor:
            return ball.color == frame.specificColorOn;
    }
    return false;
}

TouchingBallInfo SnookerRules::detectTouchingBall(const FrameState& frame,
                                                  const TableState& table) const {
    TouchingBallInfo info{};
    const auto& cue = table.cueBall();
    if (!cue.inTable || cue.pocketed) return info;

    const double threshold = 2.0 * geom_.spec().ballRadius + kTouchingMargin;
    const double thresholdSq = threshold * threshold;
    double bestDistSq = thresholdSq;

    for (const auto& b : table.balls) {
        if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
        double dx = b.pos.x - cue.pos.x;
        double dz = b.pos.z - cue.pos.z;
        double d2 = dx * dx + dz * dz;
        if (d2 <= bestDistSq) {
            bestDistSq = d2;
            info.isTouching = true;
            info.ballId = b.id;
            info.color = b.color;
            info.isBallOn = isBallOn(frame, b);
        }
    }
    return info;
}

bool SnookerRules::hasDirectExtremeEdgeSight(const TableState& table, const BallState& target,
                                             const FrameState& frame) const {
    const auto& cue = table.cueBall();
    if (!cue.inTable || cue.pocketed) return false;

    const double R = geom_.spec().ballRadius;
    const double twoR = 2.0 * R;
    const Vec2 C{cue.pos.x, cue.pos.z};
    const Vec2 T{target.pos.x, target.pos.z};
    const Vec2 D = T - C;
    const double dist = D.length();
    if (dist <= twoR + 1e-4) return true; // Touching ball is directly hittable

    // Extreme left and right ghost-ball centers for thin contact on both edges of `target`
    const double ratio = std::min(0.995, (twoR - 0.0005) / dist);
    const double alpha = std::asin(ratio);
    const double baseAngle = std::atan2(D.z, D.x);
    const double segLen = std::sqrt(std::max(0.0, dist * dist - (twoR - 0.0005) * (twoR - 0.0005)));

    auto pathClear = [&](double angle) -> bool {
        Vec2 ghost{C.x + std::cos(angle) * segLen, C.z + std::sin(angle) * segLen};
        for (const auto& other : table.balls) {
            if (!other.inTable || other.pocketed) continue;
            if (other.id == kCueBallId || other.id == target.id) continue;
            // WPBSA Rule 3.12: Free ball requires obstruction by a ball NOT "on"
            if (isBallOn(frame, other)) continue;
            Vec2 B{other.pos.x, other.pos.z};
            if (segmentIntersectsCircle(C, ghost, B, twoR - 0.0004)) {
                return false;
            }
        }
        return true;
    };

    return pathClear(baseAngle + alpha) && pathClear(baseAngle - alpha);
}

bool SnookerRules::isSnookered(const FrameState& frame, const TableState& table) const {
    const auto& cue = table.cueBall();
    if (!cue.inTable || cue.pocketed) return false;

    // Temporarily evaluate against real balls "on" (ignoring freeBallNominatedId)
    FrameState realFrame = frame;
    realFrame.freeBallActive = false;
    realFrame.freeBallNominatedId = -1;
    realFrame.manualNomination = false;

    bool anyBallOnExists = false;
    for (const auto& b : table.balls) {
        if (!isBallOn(realFrame, b)) continue;
        anyBallOnExists = true;
        if (hasDirectExtremeEdgeSight(table, b, realFrame)) {
            return false; // At least one ball "on" has full clear sight on both extreme edges
        }
    }
    return anyBallOnExists;
}

void SnookerRules::updatePreShotState(FrameState& frame, const TableState& table) const {
    frame.touching = detectTouchingBall(frame, table);
    frame.wasSnookeredBeforeShot = isSnookered(frame, table);
}

void SnookerRules::updateAutoNomination(FrameState& frame, const TableState& table,
                                        double aimYaw) const {
    if (frame.ballOn != BallOnType::AnyColor || frame.manualNomination) return;

    const auto& cue = table.cueBall();
    if (!cue.inTable || cue.pocketed) return;

    const Vec2 origin{cue.pos.x, cue.pos.z};
    const Vec2 dir{std::sin(aimYaw), -std::cos(aimYaw)};

    double bestPerp = std::numeric_limits<double>::max();
    BallColor bestColor = frame.nominatedColor;

    for (int id = kYellowId; id <= kBlackId; ++id) {
        const auto& b = table.balls[id];
        if (!b.inTable || b.pocketed) continue;
        Vec2 rel{b.pos.x - origin.x, b.pos.z - origin.z};
        double along = rel.dot(dir);
        if (along <= 0.0) continue;
        Vec2 perp = rel - dir * along;
        double perpDist = perp.length();
        // Slight preference for closer balls if two colors align
        double score = perpDist + 0.005 * along;
        if (score < bestPerp) {
            bestPerp = score;
            bestColor = b.color;
        }
    }
    frame.nominatedColor = bestColor;
}

void SnookerRules::nominateColor(FrameState& frame, BallColor color) const {
    if (!isColorBall(color)) return;
    if (frame.ballOn == BallOnType::AnyColor) {
        frame.nominatedColor = color;
        frame.manualNomination = true;
    }
}

bool SnookerRules::nominateFreeBall(FrameState& frame, const TableState& table, int ballId) const {
    if (!frame.freeBallActive) return false;
    if (ballId <= kCueBallId || ballId >= kMaxBalls) return false;
    const auto& b = table.balls[ballId];
    if (!b.inTable || b.pocketed) return false;
    // Free ball must be a ball NOT normally "on"
    FrameState temp = frame;
    temp.freeBallActive = false;
    temp.freeBallNominatedId = -1;
    if (isBallOn(temp, b)) return false;

    frame.freeBallNominatedId = ballId;
    return true;
}

void SnookerRules::recordPreShotSnapshot(FrameState& frame, const TableState& table) const {
    frame.preShotTable = table;
    frame.preShotBallOn = frame.ballOn;
    frame.preShotSpecificColor = frame.specificColorOn;
    updatePreShotState(frame, table);
}

void SnookerRules::respotColorBall(TableState& table, int ballId) const {
    if (ballId < kYellowId || ballId > kBlackId) return;
    BallState& b = table.balls[ballId];
    Vec2 spot = geom_.findRespotPosition(table, b.color, ballId);
    b.pos = {spot.x, geom_.spec().ballRadius, spot.z};
    b.vel = {0.0, 0.0, 0.0};
    b.angVel = {0.0, 0.0, 0.0};
    b.pocketed = false;
    b.inTable = true;
    b.pocketIndex = -1;
    b.dropAnim = 0.0;
}

void SnookerRules::advanceNextBallOnAfterClearance(FrameState& frame,
                                                   const TableState& table) const {
    if (remainingReds(table) > 0) {
        frame.ballOn = BallOnType::Red;
    } else {
        frame.ballOn = BallOnType::SpecificColor;
        frame.specificColorOn = nextClearanceColor(table);
    }
}

void SnookerRules::triggerRespottedBlack(FrameState& frame, TableState& table,
                                         int nextPlayer) const {
    frame.isRespottedBlack = true;
    frame.activePlayer = nextPlayer;
    frame.currentBreak = 0;
    frame.ballOn = BallOnType::SpecificColor;
    frame.specificColorOn = BallColor::Black;
    frame.freeBallActive = false;
    frame.freeBallNominatedId = -1;
    frame.manualNomination = false;

    // Respot Black on its spot and give Cue Ball in the D
    respotColorBall(table, kBlackId);
    BallState& cue = table.cueBall();
    Vec2 dSpot = geom_.spotForColor(BallColor::Cue);
    cue.pos = {dSpot.x, geom_.spec().ballRadius, dSpot.z};
    cue.vel = {0.0, 0.0, 0.0};
    cue.angVel = {0.0, 0.0, 0.0};
    cue.pocketed = false;
    cue.inTable = true;
    cue.dropAnim = 0.0;

    frame.phase = TurnPhase::PlaceCueInD;
    frame.statusBanner = "SCORES TIED - Re-Spotted Black! Place cue ball in D";
}

void SnookerRules::evaluateShot(FrameState& frame, TableState& table,
                                const ShotTelemetry& telemetry) const {
    const int striker = frame.activePlayer;
    const int opponent = 1 - striker;
    const int ptsRemBefore = pointsRemainingOnTable(frame, frame.preShotTable);
    const int scoreDiffBefore = std::abs(frame.scores[0] - frame.scores[1]);
    const bool wasFinalBlack =
        (frame.ballOn == BallOnType::SpecificColor && frame.specificColorOn == BallColor::Black) ||
        frame.isRespottedBlack;

    FoulInfo foul{};
    foul.offenderPlayer = striker;

    auto registerFoul = [&](int involvedVal, const std::string& reason, bool missEligible = false) {
        if (!foul.occurred) {
            foul.reason = reason;
        }
        foul.occurred = true;
        int ballOnVal = currentBallOnValue(frame);
        foul.penaltyPoints = std::max({foul.penaltyPoints, 4, ballOnVal, involvedVal});
        if (missEligible) foul.isMissEligible = true;
    };

    // Determine effective first-hit ball (respecting WPBSA Touching Ball rule)
    int effectiveFirstHit = telemetry.firstHitBallId;
    if (frame.touching.isTouching && frame.touching.isBallOn) {
        if (telemetry.touchingBallMoved) {
            registerFoul(ballPointValue(frame.touching.color),
                         "Foul: Push shot (moved touching ball)", false);
        } else if (effectiveFirstHit == -1) {
            // Playing cleanly away from a touching ball "on" counts as legally hitting it!
            effectiveFirstHit = frame.touching.ballId;
        }
    }

    // 1. Check In-Off (Cue ball pocketed)
    if (telemetry.cueBallPocketed) {
        foul.cueInOff = true;
        registerFoul(currentBallOnValue(frame), "Foul: Cue ball potted (In-Off)", false);
    }

    // 2. Check First Contact
    if (effectiveFirstHit == -1) {
        registerFoul(currentBallOnValue(frame), "Foul: Failed to hit a ball on", true);
    } else {
        const BallState& hitBall = table.balls[effectiveFirstHit];
        bool legalHit = false;
        if (frame.freeBallActive && frame.freeBallNominatedId == hitBall.id) {
            legalHit = true;
        } else if (frame.ballOn == BallOnType::Red) {
            legalHit = (hitBall.color == BallColor::Red);
        } else if (frame.ballOn == BallOnType::AnyColor) {
            // If manually nominated, must hit nominated color; otherwise hitting any color selects it
            if (frame.manualNomination) {
                legalHit = (hitBall.color == frame.nominatedColor);
            } else if (isColorBall(hitBall.color)) {
                frame.nominatedColor = hitBall.color;
                legalHit = true;
            }
        } else if (frame.ballOn == BallOnType::SpecificColor) {
            legalHit = (hitBall.color == frame.specificColorOn);
        }

        if (!legalHit) {
            registerFoul(ballPointValue(hitBall.color),
                         std::string("Foul: Hit ") + ballColorName(hitBall.color) + " first",
                         true);
        }
    }

    // 3. Check Pocketed Object Balls
    int legalPottedCount = 0;
    int pointsScored = 0;
    bool pottedFreeBall = false;
    std::vector<int> colorsToRespot;

    for (int id : telemetry.pocketedBallIds) {
        const BallState& b = table.balls[id];
        if (frame.freeBallActive && id == frame.freeBallNominatedId) {
            pottedFreeBall = true;
            ++legalPottedCount;
            pointsScored += currentBallOnValue(frame);
            if (isColorBall(b.color)) colorsToRespot.push_back(id);
            continue;
        }

        bool legalPot = false;
        if (frame.ballOn == BallOnType::Red) {
            legalPot = (b.color == BallColor::Red);
        } else if (frame.ballOn == BallOnType::AnyColor) {
            // Only the single nominated color may be potted
            legalPot = (b.color == frame.nominatedColor);
        } else if (frame.ballOn == BallOnType::SpecificColor) {
            legalPot = (b.color == frame.specificColorOn);
        }

        if (legalPot) {
            ++legalPottedCount;
            pointsScored += ballPointValue(b.color);
            // Colors potted during the red/color cycle (AnyColor) MUST be respotted
            if (frame.ballOn == BallOnType::AnyColor && isColorBall(b.color)) {
                colorsToRespot.push_back(id);
            }
        } else {
            registerFoul(ballPointValue(b.color),
                         std::string("Foul: Potted ") + ballColorName(b.color) + " out of turn",
                         false);
            if (isColorBall(b.color)) {
                colorsToRespot.push_back(id);
            }
        }
    }

    // If a foul occurred, ALL pocketed colors (even the nominated one) must be respotted,
    // while reds stay pocketed (unless Foul & a Miss restores positions later).
    if (foul.occurred) {
        for (int id : telemetry.pocketedBallIds) {
            if (isColorBall(table.balls[id].color) &&
                std::find(colorsToRespot.begin(), colorsToRespot.end(), id) == colorsToRespot.end()) {
                colorsToRespot.push_back(id);
            }
        }
    }

    // Respot queued colors (WPBSA order: highest value first if multiple colors were pocketed)
    std::sort(colorsToRespot.begin(), colorsToRespot.end(), std::greater<int>());
    for (int id : colorsToRespot) {
        respotColorBall(table, id);
    }

    // Also respot Free Ball if it was a red? Wait: WPBSA Rule 3.12(c): A free ball is ALWAYS respotted.
    if (pottedFreeBall && frame.freeBallNominatedId >= kFirstRedId &&
        frame.freeBallNominatedId <= kLastRedId) {
        // Rare case (free ball nominated as a red): respot back near its pre-shot position
        BallState& fb = table.balls[frame.freeBallNominatedId];
        fb.pos = frame.preShotTable.balls[frame.freeBallNominatedId].pos;
        fb.pocketed = false;
        fb.inTable = true;
        fb.dropAnim = 0.0;
    }

    frame.isBreakOffShot = false;
    frame.manualNomination = false;

    // -----------------------------------------------------------------------
    // Outcome Branch A: FOUL
    // -----------------------------------------------------------------------
    if (foul.occurred) {
        frame.scores[opponent] += foul.penaltyPoints;
        frame.currentBreak = 0;
        frame.freeBallActive = false;
        frame.freeBallNominatedId = -1;

        // Check Re-spotted Black / Final Black frame end on foul
        if (wasFinalBlack && remainingReds(table) == 0) {
            // Only Black was on the table
            bool onlyBlackLeft = true;
            for (int id = kYellowId; id < kBlackId; ++id) {
                if (table.balls[id].inTable && !table.balls[id].pocketed) onlyBlackLeft = false;
            }
            if (onlyBlackLeft) {
                if (frame.scores[0] == frame.scores[1]) {
                    frame.lastFoul = foul;
                    triggerRespottedBlack(frame, table, opponent);
                    return;
                }
                frame.phase = TurnPhase::FrameOver;
                frame.frameWinner = (frame.scores[0] > frame.scores[1]) ? 0 : 1;
                frame.lastFoul = foul;
                frame.statusBanner = foul.reason + " - Frame won by Player " +
                                     std::to_string(frame.frameWinner + 1);
                return;
            }
        }

        // Advance next ball "on" for the incoming turn
        advanceNextBallOnAfterClearance(frame, table);

        // Determine if Foul & a Miss applies (neither player needed snookers before/after foul)
        const int ptsRemAfter = pointsRemainingOnTable(frame, table);
        const int scoreDiffAfter = std::abs(frame.scores[0] - frame.scores[1]);
        const bool snookersNeeded = (scoreDiffBefore > ptsRemBefore) || (scoreDiffAfter > ptsRemAfter);
        if (snookersNeeded) {
            foul.isMissEligible = false;
        }

        // WPBSA 3-Consecutive-Misses Rule (when NOT snookered before the shot)
        if (frame.threeMissRuleEnabled && foul.isMissEligible && !frame.wasSnookeredBeforeShot) {
            ++frame.consecutiveMisses;
            if (frame.consecutiveMisses == 2) {
                foul.twoMissWarning = true;
            } else if (frame.consecutiveMisses >= 3) {
                foul.frameForfeitedByThreeMisses = true;
                frame.lastFoul = foul;
                frame.phase = TurnPhase::FrameOver;
                frame.frameWinner = opponent;
                frame.statusBanner = "3 Consecutive Misses (un-snookered) - Frame forfeited to Player " +
                                     std::to_string(opponent + 1);
                return;
            }
        } else {
            frame.consecutiveMisses = 0;
        }

        // Check Free Ball eligibility for opponent (only when cue ball remained on table)
        if (!foul.cueInOff) {
            foul.freeBallAvailable = isSnookered(frame, table);
        }

        frame.lastFoul = foul;
        frame.activePlayer = opponent;
        frame.phase = TurnPhase::FoulDecision;

        std::ostringstream oss;
        oss << foul.reason << " (+" << foul.penaltyPoints << " pts to P" << (opponent + 1) << ")";
        if (foul.twoMissWarning) oss << " | WARNING: 2nd Miss!";
        if (foul.freeBallAvailable) oss << " | FREE BALL available";
        frame.statusBanner = oss.str();
        return;
    }

    // -----------------------------------------------------------------------
    // Outcome Branch B: LEGAL SHOT
    // -----------------------------------------------------------------------
    frame.consecutiveMisses = 0;
    frame.lastFoul = FoulInfo{};
    frame.freeBallActive = false;
    frame.freeBallNominatedId = -1;

    if (legalPottedCount > 0) {
        frame.scores[striker] += pointsScored;
        frame.currentBreak += pointsScored;
        if (frame.currentBreak > frame.highestBreak[striker]) {
            frame.highestBreak[striker] = frame.currentBreak;
        }

        // Final Black potted -> check tie (Re-spotted Black) or Frame Win
        if (wasFinalBlack) {
            if (frame.scores[0] == frame.scores[1]) {
                triggerRespottedBlack(frame, table, opponent);
                return;
            }
            frame.phase = TurnPhase::FrameOver;
            frame.frameWinner = (frame.scores[0] > frame.scores[1]) ? 0 : 1;
            frame.statusBanner = "Final Black potted - Player " +
                                 std::to_string(frame.frameWinner + 1) + " wins the frame!";
            return;
        }

        // Transition ballOn for continuing break
        if (frame.ballOn == BallOnType::Red) {
            frame.ballOn = BallOnType::AnyColor;
            frame.nominatedColor = BallColor::Black;
            frame.statusBanner = "Break: " + std::to_string(frame.currentBreak) + " - Color on";
        } else if (frame.ballOn == BallOnType::AnyColor) {
            advanceNextBallOnAfterClearance(frame, table);
            frame.statusBanner = "Break: " + std::to_string(frame.currentBreak) +
                                 (frame.ballOn == BallOnType::Red
                                      ? " - Red on"
                                      : std::string(" - ") + ballColorName(frame.specificColorOn) + " on");
        } else {
            // Clearance color potted
            advanceNextBallOnAfterClearance(frame, table);
            frame.statusBanner = "Break: " + std::to_string(frame.currentBreak) +
                                 " - " + ballColorName(frame.specificColorOn) + " on";
        }

        frame.phase = TurnPhase::Aiming;
        updatePreShotState(frame, table);
    } else {
        // Legal safety / miss - turn passes to opponent
        frame.currentBreak = 0;
        frame.activePlayer = opponent;
        advanceNextBallOnAfterClearance(frame, table);
        frame.phase = TurnPhase::Aiming;
        updatePreShotState(frame, table);

        frame.statusBanner = "Player " + std::to_string(opponent + 1) + "'s turn - " +
                             (frame.ballOn == BallOnType::Red
                                  ? std::string("Red on")
                                  : std::string(ballColorName(frame.specificColorOn)) + " on");
    }
}

void SnookerRules::applyTimeFoul(FrameState& frame, TableState& table) const {
    const int offender = frame.activePlayer;
    const int opponent = 1 - offender;

    FoulInfo foul{};
    foul.occurred = true;
    foul.penaltyPoints = std::max(4, currentBallOnValue(frame));
    foul.reason = "Foul: Shot clock expired";
    foul.offenderPlayer = offender;
    foul.isMissEligible = false;                       // No shot was played: nothing to restore
    foul.cueInOff = (frame.phase == TurnPhase::PlaceCueInD); // Cue ball still in hand

    frame.scores[opponent] += foul.penaltyPoints;
    frame.currentBreak = 0;
    frame.consecutiveMisses = 0;
    frame.freeBallActive = false;
    frame.freeBallNominatedId = -1;

    if (frame.isRespottedBlack) {
        frame.lastFoul = foul;
        frame.phase = TurnPhase::FrameOver;
        frame.frameWinner = opponent;
        frame.statusBanner = foul.reason + " on the re-spotted black - Player " +
                             std::to_string(opponent + 1) + " wins the frame";
        return;
    }

    // After any foul the incoming player is on a red while reds remain.
    advanceNextBallOnAfterClearance(frame, table);
    if (!foul.cueInOff) foul.freeBallAvailable = isSnookered(frame, table);

    frame.lastFoul = foul;
    frame.activePlayer = opponent;
    frame.phase = TurnPhase::FoulDecision;
    frame.statusBanner = foul.reason + " (+" + std::to_string(foul.penaltyPoints) + " pts to P" +
                         std::to_string(opponent + 1) + ")" +
                         (foul.freeBallAvailable ? " | FREE BALL available" : "");
}

void SnookerRules::applyFoulChoice(FrameState& frame, TableState& table, FoulChoice choice) const {
    if (frame.phase != TurnPhase::FoulDecision) return;

    const int offender = frame.lastFoul.offenderPlayer;
    const int nonOffender = 1 - offender;

    if (choice == FoulChoice::RestoreAndReplay && frame.lastFoul.isMissEligible) {
        // Restore exact pre-shot table & ball-on state; offender must play again
        table = frame.preShotTable;
        frame.ballOn = frame.preShotBallOn;
        frame.specificColorOn = frame.preShotSpecificColor;
        frame.activePlayer = offender;
        frame.freeBallActive = false;
        frame.freeBallNominatedId = -1;
        frame.phase = TurnPhase::Aiming;
        updatePreShotState(frame, table);
        frame.statusBanner = "Foul & a Miss — Positions restored; Player " +
                             std::to_string(offender + 1) + " to replay";
        return;
    }

    if (choice == FoulChoice::MakeOpponentPlay) {
        frame.activePlayer = offender;
        frame.freeBallActive = false;
        frame.freeBallNominatedId = -1;
    } else {
        // PlayFromHere
        frame.activePlayer = nonOffender;
        frame.freeBallActive = frame.lastFoul.freeBallAvailable;
        frame.freeBallNominatedId = -1;
    }

    if (frame.lastFoul.cueInOff) {
        // Restore cue ball into D for placement
        BallState& cue = table.cueBall();
        Vec2 dSpot = geom_.spotForColor(BallColor::Cue);
        if (!geom_.isPositionFree(table, dSpot, kCueBallId)) {
            dSpot = {0.0, geom_.spec().baulkLineZ() + 0.14};
        }
        cue.pos = {dSpot.x, geom_.spec().ballRadius, dSpot.z};
        cue.vel = {0.0, 0.0, 0.0};
        cue.angVel = {0.0, 0.0, 0.0};
        cue.pocketed = false;
        cue.inTable = true;
        cue.dropAnim = 0.0;
        frame.phase = TurnPhase::PlaceCueInD;
        frame.statusBanner = "Player " + std::to_string(frame.activePlayer + 1) +
                             " — Place cue ball in the D";
    } else {
        frame.phase = TurnPhase::Aiming;
        updatePreShotState(frame, table);
        frame.statusBanner = "Player " + std::to_string(frame.activePlayer + 1) +
                             (frame.freeBallActive ? " — FREE BALL (select any ball or play ball on)"
                                                   : " to play");
    }
}

} // namespace snooker
