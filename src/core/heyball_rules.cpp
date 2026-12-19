#include "core/heyball_rules.hpp"

#include <algorithm>

namespace snooker {

namespace {

BallGroup opposite(BallGroup g) {
    return g == BallGroup::Solid ? BallGroup::Stripe : BallGroup::Solid;
}

bool isGroupBall(const BallState& b) {
    return b.group == BallGroup::Solid || b.group == BallGroup::Stripe;
}

// Own-group balls still on the table before this shot (on table now + potted this shot).
int groupCountBeforeShot(const TableState& table, const ShotTelemetry& tel, BallGroup group) {
    int n = pool::countOnTable(table, group);
    for (int id : tel.pocketedBallIds) {
        if (id != kCueBallId && table.balls[id].group == group) ++n;
    }
    return n;
}

} // namespace

const char* HeyballRules::groupName(BallGroup g) {
    switch (g) {
        case BallGroup::Solid:  return "Solids";
        case BallGroup::Stripe: return "Stripes";
        case BallGroup::Eight:  return "8-Ball";
        default:                return "Open";
    }
}

void HeyballRules::startFrame(RulesState& rules, TableState& table, int breaker, uint64_t seed,
                              bool practice) const {
    const ShotClockState clock = rules.shotClock;
    rules = RulesState{};
    rules.ruleset = GameRulesetType::Heyball;
    rules.shotClock = clock;
    rules.shotClock.extensionUsed = {false, false};
    rules.shotClock.remainingSeconds = clock.limitSeconds;
    rules.practice = practice;
    rules.breaker = breaker;
    rules.activePlayer = breaker;
    rules.isBreakShot = true;
    rules.tableOpen = true;
    table = geom_.createHeyballRack(seed);
    rules.phase = TurnPhase::BallInHandBehindHeadString;
    rules.statusBanner = "Player " + std::to_string(breaker + 1) +
                         " to break - place the cue ball behind the head string";
}

void HeyballRules::prepareShot(RulesState& rules, const TableState&) const {
    rules.lastFoul = FoulRecord{};
}

void HeyballRules::evaluateShot(RulesState& rules, TableState& table,
                                const ShotTelemetry& tel) const {
    const int striker = rules.activePlayer;
    const int opponent = 1 - striker;
    const bool breakShot = rules.isBreakShot;
    rules.isBreakShot = false;
    rules.lastFoul = FoulRecord{};

    std::string foulReason;
    auto foul = [&](const std::string& reason) {
        if (foulReason.empty()) foulReason = reason;
    };

    bool eightPotted = false;
    std::vector<int> pottedGroupBalls;
    for (int id : tel.pocketedBallIds) {
        if (id == kCueBallId) continue;
        const BallState& b = table.balls[id];
        if (b.group == BallGroup::Eight) eightPotted = true;
        else if (isGroupBall(b)) pottedGroupBalls.push_back(id);
    }

    const BallGroup myGroup = rules.playerGroup[striker];
    const bool groupsAssigned = !rules.tableOpen && myGroup != BallGroup::Cue;
    const int myGroupBefore = groupsAssigned ? groupCountBeforeShot(table, tel, myGroup) : -1;

    if (tel.cueBallPocketed) foul("Scratch - cue ball potted");
    if (tel.ballOffTable) foul("Ball jumped off the table");

    const int first = tel.firstHitBallId;
    if (first < 0) {
        foul("No ball contacted");
    } else if (!breakShot) {
        const BallState& fb = table.balls[first];
        bool legalFirst = false;
        if (!groupsAssigned) {
            legalFirst = isGroupBall(fb); // Open table: any ball except the 8
        } else if (myGroupBefore > 0) {
            legalFirst = (fb.group == myGroup);
        } else {
            legalFirst = (fb.group == BallGroup::Eight);
        }
        if (!legalFirst) {
            foul(std::string("Wrong ball first (") +
                 (fb.group == BallGroup::Eight ? "8-ball" : groupName(fb.group)) + ")");
        }
        // Only a legal pot excuses the rail requirement: own group (or any group ball on an open
        // table). Potting an opponent ball or the 8 does not.
        bool legalPot = false;
        for (int id : pottedGroupBalls) {
            if (!groupsAssigned || table.balls[id].group == myGroup) legalPot = true;
        }
        if (!legalPot && !tel.cushionHitAfterFirstContact) {
            foul("No rail after contact");
        }
    }

    if (breakShot) {
        const int rails = pool::countBits(tel.objectBallsHitRailMask);
        const bool anyPot = eightPotted || !pottedGroupBalls.empty();
        if (!anyPot && rails < 4) {
            foul("Illegal break - fewer than 4 balls reached a rail");
        }
    }

    // --- 8-ball outcomes ---------------------------------------------------------------
    if (eightPotted && breakShot) {
        pool::spotBall(geom_, table, [&] {
            for (const auto& b : table.balls)
                if (b.group == BallGroup::Eight) return b.id;
            return 8;
        }());
        eightPotted = false;
    }
    if (eightPotted) {
        const bool legalWin = foulReason.empty() && groupsAssigned && myGroupBefore == 0;
        rules.frameWinner = legalWin ? striker : opponent;
        rules.phase = TurnPhase::FrameOver;
        if (!foulReason.empty()) {
            rules.lastFoul = {true, 0, striker, foulReason};
        }
        rules.statusBanner = legalWin
                                 ? "8-ball potted - Player " + std::to_string(striker + 1) +
                                       " wins the rack!"
                                 : "8-ball potted " +
                                       std::string(foulReason.empty() ? "early" : "on a foul") +
                                       " - Player " + std::to_string(opponent + 1) + " wins the rack";
        return;
    }

    // --- Fouls -------------------------------------------------------------------------
    if (!foulReason.empty()) {
        // Kitchen ball in hand after any break foul; anywhere otherwise.
        const bool kitchen = breakShot; // Every break foul: ball in hand behind the head string
        pool::awardBallInHand(geom_, rules, table, foulReason, kitchen);
        return;
    }

    // --- Legal shot --------------------------------------------------------------------
    // Group assignment happens on the first legal pot after the break.
    if (!breakShot && !groupsAssigned && !pottedGroupBalls.empty()) {
        // First ball to drop decides when both groups go down on the same shot.
        int firstPotted = pottedGroupBalls.front();
        for (int id : tel.pocketedBallIds) {
            if (std::find(pottedGroupBalls.begin(), pottedGroupBalls.end(), id) !=
                pottedGroupBalls.end()) {
                firstPotted = id;
                break;
            }
        }
        const BallGroup g = table.balls[firstPotted].group;
        rules.playerGroup[striker] = g;
        rules.playerGroup[opponent] = opposite(g);
        rules.tableOpen = false;
    }

    int ownPots = 0;
    const BallGroup ownNow = rules.playerGroup[striker];
    for (int id : pottedGroupBalls) {
        if (breakShot || rules.tableOpen || table.balls[id].group == ownNow) ++ownPots;
    }
    rules.scores[striker] += ownPots;

    if (ownPots > 0) {
        rules.phase = TurnPhase::Aiming;
        rules.statusBanner = "Player " + std::to_string(striker + 1) + " continues" +
                             (rules.tableOpen ? " - table open"
                                              : std::string(" on ") + groupName(ownNow));
    } else {
        rules.activePlayer = opponent;
        rules.phase = TurnPhase::Aiming;
        rules.statusBanner = "Player " + std::to_string(opponent + 1) + " to shoot";
    }
}

void HeyballRules::applyTimeFoul(RulesState& rules, TableState& table) const {
    // No shot was played: an unbroken rack stays unbroken, so the incoming player breaks from
    // the kitchen; otherwise ball in hand anywhere.
    pool::awardBallInHand(geom_, rules, table, "Shot clock expired", rules.isBreakShot);
}

std::vector<int> HeyballRules::legalTargets(const RulesState& rules, const TableState& table) const {
    std::vector<int> out;
    const BallGroup g = rules.playerGroup[rules.activePlayer];
    const bool assigned = !rules.tableOpen && g != BallGroup::Cue;
    const int groupLeft = assigned ? pool::countOnTable(table, g) : 0;
    for (const auto& b : table.balls) {
        if (b.id == kCueBallId || !pool::isOnTable(b)) continue;
        if (rules.isBreakShot) {
            out.push_back(b.id);
        } else if (!assigned) {
            if (isGroupBall(b)) out.push_back(b.id);
        } else if (groupLeft > 0) {
            if (b.group == g) out.push_back(b.id);
        } else if (b.group == BallGroup::Eight) {
            out.push_back(b.id);
        }
    }
    return out;
}

std::string HeyballRules::ballOnLabel(const RulesState& rules, const TableState& table) const {
    if (rules.isBreakShot) return "Break";
    const BallGroup g = rules.playerGroup[rules.activePlayer];
    if (rules.tableOpen || g == BallGroup::Cue) return "Open table";
    if (pool::countOnTable(table, g) == 0) return "8-ball";
    return groupName(g);
}

} // namespace snooker
