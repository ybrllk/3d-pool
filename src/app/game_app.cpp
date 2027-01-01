#include "app/game_app.hpp"
#include "app/rooms/room_looks.hpp"

#include "app/cues/cue_trial.hpp"
#include "app/ui/rank_view.hpp"
#include "app/ui/theme.hpp"
#include "app/cues/cue_rack.hpp"

#include "app/friend_bot.hpp"

#include "app/branding.hpp"
#include "app/gl_probe.hpp"
#include "app/match_seed.hpp"
#include "app/ui/hud_layout.hpp"

#include "app/input/aim_helper.hpp"
#include "app/input/cursor_policy.hpp"
#include "app/input/pad_play.hpp"
#include "app/input/pad_reader.hpp"
#include "app/ui/pad_symbols.hpp"
#include "app/settings_io.hpp"
#include "app/text/match_text.hpp"
#include "app/text/names.hpp"
#include "app/story/stories.hpp"
#include "app/text/strings.hpp"
#include "app/update/windows_update.hpp"
#include "app/user_files.hpp"
#include "net/codec.hpp"
#include "core/miscue.hpp"
#include "core/ruleset.hpp"

#include <imgui.h>
#include <raylib.h>
#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <utility>

namespace snooker::app {

namespace {

using pool::isOnTable;
using text::tr;
using text::trf;

bool isPlacement(TurnPhase p) { return ui::isPlacing(p); }

bool isDecision(TurnPhase p) {
    return p == TurnPhase::FoulDecision || p == TurnPhase::PushOutDecision || p == TurnPhase::BreakDecision;
}

const char* groupName(BallGroup g) {
    switch (g) {
        case BallGroup::Solid: return tr("SOLIDS");
        case BallGroup::Stripe: return tr("STRIPES");
        default: return "";
    }
}

int snookerValue(BallColor c) { return ballPointValue(c); }

} // namespace

// ============================================================================ lifecycle
GameApp::GameApp(LaunchOptions opts) : opts_(std::move(opts)) {
    const bool automated = opts_.e2eSuite || !opts_.screenshot.empty();
    settingsPath_ = settingsFile(opts_.settingsPath, userDir());
    if (!automated) settings_ = loadSettingsOrLegacy(settingsPath_, opts_.dev ? settingsFile({}, userDataDir()) : "3d-pool.ini");
    else if (!opts_.settingsPath.empty()) settings_ = loadSettings(settingsPath_); // Asked for by name
    // Screenshots and tests are in English unless told otherwise, whatever the computer is set to
    const bool fixed = automated && settings_.language == text::LanguageChoice::System;
    text::setLanguage(!opts_.lang.empty() ? text::languageOfLocale(opts_.lang)
                      : fixed             ? text::Language::English
                                          : text::resolve(settings_.language));
    if (!opts_.careerPath.empty()) careerPath_ = opts_.careerPath;
    else if (!automated) careerPath_ = career::progressFile(userDir());
    if (!careerPath_.empty()) {
        bool unreadable = false, fromBackup = false;
        if (firstTestRun(careerPath_)) career::saveProgress(devCareer(), careerPath_);
        progress_ = career::loadProgress(careerPath_, &unreadable, &fromBackup);
        sayRead(unreadable, fromBackup, "Your career file could not be read. It was kept, and a new career started.");
    }
    careerChoice_ = ui::careerStart(progress_);
    if (!opts_.recordsPath.empty()) recordsPath_ = opts_.recordsPath;
    else if (!automated) recordsPath_ = moments::recordsFile(userDir());
    if (!recordsPath_.empty()) {
        bool unreadable = false, fromBackup = false;
        records_ = moments::loadRecords(recordsPath_, &unreadable, &fromBackup);
        sayRead(unreadable, fromBackup, "Your records file could not be read. It was kept, and new records started.");
        moments::adoptCareer(records_, progress_); // Saved with the next match
    }
    menus_.setTestAccount(opts_.dev);
    setUpUpdates();
    winReplays_ = !automated;
    wipesOn_ = !automated;
    scene_.waitForCues(automated);
    cueViews_.setWait(!opts_.screenshot.empty()); // A picture shows them all; the checks see what a player does
    lags_ = !automated;
    keepMatches_ = !automated || !opts_.matchPath.empty();
    if (keepMatches_) {
        matchFile_ = moments::MatchFile(opts_.matchPath.empty() ? moments::savedMatchFile(userDir()) : std::filesystem::path(opts_.matchPath));
        saved_ = matchFile_.load();
        if (saved_ && saved_->story) saved_.reset(); // Has a file of its own
        std::filesystem::path own = opts_.matchPath.empty() ? moments::savedStoryMatchFile(userDir()) : std::filesystem::path(opts_.matchPath + ".story");
        storyFile_ = moments::MatchFile(std::move(own));
        savedStory_ = storyFile_.load();
        if (savedStory_ && !savedStory_->story) savedStory_.reset();
    }
    if (!automated) positions_.open(userDir() / "positions");
    if (!opts_.trainingPath.empty()) trainingPath_ = opts_.trainingPath;
    else if (!automated) trainingPath_ = training::progressFile(userDir());
    if (!trainingPath_.empty()) {
        bool unreadable = false, fromBackup = false;
        trained_ = training::loadProgress(trainingPath_, &unreadable, &fromBackup);
        sayRead(unreadable, fromBackup, "Your training file could not be read. It was kept, and a new one started.");
    }
    trainingChoice_ = ui::trainingOpensAt(trained_);
    loadStories(automated);
    loadCard(automated);
    loadPurse(automated);
    loadRank(automated);
    if (automated) settings_.trainingOffered = opts_.overlay != "new_here"; // Not in the way of other pictures
    if (!opts_.quality.empty()) {
        const std::string& q = opts_.quality;
        settings_.quality = q == "low" ? GraphicsQuality::Low
                            : q == "medium" ? GraphicsQuality::Medium
                            : q == "ultra" ? GraphicsQuality::Ultra
                                           : GraphicsQuality::High;
    }
    choice_.mode = opts_.mode == "snooker" ? GameRulesetType::Snooker
                   : opts_.mode == "9ball" || opts_.mode == "9ball-cn" ? GameRulesetType::NineBall
                                           : GameRulesetType::Heyball;
    choice_.play = opts_.play == "ai" ? PlayMode::VsAI : (opts_.play == "practice" ? PlayMode::FreePractice : PlayMode::Local2Player);
    choice_.ai = opts_.ai == "easy" ? AIDifficulty::Easy : (opts_.ai == "pro" ? AIDifficulty::Pro : static_cast<AIDifficulty>(settings_.aiLevel));
    if (opts_.ai != "medium") settings_.aiLevel = static_cast<int>(choice_.ai);
    choice_.chineseNine = opts_.mode == "9ball-cn" || (opts_.mode != "9ball" && settings_.chineseNine);
    choice_.americanEight = opts_.mode == "8ball-us" || (settings_.americanEight && !(opts_.modeGiven && opts_.mode == "8ball"));
    choice_.target = settings_.targetPoints;
    choice_.shotClock = settings_.shotClock;
    if (!opts_.pockets.empty())
        settings_.pockets = opts_.pockets == "pro" ? PocketSize::Pro
                            : opts_.pockets == "club" ? PocketSize::Club
                                                      : PocketSize::Standard;
    choice_.pockets = settings_.pockets;
    onlineChoice_.match.shotClock = settings_.onlineClock;
    screen_ = opts_.noMenu || opts_.e2eSuite || opts_.exercise >= 0 ? Screen::Playing
              : opts_.overlay == "career"                            ? Screen::Career
              : opts_.overlay == "cues" || opts_.overlay == "circle_close" ? Screen::Cues
              : opts_.overlay.starts_with("card") && opts_.overlay != "card_win" ? Screen::Card
              : opts_.overlay == "training"                          ? Screen::Training
                                                                     : Screen::Start;
    paused_ = screen_ == Screen::Playing && opts_.overlay == "pause";
    showControls_ = opts_.overlay == "controls";
    perfOverlay_ = opts_.overlay == "perf";

    const std::string& v = opts_.view;
    if (v == "hero" || v == "pocket" || v == "side_pocket" || v == "legs" || v == "side_elevated") showcase_ = v;
}

GameApp::~GameApp() { shutdown(); }

bool GameApp::initWindowAndRenderer() {
    const bool automated = opts_.e2eSuite || !opts_.screenshot.empty();
    unsigned flags = FLAG_WINDOW_RESIZABLE;
    if (!automated && settings_.fpsCap == FpsCapMode::VSync) flags |= FLAG_VSYNC_HINT;
    SetConfigFlags(flags);
    SetTraceLogLevel(LOG_WARNING);
    if (const std::string reason = probeOpenGL33(); !reason.empty()) {
        showFatalError(std::string(tr("This PC could not start the game's graphics (OpenGL 3.3).")) + "\n\n" +
                       tr("Updating the graphics driver often fixes this.") + "\n\n" + trf("Details: {0}", {reason}));
        return false;
    }
    InitWindow(opts_.width, opts_.height, brand::kName);
    if (!IsWindowReady()) return false;
    SetExitKey(KEY_NULL);
    if (automated) SetTargetFPS(0);
    else window_.init(settings_);

    gui_.init();
    gpuTimer_.init();
    TraceLog(LOG_WARNING, "3D-POOL: GPU %s (%s)", gpuTimer_.rendererName().c_str(), gpuTimer_.vendorName().c_str());
    audio_.init(!opts_.noAudio && !automated);
    audio_.setMuted(settings_.muted);
    audio_.setVolume(settings_.masterVolume);

    cam_.setDampingRate(settings_.cameraDamping);
    cam_.setTvCamera(settings_.tvCamera);
    cam_.setShotOverview(settings_.shotOverview);
    cam_.setFieldOfView(settings_.fieldOfView);
    openTable();
    if (!opts_.overlay.empty()) keepNothing();
    if (!sceneReady_) {
        showFatalError(std::string(tr("The graphics driver rejected the game's shaders.")) + "\n\n" +
                       tr("Updating the graphics driver often fixes this."));
        return false;
    }

    paintRoomsAhead();
    if (screen_ == Screen::Cues) cueShown_ = cues::parseChoice(opts_.cue.empty() ? "porcelain" : opts_.cue).value_or(cues::Choice{});
    else if (!opts_.cue.empty()) trying_ = cues::parseChoice(opts_.cue);
    if (!opts_.cloth.empty()) {
        triedCloth_ = career::lookIndex(opts_.cloth);
        applyLooks();
    }
    const std::string& v = opts_.view;
    if (screen_ != Screen::Playing) cam_.setMode(input::CameraMode::FreeOrbit);
    else if (v == "1" || v == "orbit") cam_.setMode(input::CameraMode::FreeOrbit);
    else if (v == "2" || v == "overhead") cam_.setMode(input::CameraMode::TopDown);
    else if (v == "3") cam_.setMode(input::CameraMode::ShotFollow);
    else if (v == "0" || v == "cue") cam_.setMode(input::CameraMode::CueAim);
    else cam_.setMode(static_cast<input::CameraMode>(std::clamp(settings_.defaultCamera, 0, 3)));

    if (opts_.overlay.starts_with("card") || opts_.overlay == "entrance") setUpCardPicture();
    if (opts_.overlay.starts_with("rank")) setUpRankPicture();
    if (opts_.overlay.starts_with("store")) setUpStorePicture();
    if (opts_.overlay.starts_with("story")) setUpStoryPicture();
    if (opts_.overlay == "online" || opts_.overlay == "room" || opts_.overlay.starts_with("friend_")) setUpOnlinePicture();
    if (opts_.overlay.starts_with("opponent")) {
        startCareerMatch(opts_.overlay == "opponent_pushout" ? 11 : 9); // Jet Moreno at 9-ball, Captain Sable at 8-ball
        const double jump = mc_.geometry().spec().minJumpElevationDeg;
        const bool found = playUntil([&](const AITurn& t) {
            if (opts_.overlay == "opponent_jump") return t.cueOut && t.shot.elevationDeg >= jump && t.progress > 0.3;
            if (opts_.overlay == "opponent_pushout") return t.pushOut && t.progress > 0.5;
            if (opts_.overlay == "opponent_hit") return t.hitting && t.shot.tipOffsetX != 0.0 && t.gap > 0.08;
            return t.cueOut && t.progress > 0.35 && !mc_.rulesState().isBreakShot;
        }, 4000000);
        if (!found) TraceLog(LOG_WARNING, "No such turn came up");
    }
    if (opts_.overlay == "jump_foul" && mc_.config().ruleset == GameRulesetType::Snooker) { // Over the brown, into the reds
        const Vec2 brown = mc_.geometry().spotForColor(BallColor::Brown);
        Vec2 red{}; // The one furthest to the right, clear of the blue and the pink
        for (int id = kFirstRedId; id <= kLastRedId; ++id)
            if (const Vec3& p = mc_.table().balls[static_cast<std::size_t>(id)].pos; p.x > red.x) red = {p.x, p.z};
        const Vec2 way = (red - brown).normalized();
        if (mc_.placeCueBall(brown - way * 0.15)) {
            ShotInput s{};
            s.aimYaw = std::atan2(way.x, -way.z);
            s.elevationDeg = 50.0;
            s.cueSpeed = 4.0;
            mc_.executeShot(s);
            for (int i = 0; i < 60 * 40 && mc_.phase() == TurnPhase::Simulating; ++i) mc_.update(1.0 / 60.0);
        }
    }
    if (opts_.overlay == "match_result" || opts_.overlay == "career_result" || opts_.overlay == "card_win" || opts_.overlay == "winning_shot" || opts_.overlay == "match_point") {
        if (opts_.overlay == "career_result") startCareerMatch(4); // The first boss
        winReplays_ = opts_.overlay == "winning_shot";
        const bool found = playOn([&] {
            if (opts_.overlay == "match_point") {
                const auto m = ui::matchPoint(mc_);
                return m.player[0] && !m.player[1] && mc_.phase() == TurnPhase::Aiming && !mc_.rulesState().isBreakShot;
            }
            if (mc_.matchWinner() != 0) return false;
            return opts_.overlay != "winning_shot" || winShot_.has_value();
        }, 4000000, AIDifficulty::Pro);
        if (!found) TraceLog(LOG_WARNING, "No such moment came up");
        wonFor_ = card::kWin;
        prevTableOpen_ = mc_.rulesState().tableOpen; // Old news by now
        prevPhase_ = mc_.phase();
        toasts_.clear();
        if (winShot_) { // Just before the ball drops
            winPause_ = 0.0;
            mc_.replay().startPlayback(moments::kSlowMotion, std::max(winShot_->from, winShot_->to - moments::kAfter - 0.25));
        }
    }
    if (opts_.overlay == "lag" || opts_.overlay == "lag_turn" || opts_.overlay == "lag_result") {
        lags_ = true;
        startMatch(choice_);
        AIPlayer me;
        me.configure(AIDifficulty::Medium, 3);
        const auto roll = [&] {
            mc_.executeShot(me.planShot(mc_.ruleset(), mc_.physics(), mc_.rulesState(), mc_.table()));
            for (int i = 0; i < 60 * 40 && mc_.phase() == TurnPhase::Simulating; ++i) mc_.update(1.0 / 60.0);
        };
        if (opts_.overlay == "lag_turn") roll();
        if (opts_.overlay == "lag_result")
            for (int i = 0; i < 8 && mc_.phase() != TurnPhase::MatchOver; ++i) roll();
        lagBefore_ = mc_.rulesState();
    }
    if (opts_.overlay == "unfinished") { // Left in the middle of the second rack, and back on the home screen
        keepMatches_ = true;
        const bool found = playOn([&] {
            keepMatch();
            return mc_.frameNumber() == 2 && mc_.phase() == TurnPhase::Aiming && myTurn() && !mc_.rulesState().isBreakShot &&
                   mc_.playerPoints(0) + mc_.playerPoints(1) + stats_.player(0).balls > 3;
        }, 4000000, AIDifficulty::Pro);
        if (!found) TraceLog(LOG_WARNING, "No such moment came up");
        screen_ = Screen::Playing;
        toMainMenu();
        toasts_.clear();
    }
    if (!opts_.screenshot.empty() && opts_.overlay != "placing" && !online_) autoPlaceCueBall();
    if (opts_.overlay == "move_balls" && mc_.isPractice()) { // A position being set up, with a ball in hand
        const std::pair<int, Vec2> spots[] = {{1, {-0.42, -0.86}}, {2, {0.36, -0.52}}, {3, {-0.18, -0.30}}, {5, {0.48, 0.18}}, {6, {-0.50, 0.24}}, {4, {0.10, 0.02}}};
        for (const auto& [id, at] : spots) mc_.moveBallInPractice(id, at);
        startMovingBalls();
        hand_.begin({0.10, 0.02});
        hand_.pickUp(mc_.table(), mc_.geometry().spec().ballRadius);
    }
    if (opts_.overlay == "positions" && canOpenPositions()) { // Four kept on the way through some sample matches
        positions_.open({}); // Not among the player's own
        constexpr struct {
            GameRulesetType game;
            int shots;
        } kSamples[] = {{GameRulesetType::Heyball, 9}, {GameRulesetType::NineBall, 4}, {GameRulesetType::Snooker, 12}, {GameRulesetType::Heyball, 22}};
        AIPlayer hand;
        hand.configure(AIDifficulty::Pro, 11);
        MatchController m;
        int place = 0;
        for (const auto& k : kSamples) {
            MatchConfig cfg{};
            cfg.ruleset = k.game;
            cfg.playMode = PlayMode::VsAI;
            cfg.aiDifficulty = AIDifficulty::Medium;
            cfg.rngSeed = 71 + static_cast<uint64_t>(place);
            m.startMatch(cfg);
            int shots = 0;
            for (int i = 0; i < 200000 && !(shots >= k.shots && moments::canKeepPosition(m)); ++i) {
                if (m.isHumanTurn() && m.phase() != TurnPhase::Simulating) {
                    if (isPlacementPhase(m.phase())) m.placeCueBall(hand.planCuePlacement(m.ruleset(), m.rulesState(), m.table()));
                    else if (m.phase() == TurnPhase::Aiming) m.executeShot(hand.planShot(m.ruleset(), m.physics(), m.rulesState(), m.table()));
                    else if (m.phase() == TurnPhase::FoulDecision) m.applyFoulChoice(FoulChoice::PlayFromHere);
                    else if (m.phase() == TurnPhase::PushOutDecision) m.applyPushOutChoice(true);
                    else m.startNextFrame();
                }
                const bool rolling = m.phase() == TurnPhase::Simulating;
                m.update(0.1);
                if (rolling && m.phase() != TurnPhase::Simulating) ++shots;
            }
            if (moments::canKeepPosition(m)) positions_.keep(place++, moments::positionOf(m));
        }
        if (mc_.isPractice() && place > 0) mc_.setUpPractice(positions_.at(0)->at);
        paused_ = showPositions_ = true;
    }
    if (!exercise_ && !storyMatch_) aimAtRack();
    if (opts_.overlay.starts_with("opening") || (!automated && !opts_.noMenu && opts_.overlay.empty() && settings_.animations && screen_ == Screen::Start)) startOpening();
    if (automated && opening_) opening_->update(2.0); // The name has come up
    if (opts_.overlay.starts_with("opening_")) { // Pictures of the way in
        const double until = opts_.overlay == "opening_break" ? 0.42 : opts_.overlay == "opening_scatter" ? 1.05 : opening::kCoverFrom + 0.27;
        opening_->press();
        while (opening_->sinceHit() < until) opening_->update(1.0 / 240.0);
    }
    cam_.snap(cameraContext());
    lastViewportW_ = GetRenderWidth();
    lastViewportH_ = GetRenderHeight();
    return true;
}

void GameApp::shutdown() {
    leaveOnline();
    saveStories();
    motor_.stop();
    if (!IsWindowReady()) return;
    cueViews_.shutdown();
    cards_.shutdown();
    wipes_.shutdown();
    scene_.shutdown();
    gpuTimer_.shutdown();
    audio_.shutdown();
    gui_.shutdown();
    CloseWindow();
}

void GameApp::rebuildScene() {
    scene_.setTableStyle(opts_.tableStyle == "xframe" ? renderer::TableStyle::XFrameRed : renderer::TableStyle::Tour);
    syncBoard();
    scene_.setRoom(room());
    applyLooks();
    sceneReady_ = scene_.init(mc_.geometry(), mc_.config().ruleset, settings_.quality, GetRenderWidth(), GetRenderHeight());
}

rooms::Place GameApp::place() const {
    if (online_ && online_->matchesStarted() > 0) return rooms::Place::Online;
    if (ranked_) return rooms::Place::Ranked;
    if (storyMatch_ || solo_ || laid_) return rooms::Place::Story;
    if (careerRival_ >= 0) return rooms::Place::Career;
    if (exercise_) return rooms::Place::Training;
    return mc_.isPractice() ? rooms::Place::Practice : rooms::Place::Quick;
}

rooms::Room GameApp::room() const {
    if (const auto asked = rooms::roomNamed(opts_.room)) return *asked;
    if (opening_ || screen_ == Screen::Start) return rooms::Room::Plain; // Dark, for the words; and there without a wait
    if (clothOnShow()) return rooms::Room::Plain; // Nothing but the cloth, and all of them in the same light
    return rooms::roomFor(settings_.rooms, place(), careerRival_ >= 0 ? career::stageOf(careerRival_) : 0);
}

void GameApp::paintRoomsAhead() {
    if (!opts_.screenshot.empty() || !opts_.room.empty()) return;
    for (int p = 0; p < rooms::kPlaces; ++p) scene_.expectRoom(rooms::roomFor(settings_.rooms, static_cast<rooms::Place>(p)));
    for (int r = 1; r < rooms::kRooms; ++r) scene_.expectRoom(static_cast<rooms::Room>(r)); // The others may be picked
}

void GameApp::applyLooks() {
    clothDrawn_ = clothOnTable();
    scene_.setCloth(career::clothFor(clothDrawn_, mc_.geometry().spec().kind));
    syncCues();
}

namespace {
int rivalCue(story::Who who) { // Someone from the ladder has the same one here
    const int rung = story::someone(who).ladder;
    return rung >= 0 ? cues::rivalStyle(rung) : cues::computerStyle(AIDifficulty::Medium);
}
} // namespace

cues::CueSet GameApp::theirCues() const {
    if (online_) return cues::known(online_->friendCues());
    cues::CueSet all{};
    if (mc_.config().playMode == PlayMode::VsAI)
        all.fill(storyMatch_ ? rivalCue(story::boutAt(storyMatch_->at)->rival) : careerRival_ >= 0 ? cues::rivalStyle(careerRival_) : cues::computerStyle(ranked_ ? static_cast<AIDifficulty>(std::min(2, static_cast<int>(rank::placeOf(rankedAt_).tier) / 3)) : mc_.config().aiDifficulty));
    else all = cues::usable(holdings(), settings_.cues); // Two at one PC share theirs
    return all;
}

cues::CueSet GameApp::myCues() const {
    if (online_ && online_->matchesStarted() > 0) return online_->cues(); // As the friend sees them
    return cues::usable(holdings(), settings_.cues);
}

void GameApp::syncCues() {
    scene_.setCues(myCues(), theirCues());
    if (trying_) scene_.showCue(*trying_);
}

bool GameApp::canTryCue() const {
    return !online_ && !(atTable() && (drilling() || lagging()));
}

void GameApp::tryCue(const cues::Choice& cue) {
    if (!canTryCue()) return;
    putMatchAway();
    careerRival_ = -1, ranked_ = false;
    const moments::Position p = cues::trialTable(cue.type, ui::matchConfig(cues::trialChoice(cue.type, choice_), matchSeed()));
    beginMatch(p.table);
    if (cue.type != cues::Type::Break) mc_.setUpPractice(p.at);
    prevPhase_ = mc_.phase();
    prevTableOpen_ = mc_.rulesState().tableOpen;
    faceBallOn();
    trying_ = cue;
    paused_ = false;
    enterTable();
}

cues::Choice GameApp::cueInHand(bool theirs) const {
    if (trying_) return *trying_;
    const auto shot = theirs ? opponentShot() : std::nullopt;
    cues::Moment m{};
    m.snooker = mc_.config().ruleset == GameRulesetType::Snooker;
    m.breakShot = mc_.rulesState().isBreakShot;
    m.lag = lagging();
    m.raisedDeg = shot ? shot->elevationDeg : stroke_.manualElevationDeg();
    m.jumpDeg = mc_.geometry().spec().minJumpElevationDeg;
    cues::Type type = cues::inHand(m);
    if (theirs && online_ && online_->friendAim()) type = static_cast<cues::Type>(online_->friendAim()->cue); // As they see it
    const cues::CueSet set = theirs ? theirCues() : myCues();
    return {set[static_cast<std::size_t>(type)], type};
}

void GameApp::applyQuality() {
    rebuildScene();
    toast(trf("Graphics: {0}", {text::graphicsName(settings_.quality)}));
}

void GameApp::startMatch(const ui::StartChoice& c) {
    if (c.ranked && c.play == PlayMode::VsAI) return startRankedMatch();
    careerRival_ = -1, ranked_ = false;
    openMatch(ui::matchConfig(c, matchSeed()));
}

void GameApp::openMatch(const MatchConfig& cfg) {
    if (cfg.playMode == PlayMode::FreePractice || !lags_) {
        beginMatch(cfg);
    } else if (settings_.lag) {
        afterLag_ = cfg;
        beginMatch(lagFor(cfg));
        lagBefore_ = mc_.rulesState();
    } else {
        tossCoin(cfg);
    }
}

void GameApp::tossCoin(const MatchConfig& match) {
    MatchConfig cfg = match;
    cfg.firstBreaker = static_cast<int>(cfg.rngSeed >> 63);
    beginMatch(cfg);
    toast(trf("The coin says: {0} to break", {playerNames()[static_cast<std::size_t>(cfg.firstBreaker)]}), ui::ToastKind::Moment, 3.5);
    keepRankedFromHere();
}

void GameApp::trackLag() {
    if (!lagging()) return;
    const RulesState& r = mc_.rulesState();
    if (r.activePlayer == lagBefore_.activePlayer && r.reracks == lagBefore_.reracks) return;
    if (const std::string news = ui::lagNews(lagBefore_, r, playerNames()); !news.empty()) toast(news, ui::ToastKind::Info, 3.0);
    lagBefore_ = r;
    stroke_.resetForNewTurn(0.0);
    aimAtRack(); // From where the next ball is
}

std::array<std::string, 2> GameApp::playerNames() const {
    const auto& cfg = mc_.config();
    if (online_) {
        std::array<std::string, 2> names{tr("You"), tr("You")};
        names[static_cast<std::size_t>(1 - online_->seat())] = friendName();
        return names;
    }
    if (storyMatch_ || solo_) {
        const story::At& at = storyMatch_ ? storyMatch_->at : solo_->at;
        const story::Bout* b = story::boutAt(at);
        const std::string hero = ui::storyHero(story::stories()[static_cast<std::size_t>(at.story)], b);
        return {hero, b ? std::string(tr(story::someone(b->rival).name)) : hero};
    }
    if (ranked_) return text::playerNames(cfg.playMode, cfg.aiDifficulty, rank::placeName(rank::placeOf(rankedAt_)).c_str());
    return text::playerNames(cfg.playMode, cfg.aiDifficulty,
                             careerRival_ >= 0 ? tr(career::rivals()[static_cast<std::size_t>(careerRival_)].name) : nullptr);
}

// What came of a file of the player's.
void GameApp::sayRead(bool unreadable, bool fromBackup, text::Key lost) {
    if (unreadable) toast(tr(lost), ui::ToastKind::Warning, 8.0);
    else if (fromBackup) toast(tr("A saved file could not be read. It was kept, and its backup is used."), ui::ToastKind::Warning, 8.0);
}

void GameApp::applyLanguage() {
    if (!newLanguage_) return;
    text::setLanguage(*newLanguage_);
    settings_.language = *newLanguage_ == text::Language::Chinese ? text::LanguageChoice::Chinese : text::LanguageChoice::English;
    newLanguage_.reset();
    toasts_.clear(); // Worded in the old one
    if (storyResult_) storyResult_ = ui::storyResult(storyBooked_, stories_, storyNews_, storyResult_->won);
    settingsDirty_ = true;
    saveSettingsIfDirty();
}

void GameApp::openTable() {
    const ui::ToastQueue said = toasts_; // By the files just read; a new match would clear it unseen
    if (opts_.exercise >= 0) startExercise(opts_.exercise);
    else if (screen_ == Screen::Playing) startMatch(choice_);
    else beginMatch(ui::matchConfig(choice_, matchSeed())); // The table behind the menu
    if (!said.toasts().empty()) toasts_ = said;
}

void GameApp::keepNothing() {
    for (auto* path : {&settingsPath_, &careerPath_, &recordsPath_, &trainingPath_, &cardPath_, &pursePath_, &storiesPath_, &rankPath_}) path->clear();
    keepMatches_ = false;
    matchFile_ = moments::MatchFile();
    storyFile_ = moments::MatchFile();
    savedStory_.reset();
    rankedFile_ = moments::MatchFile();
    savedRanked_.reset();
    rank_ = {};
    stories_ = {};
}

uint64_t GameApp::matchSeed() const {
    // Automated runs (screenshots, E2E) keep one fixed match so their results compare
    const bool automated = opts_.e2eSuite || !opts_.screenshot.empty();
    return chooseMatchSeed(opts_.seed > 0 ? static_cast<uint64_t>(opts_.seed) : (automated ? 42u : 0u));
}

void GameApp::startCareerMatch(int rival) {
    careerRival_ = careerChoice_ = rival;
    ranked_ = false;
    openMatch(career::matchFor(rival, matchSeed()));
}

void GameApp::enterTable() {
    screen_ = Screen::Playing;
    cam_.setMode(static_cast<input::CameraMode>(std::clamp(settings_.defaultCamera, 0, 3)));
    showcase_.clear();
    audio_.play(audio::Sfx::UiConfirm, 0.7);
}

void GameApp::openCareer() {
    screen_ = Screen::Career;
    cam_.setMode(input::CameraMode::FreeOrbit);
}

void GameApp::openCues() {
    cuesFromTable_ = screen_ == Screen::Playing;
    cueShown_.type = cuesFromTable_ ? cueInHand(false).type : cues::Type::Play;
    cueShown_.style = cues::usable(holdings(), settings_.cues)[static_cast<std::size_t>(cueShown_.type)];
    paused_ = false;
    screen_ = Screen::Cues;
    menus_.openCues();
}

std::string GameApp::cuesMatchLine() const {
    return cuesFromTable_ && online_ ? ui::matchLine(myTurn(), mc_.phase(), friendName(), mc_.shotClock()) : std::string{};
}

void GameApp::pickCues(const cues::CueSet& set) {
    settings_.cues = set;
    settingsDirty_ = true;
    saveSettingsIfDirty();
    audio_.play(audio::Sfx::UiConfirm, 0.7);
}

void GameApp::drawCuesScreen() {
    if (cuesFromTable_ && online_ && friendMissing()) { // The table says so, and asks what to do
        goBack();
        paused_ = false;
        return;
    }
    ui::CuesScreen m{};
    m.fromTable = cuesFromTable_;
    m.canTry = canTryCue();
    m.nextMatch = cuesFromTable_ && online_ != nullptr;
    m.match = cuesMatchLine();
    m.hurry = myTurn() && mc_.phase() != TurnPhase::Simulating && mc_.shotClock().warning();
    m.pictures = cueViews_.of(cueShown_.type);
    const auto a = menus_.drawCues(holdings(), settings_.cues, cueShown_, m, gui_);
    if (a.useCue) {
        cues::CueSet set = settings_.cues;
        set[static_cast<std::size_t>(cueShown_.type)] = cueShown_.style;
        pickCues(set);
    }
    if (a.useAllCues) pickCues(ui::useAllFour(holdings(), settings_.cues, cueShown_.style));
    if (a.tryCue) tryCue(cueShown_);
    else if (a.store) openStore(ui::storeAt(ui::StoreTab::Cues, static_cast<int>(cueShown_.type), cueShown_.style).value_or(ui::StoreChoice{}));
    else if (a.mainMenu) goBack();
}

void GameApp::openTraining() {
    screen_ = Screen::Training;
    cam_.setMode(input::CameraMode::FreeOrbit);
    if (!settings_.trainingOffered) {
        settings_.trainingOffered = true;
        settingsDirty_ = true;
        saveSettingsIfDirty();
    }
}

void GameApp::startExercise(int id) {
    exercise_.emplace(id);
    trainingChoice_ = id;
    trainingResult_.reset();
    setUpTry();
}

void GameApp::setUpTry() {
    careerRival_ = -1, ranked_ = false;
    beginMatch(exercise_->match());
    exercise_->begun(mc_);
    const auto& cue = mc_.table().cueBall().pos;
    stroke_.setAimTowards({cue.x, cue.z}, exercise_->layout().aimAt);
    stroke_.setAimYaw(stroke_.aimYaw() + training::exercise(exercise_->session().id()).aimOffDeg * 3.14159265358979 / 180.0);
}

void GameApp::trackTraining(double dt) {
    if (!exercise_ || trainingResult_) return;
    switch (exercise_->observe(mc_, dt, mc_.replay().isPlaying())) {
        case training::Flow::Event::None: break;
        case training::Flow::Event::Judged:
            if (exercise_->good()) {
                toast(tr("Good shot"), ui::ToastKind::Success, 1.4);
                audio_.play(audio::Sfx::UiConfirm, 0.6);
            } else if (inLesson() && !mc_.rulesState().lastFoul.occurred && !mc_.lastTelemetry().miscue) {
                toast(tr("Try again"), ui::ToastKind::Info, 1.4);
            }
            if (exercise_->session().finished()) { // Kept now: the player may move on before the result shows
                trainingNews_ = training::record(trained_, exercise_->session());
                if (trainingNews_ && !trainingPath_.empty() && !training::saveProgress(trained_, trainingPath_))
                    toast(tr("Your training could not be saved"), ui::ToastKind::Warning, 6.0);
                giveTitles(card::adopt(cardBook_, progress_, trained_, nullptr));
                saveCard();
                payOnceOnly("+{0} Chalk for your training");
            }
            break;
        case training::Flow::Event::SetUp: setUpTry(); break;
        case training::Flow::Event::Finished: {
            const training::Session& s = exercise_->session();
            trainingResult_ = ui::TrainingResult{s.id(), s.score(), trained_.bestOf(s.id()), trainingNews_};
            break;
        }
    }
}

void GameApp::skipLesson() {
    if (!inLesson() || trainingResult_) return;
    const int next = ui::nextExercise(exercise_->session().id());
    if (next >= 0) {
        startExercise(next);
        return;
    }
    openTraining();
    trainingChoice_ = training::kLessons; // On to the drills
}

void GameApp::beginMatch(const MatchConfig& cfg) {
    if (!cfg.drill || cfg.lag) exercise_.reset();
    leaveStoryMatch();
    const MatchConfig before = mc_.config();
    mc_.startMatch(cfg);
    matchBegan(before);
}

void GameApp::resumeSavedMatch(bool ranked) {
    if (!(ranked ? savedRanked_ : saved_)) return;
    exercise_.reset();
    leaveStoryMatch();
    ranked_ = ranked;
    std::optional<moments::SavedMatch>& saved = kept();
    careerRival_ = saved->rival;
    if (careerRival_ >= 0) careerChoice_ = careerRival_;
    choice_ = ranked ? ui::rankedChoiceOf(*saved, choice_) : ui::choiceOf(*saved, choice_);
    if (ranked) {
        rankedAt_ = rank_.points;
        saved->config.aiPersona = rank::rivalAt(rank_.points, saved->config.rngSeed); // Nothing has changed them since it began
    }
    const MatchConfig before = mc_.config();
    mc_.resumeMatch(saved->config, saved->at);
    matchBegan(before);
    goOnFrom(*saved);
}

// Everything a saved match has beside its table, which is there again. For every kind of match.
void GameApp::goOnFrom(const moments::SavedMatch& saved) {
    stats_ = saved.stats;
    if (saved.watch) cardWatch_ = *saved.watch;
    matchChalk_ = saved.chalk;
    prevTableOpen_ = mc_.rulesState().tableOpen; // Old news
    faceBallOn();
    keeper_.begin(mc_, true);
    if (const auto shot = saved.shot) apply(mc_, *shot); // The game was closed while the balls ran: they run again, to the same place
}

void GameApp::saveMatch() {
    std::optional<moments::SavedMatch>& to = kept();
    to = moments::SavedMatch{mc_.config(), careerRival_, {}, stats_, cardWatch_, matchChalk_, storyMatch_, {}};
    if (const auto shot = moments::savedShot(mc_)) to->at = shot->from, to->shot = shot->action;
    else to->at = mc_.standing();
    keptFile().save(moments::packMatch(*to));
}

void GameApp::keepMatch() {
    if (!keepMatches_ || online_ || drilling() || lagging()) return;
    switch (keeper_.observe(mc_)) {
        case moments::MatchKeeper::Do::Nothing: break;
        case moments::MatchKeeper::Do::Save: saveMatch(); break;
        case moments::MatchKeeper::Do::Forget:
            kept().reset();
            keptFile().forget();
            break;
    }
}

void GameApp::putMatchAway() {
    saveCard();
    putSoloAway();
    if (!keepMatches_ || online_ || drilling() || lagging() || !atTable()) return;
    // Leaving does not take a shot back
    for (int i = 0; i < 60 * 60 && mc_.phase() == TurnPhase::Simulating; ++i) {
        mc_.update(1.0 / 60.0);
        trackMatch();
        keepMatch();
    }
    winShot_.reset();
    // The time left, the pocket called, where the cue ball is held. The computer starts its turn again.
    if (keeper_.started() && moments::canKeep(mc_) && mc_.phase() != TurnPhase::Simulating && mc_.isHumanTurn()) saveMatch();
    saveCard(); // With that last shot
}

void GameApp::matchBegan(const MatchConfig& before) {
    ++tablesLaid_;
    const MatchConfig& cfg = mc_.config();
    trying_.reset();
    if (triedCloth_) {
        triedCloth_.reset();
        applyLooks();
    }
    trainingResult_.reset();
    const bool geometryChanged = !sceneReady_ || before.ruleset != cfg.ruleset || before.tableSize != cfg.tableSize || before.pockets != cfg.pockets;
    if (geometryChanged) rebuildScene();
    stroke_.resetForNewTurn(0.0);
    aimAtRack();
    eventsSeen_ = 0;
    replayEventIdx_ = 0;
    prevPhase_ = mc_.phase();
    prevTableOpen_ = true;
    dragBall_ = -1;
    hand_.end();
    viewBeforeMoving_.reset();
    toasts_.clear();
    stats_.reset();
    cardWatch_.begin(mc_, std::max(0, cardSeat()), cardBook_.shots);
    keeper_.begin(mc_, false);
    matchSaveFailed_ = false;
    rackMoment_.clear();
    recordNews_.clear();
    rackChalk_ = {};
    matchChalk_ = 0;
    winShot_.reset();
    careerResult_.reset();
    rankChange_.reset();
    rankSaid_ = true;
    entranceFor_ = -1.0;
    wonFor_ = 0.0;
    if (!online_) gui_.setNames(settings_.onlineName); // On the card at a win
}

void GameApp::trackMatch() {
    if (drilling() || lagging() || mc_.isPractice()) return;
    const moments::News news = stats_.observe(mc_);
    applaud(news);
    if (storyMatch_) storyMatch_->observe(news, stats_);
    watchForCard(news);
    if (news.breakMark > 0)
        toast(ui::breakMarkLine(playerNames()[static_cast<std::size_t>(news.breakBy)], news.breakMark), ui::ToastKind::Moment, 5.0);
    if (!news.rackOver) return;
    rackMoment_ = ui::momentTitle(news.moment);
    if (news.matchOver) {
        bookCareer();
        bookRank();
        bookRecords();
        if (storyMatch_) bookStory(storyMatch_->at, storyMatch_->result(mc_, stats_));
    }
    const bool person = mc_.config().playMode == PlayMode::Local2Player || news.winner != MatchController::kAIPlayer;
    if (person && news.decidingBall >= 0) showWinningShot(news.decidingBall);
}

void GameApp::bookRecords() {
    const int me = cardSeat();
    if (me < 0) return;
    recordNews_ = ui::recordNewsLine(moments::record(records_, stats_.player(me), mc_.matchWinner() == me), records_);
    if (!recordsPath_.empty() && !moments::saveRecords(records_, recordsPath_))
        toast(tr("Your records could not be saved"), ui::ToastKind::Warning, 6.0);
}

void GameApp::showWinningShot(int ball) {
    if (!winReplays_ || !settings_.winReplay) return;
    winShot_ = moments::winningShot(mc_.geometry(), mc_.replay(), ball,
                                    static_cast<double>(std::max(1, GetScreenWidth())) / std::max(1, GetScreenHeight()), rooms::cameraRoom(room()));
    winPause_ = moments::kPause;
    skipReplay_ = false;
}

void GameApp::playWinningShot(double dt) {
    ReplayRecorder& replay = mc_.replay();
    if (winPause_ > 0.0 && !skipReplay_) {
        winPause_ -= dt;
        if (winPause_ > 0.0) return;
        replay.startPlayback(moments::kSlowMotion, winShot_->from);
        const auto& ev = replay.events();
        replayEventIdx_ = static_cast<std::size_t>(
            std::find_if(ev.begin(), ev.end(), [&](const ImpactEvent& e) { return e.time >= winShot_->from; }) - ev.begin());
        soundTime_ = winShot_->from;
        return;
    }
    if (!skipReplay_) replay.update(dt);
    if (skipReplay_ || !replay.isPlaying() || replay.playbackTime() >= winShot_->to) {
        replay.stopPlayback();
        winShot_.reset();
    }
}

void GameApp::skipReplay() {
    skipReplay_ = replaying(); // Ends with this frame's step, so that the same press does not also shoot or place the ball
}

const input::CamPose& GameApp::viewPose() const { return winShot_ && winPause_ <= 0.0 ? winShot_->view : cam_.pose(); }

void GameApp::bookCareer() {
    if (careerRival_ < 0) return;
    const auto outcome = career::recordMatch(progress_, careerRival_, mc_.matchWinner() == 0, stats_.tracker(0));
    careerResult_ = ui::CareerResult{outcome, progress_.rivals[static_cast<std::size_t>(careerRival_)], careerRival_};
    if (outcome.unlockedRival >= 0) careerChoice_ = outcome.unlockedRival;
    if (!careerPath_.empty() && !career::saveProgress(progress_, careerPath_))
        toast(tr("Your career could not be saved"), ui::ToastKind::Warning, 6.0);
    giveTitles(card::adopt(cardBook_, progress_, trained_, nullptr));
    saveCard();
    payOnceOnly("+{0} Chalk for your career stars");
}

void GameApp::saveSettingsIfDirty() {
    if (!settingsDirty_ || settingsPath_.empty() || opts_.e2eSuite || !opts_.screenshot.empty()) return;
    settings_.display = window_.display();
    if (!saveSettings(settings_, settingsPath_))
        toast(tr("Your settings could not be saved"), ui::ToastKind::Warning, 5.0);
    settingsDirty_ = false;
}

// ============================================================================ helpers
const TableState& GameApp::displayTable() const {
    return mc_.replay().isPlaying() ? mc_.replay().playbackTable() : mc_.renderTable();
}

bool GameApp::humanCanShoot() const {
    return screen_ == Screen::Playing && mc_.phase() == TurnPhase::Aiming && myTurn() &&
           !mc_.replay().isPlaying() && !(exercise_ && exercise_->waiting()) && !(solo_ && solo_->tries.waiting()) && !hand_.active();
}

bool GameApp::humanPlacing() const {
    return screen_ == Screen::Playing && !drilling() && isPlacement(mc_.phase()) && myTurn() && !mc_.replay().isPlaying() && !hand_.active();
}

void GameApp::autoPlaceCueBall() {
    const TurnPhase p = mc_.phase();
    if (!isPlacement(p)) return;
    mc_.placeCueBall(mc_.geometry().findValidCueBallSpot(p == TurnPhase::BallInHandBehindHeadString,
                                                         p == TurnPhase::PlaceCueInD, mc_.table()));
}

bool GameApp::playUntil(const std::function<bool(const AITurn&)>& wanted, int maxSteps) {
    return playOn([&] { return mc_.isAITurn() && mc_.phase() == TurnPhase::Aiming && wanted(mc_.aiTurn()); }, maxSteps);
}

bool GameApp::playOn(const std::function<bool()>& wanted, int maxSteps, AIDifficulty skill) {
    AIPlayer me;
    me.configure(skill, 5);
    const auto& r = mc_.rulesState();
    for (int i = 0; i < maxSteps; ++i) {
        const TurnPhase p = mc_.phase();
        trackMatch();
        if (wanted()) return true;
        winShot_.reset();
        if (p == TurnPhase::MatchOver) beginMatch(mc_.config());
        else if (p == TurnPhase::FrameOver) mc_.startNextFrame();
        else if (p == TurnPhase::Simulating || mc_.isAITurn()) {
            mc_.setLive(false); // Nobody is watching
            mc_.update(1.0 / 60.0);
        } else if (isPlacement(p)) {
            if (!mc_.placeCueBall(me.planCuePlacement(mc_.ruleset(), r, mc_.table()))) autoPlaceCueBall();
        } else if (p == TurnPhase::FoulDecision) mc_.applyFoulChoice(me.chooseFoulChoice(mc_.ruleset(), r, mc_.table()));
        else if (p == TurnPhase::PushOutDecision) mc_.applyPushOutChoice(me.choosePlayAfterPushOut(mc_.ruleset(), r, mc_.table()));
        else if (p == TurnPhase::BreakDecision) mc_.applyBreakChoice(me.chooseBreakChoice(mc_.ruleset(), r, mc_.table()));
        else {
            const AIPlayer::ShotPlan plan = me.plan(mc_.ruleset(), mc_.physics(), r, mc_.table());
            if (plan.pushOut) mc_.declarePushOut();
            mc_.setCalledPocket(plan.calledPocket);
            if (!mc_.executeShot(plan.shot)) return false;
        }
    }
    return false;
}

void GameApp::faceBallOn() {
    if (lagging() || mc_.rulesState().isBreakShot) return aimAtRack();
    const auto& cue = mc_.table().cueBall().pos;
    if (const auto p = input::facingAim(mc_.table(), mc_.geometry().spec().ballRadius, mc_.ruleset().legalTargets(mc_.rulesState(), mc_.table()), stroke_.aimYaw()))
        stroke_.setAimTowards({cue.x, cue.z}, *p);
}

void GameApp::aimAtRack() {
    if (lagging()) return stroke_.setAimYaw(0.0); // Straight up the table
    const auto& cue = mc_.table().cueBall().pos;
    const TableSpec& s = mc_.geometry().spec();
    const bool snooker = mc_.config().ruleset == GameRulesetType::Snooker;
    Vec2 target = snooker ? mc_.geometry().spotForColor(BallColor::Pink) : Vec2{0.0, s.footSpotZ};
    if (const auto open = input::openingAimPoint(mc_.table(), s.ballRadius, target, snooker)) target = *open;
    if (std::abs(target.z - cue.z) < 0.05 && std::abs(target.x - cue.x) < 0.05) target.z -= 0.5;
    stroke_.setAimTowards({cue.x, cue.z}, target);
}

std::optional<ShotInput> GameApp::opponentShot() const {
    if (!theirTurn() || mc_.replay().isPlaying()) return std::nullopt;
    if (mc_.phase() == TurnPhase::Simulating) return mc_.lastShot();
    const AITurn t = theirCue();
    return t.cueOut ? std::optional(t.shot) : std::nullopt;
}

double GameApp::drawnCueElevation() const {
    const TableSpec& spec = mc_.geometry().spec();
    if (const auto s = opponentShot())
        return input::drawnCueElevationDeg(spec, displayTable(), s->aimYaw, s->tipOffsetX, s->tipOffsetY,
                                           mc_.physics().held(mc_.table(), *s).elevationDeg);
    return input::drawnCueElevationDeg(spec, displayTable(), stroke_.aimYaw(), stroke_.tipOffsetX(), stroke_.tipOffsetY(),
                                       stroke_.effectiveElevationDeg());
}

input::CameraContext GameApp::cameraContext() const {
    input::CameraContext c{};
    const TableState& t = displayTable();
    const TableSpec& s = mc_.geometry().spec();
    const auto& cue = t.cueBall();
    c.cueBall = isOnTable(cue) ? cue.pos : Vec3{0.0, s.ballRadius, s.headStringZ};
    const auto opponent = opponentShot();
    c.aimYaw = opponent ? opponent->aimYaw : stroke_.aimYaw();
    c.elevationDeg = drawnCueElevation();
    c.simulating = mc_.phase() == TurnPhase::Simulating || replaying();
    c.opponentTurn = theirTurn();
    c.opponentCue = opponent && !c.simulating;
    c.question = isDecision(mc_.phase()) && myTurn() && !drilling() && !c.simulating;
    c.rackOver = isFrameEndPhase(mc_.phase());
    double wsum = 0.0;
    Vec3 focus{};
    for (const auto& b : t.balls) {
        if (!isOnTable(b)) continue;
        const double sp = b.vel.length();
        if (sp < 0.02) continue;
        focus += b.pos * sp;
        wsum += sp;
    }
    c.anyMoving = wsum > 0.0;
    c.motionFocus = c.anyMoving ? focus / wsum : c.cueBall;
    c.tableHalfLength = s.outerLength * 0.5;
    c.tableHalfWidth = s.outerWidth * 0.5;
    c.clothHalfLength = s.halfLength();
    c.clothHalfWidth = s.halfWidth();
    c.tvYaw = mc_.config().ruleset == GameRulesetType::Snooker ? std::numbers::pi : 0.0; // Snooker is shown over the black
    c.aimTop = ui::aimTop(static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()));
    c.aspect = static_cast<double>(std::max(1, GetScreenWidth())) / std::max(1, GetScreenHeight());
    const ui::HudInsets hud = ui::hudInsets(static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()), cardAtSide(), c.question);
    c.insets = {hud.left, hud.top, hud.right, hud.bottom};
    return c;
}

