#include "core/match_controller.hpp"
#include "core/lag_rules.hpp"

#include "core/miscue.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <initializer_list>
#include <cmath>

namespace snooker {

MatchController::MatchController() { startMatch(MatchConfig{}); }

MatchController::~MatchController() { cancelAIPlan(); }

void MatchController::rebuildWorld(const TableSpec& spec, GameRulesetType type) {
    // Physics and rules hold references to the geometry, so rebuild all three together.
    cancelAIPlan(); // A pending AI plan reads the old ruleset/physics
    ruleset_.reset();
    physics_.reset();
    geometry_ = std::make_unique<TableGeometry>(spec);
    physics_ = std::make_unique<PhysicsSolver>(*geometry_);
    ruleset_ = config_.lag ? std::make_unique<LagRules>(type, *geometry_) : config_.drill ? makeDrillRuleset(type, *geometry_) : makeRuleset(type, *geometry_);
}

void MatchController::startMatch(const MatchConfig& config) {
    config_ = config;
    config_.bestOfFrames = std::max(1, config_.bestOfFrames | 1); // Odd: 1, 3, 5, 7...
    config_.targetPoints = std::max(1, config_.targetPoints);
    rebuildWorld(tableSpecFor(config_.ruleset, config_.tableSize, config_.pockets), config_.ruleset);
    configureAI(0);
    framesWon_ = framesWonBefore_ = pointsBefore_ = {0, 0};
    frameNumber_ = 1;
    frameBreaker_ = config_.firstBreaker == 1 ? 1 : 0;
    clockHeld_ = false;
    beginFrame();
}

void MatchController::configureAI(uint64_t salt) {
    const uint64_t seed = config_.rngSeed ^ 0xA11CE5EEDULL ^ salt;
    if (config_.aiPersona) ai_.configure(config_.aiPersona->skill, config_.aiPersona->style, seed);
    else ai_.configure(config_.aiDifficulty, seed);
}

MatchStanding MatchController::standing() const {
    return {snapshot(), frameNumber_, frameBreaker_, pointsBefore_, framesWonBefore_, rules_.shotClock.remainingSeconds};
}

void MatchController::resumeMatch(const MatchConfig& config, const MatchStanding& from) {
    startMatch(config);
    frameNumber_ = std::max(1, from.frameNumber);
    frameBreaker_ = from.frameBreaker == 1 ? 1 : 0;
    pointsBefore_ = from.pointsBefore;
    framesWonBefore_ = from.framesWonBefore;
    beginFrame();
    adopt(from.now);
    ShotClockState& clock = rules_.shotClock;
    clock.remainingSeconds = std::clamp(from.clockLeft, 0.0, clock.limitSeconds + clock.extensionSeconds);
    // The computer's luck is not saved. From the same position it is the same again, however often
    // the match is opened, and from another position it is another.
    const auto& cue = table_.cueBall().pos;
    configureAI((std::bit_cast<uint64_t>(cue.x) * 0x9E3779B97F4A7C15ULL) ^ std::bit_cast<uint64_t>(cue.z) ^ rackSeed());
}

uint64_t MatchController::rackSeed() const {
    return config_.rngSeed * 0x9E3779B97F4A7C15ULL + static_cast<uint64_t>(frameNumber_);
}

void MatchController::beginFrame() {
    cancelAIPlan();
    // A restarted rack takes back what it had won
    framesWon_ = framesWonBefore_;
    matchWinner_ = -1;
    rules_ = RulesState{};
    rules_.shotClock.enabled = config_.shotClockEnabled && !isPractice();
    rules_.shotClock.limitSeconds = std::max(1.0, config_.shotClockSeconds);
    rules_.shotClock.remainingSeconds = rules_.shotClock.limitSeconds;
    if (config_.drill) {
        table_ = *config_.drill;
        ruleset_->startDrill(rules_, table_);
    } else {
        ruleset_->startFrame(rules_, table_, frameBreaker_, rackSeed(), isPractice());
    }
    if (ruleset_->scoresPoints() && !isPractice()) {
        rules_.carriedPoints = pointsBefore_;
        rules_.targetPoints = config_.targetPoints;
    }
    telemetry_.reset();
    replay_.clear();
    undoStack_.clear();
    hasRetry_ = false;
    accumulator_ = 0.0;
    shotTime_ = 0.0;
    endAIAction();
    touchingBallId_ = -1;
    resetShotClock();
    syncRenderToTable();
}

void MatchController::startNextFrame() {
    if (matchWinner_ >= 0) return;
    if (!isFrameEndPhase(rules_.phase) && !isPractice()) return;
    pointsBefore_ = {playerPoints(0), playerPoints(1)};
    framesWonBefore_ = framesWon_;
    if (!isPractice() && rules_.frameWinner >= 0) frameBreaker_ = ruleset_->nextBreaker(frameBreaker_, rules_.frameWinner);
    ++frameNumber_;
    beginFrame();
}

void MatchController::restartFrame() { beginFrame(); }

void MatchController::concedeFrame() {
    if (isPractice() || isFrameEndPhase(rules_.phase) || rules_.phase == TurnPhase::Simulating) return;
    cancelAIPlan();
    // Only a human can concede, whoever is at the table
    const int loser = config_.playMode == PlayMode::VsAI ? 1 - kAIPlayer : rules_.activePlayer;
    ruleset_->applyConcede(rules_, table_, loser);
    rules_.notice = {.id = NoticeId::Conceded, .player = loser};
    afterRulesChange();
}

void MatchController::syncRenderToTable() {
    prevStep_ = table_;
    renderTable_ = table_;
}

// -------------------------------------------------------------------------------------------
// Placement
// -------------------------------------------------------------------------------------------
bool MatchController::isCuePlacementValid(const Vec2& pos) const {
    const TableGeometry& g = *geometry_;
    switch (rules_.phase) {
        case TurnPhase::PlaceCueInD:
            if (!g.isInsideD(pos)) return false;
            break;
        case TurnPhase::BallInHandBehindHeadString:
            if (!g.isBehindHeadString(pos)) return false;
            break;
        case TurnPhase::BallInHandAnywhere:
            break;
        default:
            return false;
    }
    return g.isValidTablePosition(pos) && g.isPositionFree(table_, pos, kCueBallId);
}

bool MatchController::setCueBallPosition(const Vec2& pos) {
    if (!isPlacementPhase(rules_.phase)) return false;
    Vec2 p = pos;
    if (rules_.phase == TurnPhase::PlaceCueInD) p = geometry_->clampToD(p);
    else if (rules_.phase == TurnPhase::BallInHandBehindHeadString) p = geometry_->clampBehindHeadString(p);
    if (!isCuePlacementValid(p)) return false;
    pool::restoreToSlate(table_.cueBall(), p, geometry_->spec().ballRadius);
    syncRenderToTable();
    return true;
}

bool MatchController::confirmCueBallPlacement() {
    if (!isPlacementPhase(rules_.phase)) return false;
    const auto& cue = table_.cueBall();
    if (!cue.inTable || cue.pocketed || !isCuePlacementValid({cue.pos.x, cue.pos.z})) return false;
    rules_.phase = TurnPhase::Aiming;
    ruleset_->onControllerEdit(rules_, table_); // e.g. refresh touching-ball / snookered state
    aiTimer_ = 0.0;
    return true;
}

bool MatchController::placeCueBall(const Vec2& pos) {
    return setCueBallPosition(pos) && confirmCueBallPlacement();
}

// -------------------------------------------------------------------------------------------
// Shots
// -------------------------------------------------------------------------------------------
bool MatchController::executeShot(const ShotInput& shot) {
    if (rules_.phase != TurnPhase::Aiming) return false;
    const auto& cue = table_.cueBall();
    if (!cue.inTable || cue.pocketed) return false;
    struck_ = {standing(), shot};

    if (isPractice()) {
        PracticeSnapshot snap{table_, rules_, shot};
        undoStack_.push_back(snap);
        if (undoStack_.size() > 64) undoStack_.erase(undoStack_.begin());
        retry_ = snap;
        hasRetry_ = true;
        lastShotUndone_ = false;
    }

    ruleset_->prepareShot(rules_, table_);
    touchingBallId_ = ruleset_->touchingBallId(rules_);
    touchingInitPos_ = touchingBallId_ >= 0
                           ? Vec2{table_.balls[touchingBallId_].pos.x, table_.balls[touchingBallId_].pos.z}
                           : Vec2{};

    telemetry_.reset();
    lastRoom_ = CueRoom(geometry_->spec(), table_, shot.aimYaw);
    const CueRoom::Held held = lastRoom_.hold(shot);
    lastShot_ = held.shot;
    lastTipLimit_ = tipLimit(shot.cueSpeed, geometry_->spec().maxCueSpeed, held.steepDeg);
    telemetry_.miscue = physics_->slips(table_, shot);
    replay_.beginShot(table_);
    physics_->applyCueStrike(table_, shot, &telemetry_.events);
    rules_.phase = TurnPhase::Simulating;
    ruleset_->onControllerEdit(rules_, table_);
    accumulator_ = 0.0;
    shotTime_ = 0.0;
    stepsSinceRecord_ = 0;
    prevStep_ = table_;
    renderTable_ = table_;
    return true;
}

void MatchController::update(double frameDt) {
    const double dt = std::clamp(std::isfinite(frameDt) ? frameDt : 0.0, 0.0, 0.25);

    if (rules_.phase == TurnPhase::Simulating) {
        accumulator_ += dt;
        constexpr double kStep = PhysicsSolver::kFixedDt;
        constexpr int kStepsPerRecord = static_cast<int>(1.0 / (ReplayRecorder::kRecordHz * kStep) + 0.5);
        // Small epsilon so 1.5 s of 1/144 s frames is exactly 360 steps despite FP summation.
        while (accumulator_ >= kStep - 1e-9) {
            accumulator_ -= kStep;
            prevStep_ = table_;
            const bool moving =
                physics_->stepFixed(table_, &telemetry_, touchingBallId_, touchingInitPos_);
            ++fixedStepsTotal_;
            shotTime_ += kStep;
            if (++stepsSinceRecord_ >= kStepsPerRecord) {
                stepsSinceRecord_ = 0;
                replay_.record(table_, shotTime_);
            }
            const bool timedOut = shotTime_ >= kShotTimeoutSeconds;
            if (!moving || timedOut) {
                if (timedOut && moving) {
                    telemetry_.timedOut = true;
                    for (auto& b : table_.balls) {
                        b.vel = {};
                        b.angVel = {};
                    }
                }
                finishShot();
                return;
            }
        }
        const double alpha = std::clamp(accumulator_ / kStep, 0.0, 1.0);
        renderTable_ = PhysicsSolver::interpolate(prevStep_, table_, alpha);
        return;
    }

    tickShotClock(dt);
    tickAI(dt);
}

void MatchController::finishShot() {
    telemetry_.simulatedSeconds = shotTime_;
    telemetry_.duration = shotTime_;
    replay_.endShot(table_, shotTime_, telemetry_.events);
    accumulator_ = 0.0;
    ruleset_->evaluateShot(rules_, table_, telemetry_);
    afterRulesChange();
    syncRenderToTable();
}

void MatchController::afterRulesChange() {
    if (isPractice()) {
        // Free Practice: one player, decisions resolved automatically.
        for (int guard = 0; guard < 4; ++guard) {
            if (rules_.phase == TurnPhase::FoulDecision) {
                ruleset_->applyFoulChoice(rules_, table_, FoulChoice::PlayFromHere);
            } else if (rules_.phase == TurnPhase::PushOutDecision) {
                ruleset_->applyPushOutChoice(rules_, table_, true);
            } else if (rules_.phase == TurnPhase::BreakDecision) {
                // Play on where the rules allow it, else break again
                for (const BreakChoice c : {BreakChoice::MakeBreakerPlay, BreakChoice::Play, BreakChoice::MakeBreakerRebreak})
                    ruleset_->applyBreakChoice(rules_, table_, c);
            } else {
                break;
            }
        }
        rules_.activePlayer = 0;
        ruleset_->onControllerEdit(rules_, table_);
    }

    if (rules_.phase == TurnPhase::FrameOver && !isPractice() && rules_.frameWinner >= 0) {
        ++framesWon_[rules_.frameWinner];
        if (!ruleset_->scoresPoints() && framesWon_[rules_.frameWinner] >= framesToWin()) matchWinner_ = rules_.frameWinner;
    }
    if (rules_.targetPoints > 0 && matchWinner_ < 0) { // Reached by a rack, or in the middle of one by a foul
        for (int p = 0; p < 2; ++p)
            if (playerPoints(p) >= rules_.targetPoints) matchWinner_ = p;
    }
    if (matchWinner_ >= 0) {
        rules_.phase = TurnPhase::MatchOver;
        const auto score = matchScore();
        rules_.notice = {.id = NoticeId::MatchWon, .player = matchWinner_, .a = score[0], .b = score[1]};
    }
    aiTimer_ = 0.0;
    resetShotClock();
}

int MatchController::playerPoints(int player) const {
    const auto p = static_cast<std::size_t>(player);
    return pointsBefore_[p] + rules_.rackPoints[p];
}

std::array<int, 2> MatchController::matchScore() const {
    if (!ruleset_->scoresPoints()) return framesWon_;
    return {playerPoints(0), playerPoints(1)};
}

bool MatchController::atMatchPoint(int player) const {
    if (isPractice() || matchWinner_ >= 0) return false;
    if (ruleset_->scoresPoints()) return playerPoints(player) + ruleset_->plainWinPoints() >= config_.targetPoints;
    return framesToWin() > 1 && framesWon_[static_cast<std::size_t>(player)] == framesToWin() - 1;
}

// -------------------------------------------------------------------------------------------
// Decisions
// -------------------------------------------------------------------------------------------
bool MatchController::needsCalledPocket() const {
    return rules_.phase == TurnPhase::Aiming && ruleset_->needsCalledPocket(rules_, table_);
}

int MatchController::calledPocket() const {
    const bool live = rules_.phase == TurnPhase::Simulating || needsCalledPocket();
    return live ? rules_.calledPocket : -1;
}

bool MatchController::setCalledPocket(int pocketIndex) {
    if (pocketIndex < -1 || pocketIndex >= static_cast<int>(geometry_->pockets().size())) return false;
    if (pocketIndex >= 0 && !needsCalledPocket()) return false;
    rules_.calledPocket = pocketIndex;
    return true;
}

bool MatchController::canDeclarePushOut() const {
    return !isPractice() && ruleset_->canDeclarePushOut(rules_);
}

bool MatchController::declarePushOut() {
    if (!canDeclarePushOut()) return false;
    rules_.pushOutDeclared = true;
    rules_.notice = {.id = NoticeId::PushOutDeclared, .player = rules_.activePlayer};
    return true;
}

void MatchController::applyPushOutChoice(bool playFromHere) {
    if (rules_.phase != TurnPhase::PushOutDecision) return;
    ruleset_->applyPushOutChoice(rules_, table_, playFromHere);
    resetShotClock();
    aiTimer_ = 0.0;
}

void MatchController::applyFoulChoice(FoulChoice choice) {
    if (rules_.phase != TurnPhase::FoulDecision) return;
    ruleset_->applyFoulChoice(rules_, table_, choice);
    afterRulesChange();
    syncRenderToTable();
}

void MatchController::applyBreakChoice(BreakChoice choice) {
    if (rules_.phase != TurnPhase::BreakDecision) return;
    ruleset_->applyBreakChoice(rules_, table_, choice);
    afterRulesChange();
    syncRenderToTable();
}

// -------------------------------------------------------------------------------------------
// Shot clock
// -------------------------------------------------------------------------------------------
void MatchController::resetShotClock() {
    rules_.shotClock.remainingSeconds = rules_.shotClock.limitSeconds;
}

bool MatchController::canExtendShotClock() const {
    return shotIsTimed() && !rules_.shotClock.extensionUsed[static_cast<std::size_t>(rules_.activePlayer)];
}

void MatchController::requestShotClockExtension() {
    if (!canExtendShotClock()) return;
    auto& c = rules_.shotClock;
    c.extensionUsed[static_cast<std::size_t>(rules_.activePlayer)] = true;
    c.remainingSeconds += c.extensionSeconds;
}

bool MatchController::shotIsTimed() const {
    return rules_.shotClock.enabled && (rules_.phase == TurnPhase::Aiming || isPlacementPhase(rules_.phase));
}

void MatchController::tickShotClock(double dt) {
    auto& c = rules_.shotClock;
    if (!shotIsTimed() || clockHeld_ || dt <= 0.0) return;
    c.remainingSeconds -= dt;
    if (c.remainingSeconds > 1e-9) return;
    c.remainingSeconds = 0.0;
    if (!config_.clockIsCalled) callTimeFoul();
}

bool MatchController::clockExpired() const {
    return config_.clockIsCalled && !clockHeld_ && shotIsTimed() && rules_.shotClock.remainingSeconds <= 0.0;
}

void MatchController::callTimeFoul() {
    if (!shotIsTimed()) return;
    cancelAIPlan();
    ruleset_->applyTimeFoul(rules_, table_);
    afterRulesChange();
    syncRenderToTable();
}

void MatchController::adopt(const MatchSnapshot& s) {
    if (rules_.phase == TurnPhase::Simulating) return;
    cancelAIPlan();
    table_ = s.table;
    geometry_->clearHoles(table_);
    const ShotClockState clock = rules_.shotClock;
    rules_ = s.rules;
    rules_.shotClock = clock;
    rules_.shotClock.extensionUsed = s.rules.shotClock.extensionUsed;
    framesWon_ = s.framesWon;
    matchWinner_ = s.matchWinner;
    aiTimer_ = 0.0;
    resetShotClock();
    syncRenderToTable();
}

// -------------------------------------------------------------------------------------------
// AI
// -------------------------------------------------------------------------------------------
bool MatchController::isAITurn() const {
    return config_.playMode == PlayMode::VsAI && rules_.activePlayer == kAIPlayer &&
           !isFrameEndPhase(rules_.phase);
}

AITurn MatchController::aiTurn() const {
    AITurn t{};
    if (!isAITurn() || rules_.phase == TurnPhase::Simulating) return t;
    if (!aiStroke_) {
        // How long this one takes is not known yet: fill at the pace of the longest
        const double most = rules_.phase == TurnPhase::Aiming ? ai_.profile().manner.hardSeconds : ai_.thinkSeconds();
        t.progress = std::clamp(aiTimer_ / std::max(0.05, most), 0.0, 1.0);
        return t;
    }
    const AIStroke& k = *aiStroke_;
    if (!k.cueOut(aiTimer_)) {
        t.progress = std::clamp(aiTimer_ / std::max(0.05, k.study), 0.0, 1.0);
        return t;
    }
    t.cueOut = true;
    t.hitting = aiTimer_ >= k.backswingStart();
    t.pushOut = rules_.pushOutDeclared;
    t.progress = std::clamp((aiTimer_ - k.study) / std::max(0.05, k.backswingStart() - k.study), 0.0, 1.0);
    t.gap = k.gapAt(aiTimer_);
    t.power = k.drawnAt(aiTimer_) * aiPlanned_.shot.cueSpeed / geometry_->spec().maxCueSpeed;
    t.shot = aiPlanned_.shot;
    return t;
}

void MatchController::skipAIWait() {
    if (isAITurn() && rules_.phase != TurnPhase::Simulating) aiSkip_ = true;
}

void MatchController::endAIAction() {
    aiTimer_ = 0.0;
    aiStroke_.reset();
    aiCueOut_ = aiSkip_ = false;
}

void MatchController::tickAI(double dt) {
    if (!isAITurn()) {
        cancelAIPlan();
        endAIAction();
        return;
    }
    aiTimer_ += dt;
    const TurnPhase p = rules_.phase;
    if (p == TurnPhase::Simulating) return;
    if (p != TurnPhase::Aiming) cancelAIPlan(); // A plan is only valid for the position it saw

    if (isPlacementPhase(p)) {
        if (!aiSkip_ && aiTimer_ < 0.5 * ai_.thinkSeconds()) return;
        const Vec2 spot = ai_.planCuePlacement(*ruleset_, rules_, table_);
        if (!placeCueBall(spot)) {
            placeCueBall(geometry_->findValidCueBallSpot(p == TurnPhase::BallInHandBehindHeadString,
                                                         p == TurnPhase::PlaceCueInD, table_));
        }
        const bool hurry = aiSkip_; // One press covers placing the ball and the shot
        endAIAction();
        aiSkip_ = hurry;
        return;
    }
    if (p == TurnPhase::Aiming) {
        // Planning runs on a worker thread while the AI studies the table. Some positions take longer
        // than the shortest study, or than a player who skips it.
        if (!aiStroke_ && !aiPlan_.valid()) startAIPlan();
        if (!aiStroke_) {
            if (!aiSkip_ && aiTimer_ < AIStroke::kMinStudy) return;
            if (live_ && aiPlan_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            takeAIPlan();
            if (live_) aiTimer_ = std::min(aiTimer_, aiStroke_->study); // However late, the cue comes out from the start
        }
        if (aiSkip_) {
            aiTimer_ = std::max(aiTimer_, aiStroke_->backswingStart());
            aiSkip_ = false;
        }
        if (!aiStroke_->cueOut(aiTimer_)) return;
        if (!aiCueOut_) {
            aiCueOut_ = true;
            if (aiPlanned_.pushOut) declarePushOut();
            setCalledPocket(aiPlanned_.calledPocket);
        }
        if (aiTimer_ < aiStroke_->total()) return;
        const ShotInput shot = aiPlanned_.shot;
        endAIAction();
        executeShot(shot);
        return;
    }
    if (!aiSkip_ && aiTimer_ < ai_.thinkSeconds()) return;
    if (p == TurnPhase::FoulDecision) {
        applyFoulChoice(ai_.chooseFoulChoice(*ruleset_, rules_, table_));
    } else if (p == TurnPhase::PushOutDecision) {
        applyPushOutChoice(ai_.choosePlayAfterPushOut(*ruleset_, rules_, table_));
    } else if (p == TurnPhase::BreakDecision) {
        applyBreakChoice(ai_.chooseBreakChoice(*ruleset_, rules_, table_));
    }
    endAIAction();
}

void MatchController::takeAIPlan() {
    AIPlanResult r = aiPlan_.get();
    ai_ = r.ai;
    aiPlanned_ = r.plan;
    aiPlanned_.shot = physics_->held(table_, r.plan.shot).shot; // Seen as it will be played
    const auto& clock = rules_.shotClock;
    const double longest = clock.enabled ? 0.6 * (clock.remainingSeconds + aiTimer_) : 1e9;
    aiStroke_ = AIStroke::plan(ai_.profile().manner, r.plan.ease, r.plan.shot.cueSpeed / geometry_->spec().maxCueSpeed, longest);
}

void MatchController::startAIPlan() {
    // Copies only: the worker never touches live state. ruleset_/physics_ are const-only and
    // outlive the task because cancelAIPlan() runs before either is replaced.
    aiPlan_ = std::async(std::launch::async,
                         [ai = ai_, ruleset = ruleset_.get(), physics = physics_.get(),
                          rules = rules_, table = table_]() mutable {
                             AIPlanResult r;
                             r.plan = ai.plan(*ruleset, *physics, rules, table);
                             r.ai = ai;
                             return r;
                         });
}

void MatchController::cancelAIPlan() {
    if (aiPlan_.valid()) aiPlan_.wait();
    aiPlan_ = {};
    aiStroke_.reset(); // The shot it had in mind goes with it
    aiCueOut_ = false;
}

// -------------------------------------------------------------------------------------------
// Free Practice
// -------------------------------------------------------------------------------------------
bool MatchController::moveBallInPractice(int ballId, const Vec2& pos) {
    if (!isPractice() || rules_.phase == TurnPhase::Simulating) return false;
    if (ballId < 0 || ballId >= kMaxBalls) return false;
    BallState& b = table_.balls[ballId];
    if (ballId != kCueBallId && b.id != ballId) return false;
    // Balls may touch here, as they do in the rack
    if (!geometry_->isValidTablePosition(pos) || !geometry_->isPositionFree(table_, pos, ballId, 0.0)) {
        return false;
    }
    pool::restoreToSlate(b, pos, geometry_->spec().ballRadius);
    if (ballId != kCueBallId) {
        // Rearranging an object ball breaks up the rack: the next shot is an
        // ordinary shot, not a break (no break-legality checks, no 8 respot).
        rules_.isBreakShot = false;
        rules_.goldRun = rules_.fullTableVisit = false; // Nor is it a clearance any more
    }
    if (ballId == kCueBallId && isPlacementPhase(rules_.phase)) {
        rules_.phase = TurnPhase::Aiming;
    }
    if (isFrameEndPhase(rules_.phase)) {
        rules_.phase = TurnPhase::Aiming;
        rules_.frameWinner = -1;
        rules_.rackResult = RackResult::None;
    }
    ruleset_->onControllerEdit(rules_, table_);
    syncRenderToTable();
    return true;
}

bool MatchController::setUpPractice(const MatchSnapshot& from) {
    if (!isPractice() || rules_.phase == TurnPhase::Simulating || from.rules.ruleset != rules_.ruleset) return false;
    if (from.rules.phase != TurnPhase::Aiming && !isPlacementPhase(from.rules.phase)) return false;
    const auto me = static_cast<std::size_t>(rules_.activePlayer), them = static_cast<std::size_t>(from.rules.activePlayer);
    RulesState r = rules_;
    r.phase = from.rules.phase;
    r.isBreakShot = from.rules.isBreakShot;
    r.tableOpen = from.rules.tableOpen;
    r.playerGroup[me] = from.rules.playerGroup[them];
    r.playerGroup[1 - me] = from.rules.playerGroup[1 - them];
    r.ballOnId = from.rules.ballOnId;
    r.goldRun = r.fullTableVisit = false;
    r.lastFoul = {};
    r.notice = {};
    r.frameWinner = -1;
    r.rackResult = RackResult::None;
    const FrameState& f = from.rules.snooker;
    r.snooker.ballOn = f.ballOn;
    r.snooker.specificColorOn = f.specificColorOn;
    r.snooker.nominatedColor = f.nominatedColor;
    r.snooker.freeBallActive = f.freeBallActive;
    r.snooker.freeBallNominatedId = f.freeBallNominatedId;
    r.snooker.isRespottedBlack = f.isRespottedBlack;
    replay_.clear(); // Of another layout
    telemetry_.reset();
    lastShot_ = {};
    undoStack_.clear();
    hasRetry_ = lastShotUndone_ = false;
    table_ = from.table;
    geometry_->clearHoles(table_);
    rules_ = r;
    ruleset_->onControllerEdit(rules_, table_);
    syncRenderToTable();
    return true;
}

bool MatchController::undoPracticeShot() {
    if (!canUndo() || rules_.phase == TurnPhase::Simulating) return false;
    const PracticeSnapshot snap = undoStack_.back();
    undoStack_.pop_back();
    table_ = snap.table;
    rules_ = snap.rules;
    rules_.phase = TurnPhase::Aiming;
    ruleset_->onControllerEdit(rules_, table_);
    replay_.stopPlayback();
    // Keep retry on the same timeline: retrying now replays the shot that was just undone.
    retry_ = snap;
    hasRetry_ = true;
    lastShotUndone_ = true;
    syncRenderToTable();
    return true;
}

bool MatchController::retryPracticeShot() {
    if (!canRetry() || rules_.phase == TurnPhase::Simulating) return false;
    table_ = retry_.table;
    rules_ = retry_.rules;
    rules_.phase = TurnPhase::Aiming;
    ruleset_->onControllerEdit(rules_, table_);
    syncRenderToTable();
    // executeShot pushes this snapshot again; drop the old copy unless undo already removed it.
    if (!lastShotUndone_ && !undoStack_.empty()) undoStack_.pop_back();
    return executeShot(retry_.shot);
}

} // namespace snooker
