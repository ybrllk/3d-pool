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
#include "app/user_files.hpp"
#include "net/codec.hpp"
#include "core/miscue.hpp"
#include "core/ruleset.hpp"

#include <imgui.h>
#include <imgui_internal.h> // The E2E suite asks where the menu marker is
#include <raylib.h>
#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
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
    settingsPath_ = settingsFile(opts_.settingsPath, userDataDir());
    if (!automated) settings_ = loadSettingsOrLegacy(settingsPath_, "3d-pool.ini");
    else if (!opts_.settingsPath.empty()) settings_ = loadSettings(settingsPath_); // Asked for by name
    // Screenshots and tests are in English unless told otherwise, whatever the computer is set to
    const bool fixed = automated && settings_.language == text::LanguageChoice::System;
    text::setLanguage(!opts_.lang.empty() ? text::languageOfLocale(opts_.lang)
                      : fixed             ? text::Language::English
                                          : text::resolve(settings_.language));
    if (!opts_.careerPath.empty()) careerPath_ = opts_.careerPath;
    else if (!automated) careerPath_ = career::progressFile(userDataDir());
    if (!careerPath_.empty()) {
        bool unreadable = false, fromBackup = false;
        progress_ = career::loadProgress(careerPath_, &unreadable, &fromBackup);
        sayRead(unreadable, fromBackup, "Your career file could not be read. It was kept, and a new career started.");
    }
    careerChoice_ = ui::careerStart(progress_);
    if (!opts_.recordsPath.empty()) recordsPath_ = opts_.recordsPath;
    else if (!automated) recordsPath_ = moments::recordsFile(userDataDir());
    if (!recordsPath_.empty()) {
        bool unreadable = false, fromBackup = false;
        records_ = moments::loadRecords(recordsPath_, &unreadable, &fromBackup);
        sayRead(unreadable, fromBackup, "Your records file could not be read. It was kept, and new records started.");
        moments::adoptCareer(records_, progress_); // Saved with the next match
    }
    winReplays_ = !automated;
    wipesOn_ = !automated;
    scene_.waitForCues(automated);
    cueViews_.setWait(automated);
    lags_ = !automated;
    keepMatches_ = !automated || !opts_.matchPath.empty();
    if (keepMatches_) {
        matchFile_ = moments::MatchFile(opts_.matchPath.empty() ? moments::savedMatchFile(userDataDir()) : std::filesystem::path(opts_.matchPath));
        saved_ = matchFile_.load();
        if (saved_ && saved_->story) saved_.reset(); // Has a file of its own
        std::filesystem::path own = opts_.matchPath.empty() ? moments::savedStoryMatchFile(userDataDir()) : std::filesystem::path(opts_.matchPath + ".story");
        storyFile_ = moments::MatchFile(std::move(own));
        savedStory_ = storyFile_.load();
        if (savedStory_ && !savedStory_->story) savedStory_.reset();
    }
    if (!automated) positions_.open(userDataDir() / "positions");
    if (!opts_.trainingPath.empty()) trainingPath_ = opts_.trainingPath;
    else if (!automated) trainingPath_ = training::progressFile(userDataDir());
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
    choice_.table = opts_.table == "12ft" || (opts_.mode == "snooker" && settings_.snooker12ft && opts_.table != "9ft")
                        ? TableSizeOption::WPBSA_12ft
                        : TableSizeOption::JoyQ8_9ft;
    choice_.play = opts_.play == "ai" ? PlayMode::VsAI : (opts_.play == "practice" ? PlayMode::FreePractice : PlayMode::Local2Player);
    choice_.ai = opts_.ai == "easy" ? AIDifficulty::Easy : (opts_.ai == "pro" ? AIDifficulty::Pro : static_cast<AIDifficulty>(settings_.aiLevel));
    if (opts_.ai != "medium") settings_.aiLevel = static_cast<int>(choice_.ai);
    choice_.chineseNine = opts_.mode == "9ball-cn" || (opts_.mode != "9ball" && settings_.chineseNine);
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
    cam_.setShotOverview(settings_.shotOverview);
    cam_.setFieldOfView(settings_.fieldOfView);
    openTable();
    if (!opts_.overlay.empty()) keepNothing();
    if (!sceneReady_) {
        showFatalError(std::string(tr("The graphics driver rejected the game's shaders.")) + "\n\n" +
                       tr("Updating the graphics driver often fixes this."));
        return false;
    }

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
    scene_.setTableStyle(opts_.tableStyle == "xframe" ? renderer::TableStyle::XFrameRed : renderer::TableStyle::ClassicGold);
    scene_.setRoom(rooms::roomNamed(opts_.room).value_or(rooms::Room::Plain));
    applyLooks();
    sceneReady_ = scene_.init(mc_.geometry(), mc_.config().ruleset, settings_.quality, GetRenderWidth(), GetRenderHeight());
}