Camera3D GameApp::raylibCamera() const {
    const auto& p = viewPose();
    Camera3D c{};
    c.position = {static_cast<float>(p.position.x), static_cast<float>(p.position.y), static_cast<float>(p.position.z)};
    c.target = {static_cast<float>(p.target.x), static_cast<float>(p.target.y), static_cast<float>(p.target.z)};
    c.up = {static_cast<float>(p.up.x), static_cast<float>(p.up.y), static_cast<float>(p.up.z)};
    c.fovy = static_cast<float>(p.fovyDeg);
    c.projection = CAMERA_PERSPECTIVE;
    return c;
}

std::optional<Camera3D> GameApp::showcaseCamera() const {
    if (showcase_.empty() && !clothOnShow() && !storyTable()) return std::nullopt;
    const TableSpec& s = mc_.geometry().spec();
    const float k = static_cast<float>(s.outerLength * 0.5 / 1.41); // 1.0 on the JOY Q8 9-ft
    Camera3D c{};
    c.up = {0, 1, 0};
    c.fovy = 40.0f;
    c.projection = CAMERA_PERSPECTIVE;
    const float hx = static_cast<float>(s.halfWidth()), hz = static_cast<float>(s.halfLength());
    if (clothOnShow()) { // The whole table above the store's bar
        const float wide = std::min(1.0f, static_cast<float>(GetScreenWidth()) / static_cast<float>(std::max(1, GetScreenHeight())) / 1.6f);
        const float aside = 0.42f * k; // The name stands on the left
        c.position = {2.85f * k / wide, 2.6f * k / wide, aside};
        c.target = {0.30f * k, -0.62f * k, aside};
        c.fovy = 42.0f;
    } else if (storyTable()) { // Low, between the people and above what they say
        const float wide = std::min(1.0f, static_cast<float>(GetScreenWidth()) / static_cast<float>(std::max(1, GetScreenHeight())) / 1.6f);
        const float t = storiesMove() ? static_cast<float>(uiClock_) : 0.0f; // Slowly past the table and back
        const float yaw = 0.42f + 0.16f * std::sin(0.11f * t), away = (3.25f + 0.18f * std::sin(0.07f * t)) * k / wide;
        c.position = {away * std::sin(yaw), (0.86f + 0.08f * std::sin(0.09f * t + 1.0f)) * k / wide, away * std::cos(yaw)};
        c.target = {0.0f, -0.34f * k, 0.0f};
        c.fovy = 50.0f;
    } else if (showcase_ == "pocket") {
        c.position = {hx * 0.48f, 0.30f, hz - 0.47f};
        c.target = {hx - 0.01f, 0.02f, hz - 0.03f};
        c.fovy = 38.0f;
    } else if (showcase_ == "side_pocket") { // Right middle pocket, from the table side
        c.position = {hx * 0.30f, 0.26f, 0.34f};
        c.target = {hx + 0.02f, 0.0f, 0.0f};
        c.fovy = 34.0f;
    } else if (showcase_ == "legs") {
        c.position = {2.4f * k, -0.30f, 2.1f * k};
        c.target = {0.0f, -0.32f, 0.0f};
        c.fovy = 44.0f;
    } else if (showcase_ == "side_elevated") {
        c.position = {2.3f * k, 1.15f, 0.35f * k};
        c.target = {0.0f, -0.05f, -0.05f * k};
        c.fovy = 42.0f;
    } else { // hero
        c.position = {1.75f * k, 1.30f * k, 2.55f * k};
        c.target = {0.0f, -0.08f, 0.05f};
    }
    return c;
}

std::optional<Vec2> GameApp::mouseOnSlate() const {
    const Ray ray = GetScreenToWorldRay(GetMousePosition(), showcaseCamera().value_or(raylibCamera()));
    const double planeY = mc_.geometry().spec().ballRadius;
    if (std::abs(ray.direction.y) < 1e-5f) return std::nullopt;
    const double t = (planeY - ray.position.y) / ray.direction.y;
    if (t <= 0.0) return std::nullopt;
    return Vec2{ray.position.x + ray.direction.x * t, ray.position.z + ray.direction.z * t};
}

double GameApp::panFor(const Vec3& p) const {
    const auto& pose = viewPose();
    const Vec3 f = (pose.target - pose.position).normalized();
    const Vec3 r = f.cross(pose.up).normalized();
    const Vec3 d = p - pose.position;
    return std::clamp(d.dot(r) / std::max(0.4, d.length()) * 1.4, -1.0, 1.0);
}

void GameApp::syncViewport() {
    const int w = GetRenderWidth(), h = GetRenderHeight();
    if (w <= 0 || h <= 0) return;
    if (w != lastViewportW_ || h != lastViewportH_) {
        scene_.resize(w, h);
        lastViewportW_ = w;
        lastViewportH_ = h;
    }
}

// ============================================================================ frame
void GameApp::frame(double dt, bool deterministic) {
    const double tStart = GetTime();
    if (prevFrameStart_ >= 0.0) {
        sample_.frameMs = (tStart - prevFrameStart_) * 1000.0;
        sample_.gpuSceneMs = gpuTimer_.lastMs();
        perf_.add(sample_);
    }
    prevFrameStart_ = tStart;
    sample_ = FrameSample{};
    const WindowActions wa = window_.update(hudFullscreenRequest_, !gui_.wantsKeyboard());
    hudFullscreenRequest_ = false;
    if (wa.cancelStroke) stroke_.cancelStroke();
    // Raylib reports the first cursor position as a jump from (0,0); screenshots never read the mouse
    suppressMouse_ = wa.suppressMouse || framesRun_ < 3 || deterministic;
    ++framesRun_;
    const bool wasPad = device_.pad();
    readPad(dt, deterministic);
    updateCursorLock(deterministic);
    const int firstKey = GetKeyPressed(); // Takes it: this is the only place that sees it
    const bool pressed = firstKey != 0 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
    device_.update(pad_.frame(), pressed,
                   std::hypot(GetMouseDelta().x, GetMouseDelta().y), suppressMouse_);
    if (pad_.frame().unplugged && wasPad) {
        toast(tr("Controller disconnected"), ui::ToastKind::Warning, 4.0);
        if (screen_ == Screen::Playing) {
            stroke_.cancelStroke();
            paused_ = true;
        }
    }
    const bool onPad = device_.pad() || !opts_.pad.empty();
    if (onPad && !padHinted_) { // New buttons: say what they do, even after the first few shots
        padHinted_ = true;
        hintFrom_ = humanShots_;
        hint_ = {};
        miscueNote_.clear();
    }
    // No pointer while the controller is in use. A locked one is hidden already.
    if (const bool hide = onPad && !cursor_.locked(); hide != pointerHidden_) {
        pointerHidden_ = hide;
        if (hide) HideCursor();
        else if (!cursor_.locked()) ShowCursor();
    }
    if (onPad) gui_.setMouseCaptured(true);
    const input::PadMenuKeys menuKeys = padMenu_.update(pad_.frame(), menusOpen());
    const input::PadStyle style = opts_.pad == "shapes" ? input::PadStyle::PlayStation
                                  : opts_.pad == "swapped"  ? input::PadStyle::Nintendo
                                                             : pad_.frame().style;
    gui_.setPad(onPad ? ui::Pad(style) : ui::Pad{}, menuKeys);
    if (wa.toggleDisplay) {
        settingsDirty_ = true;
        toast(window_.display() == DisplayMode::BorderlessFullscreen ? tr("Borderless fullscreen") : tr("Windowed"));
    }
    syncViewport();
    applyLanguage();
    padEditing_ = menusOpen() && ImGui::IsAnyItemActive(); // Asked now: the frame about to begin lets go of it on B
    gui_.beginFrame();

    const bool title = opening_ != nullptr;
    if (title) updateOpening(dt, wa.toggleDisplay ? 0 : firstKey, wa.toggleDisplay);
    const bool wiped = !title && updateWipe(dt, pressed), waits = title || wipeHolds();
    const bool skipped = wiped || waits || updateEntrance(dt, pressed);
    if (!skipped) {
        routeEscapeKey();
        handleGlobalKeys();
        handlePadButtons();
    }
    updateOnline(dt);
    if (bot_) bot_->update(dt);
    // A friend does not wait for a menu: only the player's hands are off the table then
    if (!waits && atTable() && (!entranceOn() || online_) && (screen_ == Screen::Playing ? !paused_ || online_ : online_ != nullptr)) {
        if (screen_ == Screen::Playing && !paused_ && !onlinePanelOpen() && !entranceOn() && !letGoFirst_) {
            updatePocketCall();
            if (!scriptedInput_) handleGameplayInput(dt);
        }
        showMyCue();
        if (winShot_) playWinningShot(dt);
        else if (mc_.replay().isPlaying() && skipReplay_) mc_.replay().stopPlayback();
        else if (mc_.replay().isPlaying()) mc_.replay().update(dt);
        else if (!online_) { // Online the session moves it
            mc_.setLive(opts_.screenshot.empty()); // Pictures have to come out the same
            const bool held = !paused_ && ((!gui_.wantsKeyboard() && IsKeyDown(KEY_SPACE)) || pad_.frame().isDown(input::PadButton::A));
            rollRate_ = faster_.update(mc_.phase() == TurnPhase::Simulating, held, theirTurn());
            mc_.update(dt * rollRate_);
        }
        skipReplay_ = false;
        postShotFeedback();
        trackMatch();
        trackLag();
        keepMatch();
        processAudio(); // Before the next try clears the last shot's sounds
        trackTraining(dt);
        trackSolo(dt);
    }
    const bool written = matchFile_.settled(false), storyWritten = storyFile_.settled(false), rankedWritten = rankedFile_.settled(false);
    if ((!written || !storyWritten || !rankedWritten) && !std::exchange(matchSaveFailed_, true)) // On any screen: leaving the table saves too
        toast(tr("Your match could not be saved"), ui::ToastKind::Warning, 6.0);
    soundRoom(dt);
    updateVibration(dt);
    updateCamera(dt);
    if (!entranceOn() && !waits) toasts_.update(dt); // Whose break it is waits until it can be read
    trails_.update(displayTable(), mc_.phase() == TurnPhase::Simulating || mc_.replay().isPlaying(), dt);

    fpsTimer_ += dt;
    ++fpsFrames_;
    if (fpsTimer_ >= 0.5) {
        fps_ = static_cast<int>(std::lround(fpsFrames_ / fpsTimer_));
        fpsTimer_ = 0.0;
        fpsFrames_ = 0;
    }

    const double tLogic = GetTime();
    sample_.logicMs = (tLogic - tStart) * 1000.0;

    scene_.pollRooms();
    BeginDrawing();
    seeScreens(false);
    // The home screen covers the table, so drawing it there would only burn battery. The first few
    // frames still do, to have the shaders warm before the first match.
    const bool tableHidden = screen_ != Screen::Playing && !clothOnShow() && !storyTable() && framesRun_ > 3;
    if (clothDrawn_ != clothOnTable()) applyLooks();
    const bool cueInStore = screen_ == Screen::Store && storeShown_.tab == ui::StoreTab::Cues;
    if (!wa.skipRender && (screen_ == Screen::Cues || cueInStore)) {
        cueTurn_ += opts_.screenshot.empty() ? static_cast<float>(dt) * 0.45f : 0.0f;
        const float w = static_cast<float>(GetScreenWidth()), h = static_cast<float>(GetScreenHeight());
        scene_.showCue(cueInStore ? cues::Choice{ui::storeNumber(storeShown_), static_cast<cues::Type>(storeShown_.part)} : cueShown_);
        const float s = ui::uiScale(w, h), bottom = cueInStore ? ui::storeLayout(w, h, s, ui::StoreTab::Cues, 0, 0.0f).stage.bottom() : ui::cuesLayout(w, h, s, 0.0f).stage.bottom();
        scene_.renderShowroom(cueTurn_, bottom / h);
    } else if (!wa.skipRender && (!tableHidden || opening_)) {
        gpuTimer_.begin();
        opening_ ? renderOpening() : renderScene();
        gpuTimer_.end();
    } else {
        ClearBackground(BLACK);
    }
    const double tScene = GetTime();
    sample_.sceneCpuMs = (tScene - tLogic) * 1000.0;
    opening_ ? drawOpening() : drawUi();
    drawWipe();
    if (std::exchange(goBackSoon_, false)) goBack();
    gui_.setRising(wipesOn_ && settings_.animations);
    gui_.endFrame();
    seeScreens(true);
    if (openingEnds_) leaveOpening(true);
    const double tUi = GetTime();
    sample_.uiMs = (tUi - tScene) * 1000.0;
    if (!captureNow_.empty()) {
        Image img = LoadImageFromScreen();
        ExportImage(img, captureNow_.c_str());
        UnloadImage(img);
        captureNow_.clear();
    }
    EndDrawing();
    sample_.presentMs = (GetTime() - tUi) * 1000.0;
    audio_.setMuted(settings_.muted);
}