void GameApp::applyLooks() {
    clothDrawn_ = clothOnTable();
    scene_.setCloth(career::cloths()[static_cast<std::size_t>(clothDrawn_)]);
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
    stats_ = saved->stats;
    if (saved->watch) cardWatch_ = *saved->watch;
    matchChalk_ = saved->chalk;
    prevTableOpen_ = mc_.rulesState().tableOpen; // Old news
    faceBallOn();
    keeper_.begin(mc_, true);
    if (const auto shot = saved->shot) apply(mc_, *shot); // The game was closed while the balls ran: they run again, to the same place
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
                                    static_cast<double>(std::max(1, GetScreenWidth())) / std::max(1, GetScreenHeight()));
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
        c.position = {0.0f, 1.55f * k / wide, 3.15f * k / wide};
        c.target = {0.0f, -0.62f * k, 0.55f * k};
        c.fovy = 46.0f;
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
        const auto& clock = mc_.shotClock();
        const bool more = clock.enabled && myTurn() &&
                          !clock.extensionUsed[static_cast<std::size_t>(mc_.rulesState().activePlayer)];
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
    const input::CursorDecision d = cursor_.update(c);
    if (d.changed) {
        if (d.locked) {
            cursorRestore_ = GetMousePosition();
            DisableCursor();
        } else {
            EnableCursor();
            pointerHidden_ = false; // It has just become visible
            SetMousePosition(static_cast<int>(cursorRestore_.x), static_cast<int>(cursorRestore_.y));
        }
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
    if (IsKeyPressed(KEY_E) && mc_.shotClock().enabled && myTurn()) act(MatchAction::of(MatchAction::Kind::MoreTime));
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
    si.lmbPressed = !overUi && !ctrl && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !humanPlacing();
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
                  !IsMouseButtonDown(MOUSE_BUTTON_RIGHT) && !overUi;
    input::padStroke(pad_.frame(), humanPlacing(), si);
    if (humanPlacing()) { // Mouse and arrows move the cue ball, not the aim
        si.mouseDx = si.mouseDy = 0.0;
        si.mouseAim = false;
        si.left = si.right = si.up = si.down = false;
    }
    const bool canShoot = humanCanShoot() && dragBall_ < 0;
    const auto res = stroke_.update(si, settings_, mc_.table(), mc_.geometry(), canShoot, dt);
    if (res.shot && act(MatchAction::play(*res.shot, mc_.calledPocket()))) {
        eventsSeen_ = 0;
        ++humanShots_; // The control hint fades after the first few
    }

    // Point-to-aim views
    const bool pointAim = !si.mouseAim && canShoot && !stroke_.strokeArmed() && !overUi &&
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
    const bool putDown = (!overUi && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !ctrl) || (kb && IsKeyPressed(KEY_ENTER)) ||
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
    cam_.setShotOverview(settings_.shotOverview);
    cam_.setFieldOfView(settings_.fieldOfView);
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
    if (r.ruleset == GameRulesetType::Heyball && prevTableOpen_ && !r.tableOpen) {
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
        if (cfg.ruleset == GameRulesetType::Heyball) {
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
    m.canExtend = clock.enabled && !clock.extensionUsed[static_cast<std::size_t>(r.activePlayer)] && myTurn();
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
    m.dial = !storyResult_ && (replaying() || drilling() || !(isFrameEndPhase(mc_.phase()) || (isDecision(mc_.phase()) && myTurn())));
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
    uiDt_ = GetFrameTime();
    uiClock_ += uiDt_;
    cards_.setRank(rank::placeOf(rank_.points).tier);
    cards_.next(settings_.quality == GraphicsQuality::Low, !opts_.screenshot.empty());
    menus_.setCovered(showControls_ || showPositions_);
    if (screen_ != Screen::Playing) hud_.menuToasts(toasts_, gui_);
    if (screen_ == Screen::Start) {
        const auto a = menus_.drawStart(choice_, !settings_.trainingOffered, saved_ ? &*saved_ : nullptr, {rank_, savedRanked_ ? &*savedRanked_ : nullptr, emblemTime(), cards_}, gui_);
        if (a.startMatch) {
            settings_.aiLevel = static_cast<int>(choice_.ai);
            settings_.shotClock = choice_.shotClock;
            settings_.snooker12ft = choice_.table == TableSizeOption::WPBSA_12ft;
            settings_.pockets = choice_.pockets;
            settings_.chineseNine = choice_.chineseNine;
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
        const bool bannerShowable = !m.simulating && !m.replayPlaying && !m.opponentTurn && !m.placingCueBall;
        banner_.update(m.banner, bannerShowable, uiDt);
        m.banner = banner_.text();
        m.bannerAlpha = banner_.alpha();
        if (m.opponentTurn || (isDecision(mc_.phase()) && overlayOpen())) m.banner.clear(); // They have a line of their own, a question has the reason in it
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
                                            canOpenPositions(), exercise_.has_value(), online_ != nullptr, m.cameraName, gui_);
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

// ============================================================================ E2E suite
// Built-in GUI verification (PROJECT.md section 4): shader/context, mode switching, the four
// camera modes with a damped orbit sweep, a live shot driven through the stroke controller,
// borderless fullscreen + resize sync, and frame-pacing telemetry.
class E2ESuite {
public:
    explicit E2ESuite(GameApp& app) : app_(app) {}

    int run() {
        std::printf("[e2e] start %dx%d\n", GetScreenWidth(), GetScreenHeight());
        frames(8);
        checkViewport("startup");
        const std::pair<const char*, void (E2ESuite::*)()> stages[] = {
            {"modes", &E2ESuite::modes},
            {"weak break", &E2ESuite::weakBreak},
            {"foul question", &E2ESuite::foulQuestion},
            {"languages", &E2ESuite::languages},
            {"qualities", &E2ESuite::qualities},
            {"cameras", &E2ESuite::cameras},
            {"shot", &E2ESuite::shot},
            {"controller", &E2ESuite::controller},
            {"opponent", &E2ESuite::opponent},
            {"cues", &E2ESuite::cueInHand},
            {"tried cues", &E2ESuite::triedCues},
            {"cues screen", &E2ESuite::cuesScreen},
            {"card", &E2ESuite::cardScreen},
            {"entrances", &E2ESuite::entrances},
            {"opening", &E2ESuite::openingStage},
            {"ranked", &E2ESuite::rankedStage},
            {"moments", &E2ESuite::moments},
            {"lag", &E2ESuite::lagForTheBreak},
            {"unfinished match", &E2ESuite::unfinishedMatch},
            {"chalk", &E2ESuite::chalk},
            {"store", &E2ESuite::storeScreen},
            {"stories", &E2ESuite::storiesStage},
            {"moving balls", &E2ESuite::movingBalls},
            {"training", &E2ESuite::training},
            {"online", &E2ESuite::online},
            {"fullscreen", &E2ESuite::fullscreen},
        };
        const std::string only = "," + app_.opts_.e2eStages + ",";
        int ran = 0;
        for (const auto& [name, checks] : stages) {
            if (!app_.opts_.e2eStages.empty() && only.find(std::string(",") + name + ",") == std::string::npos) continue;
            std::printf("[e2e] %.0f s: %s\n", GetTime(), name);
            std::fflush(stdout);
            (this->*checks)();
            ++ran;
        }
        check(mode_, ran > 0, "stages by these names");
        app_.scriptedInput_ = false;
        const bool ok = viewport_.failed == 0 && mode_.failed == 0 && camera_.failed == 0 && shot_.failed == 0 &&
                        full_.failed == 0;
        writeTelemetry();
        std::printf("[e2e] %s  viewport %d/%d  mode %d/%d  camera %d/%d  shot %d/%d  fullscreen %d/%d  frames %zu\n",
                    ok ? "PASS" : "FAIL", viewport_.passed, viewport_.passed + viewport_.failed, mode_.passed,
                    mode_.passed + mode_.failed, camera_.passed, camera_.passed + camera_.failed, shot_.passed,
                    shot_.passed + shot_.failed, full_.passed, full_.passed + full_.failed, app_.frameMs_.size());
        return ok ? 0 : 1;
    }

private:
    struct Group {
        int passed = 0;
        int failed = 0;
        std::vector<std::string> errors;
    };

    void check(Group& g, bool cond, const std::string& what) {
        if (cond) {
            ++g.passed;
        } else {
            ++g.failed;
            g.errors.push_back(what);
            std::printf("[e2e] FAIL: %s\n", what.c_str());
        }
    }

    // The player's card: on its screen, before a match and beside the result
    struct CardHands { // What a player does, by controller, keys and mouse
        E2ESuite& e;
        input::PadRaw raw{};
        explicit CardHands(E2ESuite& suite) : e(suite) {
            raw.connected = true;
            raw.style = input::PadStyle::Xbox;
        }
        void feed(int n) {
            input::PadRaws all{};
            all[0] = raw;
            e.app_.scriptedPad_ = all;
            e.frames(n);
        }
        void press(input::PadButton b) {
            for (const bool down : {true, false}) {
                raw.set(b, down);
                feed(2);
            }
        }
        void key(ImGuiKey k) {
            for (const ImGuiKey down : {k, ImGuiKey_None}) { // Only what the menus listen to gets through
                e.app_.gui_.holdKey(down);
                e.frames(2);
            }
        }
        void write(const char* text) {
            ImGui::GetIO().AddInputCharactersUTF8(text);
            e.frames(3);
        }
        void click(const ui::UiRect& r) {
            e.app_.scriptedPad_.reset();
            for (const bool down : {false, true, false}) { // Raylib cannot be told of a press
                e.app_.gui_.scriptMouse(ui::ImGuiRaylibBackend::Mouse{r.x + r.w * 0.5f, r.y + r.h * 0.5f, down});
                e.frames(2);
            }
            e.app_.gui_.scriptMouse({});
        }
    };

    void cardScreen() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "card: " + what); };
        using card::Part;
        using input::PadButton;
        using Screen = GameApp::Screen;
        GameApp& a = app_;
        CardHands hands(*this);
        const AppSettings before = a.settings_;
        const career::Progress progress = a.progress_;
        const card::Book book = a.cardBook_;
        a.settings_.card = {};
        a.settings_.onlineName = "Ada";
        a.cardBook_.deeds = items::bit(items::Deed::RackRunner);
        a.paused_ = false;
        a.toMainMenu();
        a.scriptedInput_ = false;
        const auto layout = [&] {
            const float w = static_cast<float>(GetScreenWidth()), h = static_cast<float>(GetScreenHeight());
            return ui::cardLayout(w, h, ui::uiScale(w, h), static_cast<int>(card::itemsOf(a.cardShown_.part).size()), 0.0f);
        };
        const auto mine = [&](Part p) { return a.settings_.card[static_cast<std::size_t>(p)]; };

        hands.feed(3);
        for (int i = 0; i < 3; ++i) hands.press(PadButton::Up); // To the chips along the top
        for (int i = 0; i < 8; ++i) hands.press(PadButton::Left); // Wherever the marker was left the last time
        for (int i = 0; i < 2; ++i) hands.press(PadButton::Right);
        hands.press(PadButton::A);
        ok(a.screen_ == Screen::Card && a.cardShown_ == ui::CardChoice{Part::Frame, 0}, "opens from the home screen on the frame in use");
        hands.press(PadButton::Right);
        ok(a.cardShown_.item == 1 && mine(Part::Frame) == 0, "one that is not owned is only looked at");
        hands.press(PadButton::Down);
        hands.press(PadButton::Right);
        ok(a.cardShown_ == ui::CardChoice{Part::Background, 1} && mine(Part::Background) == 1, "one that is owned is on the card at once");
        hands.press(PadButton::Down);
        const int runner = card::titleFor(items::Deed::RackRunner);
        for (int i = 0; i < runner; ++i) hands.press(PadButton::Right);
        ok(mine(Part::Title) == runner, "a title that was won");
        hands.press(PadButton::X);
        frames(30);
        ok(a.menus_.cardTurned(), "X turns it over");
        hands.press(PadButton::Y);
        frames(30);
        ok(!a.menus_.cardTurned() && a.menus_.cardMoving(), "Y shows how it comes in, from the front");
        frames(200);
        ok(!a.menus_.cardMoving(), "which ends");
        hands.press(PadButton::A);
        ok(a.menus_.typing(), "A writes the name");
        hands.press(PadButton::Up);
        hands.press(PadButton::A);
        ok(!a.menus_.typing() && a.settings_.onlineName != "Ada" && !a.settings_.onlineName.empty(), "with the controller too: " + a.settings_.onlineName);
        hands.press(PadButton::B);
        ok(a.screen_ == Screen::Start, "B goes home");

        a.scriptedPad_.reset();
        hands.raw.connected = false;
        frames(3);
        a.settings_.onlineName = "Ada";
        a.openCard();
        frames(3);
        hands.click(layout().parts[static_cast<std::size_t>(Part::Ball)]);
        ok(a.cardShown_.part == Part::Ball, "a part is picked with the mouse");
        hands.click(layout().strip[2]);
        ok(mine(Part::Ball) == 2, "and a ball");
        hands.click(layout().turnOver);
        frames(30);
        ok(a.menus_.cardTurned(), "the button turns it over");
        hands.click(layout().card);
        frames(30);
        ok(!a.menus_.cardTurned(), "and so does the card itself");
        hands.click(layout().entrance);
        ok(a.menus_.cardMoving(), "the button plays the entrance");
        hands.click(layout().rename);
        ok(a.menus_.typing() && !a.menus_.cardMoving(), "a click writes the name");
        for (int i = 0; i < 3; ++i) hands.key(ImGuiKey_Backspace);
        hands.write("Te T");
        hands.key(ImGuiKey_T);
        ok(a.screen_ == Screen::Card && a.cardShown_.part == Part::Ball && !a.menus_.cardTurned(), "letters are only letters while it is written");
        hands.key(ImGuiKey_Enter);
        ok(!a.menus_.typing() && a.settings_.onlineName == net::cleanName("Te T"), "Enter ends it");
        hands.key(ImGuiKey_Enter);
        for (int i = 0; i < 12; ++i) hands.key(ImGuiKey_Backspace);
        hands.key(ImGuiKey_Enter);
        ok(a.myCard(a.choice_.mode).name == tr("Player"), "no name at all is Player");
        hands.key(ImGuiKey_T);
        frames(30);
        ok(a.menus_.cardTurned(), "the T key");
        hands.key(ImGuiKey_E);
        ok(a.menus_.cardMoving(), "the E key");
        hands.key(ImGuiKey_UpArrow);
        ok(a.cardShown_.part == Part::Title && a.cardShown_.item == runner, "up goes back to the title in use");

        // Titles out of the career and the drills
        a.cardBook_.deeds = 0;
        a.toasts_.clear();
        for (auto& r : a.progress_.rivals) r.won = 1;
        a.giveTitles(card::adopt(a.cardBook_, a.progress_, a.trained_, nullptr));
        ok((a.cardBook_.deeds & items::bit(items::Deed::Champion)) != 0 && !a.toasts_.toasts().empty() && a.cardDirty_, "a title is announced and will be saved");
        a.toasts_.clear();

        // Every label has room in a small window, and so has a name of the most letters
        const int w = GetScreenWidth(), h = GetScreenHeight();
        const text::Language language = text::language();
        SetWindowSize(1024, 576);
        frames(40, 0.03);
        for (const text::Language l : {text::Language::English, text::Language::Chinese}) {
            a.newLanguage_ = l;
            frames(3);
            const float s = a.gui_.scale();
            const ui::CardLayout at = layout();
            const auto fits = [&](ImFont* font, float size, float room, const char* label) {
                const float need = ui::theme::textWidth(font, size * s, label);
                ok(need <= room, std::string("room for \"") + label + "\" at 1024x576");
            };
            const float pad = 28.0f * s;
            for (const char* label : {tr("Change name  (Enter)"), tr("Name done  (Enter)")}) fits(a.gui_.bold(), 25.0f, at.rename.w - pad, label);
            fits(a.gui_.bold(), 25.0f, at.turnOver.w - pad, tr("Turn over  (T)"));
            fits(a.gui_.bold(), 25.0f, at.entrance.w - pad, tr("Play entrance  (E)"));
            fits(a.gui_.body(), 23.0f, at.home.w - pad, tr("Home"));
            for (int p = 0; p < card::kParts; ++p) {
                fits(a.gui_.body(), 24.0f, at.parts[static_cast<std::size_t>(p)].w - pad, card::partName(static_cast<Part>(p)));
                if (static_cast<Part>(p) == Part::Title) continue; // In two lines
                for (int i = 0; i < static_cast<int>(card::itemsOf(static_cast<Part>(p)).size()); ++i)
                    fits(a.gui_.bold(), 21.0f, at.strip[0].w - pad, card::itemName(static_cast<Part>(p), i).c_str());
            }
            for (const char* name : {"WWWWWWWWWWWW", "国国国国国国国国国国国国"}) {
                a.settings_.onlineName = name;
                frames(4);
                ok(a.myCard(a.choice_.mode).name == name, std::string("a long name is shown: ") + name);
                ok(a.cards_.nameSize() >= 16.0f, std::string("and large enough to read: ") + name);
            }
        }
        a.newLanguage_ = language;
        SetWindowSize(w, h);
        frames(40, 0.03);
        a.settings_ = before;
        a.progress_ = progress;
        a.cardBook_ = book;
        a.scriptedInput_ = true;
        a.screen_ = Screen::Playing;
        a.startMatch(a.choice_);
        frames(2);
    }

    // For a stage of many frames that judges what happens and not how it looks: they are drawn in a fraction of the time.
    class PlainPictures {
    public:
        explicit PlainPictures(GameApp& app) : app_(app), was_(app.settings_.quality) { use(GraphicsQuality::Low); }
        ~PlainPictures() { use(was_); }
        PlainPictures(const PlainPictures&) = delete;
        PlainPictures& operator=(const PlainPictures&) = delete;

    private:
        void use(GraphicsQuality q) {
            app_.settings_.quality = q;
            app_.applyQuality();
        }
        GameApp& app_;
        GraphicsQuality was_;
    };

    // A ranked match: it waits when it is left, cannot be swapped or rehearsed, and counts once
    void rankedStage() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "ranked: " + what); };
        GameApp& a = app_;
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "3d-pool-e2e-ranked";
        std::filesystem::remove_all(dir, ec);
        const ui::StartChoice home = a.choice_;
        a.keepMatches_ = true;
        a.scriptedInput_ = true;
        a.paused_ = false;
        a.rankPath_ = rank::file(dir);
        a.rankedFile_ = moments::MatchFile(moments::savedRankedMatchFile(dir));
        a.savedRanked_.reset();
        a.rank_ = {.points = 290, .inARow = 1, .played = 12, .won = 9, .last = 1};
        const bool ordinary = a.saved_.has_value();
        a.choice_ = {};
        a.choice_.play = PlayMode::VsAI;
        a.choice_.ranked = true;
        a.startMatch(a.choice_);
        a.enterTable();
        frames(3);
        ok(a.ranked_ && rank::fits(a.mc_.config()) && a.playerNames()[1] == "Chalk I", "the rival is as good as the player's rank");
        ok(!a.canRestart() && !a.canOpenPositions(), "no second try at a rack, and no rehearsal");
        const bool there = a.playOn([&] { return a.humanPlacing() || a.humanCanShoot(); }, 400000);
        a.autoPlaceCueBall();
        ShotInput s{};
        s.aimYaw = a.stroke_.aimYaw();
        s.cueSpeed = 3.0;
        ok(there && a.mc_.executeShot(s), "a shot is played");
        frames(3);
        a.toMainMenu();
        frames(3);
        const net::Bytes left = net::pack(a.mc_.snapshot());
        ok(a.savedRanked_ && a.saved_.has_value() == ordinary, "it waits in a place of its own");
        a.rankedFile_.settled();
        a.savedRanked_ = a.rankedFile_.load(); // As after starting the game again
        ok(a.savedRanked_ && rank::fits(a.savedRanked_->config), "and is read back");
        a.choice_.mode = GameRulesetType::Snooker;
        a.startMatch(a.choice_);
        a.enterTable();
        ok(net::pack(a.mc_.snapshot()) == left && a.choice_.mode == GameRulesetType::Heyball && a.choice_.ranked, "another one cannot be started before it");
        ok(a.mc_.config().aiPersona && a.mc_.config().aiPersona->skill == rank::skillAt(290), "against the same rival");
        const bool over = a.playOn([&] {
            a.trackMatch();
            a.keepMatch();
            return a.mc_.phase() == TurnPhase::MatchOver;
        }, 400000, AIDifficulty::Pro);
        const bool won = a.mc_.matchWinner() == 0;
        ok(over && a.rank_.played == 13 && a.rank_.points == (won ? 325 : 290) && !a.savedRanked_, "it counts, and no longer waits");
        ok(rank::load(a.rankPath_) == a.rank_, "the file has it");
        a.rankChange_ = rank::Change{true, 290, 325, 2};
        a.rankSaid_ = false;
        a.rankFor_ = 0.0;
        a.winShot_.reset();
        frames(4);
        ok(!a.rankSaid_ && a.rankFor_ > 0.0, "the rank is shown before the result");
        a.rankFor_ = ui::kRankShow;
        frames(2);
        ok(a.rankSaid_, "and makes way for it");
        a.startMatch(a.choice_);
        ok(a.ranked_ && !a.rankChange_, "a rematch counts too");
        const int before = a.rank_.points;
        a.rank_.last = 1; // These runs deal every match alike
        a.act(MatchAction::of(MatchAction::Kind::Concede));
        for (int i = 0; i < 4 && a.mc_.phase() != TurnPhase::MatchOver; ++i) {
            a.trackMatch();
            a.act(MatchAction::of(MatchAction::Kind::NextRack));
            a.act(MatchAction::of(MatchAction::Kind::Concede));
        }
        a.trackMatch();
        ok(a.mc_.phase() == TurnPhase::MatchOver && a.rank_.inARow == 0 && a.rank_.points <= before && a.rank_.played == 14, "giving up is a loss");
        a.rankedFile_.settled();
        a.rankedFile_ = moments::MatchFile();
        a.savedRanked_.reset();
        a.rank_ = {};
        a.rankPath_.clear();
        a.keepMatches_ = false;
        a.choice_ = home;
        a.startMatch(a.choice_);
        frames(2);
        ok(!a.ranked_, "the next match is an ordinary one");
        std::filesystem::remove_all(dir, ec);
    }

    // The way in, and from one screen to the next
    void openingStage() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "opening: " + what); };
        using input::PadButton;
        using Screen = GameApp::Screen;
        using Kind = ui::Wipe::Kind;
        GameApp& a = app_;
        const PlainPictures plain(a);
        CardHands hands(*this);
        const ui::StartChoice home = a.choice_;
        const bool on = std::exchange(a.settings_.animations, true), entrances = std::exchange(a.settings_.entrances, false);
        a.scriptedInput_ = false;
        a.choice_ = ui::StartChoice{};
        a.toMainMenu();
        frames(3);
        hands.raw.connected = true;
        hands.feed(2);
        a.startOpening();
        const int laid = a.tablesLaid_;
        frames(40);
        ok(a.opening_ && a.opening_->stage() == opening::Opening::Stage::Waiting, "it waits");
        hands.press(PadButton::A);
        ok(a.opening_ && a.opening_->stage() == opening::Opening::Stage::Breaking, "a button breaks the rack");
        int n = 0;
        while (a.opening_ && ++n < 400) frames(1);
        ok(!a.opening_ && n > 60 && n < 170, "and the home screen follows by itself, after " + std::to_string(n) + " pictures");
        ok(a.screen_ == Screen::Start && a.wipe_.kind == Kind::Open && a.tablesLaid_ == laid, "with nothing on it chosen, behind the 8");
        frames(40);
        ok(!a.wipe_.on(), "which goes away");
        a.startOpening();
        frames(3);
        hands.press(PadButton::A);
        hands.press(PadButton::A);
        ok(!a.opening_ && a.screen_ == Screen::Start, "a second press ends it at once and chooses nothing");
        frames(40);

        a.wipesOn_ = true;
        a.shown_ = a.shownNow();
        a.openStore();
        frames(1);
        ok(a.wipe_.kind == Kind::None, "nothing moves for what the game did itself");
        a.toMainMenu();
        frames(1);
        hands.raw.connected = true;
        hands.feed(3);
        for (int i = 0; i < 3; ++i) hands.press(PadButton::Up);
        hands.press(PadButton::Down);
        for (int i = 0; i < 20 && a.screen_ == Screen::Start; ++i) hands.press(i % 2 == 0 ? PadButton::A : PadButton::Down);
        ok(a.screen_ == Screen::Playing && a.wipe_.kind == Kind::Ball && a.wipe_.ball == ui::Wipe::Ball::Eight, "the 8 rolls into a match");
        const double yaw = a.stroke_.aimYaw();
        hands.raw.set(PadButton::Right, true);
        frames(10);
        ok(a.wipe_.on() && a.stroke_.aimYaw() == yaw, "the table waits for it");
        hands.raw.set(PadButton::Right, false);
        hands.feed(1);
        for (int i = 0; i < 90 && a.wipe_.on(); ++i) frames(1);
        ok(!a.wipe_.on(), "and it goes by");
        hands.press(PadButton::Menu);
        ok(a.paused_, "then the menu opens as always");
        a.paused_ = false;
        a.startMatch(a.choice_);
        frames(1);
        ok(!a.wipe_.on(), "none for a match the game began");
        a.wipe_ = ui::ballWipe(a.mc_.config().ruleset);
        a.wipes_.takePicture();
        frames(5);
        hands.press(PadButton::Menu);
        ok(!a.wipe_.on() && !a.paused_, "a button ends the ball and does nothing else");
        a.settings_.animations = false;
        a.toMainMenu();
        frames(3);
        for (int i = 0; i < 20 && a.screen_ == Screen::Start; ++i) hands.press(i % 2 == 0 ? PadButton::A : PadButton::Down);
        ok(a.screen_ == Screen::Playing && !a.wipe_.on(), "none when it is switched off");
        a.wipesOn_ = false;
        a.settings_.animations = on;
        a.settings_.entrances = entrances;
        a.choice_ = home;
        a.scriptedPad_.reset();
        a.scriptedInput_ = true;
        frames(2);
    }

    void entrances() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "entrance: " + what); };
        using input::PadButton;
        using Screen = GameApp::Screen;
        GameApp& a = app_;
        const PlainPictures plain(a);
        CardHands hands(*this);
        const ui::StartChoice home = a.choice_;
        const bool on = a.settings_.entrances;
        a.settings_.entrances = true;
        a.scriptedInput_ = false;
        a.choice_ = ui::StartChoice{};
        a.choice_.play = PlayMode::VsAI;
        a.choice_.shotClock = true;
        const auto play = [&] { // From the home screen
            a.paused_ = false;
            a.toMainMenu();
            hands.raw.connected = true;
            hands.feed(3);
            for (int i = 0; i < 3; ++i) hands.press(PadButton::Up); // The marker may be on any of it: to the top, then onto the games
            hands.press(PadButton::Down);
            for (int i = 0; i < 20 && a.screen_ == Screen::Start; ++i) hands.press(i % 2 == 0 ? PadButton::A : PadButton::Down);
        };
        const auto alone = [&] { // The controller put away
            a.scriptedPad_.reset();
            hands.raw.connected = false;
            frames(3);
            a.paused_ = false;
        };
        play();
        ok(a.screen_ == Screen::Playing && a.entranceOn(), "a match against the computer begins with it");
        const double clock = a.mc_.shotClockRemaining();
        frames(60);
        ok(a.entranceOn() && a.mc_.shotClockRemaining() == clock && a.mc_.table().simTime == 0.0, "the match and its clock wait");
        ok(!a.paused_ && a.overlayOpen(), "nothing else is open");
        hands.press(PadButton::Menu);
        ok(!a.entranceOn() && !a.paused_, "a button ends it and does nothing else");
        hands.press(PadButton::Menu);
        ok(a.paused_, "the next one opens the menu");
        a.paused_ = false;

        play();
        alone();
        hands.key(ImGuiKey_Space);
        ok(!a.entranceOn() && !a.stroke_.strokeArmed() && a.mc_.phase() != TurnPhase::Simulating, "Space ends it without a shot");
        play();
        alone();
        hands.click({0.0f, 0.0f, static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight())});
        ok(!a.entranceOn() && !a.stroke_.strokeArmed() && a.mc_.phase() != TurnPhase::Simulating, "and so does a click");
        for (int i = 0; i < 12 && (i == 0 || !a.myTurn()); ++i) play(); // Until the player breaks
        const auto held = [&] { return std::array{a.stroke_.aimYaw(), a.mc_.table().cueBall().pos.x, a.mc_.table().cueBall().pos.z}; };
        const auto was = held();
        hands.raw.set(PadButton::Right, true);
        hands.feed(20);
        ok(!a.entranceOn() && a.myTurn() && held() == was, "one held down moves neither the aim nor the white");
        hands.raw.set(PadButton::Right, false);
        hands.feed(3);
        hands.raw.set(PadButton::Right, true);
        hands.feed(20);
        ok(held() != was, "until it is pressed again");
        hands.raw.set(PadButton::Right, false);
        play();
        alone();
        const auto ends = [&] { // The card may still be on its way to the screen
            for (int i = 0; i < 900 && a.entranceOn(); ++i) frames(1);
            return !a.entranceOn();
        };
        ok(ends(), "left alone it ends by itself");
        frames(30);
        ok(a.mc_.shotClockRemaining() < clock || a.mc_.isAITurn() || a.humanPlacing(), "and the match goes on");

        a.lags_ = true;
        play();
        ok(a.entranceOn() && a.lagging(), "it comes before the lag");
        ok(ends(), "and ends");
        a.beginMatch(a.afterLag_);
        frames(2);
        ok(!a.entranceOn(), "and not again after it");
        a.lags_ = false;

        a.settings_.entrances = false;
        const std::string named = std::exchange(a.settings_.onlineName, "王小明"); // Not in the game's own words
        play();
        ok(a.screen_ == Screen::Playing && !a.entranceOn(), "none when it is switched off");
        ok(a.myCard(a.choice_.mode).name == "王小明", "the name is ready for the win all the same");
        a.settings_.onlineName = named;
        a.settings_.entrances = true;
        for (const PlayMode mode : {PlayMode::FreePractice, PlayMode::Local2Player}) {
            a.choice_.play = mode;
            play();
            ok(a.screen_ == Screen::Playing && !a.entranceOn(), "none in practice or for two at one PC");
        }
        a.choice_.play = PlayMode::VsAI;

        // The match won, and lost
        alone();
        a.choice_.bestOf = 1;
        const auto finish = [&](int winner) {
            a.startMatch(a.choice_);
            a.screen_ = Screen::Playing;
            const bool over = a.playOn([&] { return a.mc_.phase() == TurnPhase::MatchOver; }, 4000000, winner == 0 ? AIDifficulty::Pro : AIDifficulty::Easy) && a.mc_.matchWinner() == winner;
            a.winShot_.reset();
            return over;
        };
        const auto until = [&](int winner) {
            a.choice_.ai = winner == 0 ? AIDifficulty::Easy : AIDifficulty::Pro;
            for (int i = 0; i < 12; ++i)
                if (finish(winner)) return true;
            return false;
        };
        if (!until(0)) ok(false, "a match is won");
        for (int i = 0; i < 300 && a.wonFor_ == 0.0; ++i) frames(1);
        ok(a.cardAtResult() && a.wonFor_ > 0.0 && a.wonFor_ < card::kWin, "a match won brings it in beside the result");
        hands.raw.connected = true;
        hands.feed(3);
        hands.press(PadButton::Left); // The first press after a mouse only shows the marker
        hands.press(PadButton::A);
        ok(a.mc_.phase() != TurnPhase::MatchOver && !a.entranceOn() && !a.cardAtResult(), "a rematch begins without an entrance");
        alone();
        if (!until(1)) ok(false, "a match is lost");
        frames(3);
        ok(!a.cardAtResult(), "a match lost has no card");
        a.settings_.entrances = false;
        if (!until(0)) ok(false, "another match is won");
        frames(2);
        ok(a.cardAtResult() && a.wonFor_ == card::kWin, "switched off, it is there but still");

        a.settings_.entrances = on;
        a.choice_ = home;
        a.scriptedInput_ = true;
        a.paused_ = false;
        a.screen_ = Screen::Playing;
        a.startMatch(a.choice_);
        frames(2);
    }

    // The computer's turn: seen, skipped with a controller, and over
    void opponent() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "opponent: " + what); };
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        app_.cam_.setMode(input::CameraMode::CueAim);
        app_.startCareerMatch(9);
        ok(app_.playUntil([](const AITurn& t) { return !t.cueOut && t.progress > 0.0; }, 200000), "its turn comes");
        frames(2);
        ok(!app_.humanCanShoot() && !app_.opponentShot(), "it studies the table first");
        int n = 0;
        for (; n < 60 * 9 && !app_.opponentShot(); ++n) frames(1);
        const auto shot = app_.opponentShot();
        ok(shot.has_value(), "its cue comes out");
        if (!shot) return;
        frames(55);
        const double beside = std::abs(input::CameraRig::angleDelta(app_.cam_.yaw(), shot->aimYaw));
        ok(beside > 0.2 && beside < 0.8, "the camera stands beside it");
        ok(app_.mc_.phase() == TurnPhase::Aiming && !app_.mc_.aiTurn().hitting, "it is still practising");
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int count) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(count);
        };
        app_.scriptedInput_ = false;
        feed(2);
        raw.set(input::PadButton::A, true);
        feed(2);
        ok(app_.mc_.aiTurn().hitting, "A skips the wait");
        raw.set(input::PadButton::A, false);
        feed(60);
        ok(app_.mc_.phase() != TurnPhase::Aiming || !app_.opponentShot(), "and it hits");
        ok(app_.mc_.lastShot().aimYaw == shot->aimYaw, "along the line it showed");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        frames(2);
        app_.startMatch(app_.choice_);
        frames(2);
    }

    // The cue picked up for each stroke, and what a change of it leaves alone
    void cueInHand() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "cues: " + what); };
        using cues::Type;
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        ui::StartChoice c{};
        c.play = PlayMode::FreePractice;
        const auto mine = [&] { return app_.cueInHand(false).type; };
        for (const GameRulesetType game : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::Snooker}) {
            c.mode = game;
            app_.startMatch(c);
            app_.autoPlaceCueBall();
            frames(2);
            ok(mine() == (game == GameRulesetType::Snooker ? Type::Snooker : Type::Break), "for the break");
            app_.stroke_.setManualElevationDeg(40.0);
            ok(mine() == (game == GameRulesetType::Snooker ? Type::Snooker : Type::Break), "for a raised break");
        }
        c.mode = GameRulesetType::Heyball;
        app_.startMatch(c);
        app_.autoPlaceCueBall();
        MatchSnapshot at = app_.mc_.snapshot();
        at.rules.isBreakShot = false;
        ok(app_.mc_.setUpPractice(at), "the second shot");
        frames(2);
        ok(mine() == Type::Play, "for the second shot");

        input::StrokeInput in{};
        const auto feed = [&] {
            app_.stroke_.update(in, app_.settings_, app_.mc_.table(), app_.mc_.geometry(), app_.humanCanShoot(), 1.0 / 60.0);
            step(1.0 / 60.0);
        };
        const double jump = app_.mc_.geometry().spec().minJumpElevationDeg, r = app_.mc_.geometry().spec().ballRadius;
        const Vec3 white = app_.mc_.table().cueBall().pos;
        app_.stroke_.setAimYaw(0.0); // Up the table
        ok(app_.mc_.moveBallInPractice(1, {white.x, white.z + 2.01 * r}), "a ball goes behind the white");
        app_.stroke_.setTipOffset(0.0, -0.4);
        feed();
        ok(app_.drawnCueElevation() > jump && app_.stroke_.manualElevationDeg() < jump, "the cue lifts over it");
        ok(mine() == Type::Play, "and is still the playing cue");
        app_.mc_.moveBallInPractice(1, {white.x + 0.4, white.z});

        app_.stroke_.resetForNewTurn(0.0);
        app_.stroke_.setTipOffset(0.0, 0.0);
        app_.stroke_.setManualElevationDeg(jump - 1.0);
        in.lmbPressed = in.lmbDown = true;
        feed();
        in.lmbPressed = false;
        in.mouseDy = 20.0;
        for (int i = 0; i < 8; ++i) feed();
        in.mouseDy = 0.0;
        feed();
        const double yaw = app_.stroke_.aimYaw(), power = app_.stroke_.powerPreview(), pull = app_.stroke_.pullBack();
        ok(mine() == Type::Play && power > 0.1, "the playing cue is drawn back");
        app_.stroke_.setManualElevationDeg(jump);
        feed();
        ok(mine() == Type::Jump, "raised far enough it is the jump cue");
        ok(app_.stroke_.strokeArmed() && app_.stroke_.aimYaw() == yaw && app_.stroke_.powerPreview() == power && app_.stroke_.pullBack() == pull,
           "and the stroke is the same");
        app_.stroke_.cancelStroke();

        app_.startCareerMatch(9);
        ok(app_.playUntil([&](const AITurn& t) { return t.cueOut && t.shot.elevationDeg >= jump; }, 4000000), "the computer jumps");
        const cues::Choice theirs = app_.cueInHand(true);
        ok(theirs == cues::Choice{cues::bossPrize(1), Type::Jump}, "with its own jump cue");
        frames(1);
        ok(app_.scene_.cuesReady() && app_.scene_.drawnStyle(theirs) == theirs.style, "which is drawn");
        app_.startMatch(app_.choice_);
        frames(2);
    }

    // Any cue, owned or not, in Practice; the player's own come back however they leave
    void triedCues() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "tried cue: " + what); };
        using cues::Type;
        GameApp& a = app_;
        a.scriptedInput_ = true;
        a.paused_ = false;
        a.screen_ = GameApp::Screen::Playing;
        const cues::Choice crown{cues::styleIndex("crown"), Type::Play};
        const auto held = [&](const cues::Choice& c) { return a.cueInHand(false) == c && a.cueInHand(true) == c; };
        const auto own = [&] { return !a.trying_ && a.cueInHand(false).style == 0; };

        const bool keepsBefore = a.keepMatches_;
        a.keepMatches_ = true;
        ui::StartChoice c = a.choice_;
        c.mode = GameRulesetType::NineBall;
        c.play = PlayMode::VsAI;
        a.choice_ = c;
        a.startMatch(c);
        const bool going = a.playOn([&] {
            a.keepMatch();
            return a.mc_.phase() == TurnPhase::Aiming && a.myTurn() && !a.mc_.rulesState().isBreakShot && a.stats_.player(0).balls + a.stats_.player(1).balls > 0;
        }, 4000000);
        ok(going && a.canTryCue(), "in the middle of a match");
        a.tryCue(crown);
        frames(2);
        ok(a.mc_.isPractice() && a.mc_.config().ruleset == GameRulesetType::NineBall && held(crown), "practice at the same game with it in hand");
        ok(a.scene_.cuesReady() && a.scene_.drawnStyle(crown) == crown.style, "it is drawn");
        { // For a player, one that takes long to paint never holds the game up
            a.scene_.waitForCues(false);
            const cues::Choice slow{cues::styleIndex("seams"), cues::Type::Play};
            const double t0 = GetTime();
            a.scene_.showCue(slow);
            const double took = GetTime() - t0;
            const bool house = a.scene_.drawnStyle(slow) == 0;
            for (int i = 0; i < 4000 && !a.scene_.cuesReady(); ++i) {
                WaitTime(0.005);
                a.scene_.setCues(a.myCues(), a.theirCues());
                a.scene_.showCue(slow);
            }
            ok(house && took < 0.1 && a.scene_.drawnStyle(slow) == slow.style, "a new one is painted meanwhile, " + std::to_string(took * 1000.0) + " ms");
            a.scene_.waitForCues(true);
            a.scene_.showCue(crown);
        }
        ok(!a.mc_.rulesState().isBreakShot && a.mc_.phase() == TurnPhase::Aiming, "the balls are spread");
        AIPlayer me;
        me.configure(AIDifficulty::Medium, 3);
        bool stays = true;
        for (int i = 0; i < 3; ++i) {
            if (isPlacementPhase(a.mc_.phase())) a.autoPlaceCueBall();
            a.mc_.executeShot(me.planShot(a.mc_.ruleset(), a.mc_.physics(), a.mc_.rulesState(), a.mc_.table()));
            for (int k = 0; k < 60 * 40 && a.mc_.phase() == TurnPhase::Simulating; ++k) a.mc_.update(1.0 / 60.0);
            frames(1);
            stays = stays && held(crown);
        }
        a.stroke_.setManualElevationDeg(40.0);
        ok(stays && held(crown), "for every shot, also a raised one");
        a.mc_.restartFrame();
        frames(1);
        ok(held(crown), "and for the next rack");

        a.toMainMenu();
        frames(1);
        ok(own(), "the main menu brings the player's own back");
        ok(a.saved_ && a.saved_->config.ruleset == GameRulesetType::NineBall && a.saved_->config.playMode == PlayMode::VsAI, "the match waits");
        a.tryCue(crown);
        a.resumeSavedMatch();
        a.enterTable();
        frames(1);
        ok(own() && !a.mc_.isPractice(), "so does Continue match");
        a.positions_.open({});
        a.keepPosition(0);
        a.tryCue(crown);
        a.playPosition(0);
        frames(1);
        ok(own() && a.mc_.isPractice(), "so does a saved position");
        a.tryCue(crown);
        a.startMatch(c);
        frames(1);
        ok(own(), "so does a new match");

        a.tryCue({crown.style, Type::Break});
        ok(a.mc_.rulesState().isBreakShot, "a break cue gets a full rack");
        a.tryCue({crown.style, Type::Snooker});
        frames(1);
        ok(a.mc_.config().ruleset == GameRulesetType::Snooker && held({crown.style, Type::Snooker}), "a snooker cue gets Snooker");
        a.startExercise(0);
        frames(1);
        ok(own() && !a.canTryCue(), "not in a lesson");
        a.tryCue(crown);
        ok(!a.trying_ && a.exercise_, "where nothing happens");
        a.lags_ = true;
        const bool lagBefore = a.settings_.lag;
        a.settings_.lag = true;
        a.startMatch(c);
        ok(a.lagging() && !a.canTryCue(), "nor in the lag");
        a.settings_.lag = lagBefore;
        a.lags_ = false;
        a.saved_.reset();
        a.positions_ = {};
        a.keepMatches_ = keepsBefore;
        a.choice_ = ui::StartChoice{};
        a.startMatch(a.choice_);
        frames(2);
    }

    // The Cues screen: there and back, by mouse, keys and controller
    void cuesScreen() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "cues screen: " + what); };
        using cues::Type;
        using input::PadButton;
        using Screen = GameApp::Screen;
        GameApp& a = app_;
        ImGuiIO& io = ImGui::GetIO();
        const career::Progress before = a.progress_;
        const cues::CueSet cuesBefore = a.settings_.cues;
        const int prize = cues::bossPrize(0), store = cues::styleIndex("crown");
        for (std::size_t i = 0; i <= 4; ++i) a.progress_.rivals[i].won = 1; // Up to the first boss
        a.settings_.cues = {};
        a.paused_ = false;
        a.toMainMenu();
        a.scriptedInput_ = false;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int n) {
            input::PadRaws all{};
            all[0] = raw;
            a.scriptedPad_ = all;
            frames(n);
        };
        const auto press = [&](PadButton b) {
            raw.set(b, true);
            feed(2);
            raw.set(b, false);
            feed(2);
        };
        const auto key = [&](ImGuiKey k) {
            io.AddKeyEvent(k, true);
            frames(2);
            io.AddKeyEvent(k, false);
            frames(2);
        };
        const auto layout = [&] {
            const float w = static_cast<float>(GetScreenWidth()), h = static_cast<float>(GetScreenHeight());
            return ui::cuesLayout(w, h, ui::uiScale(w, h), 0.0f);
        };
        const auto click = [&](const ui::UiRect& r) {
            const Vector2 at{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
            a.scriptedPad_.reset();
            for (const bool down : {false, true, false}) { // Raylib cannot be told of a press
                a.gui_.scriptMouse(ui::ImGuiRaylibBackend::Mouse{at.x, at.y, down});
                frames(2);
            }
            a.gui_.scriptMouse({});
        };

        feed(3);
        for (int i = 0; i < 3; ++i) press(PadButton::Up); // To the chips along the top
        press(PadButton::Left);
        press(PadButton::A);
        ok(a.screen_ == Screen::Cues && a.cueShown_ == cues::Choice{0, Type::Play}, "opens from the home screen on the cue in use");
        for (int i = 0; i < prize; ++i) press(PadButton::Right);
        ok(a.cueShown_.style == prize, "right goes through the styles");
        press(PadButton::A);
        ok(a.settings_.cues == cues::CueSet{prize, 0, 0, 0}, "A uses it");
        ok(a.scene_.drawnStyle(a.cueShown_) == prize, "the one on show is drawn");
        press(PadButton::Down);
        ok(a.cueShown_.type == Type::Break, "down goes through the types");
        press(PadButton::Y);
        ok(a.settings_.cues == cues::CueSet{prize, prize, prize, prize}, "Y uses all four");
        for (int i = prize; i < store; ++i) press(PadButton::Right);
        press(PadButton::A);
        press(PadButton::Y);
        ok(a.cueShown_.style == store && a.settings_.cues == cues::CueSet{prize, prize, prize, prize}, "one that is not owned cannot be used");
        press(PadButton::B);
        ok(a.screen_ == Screen::Start, "B goes home");

        a.scriptedPad_.reset();
        raw.connected = false;
        frames(3);
        a.settings_.cues = {};
        a.openCues();
        frames(3);
        click(layout().next);
        ok(a.cueShown_.style == 1, "the arrow shows the next one");
        click(layout().types[3]);
        ok(a.cueShown_.type == Type::Snooker, "a type is picked with the mouse");
        a.cueShown_.style = prize;
        frames(2);
        click(layout().use);
        ok(a.settings_.cues == cues::CueSet{0, 0, 0, prize}, "the button uses it");
        click(layout().useAll);
        ok(a.settings_.cues == cues::CueSet{prize, prize, prize, prize}, "the other one uses all four");
        a.settings_.cues = {};
        key(ImGuiKey_UpArrow);
        ok(a.cueShown_.type == Type::Jump, "the up arrow");
        key(ImGuiKey_Enter);
        ok(a.settings_.cues == cues::CueSet{0, 0, prize, 0}, "Enter uses it");
        key(ImGuiKey_A);
        ok(a.settings_.cues == cues::CueSet{prize, prize, prize, prize}, "the A key all four");
        key(ImGuiKey_T);
        ok(a.screen_ == Screen::Playing && a.trying_ == cues::Choice{prize, Type::Jump} && a.mc_.isPractice(), "T tries it");

        a.startMatch(ui::StartChoice{});
        a.paused_ = true;
        a.openCues();
        frames(2);
        ok(a.screen_ == Screen::Cues && a.cueShown_ == cues::Choice{prize, Type::Break}, "opens from the pause menu on the cue in hand");
        const int racks = a.mc_.frameNumber();
        a.goBack();
        frames(1);
        ok(a.screen_ == Screen::Playing && a.paused_ && a.mc_.frameNumber() == racks, "and goes back there");
        a.startExercise(0);
        a.openCues();
        frames(2);
        key(ImGuiKey_T);
        ok(a.screen_ == Screen::Cues && !a.trying_, "nothing is tried in a lesson");
        a.goBack();
        a.paused_ = false;

        // Another picture quality with a cue on show
        a.openCues();
        a.cueShown_ = {store, Type::Snooker};
        const GraphicsQuality quality = a.settings_.quality;
        for (const GraphicsQuality q : {GraphicsQuality::High, GraphicsQuality::Low, GraphicsQuality::Ultra, quality}) {
            a.settings_.quality = q;
            a.applyQuality();
            frames(2);
            ok(a.scene_.cuesReady() && a.scene_.drawnStyle(a.cueShown_) == store && a.scene_.cueBytes() <= 50u * 1024u * 1024u, std::string("drawn again on ") + qualityName(q));
        }

        // Every label has room on its button in a small window
        const int w = GetScreenWidth(), h = GetScreenHeight();
        const text::Language language = text::language();
        a.cueShown_ = {0, Type::Play};
        SetWindowSize(1024, 576);
        frames(40, 0.03); // The letters are drawn anew once the size has settled
        for (const text::Language l : {text::Language::English, text::Language::Chinese}) {
            a.newLanguage_ = l;
            frames(3);
            const float s = a.gui_.scale(), pad = 28.0f * s;
            const ui::CuesLayout at = layout();
            const auto fits = [&](ImFont* font, float size, const ui::UiRect& r, const char* label) {
                const float room = r.w - pad, need = ui::theme::textWidth(font, size * s, label);
                ok(need <= room, std::string("room for \"") + label + "\" at 1024x576");
            };
            fits(a.gui_.bold(), 27.0f, at.tryIt, tr("Try on table  (T)"));
            fits(a.gui_.bold(), 27.0f, at.use, tr("Use this cue"));
            fits(a.gui_.bold(), 27.0f, at.use, tr("In use"));
            fits(a.gui_.bold(), 24.0f, at.useAll, tr("Use all four  (A)"));
            fits(a.gui_.body(), 23.0f, at.home, tr("Home"));
            fits(a.gui_.body(), 23.0f, at.home, tr("Back"));
            for (int t = 0; t < cues::kTypes; ++t) fits(a.gui_.body(), 24.0f, at.types[static_cast<std::size_t>(t)], cues::typeName(static_cast<Type>(t)));
            for (int i = 0; i < cues::kStyles; ++i) {
                fits(a.gui_.display(76.0f * s), 76.0f, at.name, tr(cues::styles()[static_cast<std::size_t>(i)].name));
                fits(a.gui_.bold(), 25.0f, at.strip[static_cast<std::size_t>(i)], tr(cues::styles()[static_cast<std::size_t>(i)].name));
                fits(a.gui_.bold(), 27.0f, at.use, cues::howToGet({career::Progress{}}, i, Type::Play).c_str());
            }
        }
        a.newLanguage_ = language;
        SetWindowSize(w, h);
        frames(40, 0.03);

        a.progress_ = before;
        a.settings_.cues = cuesBefore;
        a.scriptedInput_ = true;
        a.cuesFromTable_ = false;
        a.screen_ = Screen::Playing;
        a.startMatch(a.choice_);
        frames(2);
    }

    // A match won: the winning shot again, the result, and the way on
    void moments() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "moments: " + what); };
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        app_.cam_.setMode(input::CameraMode::CueAim);
        ui::StartChoice c = app_.choice_;
        c.mode = GameRulesetType::Heyball;
        c.play = PlayMode::Local2Player;
        c.bestOf = 1;
        app_.startMatch(c);
        app_.winReplays_ = true;
        const auto won = [&] { return app_.playOn([&] { return app_.winShot_.has_value(); }, 200000, AIDifficulty::Pro); };
        ok(won() && app_.mc_.phase() == TurnPhase::MatchOver, "a match is won with a pot");
        if (!app_.winShot_) return;
        frames(2);
        ok(!app_.overlayOpen() && !app_.mc_.replay().isPlaying(), "a pause first, without the result");
        frames(50);
        ok(app_.mc_.replay().isPlaying() && app_.mc_.replay().speed() < 0.75, "then the shot in slow motion");
        ok((app_.viewPose().position - app_.cam_.pose().position).length() > 0.05, "from a view of its own");
        int n = 0;
        for (; n < 60 * 12 && app_.winShot_; ++n) frames(1);
        ok(!app_.winShot_ && !app_.mc_.replay().isPlaying() && app_.overlayOpen(), "the result follows by itself");
        const auto& s = app_.stats_;
        ok(s.player(0).balls + s.player(1).balls >= 8 && s.player(0).breaks + s.player(1).breaks >= 1, "with both players' figures");

        app_.startMatch(c);
        ok(won(), "another one");
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int count) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(count);
        };
        app_.scriptedInput_ = false;
        feed(50);
        ok(app_.mc_.replay().isPlaying(), "the replay runs");
        raw.set(input::PadButton::A, true);
        feed(4);
        ok(!app_.winShot_ && app_.overlayOpen(), "A skips it");
        ok(app_.mc_.phase() == TurnPhase::MatchOver, "and does not answer the result as well");
        ok(!app_.canRestart(), "a match that has been booked cannot be restarted");
        raw.set(input::PadButton::A, false);
        app_.winReplays_ = false;
        app_.startMatch(c);
        ok(app_.playOn([&] { return app_.humanPlacing() && app_.mc_.replay().hasRecording(); }, 400000, AIDifficulty::Easy), "a foul gives the ball in hand");
        app_.toggleReplay();
        feed(5);
        ok(app_.mc_.replay().isPlaying(), "the foul is watched again");
        raw.set(input::PadButton::A, true);
        feed(4);
        ok(!app_.replaying() && app_.humanPlacing(), "A ends that replay and does not put the ball down as well");
        raw.set(input::PadButton::A, false);
        feed(2);
        app_.winReplays_ = true;
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        app_.settings_.winReplay = false;
        app_.startMatch(c);
        for (int i = 0; i < 3 && app_.mc_.phase() != TurnPhase::MatchOver; ++i)
            app_.playOn([&] { return app_.mc_.phase() == TurnPhase::MatchOver; }, 200000, AIDifficulty::Pro);
        frames(2);
        ok(!app_.winShot_ && app_.overlayOpen(), "turned off, the result shows at once");
        app_.settings_.winReplay = true;
        app_.winReplays_ = false;
        app_.startMatch(app_.choice_);
        frames(2);
    }

    // Who breaks: the lag before a match, the coin in its place, and the choice at the end
    void lagForTheBreak() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "lag: " + what); };
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        app_.lags_ = true;
        ui::StartChoice c = app_.choice_;
        c.mode = GameRulesetType::Heyball;
        c.play = PlayMode::VsAI;
        c.bestOf = 3;
        app_.startMatch(c);
        frames(3);
        ok(app_.lagging() && app_.humanCanShoot() && app_.stroke_.aimYaw() == 0.0, "a match starts with it, aimed straight up the table");
        ok(!app_.canRestart() && app_.canTossCoin(), "it cannot be taken back, but a coin can take its place");
        const auto roll = [&](double share) {
            ShotInput s = *app_.mc_.ruleset().onlyShot(app_.mc_.physics(), app_.mc_.table());
            s.cueSpeed *= share;
            return app_.mc_.executeShot(s);
        };
        const auto rest = [&] {
            app_.mc_.setLive(false);
            for (int i = 0; i < 60 * 60 && app_.lagging() && app_.mc_.phase() != TurnPhase::MatchOver && !(i > 0 && app_.humanCanShoot()); ++i) {
                app_.mc_.update(1.0 / 60.0);
                app_.trackLag();
            }
        };
        ok(roll(0.999), "the player rolls");
        rest();
        frames(3);
        ok(app_.mc_.phase() == TurnPhase::MatchOver && app_.mc_.matchWinner() == 0, "a perfect roll wins");
        ok(app_.overlayOpen() && app_.stats_.player(0).balls == 0 && !app_.winShot_, "the result shows, and nothing is booked");

        // The second button: the computer breaks
        app_.scriptedInput_ = false;
        app_.scriptedPad_ = input::PadRaws{};
        auto& raw = (*app_.scriptedPad_)[0];
        raw.connected = true;
        const auto press = [&](input::PadButton b) {
            raw.set(b, true);
            frames(2);
            raw.set(b, false);
            frames(3);
        };
        frames(4);
        press(input::PadButton::Down);
        press(input::PadButton::A);
        ok(!app_.lagging() && app_.mc_.rulesState().breaker == 1 && app_.mc_.config().bestOfFrames == 3, "the winner can let the other player break");

        app_.startMatch(c);
        frames(3);
        press(input::PadButton::View);
        ok(!app_.lagging() && app_.mc_.rulesState().isBreakShot, "the View button tosses a coin");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        app_.settings_.lag = false;
        app_.startMatch(c);
        ok(!app_.lagging(), "turned off, there is a coin only");
        app_.settings_.lag = true;
        app_.startCareerMatch(0);
        app_.beginMatch(app_.afterLag_);
        ok(app_.careerRival_ == 0 && app_.mc_.config().aiPersona.has_value(), "a career match goes on against its rival");
        c.play = PlayMode::FreePractice;
        app_.startMatch(c);
        ok(!app_.lagging(), "practice has none");
        app_.lags_ = false;
        app_.startMatch(app_.choice_);
        frames(2);
    }

    // A match left on the way, with its file: back from the home screen's card, and gone once it is over
    // Chalk: paid for each rack, shown, kept, and never twice
    void chalk() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "chalk: " + what); };
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "3d-pool-e2e-chalk";
        std::filesystem::remove_all(dir, ec);
        const auto file = store::purseFile(dir);
        const auto kept = [&] {
            const auto p = store::loadPurse(file);
            return p ? p->chalk : -1;
        };
        GameApp& a = app_;
        a.purse_ = {};
        a.pursePath_ = file;
        a.scriptedInput_ = true;
        a.paused_ = false;
        a.screen_ = GameApp::Screen::Playing;
        const ui::StartChoice home = a.choice_;
        ui::StartChoice c{};
        c.play = PlayMode::VsAI;
        c.ai = AIDifficulty::Easy;
        c.bestOf = 3;
        const auto rackEnds = [&] { return a.playOn([&] { return isFrameEndPhase(a.mc_.phase()); }, 400000, AIDifficulty::Pro); };
        const auto due = [&](int before) { // What the rack just finished should have paid
            const int extra = a.rackChalk_.clearance;
            return before + (a.mc_.rulesState().frameWinner == 0 ? 20 : 10) + extra;
        };
        a.startMatch(c);
        ok(rackEnds(), "a rack is played");
        int have = due(0);
        frames(3);
        ok(a.purse_.chalk == have && kept() == have && a.matchChalk_ == have, "it pays, and it is written down");
        ok(a.overlayOpen(), "with the result");
        a.mc_.restartFrame(); // From the pause menu
        a.stats_.restartRack();
        a.cardWatch_.restarted();
        ok(rackEnds() && a.purse_.chalk == have, "the same rack again pays nothing more");
        const moments::SavedMatch old{a.mc_.config(), -1, a.mc_.standing(), a.stats_, a.cardWatch_, a.matchChalk_, {}, {}};
        if (a.mc_.phase() == TurnPhase::FrameOver) {
            a.act(MatchAction::of(MatchAction::Kind::NextRack));
            ok(rackEnds(), "the next rack");
            have = due(have);
            ok(a.purse_.chalk == have && kept() == have, "pays too");
            const int second = a.mc_.frameNumber();
            a.startMatch(ui::StartChoice{}); // Two at one PC
            ok(rackEnds() && a.purse_.chalk == have, "two players at one PC earn nothing");
            a.saved_ = old; // The power went before the second rack was written down
            a.resumeSavedMatch();
            ok(a.matchChalk_ == old.chalk, "a continued match knows what it has paid");
            a.act(MatchAction::of(MatchAction::Kind::NextRack));
            ok(rackEnds() && a.mc_.frameNumber() == second && a.purse_.chalk == have, "a rack that was paid before the power went does not pay again");
        }
        c.ai = AIDifficulty::Medium;
        a.purse_ = {};
        a.startMatch(c);
        a.act(MatchAction::of(MatchAction::Kind::Concede));
        frames(3);
        ok(isFrameEndPhase(a.mc_.phase()) && a.purse_.chalk == 0, "a rack given up pays nothing");

        a.progress_.rivals[0] = {1, 1, true, true};
        a.payOnceOnly("+{0} Chalk for your career stars");
        ok(a.purse_.chalk == 45 && kept() == 45, "three stars pay once");
        a.payOnceOnly("+{0} Chalk for your career stars");
        ok(a.purse_.chalk == 45, "and not again");

        a.toMainMenu();
        a.toasts_.clear();
        a.toast(tr("Your settings could not be saved"));
        a.openTable();
        ok(a.toasts_.toasts().size() == 1, "what the files had to say at the start can be read on the home screen");

        std::filesystem::remove_all(dir, ec);
        a.progress_ = {};
        a.purse_ = {};
        a.pursePath_.clear();
        a.saved_.reset();
        a.choice_ = home;
        a.startMatch(a.choice_);
        frames(2);
    }

    void storiesStage() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "stories: " + what); };
        using input::PadButton;
        using story::Page;
        using Screen = GameApp::Screen;
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "3d-pool-e2e-stories";
        std::filesystem::remove_all(dir, ec);
        GameApp& a = app_;
        CardHands hands(*this);
        const auto file = story::progressFile(dir);
        a.stories_ = {};
        a.storiesPath_ = file;
        a.keepMatches_ = true;
        a.matchFile_ = moments::MatchFile(moments::savedMatchFile(dir));
        a.storyFile_ = moments::MatchFile(moments::savedStoryMatchFile(dir));
        a.saved_.reset();
        a.savedStory_.reset();
        a.purse_ = {};
        a.pursePath_ = store::purseFile(dir);
        a.paused_ = false;
        a.scriptedInput_ = true;
        const moments::Records records = a.records_;
        const PlainPictures plain(a);
        const auto closeAndOpen = [&] { // As after the program was closed
            a.saveStories();
            a.stories_ = story::loadProgress(file);
            a.storyFile_.settled();
            a.savedStory_ = a.storyFile_.load();
            a.telling_ = story::Telling();
            a.leaveStoryMatch();
        };
        const auto pass = [&](double seconds) { // By the clock of the pages
            for (const double until = ImGui::GetTime() + seconds; ImGui::GetTime() < until;) frames(1);
        };
        const auto wait = [&] { pass(story::Turning::kSettle + 0.1); }; // Until a page listens
        const auto page = [&] { return a.telling_.page(); };

        // A Ladder match is left on the way, and has to be there at the end
        a.startCareerMatch(3);
        a.enterTable();
        a.playOn([&, shots = 0]() mutable { a.keepMatch(); return a.mc_.phase() == TurnPhase::Aiming && ++shots > 400 && a.mc_.isHumanTurn(); }, 400000);
        a.toMainMenu();
        const std::string ladder = a.saved_ ? moments::packMatch(*a.saved_) : "";
        ok(a.saved_ && a.saved_->rival == 3, "a Ladder match waits");

        // With the controller, from the career to the first scene
        a.openCareer();
        hands.feed(3);
        hands.press(PadButton::R1);
        ok(a.screen_ == Screen::Stories, "R1 goes from the Ladder to the stories");
        hands.press(PadButton::R1);
        ok(a.screen_ == Screen::Career, "and back");
        a.scriptedPad_.reset();
        hands.key(ImGuiKey_Tab);
        ok(a.screen_ == Screen::Stories, "Tab does the same");
        a.storyShown_ = 0;
        wait();
        hands.key(ImGuiKey_Enter);
        ok(a.screen_ == Screen::Story && page() == Page::Path && a.telling_.chosen() == 0, "Enter opens the story");
        hands.key(ImGuiKey_RightArrow);
        ok(a.telling_.chosen() == 0, "a closed chapter cannot be marked");
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::Path, "a key pressed twice does not start the chapter");
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::Scene && a.telling_.place().line == 0 && a.storyTable(), "the scene, with the table behind it");
        wait();
        hands.key(ImGuiKey_Space);
        ok(page() == Page::Scene && a.telling_.place().line == 1, "Space goes on");
        hands.key(ImGuiKey_Escape);
        a.goBack();
        ok(page() == Page::Path && a.telling_.goesOn(a.stories_), "left in the middle of a scene");
        closeAndOpen();
        a.openStory(0);
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::Scene && a.telling_.place().line == 1, "closed there, it goes on with that line");
        wait();
        a.gui_.holdKey(ImGuiKey_Space);
        pass(story::Turning::kHold + 0.2);
        ok(page() == Page::Card && a.screen_ == Screen::Story, "holding Space skips the scene, and starts nothing");
        a.gui_.holdKey(ImGuiKey_None);
        wait();
        hands.key(ImGuiKey_Enter);
        ok(a.screen_ == Screen::Playing && a.storyMatch_ && a.mc_.phase() != TurnPhase::Simulating, "Enter starts the match, and does not shoot");
        ok(a.playerNames()[0] == tr("Wen Qiao") && a.theirName() == tr("Teacup Benny"), "between the hero and the rival");
        ok(!a.entranceOn() && a.cardSeat() < 0 && a.paySeat() == 0, "the player's card stays out of it");

        // Left in the middle, closed, and gone on with
        a.playOn([&, shots = 0]() mutable { a.keepMatch(); return a.mc_.phase() == TurnPhase::Aiming && ++shots > 300 && a.mc_.isHumanTurn(); }, 400000);
        const auto left = a.mc_.table().cueBall().pos;
        a.toMainMenu();
        ok(a.savedStory_ && a.saved_ && moments::packMatch(*a.saved_) == ladder, "a story match does not touch the Ladder's");
        closeAndOpen();
        a.openStory(0);
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::Card && a.keptStoryMatch(), "the card says that the match goes on");
        wait();
        hands.key(ImGuiKey_Enter);
        const auto back = a.mc_.table().cueBall().pos;
        ok(a.storyMatch_ && back.x == left.x && back.z == left.z, "with the balls where they were");
        ok(a.canRestart(), "the rack can be started again");

        // Lost three times
        const auto lose = [&] {
            for (int i = 0; i < 9 && !a.storyResult_; ++i) {
                a.winShot_.reset();
                if (a.mc_.phase() == TurnPhase::FrameOver) a.mc_.startNextFrame();
                a.playOn([&] { return a.mc_.isHumanTurn() && a.mc_.phase() != TurnPhase::Simulating; }, 400000);
                if (!isFrameEndPhase(a.mc_.phase())) a.act(MatchAction::of(MatchAction::Kind::Concede));
                frames(2);
            }
        };
        for (int n = 1; n <= 3; ++n) {
            lose();
            ok(a.storyResult_ && !a.storyResult_->won && a.stories_.at(0, 0).losses == n, "lost " + std::to_string(n));
            ok(a.storyResult_ && a.storyResult_->mayGoOn == (n == 3), n == 3 ? "help is offered" : "no help yet");
            if (n < 3) {
                frames(3);
                hands.key(ImGuiKey_Enter);
                ok(a.storyMatch_ && !a.storyResult_ && a.mc_.framesWon() == std::array<int, 2>{0, 0}, "Enter tries again");
            }
        }
        ui::MenuActions easier{};
        easier.easierRival = true;
        const double skill = story::skillOf(*story::boutAt({}), a.stories_.at(0, 0));
        a.storyActions(easier);
        ok(a.storyMatch_ && (a.storyMatch_->skill < skill || skill == 0.0), "the easier rival is weaker");
        a.winReplays_ = false;
        for (int n = 0; n < 12 && !(a.storyResult_ && a.storyResult_->won); ++n) {
            if (a.storyResult_) a.startStoryMatch(false);
            a.playOn([&] { return a.storyResult_.has_value(); }, 4000000, AIDifficulty::Pro);
        }
        ok(a.storyResult_ && a.storyResult_->chapter && a.stories_.at(0, 0).won, "won");
        const std::string headline = a.storyResult_->headline, wish = a.storyResult_->goals[0], news = a.storyResult_->news;
        const text::Language spoken = text::language();
        a.newLanguage_ = spoken == text::Language::Chinese ? text::Language::English : text::Language::Chinese;
        a.applyLanguage();
        ok(a.storyResult_->headline == tr("Chapter won") && a.storyResult_->headline != headline && a.storyResult_->goals[0] != wish && a.storyResult_->news != news && a.storyResult_->won,
           "the result speaks the other language at once");
        a.newLanguage_ = spoken;
        a.applyLanguage();
        ok(a.storyResult_->headline == headline && a.storyResult_->news == news, "and back");
        ok(a.records_.played == records.played && a.records_.won == records.won, "records are not touched");
        ok(a.purse_.chapters == 1 && a.purse_.chalk >= store::kChapterChalk, "the chapter has paid");
        ok(story::loadProgress(file).places[0].page == Page::After, "closed at the result, the story goes on after the match");
        frames(3);
        hands.key(ImGuiKey_Enter);
        ok(a.screen_ == Screen::Story && page() == Page::After, "Enter leads on to what they say");
        a.telling_.skip();
        a.keepPlace();
        ok(page() == Page::Path && a.telling_.chosen() == 1, "and to the next chapter");
        ok(!a.savedStory_, "a match that is over is not kept");

        // The choice, and the two endings
        for (int c = 1; c < 3; ++c) a.stories_.at(0, c).won = true;
        a.openStory(0);
        a.telling_.play(a.stories_);
        a.telling_.skip();
        a.keepPlace();
        frames(3);
        ok(page() == Page::Choice, "a choice");
        wait();
        a.gui_.holdKey(ImGuiKey_Enter, true);
        frames(3);
        a.gui_.holdKey(ImGuiKey_Enter); // Alt is let go first
        frames(3);
        a.gui_.holdKey(ImGuiKey_None);
        frames(2);
        ok(page() == Page::Choice, "Alt+Enter is full screen, and no answer");
        wait();
        hands.key(ImGuiKey_RightArrow);
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::Before && a.telling_.place().option == 1, "the second way is taken");
        hands.click(ui::sceneLayout(static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()), a.gui_.scale()).back);
        ok(page() == Page::Path, "the mouse on Back leads to the path");
        for (int c = 3; c < story::kChapters; ++c) a.stories_.at(0, c).won = true;
        a.stories_.places = {};
        a.openStory(0);
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::EndChoice && !a.stories_.finished(0), "how does it end?");
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::EndScene, "the first way");
        wait();
        hands.key(ImGuiKey_Space);
        a.goBack();
        closeAndOpen();
        a.openStory(0);
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::EndScene && a.telling_.place().line == 1, "closed in the ending, it goes on there");
        wait();
        a.gui_.holdKey(ImGuiKey_Enter);
        pass(story::Turning::kHold + 0.2);
        a.gui_.holdKey(ImGuiKey_None);
        ok(page() == Page::End && a.storyPrizeNew_ && story::loadProgress(file).finished(0), "the ending, kept");
        ok(card::owned(a.holdings(), card::Part::Frame, card::itemIndex(card::Part::Frame, "brass")), "its prize is the player's");
        wait();
        hands.key(ImGuiKey_O);
        ok(page() == Page::EndChoice, "the other ending can be seen too");
        a.telling_.choose(1);
        a.telling_.skip();
        wait();
        hands.key(ImGuiKey_Enter);
        ok(a.screen_ == Screen::Stories, "and on to all stories");
        ok(a.saved_ && moments::packMatch(*a.saved_) == ladder, "the Ladder match still waits");

        // Alone at the table
        for (int s = 0; s < static_cast<int>(story::stories().size()); ++s)
            for (int c = 0; c < story::kChapters; ++c) {
                if (story::stories()[static_cast<std::size_t>(s)].chapters[static_cast<std::size_t>(c)].alone == 0) continue;
                a.openStoryAt({s, c, 0, 0});
                for (int k = 0; k < c; ++k) a.stories_.at(s, k).won = true;
                a.openStoryAt({s, c, 0, 0});
                a.startStoryMatch(true);
                frames(3);
                ok(a.solo_ && a.humanCanShoot() && !a.canOpenPositions() && !a.canRestart() && a.paySeat() < 0, "alone at the table");
                for (int n = 0; n < story::Solo::kTries; ++n) {
                    ShotInput soft{};
                    soft.aimYaw = 3.0;
                    soft.cueSpeed = 0.3;
                    ok(a.mc_.executeShot(soft), "try " + std::to_string(n + 1));
                    for (int i = 0; i < 400 && a.solo_ && a.solo_->tries.tries() <= n; ++i) frames(1, 0.05);
                    ok(!a.humanCanShoot(), "is over, and nobody else plays");
                    frames(60, 0.05);
                }
                ok(a.storyResult_ && !a.storyResult_->won && a.stories_.at(s, c).losses == 1, "five tries, and the result");
                const auto ballsBehind = [&] {
                    int n = 0;
                    for (const BallState& b : a.mc_.table().balls) n += b.inTable && !b.pocketed && b.id != 0;
                    return n;
                };
                // Left in the visit that has won it
                a.startStoryMatch(false);
                a.solo_->tries = story::Solo(1, 200);
                a.solo_->tries.begun(a.mc_);
                AIPlayer hand;
                hand.configure(AIDifficulty::Pro, 5);
                for (int i = 0; i < 100000 && !a.solo_->tries.reached(); ++i) {
                    if (a.humanCanShoot()) a.mc_.executeShot(hand.plan(a.mc_.ruleset(), a.mc_.physics(), a.mc_.rulesState(), a.mc_.table()).shot);
                    frames(1, 0.05);
                }
                ok(!a.storyResult_ && a.humanCanShoot() && !a.toasts_.toasts().empty(), "the points are there, it is said, and the visit goes on");
                const int paid = a.purse_.chalk;
                a.toMainMenu();
                ok(a.stories_.at(s, c).won && a.purse_.chalk >= paid + store::kChapterChalk, "left now, the chapter is won all the same");
                // Behind a scene the balls lie as they will, not as the last try left them
                a.openStoryAt({s, c, 0, 0});
                a.telling_.play(a.stories_);
                a.showStory();
                ok(!a.storyResult_ && a.laid_ && ballsBehind() == 11, "its table is laid again");
                a.leaveStoryMatch();
            }

        a.storyFile_.settled();
        a.matchFile_.settled();
        std::filesystem::remove_all(dir, ec);
        a.stories_ = {};
        a.storiesPath_.clear();
        a.keepMatches_ = false;
        a.matchFile_ = moments::MatchFile();
        a.storyFile_ = moments::MatchFile();
        a.saved_.reset();
        a.savedStory_.reset();
        a.purse_ = {};
        a.pursePath_.clear();
        a.startMatch(a.choice_);
        a.enterTable();
        frames(2);
    }

    void storeScreen() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "store: " + what); };
        using card::Part;
        using input::PadButton;
        using ui::StoreTab;
        using Screen = GameApp::Screen;
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "3d-pool-e2e-store";
        std::filesystem::remove_all(dir, ec);
        GameApp& a = app_;
        CardHands hands(*this);
        const AppSettings before = a.settings_;
        const auto file = store::purseFile(dir);
        const auto kept = [&] { return store::loadPurse(file).value_or(store::Purse{}); };
        a.settings_.cues = {};
        a.settings_.card = {};
        a.settings_.cloth = 0;
        a.purse_ = {};
        a.purse_.chalk = 1000;
        a.pursePath_ = file;
        a.paused_ = false;
        a.toasts_.clear();
        a.toMainMenu();
        a.scriptedInput_ = false;
        const auto layout = [&] {
            const float w = static_cast<float>(GetScreenWidth()), h = static_cast<float>(GetScreenHeight());
            const ui::StoreChoice& c = a.storeShown_;
            return ui::storeLayout(w, h, ui::uiScale(w, h), c.tab, static_cast<int>(ui::storeStrip(c.tab, c.part).size()), 0.0f);
        };
        const int stain = cues::styleIndex("bluestain"), maple = cues::styleIndex("honey");

        // With the controller, from the home screen
        hands.feed(3);
        for (int i = 0; i < 3; ++i) hands.press(PadButton::Up); // To the chips along the top
        for (int i = 0; i < 8; ++i) hands.press(PadButton::Left);
        hands.press(PadButton::Right);
        hands.press(PadButton::A);
        ok(a.screen_ == Screen::Store && a.storeShown_ == ui::StoreChoice{}, "opens from the home screen");
        ok(ui::storeNumber(a.storeShown_) == stain, "on the first cue for Chalk");
        ok(a.scene_.drawnStyle({stain, cues::Type::Play}) == stain, "which is drawn");
        hands.press(PadButton::A);
        ok(a.menus_.storeAsks() && a.purse_.chalk == 1000, "A asks before anything is spent");
        hands.press(PadButton::Right);
        ok(a.storeShown_.item == 0, "with everything else asleep");
        hands.press(PadButton::B);
        ok(!a.menus_.storeAsks() && a.screen_ == Screen::Store && a.purse_.chalk == 1000, "B closes only the small window");
        hands.press(PadButton::A);
        hands.press(PadButton::A);
        ok(a.purse_.chalk == 800 && a.purse_.bought.has(store::find("cue:bluestain:play")->thing), "A again buys it");
        ok(kept().chalk == 800 && kept().bought.has(store::find("cue:bluestain:play")->thing), "and it is written down");
        ok(a.settings_.cues == cues::CueSet{}, "but it is not in use yet");
        hands.press(PadButton::A);
        ok(!a.menus_.storeAsks() && a.settings_.cues == cues::CueSet{stain, 0, 0, 0}, "the next press uses it");
        hands.press(PadButton::A);
        ok(a.purse_.chalk == 800 && !a.menus_.storeAsks(), "one in use has nothing more to press");
        hands.press(PadButton::Right);
        ok(ui::storeNumber(a.storeShown_) == maple, "right goes on");
        hands.press(PadButton::Y);
        hands.press(PadButton::A);
        ok(a.purse_.chalk == 200 && a.purse_.bought.has(store::find("cue:honey:snooker")->thing), "Y buys all four for less");
        hands.press(PadButton::Y);
        ok(a.settings_.cues == cues::CueSet{maple, maple, maple, maple}, "and then uses all four");
        hands.press(PadButton::Right);
        hands.press(PadButton::Down);
        ok(a.storeShown_ == ui::StoreChoice{StoreTab::Cues, 1, 2}, "down goes through the types");
        hands.press(PadButton::Y);
        ok(a.menus_.storeAsks(), "too little Chalk is told");
        hands.press(PadButton::A);
        ok(a.purse_.chalk == 200 && kept().chalk == 200, "and buys nothing");
        if (a.menus_.storeAsks()) hands.press(PadButton::B);
        ok(!a.menus_.storeAsks() && a.screen_ == Screen::Store, "and goes away");
        a.storeShown_ = *ui::storeAt(StoreTab::Cues, 0, cues::styleIndex("ember"));
        hands.press(PadButton::A);
        hands.press(PadButton::Y);
        ok(!a.menus_.storeAsks() && a.purse_.chalk == 200, "Golden Eights are not Chalk");
        a.storeShown_ = *ui::storeAt(StoreTab::Cues, 0, cues::styleIndex("crown"));
        hands.press(PadButton::A);
        ok(!a.menus_.storeAsks() && a.settings_.cues[0] == maple, "what is won is not sold");

        // The other tabs
        hands.press(PadButton::R1);
        ok(a.storeShown_ == ui::StoreChoice{StoreTab::Card, 0, 0}, "R1 goes to the next tab");
        const card::Look plain = a.settings_.card;
        hands.press(PadButton::X);
        ok(a.screen_ == Screen::Card && a.cardShown_ == ui::CardChoice{Part::Frame, card::itemIndex(Part::Frame, "walnut")} && a.settings_.card == plain, "X shows it on the card");
        hands.press(PadButton::B);
        ok(a.screen_ == Screen::Store && a.storeShown_.tab == StoreTab::Card, "and B leads back to the store");
        hands.press(PadButton::X);
        hands.press(PadButton::Right); // From the frame to the next
        hands.press(PadButton::R1);
        ok(a.screen_ == Screen::Store && ui::storeNumber(a.storeShown_) == card::itemIndex(Part::Frame, "rail"), "R1 leads there too, on what the card showed");
        hands.press(PadButton::R1);
        frames(6);
        ok(a.storeShown_.tab == StoreTab::Tables && a.clothDrawn_ == career::lookIndex("olive"), "the table wears the cloth on show");
        hands.press(PadButton::Right);
        ok(a.clothDrawn_ == career::lookIndex("sand"), "and the next one");
        a.purse_.bought.add("cloth:sand");
        hands.press(PadButton::A);
        ok(a.settings_.cloth == career::lookIndex("sand"), "an owned one is used");
        hands.press(PadButton::Right);
        hands.press(PadButton::R1);
        frames(2);
        ok(a.storeShown_.tab == StoreTab::Sets && a.clothDrawn_ == career::lookIndex("sand"), "off the tab the table has its own again");
        for (int i = 0; i < 3; ++i) hands.press(PadButton::L1);
        ok(a.storeShown_.tab == StoreTab::Cues, "L1 goes back");
        hands.press(PadButton::B);
        ok(a.screen_ == Screen::Start, "B goes home");

        // From the cues and from the card, with keys and the mouse
        a.scriptedPad_.reset();
        hands.raw.connected = false;
        frames(3);
        a.openCues();
        frames(3);
        a.cueShown_ = {cues::styleIndex("jade"), cues::Type::Break};
        frames(2);
        hands.key(ImGuiKey_Enter);
        ok(a.screen_ == Screen::Store && a.storeShown_ == *ui::storeAt(StoreTab::Cues, 1, cues::styleIndex("jade")), "the cues lead to the one they show");
        hands.key(ImGuiKey_Enter);
        ok(a.menus_.storeAsks(), "Enter asks");
        hands.click({4.0f, 4.0f, 2.0f, 2.0f});
        ok(!a.menus_.storeAsks() && a.screen_ == Screen::Store, "a click beside the window closes it");
        hands.click(layout().buy);
        ok(a.menus_.storeAsks(), "the button asks");
        const float w0 = static_cast<float>(GetScreenWidth()), h0 = static_cast<float>(GetScreenHeight()), s0 = ui::uiScale(w0, h0);
        const ui::UiRect window = ui::Menus::storeWindow(w0, h0, s0);
        const ui::UiRect yes{window.x + 60.0f * s0, window.bottom() - 80.0f * s0, 120.0f * s0, 40.0f * s0};
        { std::ofstream(dir / "file") << "x"; }
        a.pursePath_ = dir / "file" / "chalk.ini"; // In no folder: it cannot be written
        hands.click(yes);
        ok(a.purse_.chalk == 200 && !a.purse_.bought.has(store::find("cue:jade:break")->thing) && !a.toasts_.toasts().empty(), "what cannot be saved is not sold, and it is said");
        a.pursePath_ = file;
        hands.click(layout().buy);
        hands.click(yes);
        ok(a.purse_.chalk == 0 && a.purse_.bought.has(store::find("cue:jade:break")->thing), "and the window's buys it");
        hands.click(layout().buy);
        ok(a.settings_.cues[1] == cues::styleIndex("jade"), "now the button uses it");
        hands.key(ImGuiKey_Tab);
        hands.click(layout().parts[3]);
        ok(a.storeShown_ == ui::StoreChoice{StoreTab::Card, 3, 0}, "a part by mouse");
        hands.click(layout().tabs[3]);
        ok(a.storeShown_.tab == StoreTab::Sets, "a tab by mouse");
        hands.click(layout().strip[2]);
        ok(a.storeShown_.item == 2, "an item by mouse");
        hands.click(layout().home);
        ok(a.screen_ == Screen::Cues, "Back leads to the cues it came from");
        a.openStore(*ui::storeAt(StoreTab::Cues, 2, cues::styleIndex("ember")));
        frames(2);
        hands.key(ImGuiKey_T);
        ok(a.screen_ == Screen::Playing && a.trying_ == cues::Choice{cues::styleIndex("ember"), cues::Type::Jump} && a.mc_.isPractice(), "T tries a cue that is not owned");
        a.toMainMenu();
        a.openStore(*ui::storeAt(StoreTab::Tables, 0, career::lookIndex("midnight")));
        frames(2);
        hands.key(ImGuiKey_T);
        ok(a.screen_ == Screen::Playing && a.clothDrawn_ == career::lookIndex("midnight") && a.settings_.cloth == career::lookIndex("sand"), "and a cloth");
        a.settings_.cloth = career::lookIndex("sand"); // From the pause menu
        a.wearCloth();
        ok(a.clothDrawn_ == career::lookIndex("sand"), "one picked while another is tried is put on");
        a.toMainMenu();
        a.openCard();
        frames(2);
        hands.key(ImGuiKey_RightArrow);
        hands.key(ImGuiKey_S);
        ok(a.screen_ == Screen::Store && a.storeShown_ == ui::StoreChoice{StoreTab::Card, 0, 0}, "the card leads to the item it shows");
        hands.key(ImGuiKey_T);
        ok(a.screen_ == Screen::Card, "T goes back to it");
        a.goBack();
        ok(a.screen_ == Screen::Start, "and from there it is one step home");

        // Every label has room in a small window
        const int w = GetScreenWidth(), h = GetScreenHeight();
        const text::Language language = text::language();
        SetWindowSize(1024, 576);
        frames(40, 0.03);
        for (const text::Language l : {text::Language::English, text::Language::Chinese}) {
            a.newLanguage_ = l;
            frames(3);
            const float s = a.gui_.scale(), pad = 28.0f * s;
            const auto fits = [&](ImFont* font, float size, float room, const char* label) {
                ok(ui::theme::textWidth(font, size * s, label) <= room, std::string("room for \"") + label + "\" at 1024x576");
            };
            for (int t = 0; t < ui::kStoreTabs; ++t) {
                a.storeShown_ = {static_cast<StoreTab>(t), 0, 0};
                const ui::StoreLayout at = layout();
                fits(a.gui_.body(), 23.0f, at.tabs[static_cast<std::size_t>(t)].w - pad, ui::storeTabName(static_cast<StoreTab>(t)));
                fits(a.gui_.bold(), 25.0f, at.look.w - pad, t == 1 ? tr("See on my card  (T)") : tr("Try on table  (T)"));
                fits(a.gui_.bold(), 27.0f, at.buy.w - pad, tr("With the Steam version"));
                for (int p = 0; p < std::max(1, ui::storeParts(static_cast<StoreTab>(t))); ++p) {
                    if (!at.parts.empty())
                        fits(a.gui_.body(), 24.0f, at.parts[static_cast<std::size_t>(p)].w - pad, t == 0 ? cues::typeName(static_cast<cues::Type>(p)) : card::partName(static_cast<Part>(p)));
                    for (const int n : ui::storeStrip(static_cast<StoreTab>(t), p)) {
                        const ui::StoreView v = ui::storeView(a.holdings(), a.settings_, *ui::storeAt(static_cast<StoreTab>(t), p, n));
                        fits(a.gui_.display(76.0f * s), 56.0f, at.name.w, v.name.c_str()); // The largest names shrink a little
                        fits(a.gui_.bold(), 24.0f, at.buy.w - pad, v.use.c_str());
                        fits(a.gui_.body(), 17.0f, at.strip[0].w - 32.0f * s, v.how.c_str());
                    }
                }
            }
        }
        a.newLanguage_ = language;
        SetWindowSize(w, h);
        frames(40, 0.03);
        const int mine = kept().chalk;
        a.pursePath_ = file;
        a.keepNothing();
        a.setUpStorePicture();
        a.savePurse();
        ok(a.purse_.chalk != mine && kept().chalk == mine, "a sample picture leaves the player's file alone");
        std::filesystem::remove_all(dir, ec);
        a.settings_ = before;
        a.purse_ = {};
        a.pursePath_.clear();
        a.toasts_.clear();
        a.scriptedInput_ = true;
        a.startMatch(a.choice_);
        a.enterTable();
        frames(3);
    }

    void unfinishedMatch() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "unfinished match: " + what); };
        using input::PadButton;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto press = [&](PadButton b) {
            for (const bool down : {true, false}) {
                raw.set(b, down);
                std::remove_reference_t<decltype(*app_.scriptedPad_)> all{};
                all[0] = raw;
                app_.scriptedPad_ = all;
                frames(2);
            }
        };
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "3d-pool-e2e-match";
        std::filesystem::remove_all(dir, ec);
        const auto file = moments::savedMatchFile(dir);
        app_.matchFile_ = moments::MatchFile(file);
        app_.saved_.reset();
        app_.keepMatches_ = true;
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        const ui::StartChoice home = app_.choice_;
        ui::StartChoice c{};
        c.play = PlayMode::VsAI;
        c.ai = AIDifficulty::Easy;
        c.bestOf = 1;
        app_.startMatch(c);
        frames(3);
        ok(!app_.saved_, "nothing is kept before the first shot");
        const auto shoot = [&] {
            const bool there = app_.playOn([&] { return app_.humanPlacing() || app_.humanCanShoot(); }, 400000);
            app_.autoPlaceCueBall();
            ShotInput s{};
            s.aimYaw = app_.stroke_.aimYaw();
            s.cueSpeed = 3.0;
            return there && app_.mc_.executeShot(s);
        };
        ok(shoot(), "the break is played");
        frames(3);
        app_.toMainMenu(); // With the balls running
        frames(3);
        const net::Bytes left = net::pack(app_.mc_.snapshot());
        ok(app_.saved_ && app_.mc_.phase() != TurnPhase::Simulating, "leaving plays the shot out and keeps the match");
        ok(app_.matchFile_.settled(), "it is written");
        const auto read = app_.matchFile_.load();
        ok(read && net::pack(read->at.now) == left, "and the file holds the same table");

        app_.startMatch(c); // The same from the Cues screen, as when the window is closed there
        app_.enterTable();
        frames(3);
        const bool again = shoot();
        frames(3);
        app_.paused_ = true;
        app_.openCues();
        frames(2);
        const bool rolling = app_.mc_.phase() == TurnPhase::Simulating;
        app_.putMatchAway();
        ok(again && rolling && app_.saved_ && app_.mc_.phase() != TurnPhase::Simulating && net::pack(app_.saved_->at.now) == net::pack(app_.mc_.snapshot()),
           "closing the game on the Cues screen does not take a shot back");
        app_.goBack();
        app_.toMainMenu();
        app_.saved_ = read;

        app_.startMatch(c); // Killed while the balls run: the same shot goes on when it is opened again
        app_.enterTable();
        frames(3);
        const bool struck = shoot();
        frames(3);
        app_.matchFile_.settled();
        const auto killed = app_.matchFile_.load();
        const auto finish = [&] {
            app_.playOn([&] { return app_.mc_.phase() != TurnPhase::Simulating; }, 4000);
            return net::pack(app_.mc_.snapshot());
        };
        const net::Bytes should = finish();
        ok(struck && killed && killed->shot, "the shot is written down while the balls run");
        app_.toMainMenu();
        app_.saved_ = killed;
        app_.resumeSavedMatch();
        ok(app_.mc_.phase() == TurnPhase::Simulating && finish() == should, "a killed game takes no shot back");
        app_.toMainMenu();
        app_.saved_ = read;

        app_.startMatch(c); // Pressed by mistake
        app_.enterTable();
        frames(3);
        app_.toMainMenu();
        ok(app_.saved_ && net::pack(app_.saved_->at.now) == left, "a match without a shot takes nothing away");
        app_.saved_ = read; // As after starting the game again
        app_.scriptedInput_ = false;
        frames(3);
        for (int i = 0; i < 10; ++i) press(PadButton::Up);
        press(PadButton::Down);
        press(PadButton::Right); // The card has one button only
        app_.mc_.setLive(false);
        press(PadButton::A);
        ok(app_.screen_ == GameApp::Screen::Playing && app_.keeper_.started() && app_.mc_.config().playMode == PlayMode::VsAI, "A on the card goes on with it");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        app_.resumeSavedMatch();
        ok(net::pack(app_.mc_.snapshot()) == left, "with the same table and score");
        const bool over = app_.playOn([&] {
            app_.keepMatch();
            return app_.mc_.phase() == TurnPhase::MatchOver;
        }, 400000, AIDifficulty::Pro);
        ok(over && !app_.saved_ && !app_.matchFile_.load() && !std::filesystem::exists(file, ec), "once it is over it is gone, and its file");
        std::filesystem::remove_all(dir, ec);
        app_.matchFile_ = moments::MatchFile();
        app_.keepMatches_ = false;
        app_.choice_ = home;
        app_.screen_ = GameApp::Screen::Playing;
        app_.startMatch(app_.choice_);
        frames(2);
    }

    // Practice: the pause menu's Move balls with a controller, then with the keys' way out
    void movingBalls() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "moving balls: " + what); };
        using input::PadButton;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int n) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(n);
        };
        const auto press = [&](PadButton b) {
            raw.set(b, true);
            feed(2);
            raw.set(b, false);
            feed(2);
        };
        ui::StartChoice c = app_.choice_;
        c.play = PlayMode::FreePractice;
        app_.startMatch(c);
        app_.autoPlaceCueBall();
        app_.cam_.setMode(input::CameraMode::CueAim);
        app_.paused_ = false; // The last stage unplugged its controller
        app_.scriptedInput_ = false;
        feed(3);
        ok(!app_.paused_ && app_.humanCanShoot() && app_.canMoveBalls(), "practice is open");
        press(PadButton::Menu);
        ok(app_.paused_, "the pause menu");
        press(PadButton::Down); // From Resume to the two buttons under it
        press(PadButton::Right);
        press(PadButton::A);
        ok(app_.hand_.active() && !app_.paused_, "Move balls starts from there");
        ok(app_.cam_.mode() == input::CameraMode::TopDown && !app_.humanCanShoot(), "seen from above, with no shot meanwhile");
        if (!app_.hand_.active()) app_.startMovingBalls();
        const auto cue = [&] { return app_.mc_.table().cueBall().pos; };
        const Vec3 was = cue();
        press(PadButton::A);
        ok(app_.hand_.held() == kCueBallId, "A picks up the ball under the pointer");
        raw.rightX = 1.0f;
        feed(25);
        raw.rightX = 0.0f;
        feed(2);
        const Vec3 there = cue();
        ok(std::abs(there.x - was.x) > 0.05, "the stick carries it");
        press(PadButton::A);
        ok(app_.hand_.held() < 0 && (cue() - there).length() < 1e-9, "A puts it down");
        press(PadButton::A);
        raw.rightX = -1.0f;
        feed(10);
        raw.rightX = 0.0f;
        feed(2);
        ok((cue() - there).length() > 0.01, "and again");
        press(PadButton::B);
        ok(app_.hand_.active() && app_.hand_.held() < 0 && (cue() - there).length() < 1e-9, "B puts it back");
        press(PadButton::B);
        ok(!app_.hand_.active() && !app_.paused_ && app_.humanCanShoot(), "B again: ready to shoot");
        ok(app_.cam_.mode() == input::CameraMode::CueAim, "in the view from before");

        // Keep this position, spoil it, and get it back
        ok(app_.mc_.moveBallInPractice(3, {0.3, -0.2}), "a ball leaves the rack, so it is a position");
        const char* label = tr("Saved positions");
        const auto toRow = [&] {
            for (int i = 0; i < 12; ++i) {
                const ImGuiContext& g = *ImGui::GetCurrentContext();
                if (g.NavWindow != nullptr && g.NavId == g.NavWindow->GetID(label)) return true;
                press(PadButton::Down);
            }
            return false;
        };
        press(PadButton::Menu);
        ok(toRow(), "the saved positions can be reached");
        press(PadButton::A);
        ok(app_.showPositions_, "and open");
        press(PadButton::Up); // From Close to the lower row, and the upper one
        for (int i = 0; i < 6 && !app_.positions_.at(0) && !app_.positions_.at(1) && !app_.positions_.at(2); ++i) {
            press(PadButton::Up);
            press(PadButton::A);
        }
        int kept = -1;
        for (int i = 0; i < moments::PositionBook::kPlaces; ++i)
            if (app_.positions_.at(i)) kept = i;
        ok(kept >= 0, "A on an empty place keeps the balls");
        press(PadButton::B);
        ok(!app_.showPositions_ && app_.paused_, "B closes only the sheet");
        press(PadButton::B);
        const Vec3 lay = cue();
        app_.mc_.moveBallInPractice(kCueBallId, {-0.3, 0.7});
        ok((cue() - lay).length() > 0.05, "the ball is elsewhere");
        if (kept >= 0) app_.playPosition(kept);
        feed(2);
        ok((cue() - lay).length() < 1e-9, "the picture puts it back (" + std::to_string((cue() - lay).length() * 1000.0) + " mm away)");
        ok(!app_.paused_ && app_.mc_.isPractice(), "and play goes on in Practice");

        // From a match, which waits meanwhile
        app_.positions_ = {};
        app_.startMatch(app_.choice_);
        app_.autoPlaceCueBall();
        app_.keepPosition(1);
        ok(!app_.positions_.at(1), "a rack before the break is no position");
        ShotInput smash{};
        smash.cueSpeed = 8.0;
        app_.mc_.executeShot(smash);
        for (int i = 0; i < 60 * 40 && app_.mc_.phase() == TurnPhase::Simulating; ++i) app_.mc_.update(1.0 / 60.0);
        for (int i = 0; i < 60 * 60 && !moments::canKeepPosition(app_.mc_); ++i) {
            if (app_.mc_.phase() == TurnPhase::BreakDecision && app_.myTurn()) app_.mc_.applyBreakChoice(BreakChoice::Play);
            app_.mc_.update(1.0 / 60.0);
        }
        app_.keepPosition(1);
        ok(app_.positions_.at(1).has_value(), "one from the middle of a match");
        const int left = ui::ballsLeft(app_.mc_.table());
        app_.playPosition(1);
        feed(2);
        ok(app_.mc_.isPractice() && ui::ballsLeft(app_.mc_.table()) == left, "is played in practice");
        app_.positions_ = {};
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        frames(2);
        app_.startMatch(app_.choice_);
        frames(2);
    }

    void training() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "training: " + what); };
        // The aimed shot, run to rest and past the pause after it
        const auto play = [&](double speed, double tipY, double offM, bool wait = true) {
            const auto& w = app_.mc_.table().cueBall().pos;
            const Vec2 at = app_.exercise_->layout().aimAt;
            ShotInput s{};
            s.aimYaw = std::atan2(at.x + offM - w.x, -(at.z - w.z));
            s.cueSpeed = speed;
            s.tipOffsetY = tipY;
            s.elevationDeg = app_.mc_.geometry().computeMinCueElevationDeg(app_.mc_.table(), s.aimYaw);
            if (!app_.mc_.executeShot(s)) return false;
            frames(2);
            for (int i = 0; i < 60 * 40 && app_.mc_.phase() == TurnPhase::Simulating; ++i) {
                app_.mc_.update(1.0 / 60.0);
                if (i % 60 == 0) frames(1);
            }
            frames(1);
            if (!app_.exercise_->waiting() || app_.humanCanShoot()) return false;
            if (wait) frames(12, 0.25);
            return true;
        };
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.openTraining();
        frames(3);
        ok(app_.screen_ == GameApp::Screen::Training && app_.settings_.trainingOffered, "the list opens, and the home screen's card is answered");
        app_.startExercise(0);
        app_.enterTable();
        frames(3);
        ok(app_.humanCanShoot() && app_.mc_.phase() == TurnPhase::Aiming, "a lesson starts at the table");
        ok(play(1.5, 0.0, 0.6) && !app_.trainingResult_ && app_.humanCanShoot(), "a miss puts the balls back");
        ok(play(1.8, 0.0, 0.0) && app_.trainingResult_ && app_.trained_.lessonsDone() == 1, "a good shot finishes the lesson");
        ok(app_.overlayOpen(), "the result is on the screen");
        app_.startExercise(ui::nextExercise(0));
        frames(3);
        ok(app_.inLesson() && !app_.trainingResult_ && app_.humanCanShoot(), "on to the next lesson");
        app_.skipLesson();
        frames(2);
        ok(app_.exercise_->session().id() == 2, "a lesson can be skipped");
        app_.trained_ = {};
        app_.startExercise(0);
        frames(3);
        ok(play(1.8, 0.0, 0.0, false) && !app_.trainingResult_, "a good shot, with the result still to come");
        app_.skipLesson();
        frames(2);
        ok(app_.exercise_->session().id() == 1 && app_.trained_.lessonsDone() == 1, "moving on at once keeps the lesson done");
        app_.mc_.concedeFrame();
        ok(app_.mc_.phase() == TurnPhase::MatchOver && app_.canRestart(), "an exercise can be tried again even with its rack over");
        app_.startExercise(training::kLessons);
        frames(3);
        for (int i = 0; i < training::kTries; ++i) ok(play(1.8, -0.1, i == 1 ? 0.5 : 0.0), "drill try " + std::to_string(i + 1));
        ok(app_.trainingResult_ && app_.trainingResult_->score == 4 && app_.trainingResult_->news, "the drill counts four of five");
        ok(app_.trained_.stars() == 2, "and is worth two stars");

        // The same way round with a controller alone
        using input::PadButton;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int n) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(n);
        };
        const auto press = [&](PadButton b) {
            raw.set(b, true);
            feed(2);
            raw.set(b, false);
            feed(2);
        };
        app_.scriptedInput_ = false;
        app_.screen_ = GameApp::Screen::Start;
        app_.choice_ = ui::StartChoice{};
        app_.settings_.trainingOffered = false;
        feed(3);
        for (int i = 0; i < 10; ++i) press(PadButton::Up); // Up to the chips from wherever it was
        press(PadButton::Down);
        press(PadButton::A);
        ok(app_.inLesson() && app_.exercise_->session().id() == 0 && app_.settings_.trainingOffered, "A on the new player's card starts lesson 1");
        press(PadButton::View);
        ok(app_.inLesson() && app_.exercise_->session().id() == 1, "the View button skips a lesson");
        app_.openTraining();
        feed(3);
        press(PadButton::Up);
        press(PadButton::Right);
        press(PadButton::A);
        ok(app_.exercise_ && app_.exercise_->session().id() == training::kLessons, "the list is walked and started");
        app_.startExercise(0);
        feed(3);
        ok(play(1.8, 0.0, 0.0) && app_.trainingResult_, "a lesson done again");
        press(PadButton::A);
        ok(app_.inLesson() && app_.exercise_->session().id() == 1 && !app_.trainingResult_, "A goes on to the next lesson");
        app_.openTraining();
        feed(3);
        press(PadButton::B);
        ok(app_.screen_ == GameApp::Screen::Start, "B goes back home");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        frames(2);
        app_.startMatch(app_.choice_);
        frames(3);
        ok(!app_.exercise_ && !app_.trainingResult_ && app_.mc_.phase() != TurnPhase::Aiming, "a match afterwards is a match");
    }

    // A room, a match and its end against a friend in this process, over a real line and through the
    // same screens a player uses
    void online() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "online: " + what); };
        using input::PadButton;
        using Stage = net::FriendMatch::Stage;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int n) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(n);
        };
        const auto press = [&](PadButton b) {
            raw.set(b, true);
            feed(2);
            raw.set(b, false);
            feed(2);
        };
        const auto wait = [&](const auto& done, double seconds, double dt = 1.0 / 60.0) { // The line takes real time
            for (const double end = GetTime() + seconds; !done() && GetTime() < end;) frames(1, dt);
            return done();
        };
        const auto write = [&](const char* str) {
            ImGui::GetIO().AddInputCharactersUTF8(str);
            frames(2);
        };
        const std::string nameBefore = app_.settings_.onlineName;
        app_.scriptedInput_ = false;
        app_.screen_ = GameApp::Screen::Start;
        app_.choice_ = ui::StartChoice{};
        app_.openOnline();
        frames(3);
        write("k4-0i2");
        ok(app_.onlineChoice_.code == "K42", "a code is typed without choosing the boxes first");
        app_.onlineChoice_.code.clear();
        feed(3);
        for (int i = 0; i < 4; ++i) press(PadButton::Up);
        press(PadButton::A);
        ok(app_.screen_ == GameApp::Screen::Room && app_.online_, "A makes a room");
        ok(wait([&] { return !app_.hostLine_->code().empty(); }, 5.0), "the room has a code");
        checkViewport("room");
        app_.bot_ = std::make_unique<FriendBot>(std::make_unique<net::GuestLine>(app_.hostLine_->code(), std::nullopt), "Kai");
        ok(wait([&] { return app_.online_->stage() == Stage::Room; }, 8.0) && app_.friendName() == "Kai", "the friend comes in with the code");
        press(PadButton::A);
        ok(wait([&] { return app_.screen_ == GameApp::Screen::Playing; }, 5.0) && app_.online_->stage() == Stage::Playing, "both ready: the match starts");
        frames(3);
        ok(app_.entranceOn() && app_.friendCard(app_.mc_.config().ruleset).look[0] == card::itemIndex(card::Part::Frame, "porcelain"), "with both players' cards");
        ok(app_.mc_.shotClockRemaining() == app_.mc_.config().shotClockSeconds, "and no clock running");
        press(PadButton::A);
        ok(!app_.entranceOn() && !app_.paused_, "which a button ends");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        frames(3);
        ok(app_.paused_, "a controller that goes away opens the menu");
        app_.paused_ = false;

        constexpr double kFast = 1.0 / 20.0; // Three steps of the match for one picture
        AIPlayer me;
        me.configure(AIDifficulty::Medium, 3);
        GameApp& a = app_;
        int mine = 0, theirs = 0;
        bool cueSeen = false, moved = false, friendsCue = false;
        TurnPhase before = a.mc_.phase();
        const auto watch = [&] {
            const TurnPhase now = a.mc_.phase();
            if (now == TurnPhase::Simulating && before != now) ++(a.mc_.activePlayer() == a.online_->seat() ? mine : theirs);
            before = now;
            if (!a.theirTurn()) return;
            cueSeen = cueSeen || (a.theirCue().cueOut && a.buildHud().opponentTurn && !a.humanCanShoot());
            if (a.theirCue().cueOut) {
                const cues::Choice c = a.cueInHand(true);
                friendsCue = c.style == a.bot_->line().cues()[static_cast<std::size_t>(c.type)] && a.scene_.drawnStyle(c) == c.style && c.style != 0;
            }
        };
        const auto play = [&] {
            const auto& r = a.mc_.rulesState();
            if (!a.myTurn()) return;
            if (isPlacement(r.phase)) a.act(MatchAction::place(me.planCuePlacement(a.mc_.ruleset(), r, a.mc_.table())));
            else if (r.phase == TurnPhase::BreakDecision) a.act(MatchAction::of(MatchAction::Kind::Break, static_cast<int>(me.chooseBreakChoice(a.mc_.ruleset(), r, a.mc_.table()))));
            else if (r.phase == TurnPhase::Aiming) {
                const auto plan = me.plan(a.mc_.ruleset(), a.mc_.physics(), r, a.mc_.table());
                a.act(MatchAction::play(plan.shot, plan.calledPocket));
            }
        };
        for (const double end = GetTime() + 60.0; GetTime() < end && !((mine > 0 && theirs > 0) || isFrameEndPhase(a.mc_.phase()));) {
            play();
            frames(1, kFast);
            watch();
            if (a.theirTurn() && before == TurnPhase::Simulating && !moved) { // Their balls roll on under a menu
                const Vec3 was = a.mc_.table().cueBall().pos;
                a.paused_ = true;
                frames(6);
                moved = moved || (a.mc_.table().cueBall().pos - was).length() > 1e-6;
                a.paused_ = false;
            }
        }
        ok(mine > 0 && theirs > 0, "both take shots");
        ok(friendsCue && a.theirCues() == a.bot_->line().cues(), "the friend's own cue is seen");
        ok(cues::CueSet(a.bot_->line().friendCues()) == a.myCues(), "and they see the player's");
        ok(cueSeen, "the friend's cue is seen, and the player can not shoot then");
        ok(moved, "a menu does not stop the friend");
        a.paused_ = true;
        a.openCues();
        frames(2);
        ok(a.screen_ == GameApp::Screen::Cues && !a.cuesMatchLine().empty(), "the Cues screen says how the match stands");
        a.goBack();
        a.paused_ = false;
        ok(wait([&] { return a.mc_.phase() != TurnPhase::Simulating && a.bot_->match().phase() != TurnPhase::Simulating &&
                             net::pack(a.mc_.snapshot()) == net::pack(a.bot_->match().snapshot()); }, 30.0, kFast), "both tables are the same");
        ok(a.online_->corrections() == 0, "without a correction");

        a.paused_ = true;
        a.openCues();
        a.bot_.reset(); // As if their PC was switched off
        ok(wait([&] { return a.online_->lost(); }, 15.0), "a friend who is gone is noticed");
        frames(2);
        ok(a.screen_ == GameApp::Screen::Playing && !a.paused_, "also on the Cues screen, which makes way for the table");
        a.screen_ = GameApp::Screen::Playing;
        a.paused_ = false;
        frames(2);
        ok(a.onlinePanelOpen() && !a.myTurn(), "the match waits");
        a.scriptedInput_ = false;
        feed(3);
        press(PadButton::Left); // The first press after a mouse only shows the marker
        press(PadButton::A);
        ok(!a.onlinePanelOpen() && a.online_, "A keeps waiting");
        a.askLeave_ = true;
        feed(3);
        press(PadButton::B);
        ok(!a.askLeave_ && !a.paused_ && a.online_, "B stays in the match");
        a.askLeave_ = true;
        feed(3);
        press(PadButton::Right);
        press(PadButton::A);
        ok(!a.online_ && a.screen_ == GameApp::Screen::Start, "and leaving goes home");

        // The other way round: into a friend's room
        auto line = std::make_unique<net::HostLine>(std::nullopt);
        net::HostLine* door = line.get();
        auto host = net::FriendMatch::host(std::move(line), "Mia", ui::matchConfig(app_.choice_, 4));
        MatchController there;
        const auto both = [&](const auto& done, double seconds) {
            return wait([&] { host->update(1.0 / 60.0, there); return done(); }, seconds);
        };
        ok(both([&] { return !door->code().empty(); }, 5.0), "a friend has a room");
        app_.openOnline();
        feed(2);
        app_.scriptedPad_.reset();
        frames(2);
        write(door->code().c_str());
        feed(3);
        for (int i = 0; i < 4; ++i) press(PadButton::Up);
        press(PadButton::Down);
        press(PadButton::A);
        ok(both([&] { return app_.online_ && app_.online_->stage() == Stage::Room; }, 8.0) && app_.friendName() == "Mia", "their code leads there");
        host->leave();
        ok(wait([&] { return !app_.online_ && app_.screen_ == GameApp::Screen::Online; }, 5.0), "their leaving closes it");
        press(PadButton::B);
        ok(app_.screen_ == GameApp::Screen::Start, "B goes back home from there");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        app_.settings_.onlineName = nameBefore;
        frames(2);
        app_.startMatch(app_.choice_);
        frames(3);
    }

    // Flushed at once, so a run that is cut off says how far it got
    void frames(int n, double dt = 1.0 / 60.0) {
        for (int i = 0; i < n && !WindowShouldClose(); ++i) step(dt);
    }
    void step(double dt) {
        const double t0 = GetTime();
        app_.frame(dt, true);
        app_.frameMs_.push_back((GetTime() - t0) * 1000.0);
    }

    void checkViewport(const std::string& when) {
        const int rw = GetRenderWidth(), rh = GetRenderHeight();
        const ImVec2 d = ImGui::GetIO().DisplaySize;
        check(viewport_, rw > 0 && rh > 0, when + ": non-empty framebuffer");
        check(viewport_, app_.lastViewportW_ == rw && app_.lastViewportH_ == rh, when + ": render targets synced");
        check(viewport_, std::lround(d.x) == GetScreenWidth() && std::lround(d.y) == GetScreenHeight(),
              when + ": ImGui display size synced");
    }

    static int ballsOnTable(const TableState& t) {
        int n = 0;
        for (const auto& b : t.balls)
            if (isOnTable(b)) ++n;
        return n;
    }

    void modes() {
        struct M {
            GameRulesetType type;
            int balls;
        };
        const M list[] = {{GameRulesetType::Heyball, 16}, {GameRulesetType::NineBall, 10}, {GameRulesetType::Snooker, 22}, {GameRulesetType::ChineseNineBall, 10}};
        for (const auto& m : list) {
            ui::StartChoice c{};
            c.chineseNine = m.type == GameRulesetType::ChineseNineBall;
            c.mode = c.chineseNine ? GameRulesetType::NineBall : m.type;
            app_.startMatch(c);
            frames(12);
            check(mode_, app_.sceneReady_, std::string(rulesetDisplayName(m.type)) + ": renderer rebuilt");
            check(mode_, app_.mc_.ruleset().type() == m.type, std::string(rulesetDisplayName(m.type)) + ": ruleset active");
            check(mode_, ballsOnTable(app_.mc_.table()) == m.balls,
                  std::string(rulesetDisplayName(m.type)) + ": rack has " + std::to_string(m.balls) + " balls");
        }
        ui::StartChoice c{};
        c.mode = GameRulesetType::Snooker;
        c.table = TableSizeOption::WPBSA_12ft;
        app_.startMatch(c);
        frames(8);
        check(mode_, app_.mc_.geometry().spec().outerLength > 3.0, "Snooker: full-size 12-ft table option");
        check(mode_, app_.scene_.shaderCompiles() == 1, "changing mode or table keeps the compiled shader (no freeze)");
    }

    // The second player's foul with a controller: Y is the camera, and must not answer the question too
    void foulQuestion() {
        ui::StartChoice c{};
        c.mode = GameRulesetType::Snooker;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        app_.startMatch(c);
        ShotInput s{};
        s.aimYaw = 3.0; // Away from the reds: a miss
        s.cueSpeed = 0.6;
        const bool played = app_.playOn([&] { return app_.humanPlacing() || app_.humanCanShoot(); }, 40000);
        app_.autoPlaceCueBall();
        check(mode_, played && app_.mc_.executeShot(s) && app_.playOn([&] { return app_.mc_.phase() == TurnPhase::FoulDecision; }, 400000), "foul question: it is asked");
        app_.scriptedInput_ = false;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto press = [&](input::PadButton b) {
            for (const bool down : {true, false}) {
                raw.set(b, down);
                input::PadRaws all{};
                all[0] = raw;
                app_.scriptedPad_ = all;
                frames(3);
            }
        };
        press(input::PadButton::Down);
        const auto view = app_.cam_.mode();
        press(input::PadButton::Y);
        press(input::PadButton::X);
        check(mode_, app_.mc_.phase() == TurnPhase::FoulDecision && app_.cam_.mode() != view, "foul question: Y changes the camera and answers nothing");
        press(input::PadButton::A);
        check(mode_, app_.mc_.phase() != TurnPhase::FoulDecision, "foul question: A answers it");
        app_.scriptedPad_.reset();
        frames(2);
        app_.paused_ = false; // Unplugging it pauses the game
        app_.cam_.setMode(input::CameraMode::CueAim);
    }

    // A break that falls short: the panel opens, and choosing goes on with the match
    void weakBreak() {
        ui::StartChoice c{};
        c.mode = GameRulesetType::NineBall;
        c.chineseNine = true;
        app_.startMatch(c);
        app_.autoPlaceCueBall();
        app_.aimAtRack();
        ShotInput soft{};
        soft.aimYaw = app_.stroke_.aimYaw();
        soft.cueSpeed = 1.2;
        check(mode_, app_.mc_.executeShot(soft), "Chinese 9-Ball: break played");
        for (int i = 0; i < 60 * 40 && app_.mc_.phase() == TurnPhase::Simulating; ++i) app_.mc_.update(1.0 / 60.0);
        frames(3);
        check(mode_, app_.mc_.phase() == TurnPhase::BreakDecision && app_.overlayOpen(), "Chinese 9-Ball: a short break asks the opponent");
        check(mode_, app_.cameraContext().question && app_.cameraContext().insets.left > 0.25, "a question is asked beside the table, not over it");
        app_.mc_.applyBreakChoice(BreakChoice::MakeBreakerRebreak);
        frames(3);
        check(mode_, app_.mc_.phase() == TurnPhase::BallInHandBehindHeadString && app_.mc_.activePlayer() == 0,
              "Chinese 9-Ball: the breaker breaks again");
        app_.mc_.concedeFrame();
        frames(3);
        check(mode_, app_.mc_.phase() == TurnPhase::FrameOver && app_.mc_.playerPoints(1) >= 7, "Chinese 9-Ball: rack scored in points");
    }

    // The language changes in the middle of a match, and the fonts can draw all of it
    void languages() {
        app_.startMatch(ui::StartChoice{});
        app_.autoPlaceCueBall();
        frames(3);
        const text::Language before = text::language();
        const std::string english = app_.buildHud().banner;
        for (const text::Language l : {text::Language::Chinese, text::Language::English, text::Language::Chinese}) {
            app_.toast(tr("Locked")); // Any message
            app_.newLanguage_ = l;
            frames(2);
            const bool zh = l == text::Language::Chinese;
            const std::string name = zh ? "Chinese" : "English";
            const ui::HudModel m = app_.buildHud();
            check(mode_, text::language() == l && (m.banner == english) == !zh && !m.banner.empty(), name + ": the match is reworded");
            check(mode_, m.players[0].name == tr("Player 1"), name + ": players are renamed");
            check(mode_, app_.toasts_.toasts().empty(), name + ": no message left in the other language");
            const auto draws = [](ImFont* font, const char* str) {
                for (int i = 0, bytes = 0; str[i] != '\0'; i += bytes) {
                    const int c = GetCodepointNext(str + i, &bytes);
                    if (font->FindGlyphNoFallback(static_cast<ImWchar>(c)) == nullptr) return false;
                }
                return true;
            };
            bool labels = true, titles = true;
            for (std::size_t i = 0; i < text::kStringCount; ++i)
                labels = labels && draws(app_.gui_.body(), text::textOf(i, l)) && draws(app_.gui_.bold(), text::textOf(i, l));
            const float big = 124.0f * app_.gui_.scale(), title = 64.0f * app_.gui_.scale();
            for (const text::Key k : text::kBigTitles) titles = titles && draws(app_.gui_.display(big), tr(k)) && draws(app_.gui_.display(title), tr(k));
            for (const text::Key k : text::kTitles) titles = titles && draws(app_.gui_.display(title), tr(k));
            for (const auto& r : career::rivals()) titles = titles && draws(app_.gui_.display(title), tr(r.name));
            for (const text::Key k : ::snooker::story::titles()) titles = titles && draws(app_.gui_.display(title), tr(k));
            check(mode_, labels, name + ": every label can be drawn");
            float least = 1.0f;
            const auto fit = [&](const std::vector<story::Line>& lines) {
                for (const story::Line& line : lines) least = std::min(least, ui::StoryScreens::wordsFit(app_.gui_, tr(line.says)));
            };
            for (const story::Story& s : story::stories()) {
                for (const story::Chapter& c : s.chapters) {
                    fit(c.scene);
                    for (const story::Option& o : c.options) fit(o.before), fit(o.after);
                }
                for (const story::Ending& e : s.endings) fit(e.scene);
            }
            check(mode_, least > 0.99f, name + ": everything said in the stories fits its box in full size, " + std::to_string(least));
            check(mode_, titles, name + ": every title can be drawn");
            check(mode_, draws(app_.gui_.body(), text::kChineseName), name + ": the language button can be drawn");
            bool symbols = true;
            for (int s = 0; s < ui::kPadStyles; ++s)
                for (int k = 0; k < ui::kPadSymbols; ++k)
                    for (ImFont* f : {app_.gui_.body(), app_.gui_.bold()}) // What the buttons are written in
                        symbols = symbols && draws(f, ui::padText(static_cast<ui::PadSymbol>(k), static_cast<input::PadStyle>(s)).c_str());
            check(mode_, symbols, name + ": every controller button can be drawn");
        }
        app_.newLanguage_ = before;
        frames(2);
    }

    // Every quality step takes effect at once, without a restart
    void qualities() {
        const GraphicsQuality before = app_.settings_.quality;
        renderer::takeGlError(); // Whatever came before
        for (const GraphicsQuality q : {GraphicsQuality::Low, GraphicsQuality::High, GraphicsQuality::Low, before}) {
            app_.settings_.quality = q;
            app_.applyQuality();
            frames(3);
            const QualityPreset p = presetFor(q);
            const auto& t = app_.scene_.target();
            const std::string name = qualityName(q);
            check(mode_, app_.sceneReady_, name + ": renderer ready");
            check(mode_, app_.scene_.cuesReady(), name + ": every cue in use has its picture");
            check(mode_, app_.scene_.cueBytes() <= (q == GraphicsQuality::Low ? 13u : 50u) * 1024u * 1024u, name + ": graphics memory of the cues");
            check(mode_, app_.scene_.drawnStyle({cues::styleIndex("crown"), cues::Type::Jump}) == 0, name + ": a cue never asked for is drawn as the house cue");
            for (int type = 0; type < cues::kTypes; ++type) { // Each one in hand while the quality changes
                app_.trying_ = cues::Choice{cues::styleIndex("jade"), static_cast<cues::Type>(type)};
                frames(1);
                app_.applyQuality();
                frames(1);
                check(mode_, app_.cueInHand(false) == *app_.trying_ && app_.scene_.cuesReady() && app_.scene_.drawnStyle(*app_.trying_) == app_.trying_->style,
                      name + ": cue type " + std::to_string(type) + " in hand");
            }
            app_.trying_.reset();
            frames(1);
            check(mode_, renderer::takeGlError() == 0, name + ": no graphics error");
            if (app_.scene_.hdrActive()) continue; // Ultra draws into its own HDR target
            const SceneSize want = sceneSize(p, GetRenderWidth(), GetRenderHeight());
            check(mode_, t.ready() && t.width() == want.width && t.height() == want.height, name + ": 3D scene size");
            check(mode_, (t.samples() > 0) == (p.samples > 0), name + ": edge smoothing");
        }
        check(mode_, app_.scene_.shaderCompiles() == 1, "changing quality keeps the compiled shader");
    }

    static bool finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

    void cameras() {
        ui::StartChoice c{};
        app_.startMatch(c);
        app_.autoPlaceCueBall();
        app_.aimAtRack();
        app_.showcase_.clear();
        const input::RoomBounds room{};
        Vec3 lastFinal{1e9, 1e9, 1e9};
        for (int m = 0; m < 4; ++m) {
            const auto mode = static_cast<input::CameraMode>(m);
            app_.cam_.setMode(mode);
            double maxJump = 0.0;
            bool ok = true;
            Vec3 prev = app_.cam_.pose().position;
            for (int i = 0; i < 45; ++i) {
                step(1.0 / 60.0);
                const Vec3 p = app_.cam_.pose().position;
                ok = ok && finite(p) && std::abs(p.x) <= room.halfX && std::abs(p.z) <= room.halfZ &&
                     p.y >= room.floorY && p.y <= room.ceilingY;
                maxJump = std::max(maxJump, (p - prev).length());
                prev = p;
            }
            const std::string name = input::cameraModeName(mode);
            check(camera_, app_.cam_.mode() == mode, name + ": mode active");
            check(camera_, ok, name + ": pose finite and inside the room");
            check(camera_, maxJump < 0.6, name + ": smooth damped transition");
            check(camera_, (prev - lastFinal).length() > 0.05, name + ": distinct framing");
            lastFinal = prev;
        }
        // Damped orbit sweep
        app_.cam_.setMode(input::CameraMode::FreeOrbit);
        for (int i = 0; i < 150 && app_.cam_.transitioning(); ++i) step(1.0 / 60.0);
        check(camera_, !app_.cam_.transitioning(), "Free Orbit: mode transition settles");
        double last = app_.cam_.yaw(), total = 0.0, maxStep = 0.0;
        bool monotonic = true;
        for (int i = 0; i < 60; ++i) {
            app_.camInput_.dragDx = 10.0;
            step(1.0 / 60.0);
            const double d = input::CameraRig::angleDelta(last, app_.cam_.yaw());
            monotonic = monotonic && d >= -1e-9;
            maxStep = std::max(maxStep, std::abs(d));
            total += d;
            last = app_.cam_.yaw();
        }
        check(camera_, monotonic, "Free Orbit: sweep is monotonic");
        check(camera_, total > 1.0, "Free Orbit: sweep progresses");
        check(camera_, maxStep < 0.3, "Free Orbit: sweep is damped");
        app_.cam_.setMode(input::CameraMode::CueAim);
        frames(10);
    }

    void shot() {
        ui::StartChoice c{};
        c.mode = GameRulesetType::Heyball;
        c.play = PlayMode::Local2Player;
        app_.startMatch(c);
        frames(4);
        check(shot_, app_.mc_.phase() == TurnPhase::BallInHandBehindHeadString, "break starts with ball in hand (kitchen)");
        app_.autoPlaceCueBall();
        check(shot_, app_.mc_.phase() == TurnPhase::Aiming, "cue ball placed");
        app_.aimAtRack();
        frames(6);
        const TableState before = app_.mc_.table();
        const int shooter = app_.mc_.activePlayer();

        // Drive the real stroke controller: press, draw back, release.
        app_.scriptedInput_ = true;
        std::optional<ShotInput> fired;
        auto feed = [&](const input::StrokeInput& in) {
            const auto r = app_.stroke_.update(in, app_.settings_, app_.mc_.table(), app_.mc_.geometry(),
                                               app_.humanCanShoot(), 1.0 / 60.0);
            if (r.shot) fired = r.shot;
            step(1.0 / 60.0);
        };
        input::StrokeInput press{};
        press.lmbPressed = press.lmbDown = true;
        feed(press);
        check(shot_, app_.stroke_.strokeArmed(), "stroke armed by LMB");
        input::StrokeInput draw{};
        draw.lmbDown = true;
        draw.mouseDy = 30.0;
        for (int i = 0; i < 12; ++i) feed(draw);
        check(shot_, app_.stroke_.powerPreview() > 0.5, "pull-back builds power");
        input::StrokeInput release{};
        release.lmbReleased = true;
        feed(release);
        check(shot_, fired.has_value(), "release fires the shot");
        if (!fired) return;
        check(shot_, app_.mc_.executeShot(*fired), "match accepts the shot");
        app_.eventsSeen_ = 0;
        int n = 0;
        while (app_.mc_.phase() == TurnPhase::Simulating && n < 1200) {
            step(1.0 / 20.0); // Coarse frame time: the fixed 1/240 s physics still runs every step
            ++n;
        }
        const TableState& after = app_.mc_.table();
        int moved = 0;
        for (std::size_t i = 0; i < after.balls.size(); ++i) {
            if (!before.balls[i].inTable) continue;
            if ((after.balls[i].pos - before.balls[i].pos).length() > 0.01 || after.balls[i].pocketed) ++moved;
        }
        check(shot_, app_.mc_.phase() != TurnPhase::Simulating, "shot comes to rest");
        check(shot_, moved >= 3, "break displaces the rack (" + std::to_string(moved) + " balls moved)");
        bool clack = false;
        for (const auto& e : app_.mc_.lastTelemetry().events) clack = clack || e.type == ImpactType::BallBall;
        check(shot_, clack, "ball-ball impacts recorded for audio");
        const TurnPhase ph = app_.mc_.phase();
        const bool nextTurn = ph == TurnPhase::Aiming || ph == TurnPhase::BallInHandAnywhere ||
                              ph == TurnPhase::BallInHandBehindHeadString || ph == TurnPhase::FrameOver;
        check(shot_, nextTurn && !app_.mc_.rulesState().isBreakShot, "turn transition after the break");
        std::printf("[e2e] break: %d balls moved, player %d -> %d, %llu fixed steps\n", moved, shooter,
                    app_.mc_.activePlayer(), static_cast<unsigned long long>(app_.mc_.fixedStepsTotal()));
        // Instant replay
        check(shot_, app_.mc_.replay().hasRecording(), "replay recorded");
        app_.mc_.replay().startPlayback(1.0);
        frames(20);
        check(shot_, app_.mc_.replay().playbackTime() > 0.1, "replay plays back");
        app_.mc_.replay().stopPlayback();
        app_.scriptedInput_ = false;
        frames(4);
    }

    // A match from the home screen on, played with a controller alone. The buttons go through the
    // same path as a real one's.
    void controller() {
        using input::PadButton;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::PlayStation;
        const auto feed = [&](int n = 1) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(n);
        };
        const auto press = [&](PadButton b) {
            raw.set(b, true);
            feed(2);
            raw.set(b, false);
            feed(2);
        };
        const auto pad = [&](bool ok, const char* what) { check(mode_, ok, std::string("controller: ") + what); };

        app_.scriptedInput_ = false;
        app_.screen_ = GameApp::Screen::Start;
        app_.choice_ = ui::StartChoice{};
        feed(2);
        pad(!app_.gui_.pad(), "plugged in but untouched leaves the keyboard hints");
        press(PadButton::Down); // Touching it puts the marker on the games, then the first option
        pad(app_.gui_.pad() == ui::Pad(input::PadStyle::PlayStation), "touched, its own symbols show");
        press(PadButton::Right);
        pad(app_.choice_.play != PlayMode::Local2Player, "home: an option changes");
        press(PadButton::Left);
        press(PadButton::Up);
        press(PadButton::Up);
        press(PadButton::A);
        pad(app_.showControls_, "home: the Controls chip opens the sheet");
        press(PadButton::Down); // Must not move the home screen underneath
        press(PadButton::B);
        pad(!app_.showControls_, "B closes the Controls sheet");
        press(PadButton::Down);
        press(PadButton::A);
        pad(app_.screen_ == GameApp::Screen::Playing && app_.humanPlacing(), "home: A starts the match");
        frames(4);

        const double x0 = app_.mc_.table().cueBall().pos.x;
        raw.rightX = 1.0f;
        feed(20);
        raw.rightX = 0.0f;
        feed(1);
        pad(app_.mc_.table().cueBall().pos.x > x0 + 0.05, "the right stick moves the ball in hand");
        press(PadButton::A);
        pad(app_.mc_.phase() == TurnPhase::Aiming, "A puts the cue ball down");

        const double yaw = app_.stroke_.aimYaw();
        raw.rightX = 0.7f;
        feed(10);
        raw.rightX = 0.0f;
        feed(1);
        pad(std::abs(app_.stroke_.aimYaw() - yaw) > 0.01, "the right stick aims");
        raw.set(PadButton::R1, true);
        raw.rightY = 1.0f;
        feed(10);
        raw.set(PadButton::R1, false);
        raw.rightY = 0.0f;
        feed(1);
        pad(app_.stroke_.tipOffsetY() < -0.05, "R1 and the right stick set the spin");
        const input::CameraMode mode = app_.cam_.mode();
        press(PadButton::Y);
        pad(app_.cam_.mode() != mode, "Y changes the view");
        app_.cam_.setMode(mode);

        const auto squeeze = [&](float to) {
            for (int i = 1; i <= 8; ++i) {
                raw.l2 = to * static_cast<float>(i) / 8.0f;
                feed();
            }
        };
        squeeze(0.8f);
        pad(app_.stroke_.strokeArmed() && app_.stroke_.powerPreview() > 0.2, "L2 pulls the cue back");
        press(PadButton::B);
        pad(!app_.stroke_.strokeArmed() && app_.mc_.phase() == TurnPhase::Aiming, "B cancels the shot");
        raw.l2 = 0.0f;
        feed(2);

        press(PadButton::Menu);
        pad(app_.paused_, "Menu pauses");
        std::vector<ImGuiID> seen;
        const float speed = app_.settings_.padAimSpeed;
        bool shaken = false;
        for (int i = 0; i < 40; ++i) {
            press(PadButton::Down);
            const ImGuiContext& g = *ImGui::GetCurrentContext();
            const ImGuiID id = g.NavId;
            if (g.NavWindow != nullptr && id == g.NavWindow->GetID(tr("Controller aim speed")) && app_.settings_.padAimSpeed == speed) {
                press(PadButton::A);
                for (int k = 0; k < 4; ++k) press(PadButton::Right);
                press(PadButton::B);
                pad(app_.settings_.padAimSpeed > speed && app_.paused_, "a slider moves, and B only lets go of it");
            }
            if (g.NavWindow != nullptr && id == g.NavWindow->GetID(tr("Controller vibration")) && !shaken) {
                shaken = true;
                press(PadButton::A);
                pad(!app_.settings_.vibration && !app_.motorsNow_.on(), "vibration can be switched off");
                press(PadButton::A);
                pad(app_.settings_.vibration && app_.motorsNow_.on(), "switching it on gives a sample");
            }
            if (id != 0 && std::find(seen.begin(), seen.end(), id) == seen.end()) seen.push_back(id);
        }
        pad(app_.settings_.padAimSpeed != speed, "the settings sliders can be reached");
        app_.settings_.padAimSpeed = speed;
        pad(shaken, "the vibration switch can be reached");
        pad(seen.size() >= 20, "every row of the pause menu can be reached");
        press(PadButton::B);
        pad(!app_.paused_, "B resumes");
        press(PadButton::Menu);
        press(PadButton::A);
        pad(!app_.paused_, "A on Resume resumes");

        squeeze(0.9f);
        raw.r2 = 0.5f;
        feed(1);
        raw.r2 = 1.0f;
        feed(1);
        pad(app_.mc_.phase() == TurnPhase::Simulating, "R2 plays the shot");
        pad(app_.motorsNow_.on(), "the controller feels the hit");
        raw.set(PadButton::A, true); // Held while the balls run, so it must not answer anything
        const double before = app_.mc_.shotElapsedSeconds();
        feed(6);
        pad(app_.faster_.on() && app_.mc_.shotElapsedSeconds() - before > 0.25, "A held while the balls roll hurries them");
        for (int i = 0; i < 60 * 40 && app_.mc_.phase() == TurnPhase::Simulating; ++i) app_.mc_.update(1.0 / 60.0);
        feed(4);
        pad(app_.mc_.phase() != TurnPhase::Simulating && !app_.stroke_.strokeArmed(), "L2 still held does not start the next shot");
        app_.mc_.concedeFrame();
        feed(4);
        pad(app_.mc_.phase() == TurnPhase::FrameOver, "a held A does not skip the result");
        raw = input::PadRaw{};
        raw.connected = true;
        raw.style = input::PadStyle::PlayStation;
        feed(2);
        press(PadButton::A);
        pad(app_.mc_.phase() != TurnPhase::FrameOver, "A goes on to the next frame");

        raw.connected = false;
        feed(2);
        pad(app_.paused_ && !app_.gui_.pad(), "unplugging it pauses and brings the keyboard hints back");
        app_.paused_ = false;
        app_.scriptedPad_.reset();
        frames(2);
    }

    void fullscreen() {
        const int w0 = GetScreenWidth(), h0 = GetScreenHeight();
        app_.hudFullscreenRequest_ = true;
        frames(14);
        check(full_, app_.window_.display() == DisplayMode::BorderlessFullscreen && IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE),
              "borderless fullscreen on");
        checkViewport("fullscreen");
        app_.hudFullscreenRequest_ = true;
        frames(14);
        check(full_, app_.window_.display() == DisplayMode::Windowed && !IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE),
              "back to windowed");
        frames(6);
        check(full_, std::abs(GetScreenWidth() - w0) <= 2 && std::abs(GetScreenHeight() - h0) <= 2,
              "windowed size restored");
        checkViewport("windowed");
        SetWindowSize(w0 - 160, h0 - 90);
        frames(14);
        check(full_, std::abs(GetScreenWidth() - (w0 - 160)) <= 2, "window resized");
        checkViewport("resized");
        SetWindowSize(w0, h0);
        frames(10);
        checkViewport("restored");
    }

    static double percentile(std::vector<double> v, double p) {
        if (v.empty()) return 0.0;
        std::sort(v.begin(), v.end());
        const double idx = p * static_cast<double>(v.size() - 1);
        const std::size_t lo = static_cast<std::size_t>(std::floor(idx));
        const std::size_t hi = std::min(lo + 1, v.size() - 1);
        return v[lo] + (v[hi] - v[lo]) * (idx - static_cast<double>(lo));
    }

    void writeGroup(std::FILE* f, const char* name, const Group& g, bool last) {
        std::fprintf(f, "  \"%s\": {\"passed\": %d, \"failed\": %d, \"errors\": [", name, g.passed, g.failed);
        for (std::size_t i = 0; i < g.errors.size(); ++i) {
            std::string e = g.errors[i];
            for (auto& ch : e)
                if (ch == '"' || ch == '\\') ch = '\'';
            std::fprintf(f, "%s\"%s\"", i ? ", " : "", e.c_str());
        }
        std::fprintf(f, "]}%s\n", last ? "" : ",");
    }

    void writeTelemetry() {
        if (app_.opts_.telemetryOut.empty()) return;
        std::FILE* f = std::fopen(app_.opts_.telemetryOut.c_str(), "w");
        if (!f) {
            std::printf("[e2e] cannot write %s\n", app_.opts_.telemetryOut.c_str());
            return;
        }
        // Skip the first frames (shader compile / texture upload warm-up)
        std::vector<double> ms(app_.frameMs_.begin() + std::min<std::size_t>(5, app_.frameMs_.size()), app_.frameMs_.end());
        const double p50 = std::max(percentile(ms, 0.50), 0.001);
        const double p95 = std::max(percentile(ms, 0.95), p50);
        const double p99 = std::max(percentile(ms, 0.99), p95);
        const double mx = std::max(ms.empty() ? 0.0 : *std::max_element(ms.begin(), ms.end()), p99);
        std::fprintf(f, "{\n");
        std::fprintf(f, "  \"frame_count\": %zu,\n", app_.frameMs_.size());
        std::fprintf(f, "  \"p50_ms\": %.3f,\n  \"p95_ms\": %.3f,\n  \"p99_ms\": %.3f,\n  \"max_ms\": %.3f,\n", p50, p95, p99, mx);
        std::fprintf(f, "  \"fixed_steps_total\": %llu,\n", static_cast<unsigned long long>(app_.mc_.fixedStepsTotal()));
        std::fprintf(f, "  \"viewport\": [%d, %d],\n", app_.opts_.width, app_.opts_.height);
        writeGroup(f, "viewport_checks", viewport_, false);
        writeGroup(f, "mode_checks", mode_, false);
        writeGroup(f, "camera_checks", camera_, false);
        writeGroup(f, "shot_checks", shot_, false);
        writeGroup(f, "fullscreen_checks", full_, true);
        std::fprintf(f, "}\n");
        std::fclose(f);
    }

    GameApp& app_;
    Group viewport_, mode_, camera_, shot_, full_;
};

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
        E2ESuite suite(*this);
        const int rc = suite.run();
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
        if (deterministic && ++frames >= 8) break;
    }
    putMatchAway();
    matchFile_.settled();
    saveSettingsIfDirty();
    shutdown();
    return 0;
}