bool GameApp::overlayOpen() const {
    if (paused_ || showControls_ || showPositions_ || onlinePanelOpen() || entranceOn()) return true;
    if (replaying()) return false; // Seen without the panel it was started from
    if (exercise_) return trainingResult_.has_value();
    if (solo_) return storyResult_.has_value();
    const TurnPhase ph = mc_.phase();
    if (ph == TurnPhase::FrameOver || ph == TurnPhase::MatchOver) return true;
    return isDecision(ph) && myTurn();
}

bool GameApp::menusOpen() const { return screen_ != Screen::Playing || overlayOpen(); }

void GameApp::readPad(double dt, bool deterministic) {
    input::PadRaws raws{};
    if (scriptedPad_) {
        raws = *scriptedPad_;
    } else if (!deterministic) {
        bool unknown = false;
        raws = input::readPads(&unknown);
        if (unknown && !padUnknownTold_) {
            padUnknownTold_ = true;
            toast(tr("This controller was not recognised"), ui::ToastKind::Warning, 5.0);
        }
        if (!IsWindowFocused()) // The player is in another program; the pad is still plugged in
            for (auto& r : raws) {
                input::PadRaw rest{};
                rest.connected = r.connected;
                rest.style = r.style;
                rest.link = r.link;
                rest.product = r.product;
                r = rest;
            }
    }
    pad_.update(raws, dt);
}

void GameApp::handlePadButtons() {
    const input::PadFrame& p = pad_.frame();
    if (!p.connected) return;
    const bool replay = screen_ == Screen::Playing && replaying();
    input::PadBackContext c{};
    c.playing = screen_ == Screen::Playing;
    c.paused = paused_;
    c.controlsOpen = showControls_ || showPositions_;
    c.career = screen_ != Screen::Start && screen_ != Screen::Playing;
    c.replay = replay;
    c.editing = padEditing_ || menus_.typing();
    switch (input::routePadBack(c, p.wasPressed(input::PadButton::B), p.wasPressed(input::PadButton::Menu))) {
        case input::PadBack::CloseControls: closeSheet(); return;
        case input::PadBack::Resume: paused_ = false; saveSettingsIfDirty(); return;
        case input::PadBack::GoHome: goBackSoon_ = true; return;
        case input::PadBack::StopReplay: skipReplay(); return;
        case input::PadBack::Pause:
            stroke_.cancelStroke();
            paused_ = true;
            return;
        case input::PadBack::None: break;
    }
    if (screen_ != Screen::Playing || paused_ || showControls_ || showPositions_) return;
    if (askLeave_ && p.wasPressed(input::PadButton::B)) askLeave_ = false;
    if (p.wasPressed(input::PadButton::Y)) cycleCamera();
    if (hand_.active()) { // A, the sticks and the D-pad move the balls
        if (p.wasPressed(input::PadButton::B)) ballHandBack();
        return;
    }
    if (replay) {
        if (p.wasPressed(input::PadButton::A)) skipReplay();
        else if (p.wasPressed(input::PadButton::X) && !winShot_) mc_.replay().setSpeed(mc_.replay().speed() < 0.75 ? 1.0 : 0.5);
        return;
    }
    if (overlayOpen()) return;
    if (p.wasPressed(input::PadButton::X)) {
        switch (input::padXJob(mc_.canDeclarePushOut() && myTurn(), canCallPocket(), mc_.isPractice())) {
            case input::PadX::PushOut: callPushOut(); break;
            case input::PadX::CallPocket: cyclePocket(1); break;
            case input::PadX::Undo: undoShot(); break;
            case input::PadX::None: break;
        }
    }
    if (p.wasPressed(input::PadButton::View) && canTossCoin()) {
        tossCoin(afterLag_);
    } else if (p.wasPressed(input::PadButton::View) && inLesson()) {
        skipLesson();
    } else if (p.wasPressed(input::PadButton::View)) {
        const bool more = mc_.canExtendShotClock() && myTurn();
        switch (input::padViewJob(more, mc_.isPractice(), mc_.replay().hasRecording())) {
            case input::PadView::ExtraTime: act(MatchAction::of(MatchAction::Kind::MoreTime)); break;
            case input::PadView::Retry: retryShot(); break;
            case input::PadView::Replay: toggleReplay(); break;
            case input::PadView::None: break;
        }
    }
}

bool GameApp::canCallPocket() const { return humanCanShoot() && mc_.needsCalledPocket(); }

void GameApp::cyclePocket(int dir) {
    caller_.cycle(dir);
    mc_.setCalledPocket(caller_.pocket());
    toast(trf("Called: {0}", {input::pocketNameFacing(mc_.geometry(), caller_.pocket(), input::screenFarDirection(cam_.pose()))}),
          ui::ToastKind::Info, 1.4);
}

void GameApp::cycleCamera() {
    cam_.cycleMode();
    showcase_.clear();
    toast(trf("Camera: {0}", {input::cameraModeName(cam_.mode())}), ui::ToastKind::Info, 1.5);
}

void GameApp::toggleReplay() {
    if (!mc_.replay().hasRecording() || mc_.phase() == TurnPhase::Simulating) return;
    if (replaying()) {
        skipReplay();
    } else {
        stroke_.cancelStroke();
        mc_.replay().startPlayback(1.0);
        replayEventIdx_ = 0;
    }
}

bool GameApp::canMoveBalls() const {
    return screen_ == Screen::Playing && mc_.isPractice() && !drilling() && mc_.phase() != TurnPhase::Simulating &&
           !isFrameEndPhase(mc_.phase()) && !mc_.replay().isPlaying();
}

void GameApp::startMovingBalls() {
    if (!canMoveBalls() || hand_.active()) return;
    stroke_.cancelStroke();
    const Vec3& cue = mc_.table().cueBall().pos;
    hand_.begin(isOnTable(mc_.table().cueBall()) ? Vec2{cue.x, cue.z} : Vec2{});
    handRoom_ = true;
    if (cam_.mode() != input::CameraMode::TopDown) {
        viewBeforeMoving_ = cam_.mode();
        cam_.setMode(input::CameraMode::TopDown);
        showcase_.clear();
    }
}

void GameApp::stopMovingBalls() {
    if (!hand_.active()) return;
    hand_.end();
    if (viewBeforeMoving_ && cam_.mode() == input::CameraMode::TopDown) cam_.setMode(*viewBeforeMoving_); // Not if they chose another
    viewBeforeMoving_.reset();
}

void GameApp::ballHandBack() {
    if (hand_.held() < 0) return stopMovingBalls();
    mc_.moveBallInPractice(hand_.held(), hand_.home());
    hand_.putDown(mc_.table());
    handRoom_ = true;
}

void GameApp::updateBallHand(const input::PlacementInput& in, bool press) {
    if (!canMoveBalls()) return stopMovingBalls();
    const TableSpec& spec = mc_.geometry().spec();
    const Vec2 was = hand_.at(), to = hand_.move(in, {spec.halfWidth(), spec.halfLength(), spec.ballRadius});
    if (hand_.held() >= 0 && (to.x != was.x || to.z != was.z)) handRoom_ = mc_.moveBallInPractice(hand_.held(), to);
    if (!press) return;
    if (hand_.held() >= 0) {
        hand_.putDown(mc_.table());
        handRoom_ = true;
        audio_.play(audio::Sfx::UiTick, 0.6);
    } else if (hand_.pickUp(mc_.table(), spec.ballRadius)) {
        audio_.play(audio::Sfx::UiTick, 0.4);
    }
}

void GameApp::undoShot() {
    stopMovingBalls();
    if (mc_.isPractice() && mc_.phase() != TurnPhase::Simulating && mc_.undoPracticeShot()) toast(tr("Shot undone"), ui::ToastKind::Info, 1.5);
}

void GameApp::retryShot() {
    stopMovingBalls();
    if (mc_.isPractice() && mc_.phase() != TurnPhase::Simulating && mc_.retryPracticeShot())
        toast(tr("Retrying the shot"), ui::ToastKind::Info, 1.5);
}

void GameApp::callPushOut() {
    if (mc_.canDeclarePushOut() && myTurn() && act(MatchAction::of(MatchAction::Kind::PushOut))) toast(tr("Push-out declared"), ui::ToastKind::Warning);
}

void GameApp::updateCursorLock(bool deterministic) {
    input::CursorContext c{};
    c.focused = IsWindowFocused();
    c.playing = screen_ == Screen::Playing && !replaying();
    c.overlayOpen = overlayOpen();
    c.automated = deterministic || scriptedInput_ || opts_.e2eSuite || !opts_.screenshot.empty();
    c.mouseLookView = showcase_.empty() && (cam_.mode() == input::CameraMode::CueAim ||
                                            cam_.mode() == input::CameraMode::ShotFollow);
    c.canAim = humanCanShoot() && dragBall_ < 0;
    c.strokeArmed = stroke_.strokeArmed();
    c.placing = humanPlacing() || hand_.active();
    c.cameraDrag = rmbCameraDrag_ && IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
    c.freeHeld = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
    c.buttonDown = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    c.dial = c.canAim || humanPlacing();
    const bool wasPointing = cursor_.pointing();
    const input::CursorDecision d = cursor_.update(c);
    const bool toDial = d.pointer == input::PointerMove::ToDial;
    // Where it comes back to. Not a place on the dial, where Alt had put it.
    if ((d.changed && d.locked && !wasPointing) || (toDial && !d.changed)) cursorRestore_ = GetMousePosition();
    if (d.changed && d.locked) DisableCursor();
    if (d.changed && !d.locked) {
        EnableCursor();
        pointerHidden_ = false; // It has just become visible
    }
    if (toDial) {
        const auto [x, y] = ui::dialCentre(static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()));
        SetMousePosition(static_cast<int>(x), static_cast<int>(y));
    } else if ((d.changed && !d.locked) || d.pointer == input::PointerMove::Back) {
        SetMousePosition(static_cast<int>(cursorRestore_.x), static_cast<int>(cursorRestore_.y));
    }
    gui_.setMouseCaptured(d.locked);
    if (d.suppressDelta) suppressMouse_ = true;
}

void GameApp::routeEscapeKey() {
    escAction_ = input::EscAction::None;
    if (gui_.wantsTextInput() || !IsKeyPressed(KEY_ESCAPE)) return;
    input::EscContext c{};
    c.playing = screen_ == Screen::Playing;
    c.paused = paused_;
    c.controlsOpen = showControls_ || showPositions_;
    c.strokeArmed = stroke_.strokeArmed();
    c.movingBalls = hand_.active();
    c.career = screen_ != Screen::Start && screen_ != Screen::Playing;
    c.typing = menus_.typing();
    escAction_ = input::routeEscape(c);
    switch (escAction_) {
        case input::EscAction::CloseControls: closeSheet(); break;
        case input::EscAction::Resume: paused_ = false; saveSettingsIfDirty(); break;
        case input::EscAction::Pause:
            if (askLeave_) askLeave_ = false; // Esc says no to the question
            else paused_ = true;
            break;
        case input::EscAction::GoHome: goBackSoon_ = true; break;
        case input::EscAction::StopMoving: ballHandBack(); break;
        case input::EscAction::CancelStroke: // The stroke controller cancels it this frame
        case input::EscAction::None: break;
    }
}

void GameApp::handleGlobalKeys() {
    if (gui_.wantsKeyboard()) return;
    if (IsKeyPressed(KEY_H) && !showPositions_) showControls_ = !showControls_;
    if (IsKeyPressed(KEY_F3)) {
        perfOverlay_ = !perfOverlay_;
        perf_.clear();
    }
    if (screen_ != Screen::Playing) return;
    if (IsKeyPressed(KEY_ONE)) cam_.setMode(input::CameraMode::CueAim), showcase_.clear();
    if (IsKeyPressed(KEY_TWO)) cam_.setMode(input::CameraMode::FreeOrbit), showcase_.clear();
    if (IsKeyPressed(KEY_THREE)) cam_.setMode(input::CameraMode::TopDown), showcase_.clear();
    if (IsKeyPressed(KEY_FOUR)) cam_.setMode(input::CameraMode::ShotFollow), showcase_.clear();
    if (IsKeyPressed(KEY_C)) cycleCamera();
    if (IsKeyPressed(KEY_TAB)) {
        settings_.aimAssist = static_cast<AimAssistMode>((static_cast<int>(settings_.aimAssist) + 1) % 3);
        settingsDirty_ = true;
        const char* n[] = {tr("Aim assist: Full"), tr("Aim assist: Short"), tr("Aim assist: Pro (off)")};
        toast(n[static_cast<int>(settings_.aimAssist)], ui::ToastKind::Info, 1.6);
    }
    if (IsKeyPressed(KEY_M)) {
        settings_.muted = !settings_.muted;
        settingsDirty_ = true;
        toast(settings_.muted ? tr("Sound off") : tr("Sound on"), ui::ToastKind::Info, 1.4);
    }
    if (paused_) return;
    if (replaying() && IsKeyPressed(KEY_SPACE)) skipReplay();
    if (IsKeyPressed(KEY_R)) toggleReplay();
    if (IsKeyPressed(KEY_U)) undoShot();
    if (IsKeyPressed(KEY_T)) retryShot();
    if (IsKeyPressed(KEY_E) && mc_.canExtendShotClock() && myTurn()) act(MatchAction::of(MatchAction::Kind::MoreTime));
    if (IsKeyPressed(KEY_P)) callPushOut();
    if (IsKeyPressed(KEY_N)) canTossCoin() ? tossCoin(afterLag_) : skipLesson();
    if (IsKeyPressed(KEY_Q) && canCallPocket()) cyclePocket(IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT) ? -1 : 1);
}

void GameApp::updatePocketCall() {
    // The call follows the aim line (the pocket the object ball's predicted line heads for) until
    // the player picks one with Q. AI turns call their own pocket inside the controller.
    const bool needed = canCallPocket();
    int aimed = -1, fallback = -1;
    if (needed) {
        const auto targets = mc_.ruleset().legalTargets(mc_.rulesState(), mc_.table());
        if (!targets.empty()) {
            const auto& tb = mc_.table().balls[static_cast<std::size_t>(targets.front())];
            fallback = input::nearestPocket(mc_.geometry(), {tb.pos.x, tb.pos.z});
        }
        const AimPreview& pv = aimPreview();
        if (pv.hitBall && std::find(targets.begin(), targets.end(), pv.hitBallId) != targets.end()) {
            const auto& ob = mc_.table().balls[static_cast<std::size_t>(pv.hitBallId)];
            aimed = input::pocketAlongLine(mc_.geometry(), {ob.pos.x, ob.pos.z}, pv.objectTargetDir);
        }
    }
    caller_.update(needed, aimed, fallback);
    if (needed) mc_.setCalledPocket(caller_.pocket());
}

const AimPreview& GameApp::aimPreview() {
    const ShotInput shot = stroke_.aimLineShot();
    const TableState& table = mc_.table();
    std::array<Vec3, kMaxBalls> ballPos{};
    for (int i = 0; i < kMaxBalls; ++i)
        ballPos[static_cast<std::size_t>(i)] = table.balls[static_cast<std::size_t>(i)].inTable
                                                   ? table.balls[static_cast<std::size_t>(i)].pos
                                                   : Vec3{-99.0, -99.0, -99.0};
    auto samePos = [&]() {
        for (std::size_t i = 0; i < ballPos.size(); ++i)
            if (ballPos[i].x != aimCache_.ballPos[i].x || ballPos[i].z != aimCache_.ballPos[i].z) return false;
        return true;
    };
    const bool same = aimCache_.valid && aimCache_.shot.aimYaw == shot.aimYaw &&
                      aimCache_.shot.cueSpeed == shot.cueSpeed && aimCache_.shot.elevationDeg == shot.elevationDeg &&
                      aimCache_.shot.tipOffsetX == shot.tipOffsetX && aimCache_.shot.tipOffsetY == shot.tipOffsetY &&
                      aimCache_.simTime == table.simTime && samePos();
    if (!same) {
        aimCache_.preview = mc_.physics().computeAimPreview(table, shot);
        aimCache_.shot = shot;
        aimCache_.ballPos = ballPos;
        aimCache_.simTime = table.simTime;
        aimCache_.valid = true;
    }
    return aimCache_.preview;
}