int runApp(int argc, char** argv) {
    LaunchOptions opts{};
    const std::string err = parseLaunchOptions(argc, argv, opts);
    if (!err.empty()) {
        std::printf(
            "%s%s"
            "Usage: 3d-pool [--lang en|zh] [--nomenu] [--mode 8ball|9ball|9ball-cn|snooker] [--table 9ft|12ft]\n"
            "               [--play 2p|ai|practice] [--ai easy|medium|pro] [--quality low|medium|high|ultra]\n"
            "               [--view 0..3|hero|cue|orbit|overhead|pocket|side_pocket|legs|side_elevated]\n"
            "               [--width N --height N] [--screenshot out.png] [--no-audio]\n"
            "               [--e2e-suite [--e2e-stages a,b]] [--telemetry-out t.json] [--settings file.ini] [--seed N] [--server host:port]\n"
            "               [--overlay opening[_break|_scatter|_eight]|roll_[eight|nine|gold|red]|circle_[open|close]|ranks|rank_[home|unfinished|entrance|up|new|lost]|pause|controls|perf|career|weak_break|rack_end|placing|move_balls|positions|training|new_here|training_result|opponent[_hit|_jump|_pushout]|jump_foul|winning_shot|match_result|career_result|match_point|lag|lag_turn|lag_result|unfinished|online|room|card[_back|_backgrounds|_titles|_balls|_entrances|_win]|store[_gold|_card|_tables|_sets|_ask|_short]|entrance|friend_entrance|friend_turn|friend_lost|friend_result]\n"
            "               [--career-file file.ini] [--records-file file.ini] [--training-file file.ini] [--card-file file.ini] [--chalk-file file.ini] [--rank-file file.ini] [--match-file file.sav] [--exercise lesson1..7|drill1..12]\n"
            "               [--room plain|club|arena|loft|studio] [--table-style classic|xframe] [--pockets pro|club|standard] [--pad letters|shapes|swapped]\n",
            err == "help" ? "" : "error: ", err == "help" ? "" : (err + "\n").c_str());
        return err == "help" ? 0 : 64;
    }
    GameApp app(std::move(opts));
    return app.run();
}

} // namespace snooker::app