void GameApp::handleGameplayInput(double dt) {
    stroke_.setPowerLimit(storyMatch_ ? story::powerLimit(*story::boutAt(storyMatch_->at), mc_.rulesState()) : 1.0);
    const bool overUi = gui_.wantsMouse();
    const bool kb = !gui_.wantsKeyboard();
    const Vector2 rawDelta = GetMouseDelta();
    const Vector2 md = suppressMouse_ || device_.pad() ? Vector2{0, 0} : rawDelta;
    const float wheel = (suppressMouse_ || overUi) ? 0.0f : GetMouseWheelMove();
    const bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);

    // ---- Stroke ----
    input::StrokeInput si{};
    si.mouseDx = md.x;
    si.mouseDy = md.y;
    double camZoom = 0.0;
    if ((cam_.mode() == input::CameraMode::FreeOrbit && !shift) || ctrl) camZoom = wheel;
    else si.scroll = wheel;
    const bool armed = stroke_.strokeArmed();
    si.lmbPressed = !overUi && !ctrl && !cursor_.pointing() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !humanPlacing();
    si.lmbDown = IsMouseButtonDown(MOUSE_BUTTON_LEFT) && (armed || !overUi);
    si.lmbReleased = IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
    const bool rmbPressed = !overUi && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
    si.rmbPressed = rmbPressed;
    si.escPressed = escAction_ == input::EscAction::CancelStroke;
    si.spacePressed = kb && IsKeyPressed(KEY_SPACE);
    if (mc_.isAITurn() && (si.spacePressed || pad_.frame().wasPressed(input::PadButton::A))) mc_.skipAIWait();
    si.cancelButton = pendingCancel_;
    pendingCancel_ = false;
    si.shift = shift;
    si.left = kb && IsKeyDown(KEY_LEFT);
    si.right = kb && IsKeyDown(KEY_RIGHT);
    si.up = kb && IsKeyDown(KEY_UP);
    si.down = kb && IsKeyDown(KEY_DOWN);
    si.spinUp = kb && IsKeyDown(KEY_W);
    si.spinDown = kb && IsKeyDown(KEY_S);
    si.spinLeft = kb && IsKeyDown(KEY_A);
    si.spinRight = kb && IsKeyDown(KEY_D);
    si.mouseAim = showcase_.empty() &&
                  (cam_.mode() == input::CameraMode::CueAim || cam_.mode() == input::CameraMode::ShotFollow) &&
                  !IsMouseButtonDown(MOUSE_BUTTON_RIGHT) && !overUi && !cursor_.pointing();
    input::padStroke(pad_.frame(), humanPlacing(), si);
    if (humanPlacing()) { // Mouse and arrows move the cue ball, not the aim
        si.mouseDx = si.mouseDy = 0.0;
        si.mouseAim = false;
        si.left = si.right = si.up = si.down = false;
    }
    const bool canShoot = humanCanShoot() && dragBall_ < 0;
    const auto res = stroke_.update(si, settings_, mc_.table(), mc_.geometry(), canShoot, dt);
    camInput_.turn += res.turned;
    if (res.shot && act(MatchAction::play(*res.shot, mc_.calledPocket()))) {
        eventsSeen_ = 0;
        ++humanShots_; // The control hint fades after the first few
    }

    // Point-to-aim views
    const bool pointAim = !si.mouseAim && canShoot && !cursor_.pointing() && !stroke_.strokeArmed() && !overUi &&
                          !IsMouseButtonDown(MOUSE_BUTTON_RIGHT) && (md.x != 0.0f || md.y != 0.0f) &&
                          !suppressMouse_ && !ctrl;
    if (pointAim) {
        if (const auto p = mouseOnSlate()) {
            const auto& cue = mc_.table().cueBall().pos;
            stroke_.setAimTowards({cue.x, cue.z}, *p);
        }
    }

    // ---- Camera ----
    if (rmbPressed && !res.consumedRmb) rmbCameraDrag_ = true;
    if (!IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) rmbCameraDrag_ = false;
    if (rmbCameraDrag_) {
        camInput_.dragDx += md.x;
        camInput_.dragDy += md.y;
        if (md.x != 0.0f || md.y != 0.0f) showcase_.clear();
    }
    camInput_.zoom += camZoom;
    if (camZoom != 0.0) showcase_.clear();
    const input::CameraInput stick = input::padCamera(pad_.frame(), cam_.mode(), dt);
    camInput_.dragDx += stick.dragDx;
    camInput_.dragDy += stick.dragDy;
    camInput_.zoom += stick.zoom;
    if (stick.dragDx != 0.0 || stick.dragDy != 0.0 || stick.zoom != 0.0) showcase_.clear();

    // ---- Ball in hand, and arranging the balls in Practice ----
    input::PlacementInput pi{};
    if (humanPlacing() || hand_.active()) {
        if (cursor_.locked()) { // A free cursor (Alt held) is pointing at the HUD
            pi.mouseDx = md.x;
            pi.mouseDy = md.y;
        }
        pi.viewportH = static_cast<double>(std::max(1, GetRenderHeight()));
        const auto& pose = cam_.pose();
        pi.cameraForward = {pose.target.x - pose.position.x, pose.target.z - pose.position.z};
        if (kb) {
            pi.keyX = (IsKeyDown(KEY_RIGHT) ? 1.0 : 0.0) - (IsKeyDown(KEY_LEFT) ? 1.0 : 0.0);
            pi.keyY = (IsKeyDown(KEY_UP) ? 1.0 : 0.0) - (IsKeyDown(KEY_DOWN) ? 1.0 : 0.0);
        }
        pi.dt = dt;
        pi.precise = shift;
        input::padPlacement(pad_.frame(), pi);
    }
    const bool putDown = (!overUi && !cursor_.pointing() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !ctrl) || (kb && IsKeyPressed(KEY_ENTER)) ||
                         pad_.frame().wasPressed(input::PadButton::A);
    if (hand_.active()) {
        updateBallHand(pi, putDown);
    } else if (humanPlacing()) {
        const BallState& cue = mc_.table().cueBall();
        if (!wasPlacing_) placeDrag_.begin({cue.pos.x, cue.pos.z});
        const auto& spec = mc_.geometry().spec();
        const Vec2 target = placeDrag_.update(pi, {spec.halfWidth(), spec.halfLength(), spec.ballRadius});
        placeValid_ = mc_.setCueBallPosition(target);
        // The rules may clamp the ball (into the D, behind the head string): follow it
        if (placeValid_) placeDrag_.follow({cue.pos.x, cue.pos.z});
        if (putDown) {
            if (act(MatchAction::place({cue.pos.x, cue.pos.z}))) {
                audio_.play(audio::Sfx::UiTick, 0.6);
                faceBallOn();
            }
        }
    }

    wasPlacing_ = humanPlacing();

    // ---- Free Practice: Ctrl + drag any ball ----
    if (mc_.isPractice() && mc_.phase() != TurnPhase::Simulating && !hand_.active()) {
        if (ctrl && !overUi && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (const auto p = mouseOnSlate()) {
                const double R = mc_.geometry().spec().ballRadius;
                double best = R * 1.6;
                for (const auto& b : mc_.table().balls) {
                    if (!isOnTable(b)) continue;
                    const double d = std::hypot(b.pos.x - p->x, b.pos.z - p->z);
                    if (d < best) {
                        best = d;
                        dragBall_ = b.id;
                    }
                }
            }
        }
        if (dragBall_ >= 0) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                if (const auto p = mouseOnSlate()) mc_.moveBallInPractice(dragBall_, *p);
            } else {
                dragBall_ = -1;
            }
        }
    } else {
        dragBall_ = -1;
    }

}

void GameApp::updateCamera(double dt) {
    cam_.setDampingRate(settings_.cameraDamping);
    cam_.setTvCamera(settings_.tvCamera);
    cam_.setShotOverview(settings_.shotOverview);
    cam_.setFieldOfView(settings_.fieldOfView);
    cam_.setRoom(rooms::cameraRoom(room()));
    const input::CameraInput in = camInput_;
    camInput_ = {};
    cam_.update(cameraContext(), in, dt);
}

bool GameApp::canOpenPositions() const { return screen_ == Screen::Playing && !ranked_ && !online_ && !drilling() && !lagging(); }

bool GameApp::matchWaits() const { return keepMatches_ && canOpenPositions() && !mc_.isPractice() && keeper_.started() && moments::canKeep(mc_); }

void GameApp::closeSheet() { showControls_ = showPositions_ = false; }

void GameApp::keepPosition(int place) {
    if (!canOpenPositions() || !moments::canKeepPosition(mc_)) return;
    if (positions_.keep(place, moments::positionOf(mc_))) toast(tr("Position saved"), ui::ToastKind::Success, 1.8);
    else toast(tr("The position could not be saved"), ui::ToastKind::Warning, 6.0);
}

void GameApp::playPosition(int place) {
    const auto p = positions_.at(place); // A copy: the match it may come from goes
    if (!p || !canOpenPositions()) return;
    putMatchAway();
    careerRival_ = -1, ranked_ = false;
    beginMatch(p->table);
    mc_.setUpPractice(p->at);
    prevPhase_ = mc_.phase();
    prevTableOpen_ = mc_.rulesState().tableOpen;
    faceBallOn();
    showPositions_ = paused_ = false;
}

void GameApp::updateVibration(double dt) {
    const bool away = paused_ || screen_ != Screen::Playing;
    if (away && !motorsPaused_) vibration_.stop(); // A sample from the settings comes after this
    motorsPaused_ = away;
    const input::PadFrame& pad = pad_.frame();
    const bool wanted = settings_.vibration && device_.pad() && pad.connected && (scriptedPad_ || IsWindowFocused());
    motorsNow_ = wanted ? vibration_.now() : input::Motors{};
    vibration_.update(dt);
    if (!scriptedPad_) motor_.set(settings_.vibration && pad.connected ? pad.raw : input::PadRaw{}, motorsNow_);
}

void GameApp::processAudio() {
    const bool simulating = mc_.phase() == TurnPhase::Simulating;
    audio::RollingGain rolling{};
    // Each hit sounds as long after the last frame's sounds as it happened after them
    const auto playFrom = [&](const std::vector<ImpactEvent>& ev, std::size_t& next, double now, double speed) {
        if (next == 0 && !ev.empty()) soundTime_ = ev.front().time;
        for (; next < ev.size() && ev[next].time <= now; ++next) {
            const auto cues = audio::cuesFor(ev, next, panFor(ev[next].position));
            for (int c = 0; c < cues.count; ++c) {
                audio::SoundCue cue = cues.cue[static_cast<std::size_t>(c)];
                cue.delay += std::clamp((ev[next].time - soundTime_) / speed, 0.0, 0.05);
                audio_.play(cue);
            }
        }
        soundTime_ = now;
    };
    if (mc_.replay().isPlaying()) {
        const double t = mc_.replay().playbackTime(), speed = mc_.replay().speed();
        playFrom(mc_.replay().events(), replayEventIdx_, t, speed);
        constexpr double kStep = 1.0 / ReplayRecorder::kRecordHz;
        const TableState then = mc_.replay().sample(std::max(0.0, t - kStep)), now = mc_.replay().sample(t);
        for (std::size_t i = 0; i < now.balls.size(); ++i) {
            const BallState &a = then.balls[i], &b = now.balls[i];
            if (b.inTable && !b.pocketed && !a.pocketed)
                audio::addRolling(rolling, {std::hypot(b.pos.x - a.pos.x, b.pos.z - a.pos.z) / kStep * speed, panFor(b.pos)});
        }
    } else {
        if (simulating && !wasSimulating_) { // A new shot
            eventsSeen_ = 0;
            ownShot_ = !theirTurn();
            vibration_.shotBegins();
        }
        const auto& ev = mc_.lastTelemetry().events;
        if (ev.size() < eventsSeen_) eventsSeen_ = 0;
        if (ownShot_)
            for (std::size_t i = eventsSeen_; i < ev.size(); ++i) vibration_.feel(ev[i]);
        playFrom(ev, eventsSeen_, 1e9, online_ ? 1.0 : rollRate_);
        soundTime_ = mc_.table().simTime;
        if (simulating && !paused_)
            for (const BallState& b : mc_.table().balls)
                if (b.inTable && !b.pocketed && b.pos.y < mc_.geometry().spec().ballRadius * 1.1)
                    audio::addRolling(rolling, {std::hypot(b.vel.x, b.vel.z), panFor(b.pos)});
    }
    wasSimulating_ = simulating;
    audio_.setRolling(audio::rollingLevel(rolling));
    // Shot clock: 10 s warning and the last five seconds counted down
    const auto& clock = mc_.shotClock();
    if (clock.enabled && mc_.phase() != TurnPhase::Simulating) {
        const double rem = clock.remainingSeconds;
        if (prevClock_ > ShotClockState::kWarnSeconds && rem <= ShotClockState::kWarnSeconds)
            toast(tr("10 seconds"), ui::ToastKind::Warning, 2.0);
        if (rem <= ShotClockState::kCountdownSeconds && std::floor(rem) < std::floor(prevClock_) && rem > 0.0)
            audio_.play(audio::Sfx::Countdown, 0.8);
        prevClock_ = rem;
    } else {
        prevClock_ = 1e9;
    }
}

void GameApp::postShotFeedback() {
    const TurnPhase ph = mc_.phase();
    const auto& r = mc_.rulesState();
    const auto names = playerNames();
    if (prevPhase_ == TurnPhase::Simulating && ph != TurnPhase::Simulating) {
        if (r.lastFoul.occurred && !(isDecision(ph) && myTurn())) { // Else the question on the screen says it
            std::string what = trf("Foul: {0}", {text::foulText(r.lastFoul.cause)});
            if (r.targetPoints > 0 && r.lastFoul.penaltyPoints > 0)
                what += (text::chinese() ? "，" : ", ") +
                        ui::foulPointsText(r.lastFoul.penaltyPoints, names[static_cast<std::size_t>(1 - r.lastFoul.offender)]);
            toast(what, ui::ToastKind::Foul, 4.0);
            audio_.play(audio::Sfx::Foul, 0.7);
        }
        if (mc_.canDeclarePushOut() && myTurn())
            toast(ui::keyLabel(tr("Push-out available (P)"), gui_.pad().has_value(),
                               gui_.pad() ? ui::padText(ui::PadSymbol::X, *gui_.pad()) : std::string{}),
                  ui::ToastKind::Info, 3.5);
        stroke_.setTipOffset(0.0, 0.0);
        stroke_.setManualElevationDeg(0.0);
    }
    if (isEightBall(r.ruleset) && prevTableOpen_ && !r.tableOpen) {
        const int p = r.activePlayer;
        toast(ui::groupAssignedText(names[static_cast<std::size_t>(p)],
                                    r.playerGroup[static_cast<std::size_t>(p)] == BallGroup::Solid),
              ui::ToastKind::Success, 3.0);
    }
    prevTableOpen_ = r.tableOpen;
    // Practice keeps the aim, to try a shot again. With the balls in hand, the turn starts once the cue ball is down.
    if (ph == TurnPhase::Aiming && prevPhase_ != ph && myTurn() && !mc_.isPractice() && !drilling() && !lagging()) faceBallOn();
    if ((ph == TurnPhase::FrameOver || ph == TurnPhase::MatchOver) && prevPhase_ != ph)
        audio_.play(audio::Sfx::UiConfirm, 0.8);
    prevPhase_ = ph;
}

// ============================================================================ HUD
ui::HudModel GameApp::buildHud() const {
    ui::HudModel m{};
    const auto& cfg = mc_.config();
    const auto& r = mc_.rulesState();
    const TableState& t = mc_.table();
    const auto names = playerNames();
    m.mode = cfg.ruleset;
    m.play = cfg.playMode;
    m.frameNumber = mc_.frameNumber();
    m.bestOf = cfg.bestOfFrames;
    m.target = r.targetPoints;
    for (int i = 0; i < 2; ++i) {
        auto& p = m.players[static_cast<std::size_t>(i)];
        p.name = names[static_cast<std::size_t>(i)];
        p.score = cfg.ruleset == GameRulesetType::Snooker ? r.snooker.scores[static_cast<std::size_t>(i)]
                                                          : r.scores[static_cast<std::size_t>(i)];
        if (r.targetPoints > 0) p.score = mc_.playerPoints(i);
        p.frames = mc_.framesWon()[static_cast<std::size_t>(i)];
        p.active = r.activePlayer == i && !isFrameEndPhase(r.phase);
        if (isEightBall(cfg.ruleset)) {
            const BallGroup g = r.playerGroup[static_cast<std::size_t>(i)];
            if (!r.tableOpen) p.tag = groupName(g); // An open table is in the match line
            if (!r.tableOpen && (g == BallGroup::Solid || g == BallGroup::Stripe)) {
                bool any = false;
                for (const auto& b : t.balls) {
                    if (b.group == g && isOnTable(b)) {
                        p.tray.push_back({b.number, b.color, false});
                        any = true;
                    }
                }
                if (!any) {
                    for (const auto& b : t.balls)
                        if (b.group == BallGroup::Eight && isOnTable(b)) p.tray.push_back({b.number, b.color, true});
                }
            }
        }
        // A rival's name does not say that it is the computer
        if ((careerRival_ >= 0 || storyMatch_ || ranked_) && i == MatchController::kAIPlayer) p.tag = p.tag.empty() ? tr("AI") : p.tag + "  ·  " + tr("AI");
        if (cfg.ruleset == GameRulesetType::NineBall && r.consecutiveFouls[static_cast<std::size_t>(i)] > 0) {
            const int fouls = r.consecutiveFouls[static_cast<std::size_t>(i)];
            p.tag = fouls == 1 ? tr("1 FOUL") : trf("{0} FOULS", {std::to_string(fouls)});
        }
        if (r.rackFouls[static_cast<std::size_t>(i)] > 0) p.tag = ui::foulCountTag(r.rackFouls[static_cast<std::size_t>(i)]);
    }
    if (cfg.playMode == PlayMode::FreePractice) {
        m.players[1].name = "";
        m.players[0].active = true;
    }
    if (isNineBall(cfg.ruleset)) {
        int lowest = 99;
        for (const auto& b : t.balls)
            if (b.id != kCueBallId && isOnTable(b)) lowest = std::min(lowest, b.number);
        for (int n = 1; n <= 9; ++n)
            for (const auto& b : t.balls)
                if (b.number == n && b.id != kCueBallId && isOnTable(b)) m.tableTray.push_back({n, b.color, n == lowest});
    }
    if (cfg.ruleset == GameRulesetType::Snooker) {
        m.snookerBreak = r.snooker.currentBreak;
        int reds = 0, colours = 0;
        for (const auto& b : t.balls) {
            if (b.id == kCueBallId || !isOnTable(b)) continue;
            if (b.color == BallColor::Red) ++reds;
            else colours += snookerValue(b.color);
        }
        m.pointsRemaining = reds * 8 + colours;
    }
    m.ballOn = mc_.ballOn();
    if (mc_.calledPocket() >= 0 && !mc_.replay().isPlaying()) {
        m.calledPocket = input::pocketNameFacing(mc_.geometry(), mc_.calledPocket(),
                                                 input::screenFarDirection(cam_.pose()));
        m.callChangeable = humanCanShoot();
    }
    const std::array<std::string, 2> bannerNames =
        cfg.playMode == PlayMode::FreePractice ? std::array<std::string, 2>{"", ""} : names;
    m.banner = text::noticeText(r.notice, isPlacement(mc_.phase()), r.activePlayer, bannerNames);
    const auto& clock = mc_.shotClock();
    m.shotClockOn = clock.enabled;
    m.clockRemaining = clock.remainingSeconds;
    m.clockLimit = clock.limitSeconds;
    m.canExtend = mc_.canExtendShotClock() && myTurn();
    m.canShoot = humanCanShoot();
    m.strokeArmed = stroke_.strokeArmed();
    m.power = stroke_.powerPreview();
    m.powerLimit = theirTurn() ? 1.0 : stroke_.powerLimit();
    m.pushThrough = settings_.stroke == StrokeStyle::VelocityPushThrough;
    const ShotInput shown = stroke_.previewShot(); // With miscues off a hard stroke moves the tip in
    m.tipX = shown.tipOffsetX;
    m.tipY = shown.tipOffsetY;
    m.safeTip = stroke_.safeTip();
    m.miscue = miscueNote_;
    m.elevationDeg = stroke_.effectiveElevationDeg();
    m.minElevationDeg = stroke_.minAutoElevationDeg();
    m.room = stroke_.room();
    m.raisedDeg = stroke_.manualElevationDeg();
    m.tipBlocked = stroke_.tipBlocked();
    m.cameraName = showcase_.empty() ? input::cameraModeName(cam_.mode()) : tr("Showcase");
    m.overhead = showcase_.empty() && cam_.mode() == input::CameraMode::TopDown;
    m.assist = settings_.aimAssist;
    const bool rolling = mc_.phase() == TurnPhase::Simulating;
    if (rolling) { // The shot being played, not the one the tip would find now
        m.tipX = mc_.lastShot().tipOffsetX;
        m.tipY = mc_.lastShot().tipOffsetY;
        m.safeTip = mc_.lastTipLimit();
        m.tipBlocked = false;
    }
    if (const auto s = opponentShot()) { // The dial is the computer's while it plays
        const double top = mc_.geometry().spec().maxCueSpeed;
        m.power = theirCue().power;
        m.tipX = s->tipOffsetX;
        m.tipY = s->tipOffsetY;
        if (!rolling) m.safeTip = tipLimit(m.power * top, top, mc_.physics().held(mc_.table(), *s).steepDeg);
        m.room = CueRoom(mc_.geometry().spec(), mc_.table(), s->aimYaw);
        m.raisedDeg = s->elevationDeg;
        m.tipBlocked = false;
    }
    if (rolling) m.room = mc_.lastRoom(), m.raisedDeg = mc_.lastShot().elevationDeg;
    m.opponentTurn = theirTurn();
    if (m.opponentTurn && mc_.phase() != TurnPhase::Simulating) {
        const AITurn turn = theirCue();
        m.aiLine = online_ ? ui::friendLine(mc_.phase(), theirName()) : ui::opponentLine(turn, theirName());
        m.aiProgress = turn.progress;
    }
    onlineHud(m);
    m.placingCueBall = humanPlacing();
    m.dial = !(rolling && cam_.onTv()) && !storyResult_ && (replaying() || drilling() || !(isFrameEndPhase(mc_.phase()) || (isDecision(mc_.phase()) && myTurn())));
    if (hand_.active()) {
        m.moving = hand_.held() >= 0 ? (handRoom_ ? ui::Moving::Held : ui::Moving::NoRoom)
                   : hand_.over(mc_.table(), mc_.geometry().spec().ballRadius) >= 0 ? ui::Moving::Over : ui::Moving::Point;
    }
    m.placementValid = placeValid_;
    m.simulating = mc_.phase() == TurnPhase::Simulating;
    if (winShot_ && winPause_ <= 0.0) m.winningShot = rackMoment_.empty() ? tr("Winning shot") : rackMoment_;
    m.matchPoint = ui::matchPoint(mc_);
    m.replayAvailable = mc_.replay().hasRecording();
    m.replayPlaying = mc_.replay().isPlaying();
    m.replaySpeed = mc_.replay().speed();
    m.replayT = mc_.replay().playbackTime();
    m.replayDuration = mc_.replay().duration();
    m.practice = mc_.isPractice();
    m.canUndo = mc_.canUndo();
    m.canRetry = mc_.canRetry();
    m.canPushOut = mc_.canDeclarePushOut() && myTurn();
    m.fullscreen = window_.display() == DisplayMode::BorderlessFullscreen;
    m.muted = settings_.muted;
    m.showFps = settings_.showFps;
    m.cursorLocked = cursor_.locked();
    m.fps = fps_;
    if (exercise_) {
        m.training = ui::trainingCard(*exercise_, gui_.pad());
        m.banner.clear(); // Nobody else's turn to announce
    }
    if (solo_) {
        m.training = ui::soloCard(solo_->tries);
        m.banner.clear();
    }
    if (lagging()) {
        m.training = ui::lagCard(mc_.rulesState(), playerNames());
        m.banner.clear();
    }
    m.perf.show = perfOverlay_;
    if (perfOverlay_) {
        const PerfSummary ps = perf_.summary();
        m.perf.summary = ps;
        m.perf.gpuName = gpuTimer_.rendererName();
        m.perf.bottleneck = bottleneckLabel(classify(ps, window_.frameLimited()));
        m.perf.vsync = !window_.vsyncOn() ? tr("vsync|off") : (window_.adaptiveVsync() ? tr("vsync|adaptive") : tr("vsync|on"));
        m.perf.quality = text::graphicsName(settings_.quality);
        m.perf.width = GetRenderWidth();
        m.perf.height = GetRenderHeight();
    }
    return m;
}

void GameApp::drawUi() {
    updateUpdates();
    uiDt_ = GetFrameTime();
    uiClock_ += uiDt_;
    cards_.setRank(rank::placeOf(rank_.points).tier);
    cards_.next(settings_.quality == GraphicsQuality::Low, !opts_.screenshot.empty());
    menus_.setCovered(showControls_ || showPositions_);
    if (screen_ != Screen::Playing) hud_.menuToasts(toasts_, gui_);
    if (screen_ == Screen::Start) {
        ui::StartChoice waiting = choice_;
        auto a = menus_.drawStart(changingOver() ? waiting : choice_, !settings_.trainingOffered, saved_ ? &*saved_ : nullptr, {rank_, savedRanked_ ? &*savedRanked_ : nullptr, emblemTime(), cards_}, gui_);
        if (changingOver()) a = {};
        if (a.update) pressUpdate();
        if (a.startMatch) {
            settings_.aiLevel = static_cast<int>(choice_.ai);
            settings_.shotClock = choice_.shotClock;
            settings_.pockets = choice_.pockets;
            settings_.chineseNine = choice_.chineseNine;
            settings_.americanEight = choice_.americanEight;
            settings_.targetPoints = choice_.target;
            settings_.trainingOffered = true; // Knows the way
            settingsDirty_ = true;
            startMatch(choice_);
            enterTable();
            startEntrance(card::Begins::New);
        }
        if (a.resumeMatch) {
            resumeSavedMatch(choice_.ranked && choice_.play == PlayMode::VsAI);
            enterTable();
        }
        if (a.language) newLanguage_ = a.language;
        if (a.career) openCareer();
        if (a.cues) openCues();
        if (a.myCard) openCard();
        if (a.store) openStore();
        if (a.online) openOnline();
        if (a.training || a.offerStart) openTraining();
        if (a.offerStart) {
            startExercise(0);
            enterTable();
        }
        if (a.offerSkip) {
            settings_.trainingOffered = true;
            settingsDirty_ = true;
            saveSettingsIfDirty();
        }
        if (a.showControls) showControls_ = true;
        if (a.quit) quit_ = true;
    } else if (screen_ == Screen::Cues) {
        drawCuesScreen();
    } else if (screen_ == Screen::Card) {
        drawCardScreen();
    } else if (screen_ == Screen::Store) {
        drawStoreScreen();
    } else if (screen_ == Screen::Training) {
        const auto a = menus_.drawTraining(trained_, trainingChoice_, gui_);
        if (a.startMatch) {
            startExercise(trainingChoice_);
            enterTable();
        }
        if (a.mainMenu) screen_ = Screen::Start;
    } else if (screen_ == Screen::Career) {
        const auto a = menus_.drawCareer(progress_, careerChoice_, gui_);
        if (a.startMatch) {
            startCareerMatch(careerChoice_);
            enterTable();
            startEntrance(card::Begins::New);
        }
        if (a.stories) openStories();
        if (a.mainMenu) screen_ = Screen::Start;
    } else if (screen_ == Screen::Stories) {
        drawStoriesScreen();
    } else if (screen_ == Screen::Story) {
        drawStoryPage();
    } else if (screen_ == Screen::Online || screen_ == Screen::Room) {
        drawOnlineScreens();
    } else {
        const double uiDt = GetFrameTime();
        const ShotInput& last = mc_.lastShot();
        miscueNote_.update(mc_.phase() == TurnPhase::Simulating, mc_.lastTelemetry().miscue, last.tipOffsetX, last.tipOffsetY,
                           mc_.lastTipLimit(), uiDt);
        ui::HudModel m = buildHud();
        m.besideCard = cardAtResult() && !replaying();
        m.resultShown = mc_.phase() == TurnPhase::MatchOver && !replaying() && !lagging();
        const bool bannerShowable = !m.simulating && !m.replayPlaying && !m.opponentTurn && !m.placingCueBall;
        banner_.update(m.banner, bannerShowable, uiDt);
        m.banner = banner_.text();
        m.bannerAlpha = banner_.alpha();
        if (m.opponentTurn || m.resultShown || (isDecision(mc_.phase()) && overlayOpen())) m.banner.clear(); // They have a line of their own, a question has the reason in it, the result says who won
        hint_.update(humanShots_ - hintFrom_, uiDt);
        m.hint = overlayOpen() || hand_.active() ? std::string{} : ui::strokeHint(m.pushThrough, m.cursorLocked, gui_.pad());
        m.hintAlpha = cardAtSide() ? 1.0f : hint_.alpha();
        if (m.opponentTurn) {
            m.hint = online_ ? ui::replayHint(gui_.pad()) : ui::skipHint(gui_.pad()); // Nobody hurries a friend
            m.hintAlpha = m.simulating || m.replayPlaying || (online_ && !m.replayAvailable) ? 0.0f : 1.0f;
        }
        if (m.simulating && !online_ && !overlayOpen()) {
            m.hint = ui::fasterHint(faster_.on(), gui_.pad());
            m.hintAlpha = faster_.on() ? 1.0f : hint_.alpha();
        }
        if (cardSeat() >= 0 && m.matchPoint.player[static_cast<std::size_t>(cardSeat())]) winCardReady(); // Painted ahead of time
        if (onlinePanelOpen()) entranceFor_ = -1.0; // The friend is gone: that comes first
        if (entranceOn()) return drawEntrance(); // Nothing else is on yet
        const auto h = hud_.draw(m, toasts_, gui_);
        if (h.pause) paused_ = true;
        if (h.cancelShot) pendingCancel_ = true;
        if (h.replayStop) skipReplay();
        if (h.replayHalf) mc_.replay().setSpeed(0.5);
        if (h.replayFull) mc_.replay().setSpeed(1.0);
        if (h.undo) undoShot();
        if (h.retry) retryShot();
        if (h.pushOut) callPushOut();
        if (h.extension) act(MatchAction::of(MatchAction::Kind::MoreTime));
        if (h.skipLesson) canTossCoin() ? tossCoin(afterLag_) : skipLesson();
        if (h.spinEdited) stroke_.setTipOffset(h.spinX, h.spinY);

        if (trainingResult_ && !paused_ && !mc_.replay().isPlaying()) {
            const int id = trainingResult_->id;
            const auto a = menus_.drawTrainingResult(*trainingResult_, gui_);
            if (a.exerciseAgain) startExercise(id);
            else if (a.exerciseNext) startExercise(ui::nextExercise(id));
            else if (a.training) {
                openTraining();
                if (training::isLesson(id) && ui::nextExercise(id) < 0) trainingChoice_ = training::kLessons;
            }
        }

        if (solo_ && storyResult_ && !paused_ && !mc_.replay().isPlaying()) {
            ui::DecisionModel d{};
            d.phase = TurnPhase::MatchOver;
            d.story = storyResult_;
            d.story->score = std::to_string(solo_->tries.best());
            const auto a = menus_.drawDecision(d, gui_);
            storyActions(a);
        }

        // Decisions that belong to a human
        const TurnPhase ph = mc_.phase();
        const bool humanDecision = isDecision(ph) && myTurn();
        if (screen_ == Screen::Playing && !drilling() && !replaying() && !onlinePanelOpen() && !drawRankNews() && (humanDecision || ph == TurnPhase::FrameOver || ph == TurnPhase::MatchOver)) {
            const auto& r = mc_.rulesState();
            const auto names = playerNames();
            ui::DecisionModel d{};
            d.phase = ph;
            d.snooker = r.ruleset == GameRulesetType::Snooker;
            d.foulReason = r.lastFoul.occurred ? text::foulText(r.lastFoul.cause) : "";
            d.penalty = r.lastFoul.penaltyPoints;
            d.replayAvailable = r.lastFoul.replayAvailable;
            d.freeBall = r.lastFoul.freeBallAvailable;
            d.secondMiss = r.notice.secondMiss;
            d.deciderName = names[static_cast<std::size_t>(std::clamp(r.activePlayer, 0, 1))];
            d.frameWinner = r.frameWinner >= 0 ? names[static_cast<std::size_t>(r.frameWinner)] : "";
            d.matchWinner = mc_.matchWinner() >= 0 ? names[static_cast<std::size_t>(mc_.matchWinner())] : "";
            d.frames[0] = mc_.matchScore()[0];
            d.frames[1] = mc_.matchScore()[1];
            d.breakChoices = r.breakChoices;
            d.breakCrossings = r.breakCrossings;
            d.why = r.notice.id;
            d.breakRails = r.notice.a;
            d.breakerName = names[static_cast<std::size_t>(std::clamp(r.breaker, 0, 1))];
            d.result = r.rackResult;
            d.resultPoints = r.resultPoints;
            d.target = r.targetPoints;
            d.practice = mc_.isPractice();
            d.moment = rackMoment_;
            if (isFrameEndPhase(ph) && paySeat() >= 0) d.chalk = ui::chalkLine(rackChalk_, matchChalk_, ph == TurnPhase::MatchOver);
            if (ph == TurnPhase::MatchOver) {
                d.career = careerResult_;
                d.story = storyResult_;
                if (d.story) d.story->score = std::to_string(d.frames[0]) + " - " + std::to_string(d.frames[1]);
                d.names = names;
                d.stats = ui::statRows(r.ruleset, stats_.player(0), stats_.player(1));
                d.record = recordNews_;
                if (ranked_ && rankChange_) d.rank = ui::rankLine(*rankChange_);
            }
            if (lagging()) {
                const bool computer = mc_.config().playMode == PlayMode::VsAI && mc_.matchWinner() == MatchController::kAIPlayer;
                d.lag = ui::lagResult(r, names, computer, computerBreaks(afterLag_));
            }
            if (online_) d.online = friendWait();
            d.besideCard = cardAtResult();
            if (d.besideCard && winCardReady()) {
                wonFor_ = settings_.entrances ? wonFor_ + uiDt : card::kWin; // Still when it is not to move
                menus_.drawWinCard(myCard(r.ruleset), wonFor_, ui::Menus::resultWidth(!d.stats.empty(), gui_.scale()), cards_, gui_);
            }
            const auto a = menus_.drawDecision(d, gui_);
            if (a.firstBreaker) {
                MatchConfig cfg = afterLag_;
                cfg.firstBreaker = *a.firstBreaker;
                beginMatch(cfg);
                keepRankedFromHere();
            }
            if (a.foulChoiceMade) act(MatchAction::of(MatchAction::Kind::Foul, static_cast<int>(a.foulChoice)));
            if (a.pushOutChoiceMade) act(MatchAction::of(MatchAction::Kind::PushOutChoice, a.pushOutPlayFromHere ? 1 : 0));
            if (a.breakChoice) {
                act(MatchAction::of(MatchAction::Kind::Break, static_cast<int>(*a.breakChoice)));
                stroke_.resetForNewTurn(0.0);
                aimAtRack();
            }
            if (a.nextFrame && online_) {
                online_->askNextRack(mc_);
            } else if (a.nextFrame) {
                act(MatchAction::of(MatchAction::Kind::NextRack));
                stroke_.resetForNewTurn(0.0);
                aimAtRack();
            }
            if (storyMatch_ && ph == TurnPhase::MatchOver) {
                storyActions(a);
            } else if (a.newMatch) {
                if (online_) online_->setReady(true);
                else if (careerRival_ >= 0) startCareerMatch(careerRival_);
                else startMatch(choice_);
            }
            if (a.career) openCareer();
            if (a.mainMenu) toMainMenu();
        }

        if (paused_) {
            const auto a = menus_.drawPause(settings_, holdings(), records_, window_.display() == DisplayMode::BorderlessFullscreen,
                                            mc_.config().ruleset == GameRulesetType::Snooker, canRestart(),
                                            !mc_.isPractice() && !lagging() && !solo_ && !isFrameEndPhase(ph) && ph != TurnPhase::Simulating && (!online_ || myTurn()),
                                            mc_.replay().hasRecording() && ph != TurnPhase::Simulating,
                                            mc_.isPractice() ? std::optional(canMoveBalls()) : std::nullopt,
                                            canOpenPositions(), exercise_.has_value(), online_ != nullptr, m.cameraName, place(), room(), gui_);
            if (a.resume) paused_ = false;
            if (a.replay && mc_.replay().hasRecording()) {
                paused_ = false;
                winShot_.reset();
                mc_.replay().startPlayback(1.0);
                replayEventIdx_ = 0;
            }
            if (a.cycleCamera) {
                cam_.cycleMode();
                showcase_.clear();
                toast(trf("Camera: {0}", {input::cameraModeName(cam_.mode())}), ui::ToastKind::Info, 1.5);
            }
            if (a.mute) {
                settings_.muted = !settings_.muted;
                settingsDirty_ = true;
            }
            if (a.moveBalls) {
                paused_ = false;
                startMovingBalls();
            }
            if (a.restartFrame) {
                stopMovingBalls();
                if (exercise_) {
                    startExercise(exercise_->session().id());
                } else {
                    const bool over = isFrameEndPhase(mc_.phase());
                    if (storyMatch_) story::restartRack(mc_, *story::boutAt(storyMatch_->at)); // The first from the chapter's own start
                    else mc_.restartFrame();
                    stats_.restartRack();
                    if (storyMatch_) storyMatch_->restarted(stats_, over);
                    cardWatch_.restarted();
                    rackChalk_ = {};
                    keeper_.touch();
                    winShot_.reset();
                    stroke_.resetForNewTurn(0.0);
                    prevTableOpen_ = mc_.rulesState().tableOpen;
                    faceBallOn();
                }
                paused_ = false;
            }
            if (a.training) {
                paused_ = false;
                openTraining();
            }
            if (a.concede) {
                act(MatchAction::of(MatchAction::Kind::Concede));
                paused_ = false;
            }
            if (a.showControls) showControls_ = true;
            if (a.positions) showPositions_ = true;
            if (a.cues) openCues();
            if (a.mainMenu && online_ && online_->stage() == net::FriendMatch::Stage::Playing && ph != TurnPhase::MatchOver) {
                paused_ = false;
                askLeave_ = true;
            } else if (a.mainMenu) {
                toMainMenu();
            }
            if (a.quit) quit_ = true;
            if (a.language) newLanguage_ = a.language;
            if (a.settingsChanged) {
                settingsDirty_ = true;
                audio_.setVolume(settings_.masterVolume);
            }
            if (a.vibrationChanged && settings_.vibration) vibration_.add(input::contactPulse(1.6)); // What it is like
            if (a.lookChanged) wearCloth();
            if (a.room) rooms::pick(settings_.rooms, place(), *a.room);
            if (a.roomEverywhere) rooms::pickEverywhere(settings_.rooms, room());
            if (a.usualRooms) settings_.rooms = {};
            if (a.room || a.roomEverywhere || a.usualRooms) settingsDirty_ = true;
            if (a.qualityChanged) applyQuality();
            if (a.displayToggle) hudFullscreenRequest_ = true;
            if (a.fpsChanged) window_.applyFpsCap(settings_.fpsCap);
            if (!paused_) saveSettingsIfDirty();
        } else {
            drawOnlinePanel();
        }
    }
    if (opts_.overlay == "weak_break" || opts_.overlay == "rack_end") { // Preview pictures: a sample panel
        ui::DecisionModel d{};
        d.phase = opts_.overlay == "rack_end" ? TurnPhase::FrameOver : TurnPhase::BreakDecision;
        d.breakChoices = 0b1111;
        d.breakCrossings = 2;
        if (mc_.config().ruleset == GameRulesetType::AmericanEightBall) {
            d.why = NoticeId::ShortBreak;
            d.breakChoices = 0b1101;
            d.breakRails = 2;
        }
        d.breakerName = d.frameWinner = tr("Player 1");
        d.deciderName = tr("Player 2");
        d.result = RackResult::BigGold;
        d.resultPoints = 10;
        d.target = 30;
        d.frames[0] = 21;
        d.frames[1] = 14;
        d.chalk = ui::chalkLine({.rack = 30, .clearance = 25}, 55, false);
        menus_.drawDecision(d, gui_);
    }
    if (opts_.overlay == "ranks") ui::drawAllRanks(cards_, gui_);
    if (opts_.overlay == "training_result") menus_.drawTrainingResult({training::kLessons + 4, 4, 4, true}, gui_);
    if (showControls_) menus_.drawControls(&showControls_, gui_);
    if (showPositions_) {
        const auto a = menus_.drawPositions(&showPositions_, positions_, moments::canKeepPosition(mc_), mc_.isPractice(), matchWaits(), gui_);
        if (a.forgetPosition) positions_.forget(*a.forgetPosition);
        if (a.keepPosition) keepPosition(*a.keepPosition);
        if (a.playPosition) playPosition(*a.playPosition);
    }
}

// ============================================================================ 3D
void GameApp::renderScene() {
    syncCues();
    syncBoard(); // First, so that the room comes with it
    scene_.setRoom(room());
    renderer::SceneFrame f{};
    const auto showcase = showcaseCamera();
    f.camera = showcase.value_or(raylibCamera());
    f.table = &displayTable();
    if (clothOnShow() || storyTable()) f.hideCanopy = true;
    else if (showcase_.empty()) {
        const auto& light = scene_.lighting();
        input::CanopyBox box{};
        box.underY = light.canopyCenter.y;
        box.topY = light.canopyCenter.y + 0.11; // Frame depth and its offset above the panel
        box.halfX = light.canopyHalf.x + 0.05; // Plus the frame rim
        box.halfZ = light.canopyHalf.y + 0.05;
        f.hideCanopy = (!winShot_ && cam_.mode() == input::CameraMode::TopDown && cam_.pitch() > 1.2) ||
                       input::canopyBlocksTable(viewPose(), box, mc_.geometry().spec().halfWidth(),
                                                mc_.geometry().spec().halfLength());
    }
    const bool aiming = humanCanShoot() && dragBall_ < 0;
    f.showCue = aiming;
    f.cue.aimYaw = stroke_.aimYaw();
    f.cue.elevationDeg = drawnCueElevation();
    f.cue.choice = cueInHand(false);
    const ShotInput shown = stroke_.previewShot();
    f.cue.tipOffsetX = shown.tipOffsetX;
    f.cue.tipOffsetY = shown.tipOffsetY;
    f.cue.pullBack = 0.012 + stroke_.pullBack() * 0.8;
    f.showAim = aiming && settings_.aimAssist != AimAssistMode::Off;
    f.assist = settings_.aimAssist == AimAssistMode::Full ? renderer::AimAssist::Full : renderer::AimAssist::Short;
    if (f.showAim) f.preview = aimPreview();
    if (const auto shot = opponentShot(); shot && mc_.phase() != TurnPhase::Simulating) {
        f.showCue = true; // The computer's; no aim line, so where it goes is a surprise
        f.cue.aimYaw = shot->aimYaw;
        f.cue.tipOffsetX = shot->tipOffsetX;
        f.cue.tipOffsetY = shot->tipOffsetY;
        f.cue.pullBack = theirCue().gap;
        f.cue.choice = cueInHand(true);
    }
    if (mc_.calledPocket() >= 0 && !mc_.replay().isPlaying() &&
        (mc_.phase() == TurnPhase::Aiming || mc_.phase() == TurnPhase::Simulating)) {
        const auto& pk = mc_.geometry().pockets()[static_cast<std::size_t>(mc_.calledPocket())];
        f.showCall = true;
        f.callPos = {pk.dropCenter.x, 0.0, pk.dropCenter.z};
        f.callRadius = static_cast<float>(pk.dropRadius * 1.35);
    }
    if (exercise_) {
        const training::Layout& l = exercise_->layout();
        const bool ball = training::exercise(exercise_->session().id()).goal.target; // The one to hit first
        if (l.circle) {
            f.showTarget = true;
            f.targetPos = {l.circle->centre.x, 0.0, l.circle->centre.z};
            f.targetRadius = static_cast<float>(l.circle->radius);
        } else if (ball && mc_.phase() == TurnPhase::Aiming) {
            f.showTarget = true;
            f.targetPos = l.table.balls[static_cast<std::size_t>(l.target)].pos;
            f.targetRadius = 0.07f;
        }
    }
    if (humanPlacing()) {
        const TableSpec& sp = mc_.geometry().spec();
        if (sp.breakBoxSideGap > 0.0 && mc_.phase() == TurnPhase::BallInHandBehindHeadString) {
            f.showBox = true;
            f.boxHalfX = static_cast<float>(sp.halfWidth() - sp.breakBoxSideGap);
            f.boxZ0 = static_cast<float>(sp.headStringZ);
            f.boxZ1 = static_cast<float>(sp.halfLength());
        }
        f.showRing = true;
        f.ringPos = mc_.table().cueBall().pos;
        f.ringColor = placeValid_ ? Color{90, 230, 140, 200} : Color{240, 80, 70, 220};
    } else if (hand_.active()) {
        const int id = hand_.held() >= 0 ? hand_.held() : hand_.over(mc_.table(), mc_.geometry().spec().ballRadius);
        f.showRing = true;
        f.ringPos = id >= 0 ? mc_.table().balls[static_cast<std::size_t>(id)].pos
                            : Vec3{hand_.at().x, mc_.geometry().spec().ballRadius, hand_.at().z};
        f.ringScale = 1.5f; // Seen from above
        f.ringColor = hand_.held() < 0 ? (id >= 0 ? Color{240, 210, 120, 220} : Color{255, 255, 255, 150})
                      : handRoom_      ? Color{90, 230, 140, 200} : Color{240, 80, 70, 220};
    } else if (dragBall_ >= 0) {
        f.showRing = true;
        f.ringPos = mc_.table().balls[static_cast<std::size_t>(dragBall_)].pos;
        f.ringColor = Color{240, 210, 120, 200};
    }
    if (settings_.ballTrails && trails_.visible() && showcase_.empty()) f.trails = &trails_;
    if (clothOnShow() || storyTable()) { // Nothing of the match that was left there
        f.showCue = f.showAim = f.showCall = f.showTarget = f.showBox = f.showRing = false;
        f.trails = nullptr;
    }
    scene_.render(f);
}

// ============================================================================ run
void GameApp::paceFrames(double dt) {
    const Vector2 mouse = GetMouseDelta();
    const bool input = mouse.x != 0.0f || mouse.y != 0.0f || GetMouseWheelMove() != 0.0f ||
                       IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT) ||
                       pad_.frame().active || ImGui::IsAnyItemActive();
    idleSeconds_ = input ? 0.0 : idleSeconds_ + dt;
    window_.pace(activityOf(IsWindowFocused(), screen_ != Screen::Playing, paused_, idleSeconds_));
}

int GameApp::run() {
    if (!initWindowAndRenderer()) {
        shutdown();
        return 2;
    }
    if (opts_.e2eSuite) {
        const int rc = runE2ESuite(*this);
        shutdown();
        return rc;
    }
    const bool deterministic = !opts_.screenshot.empty();
    int frames = 0;
    while (!WindowShouldClose() && !quit_) {
        const double dt = deterministic ? 1.0 / 60.0 : std::clamp(static_cast<double>(GetFrameTime()), 0.0, 0.1);
        if (deterministic && frames == 7) captureNow_ = opts_.screenshot;
        if (!deterministic) paceFrames(dt);
        frame(dt, deterministic);
        if (framesRun_ == 1) update::sayRunning();
        if (deterministic && ++frames >= 8) break;
    }
    putMatchAway();
    matchFile_.settled();
    saveSettingsIfDirty();
    shutdown();
    updater_.reset(); // With the window gone, nobody sees it wait for the line
    return 0;
}

int runApp(int argc, char** argv) {
    LaunchOptions opts{};
    const std::string err = parseLaunchOptions(argc, argv, opts);
    if (!err.empty()) {
        std::printf(
            "%s%s"
            "Usage: 3d-pool [--lang en|zh] [--nomenu] [--mode 8ball|8ball-us|9ball|9ball-cn|snooker]\n"
            "               [--play 2p|ai|practice] [--ai easy|medium|pro] [--quality low|medium|high|ultra]\n"
            "               [--view 0..3|hero|cue|orbit|overhead|pocket|side_pocket|legs|side_elevated]\n"
            "               [--width N --height N] [--screenshot out.png] [--no-audio]\n"
            "               [--e2e-suite [--e2e-stages a,b]] [--telemetry-out t.json] [--settings file.ini] [--seed N] [--server host:port]\n"
            "               [--overlay opening[_break|_scatter|_eight]|roll_[eight|nine|gold|red]|circle_[open|close]|ranks|rank_[home|unfinished|entrance|up|new|lost]|pause|controls|perf|career|weak_break|rack_end|placing|move_balls|positions|training|new_here|training_result|opponent[_hit|_jump|_pushout]|jump_foul|winning_shot|match_result|career_result|match_point|lag|lag_turn|lag_result|unfinished|update[_loading|_failed]|online|room|card[_back|_backgrounds|_titles|_balls|_entrances|_win]|store[_gold|_card|_tables|_sets|_ask|_short]|entrance|friend_entrance|friend_turn|friend_lost|friend_result]\n"
            "               [--career-file file.ini] [--records-file file.ini] [--training-file file.ini] [--card-file file.ini] [--chalk-file file.ini] [--rank-file file.ini] [--match-file file.sav] [--exercise lesson1..7|drill1..12]\n"
            "               [--room plain|club|arena|loft|studio] [--table-style tour|xframe] [--pockets pro|club|standard] [--pad letters|shapes|swapped]\n",
            err == "help" ? "" : "error: ", err == "help" ? "" : (err + "\n").c_str());
        return err == "help" ? 0 : 64;
    }
    GameApp app(std::move(opts));
    return app.run();
}

} // namespace snooker::app
