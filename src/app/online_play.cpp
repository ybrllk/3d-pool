// Online play: the half of GameApp that has a friend at the other end of a line.
#include "app/friend_bot.hpp"
#include "app/game_app.hpp"

#include "app/online_server.hpp"
#include "app/text/names.hpp"
#include "app/text/strings.hpp"
#include "app/ui/online_model.hpp"
#include "net/room_line.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

namespace snooker::app {

using net::FriendMatch;
using text::tr;
using text::trf;

// ============================================================================ the friend in pictures and checks
void FriendBot::update(double dt) {
    line_->update(dt, mc_);
    if (line_->stage() == FriendMatch::Stage::Room || mc_.phase() == TurnPhase::MatchOver) {
        if (wantsMore && !line_->ready()) line_->setReady(true);
    }
    if (line_->stage() != FriendMatch::Stage::Playing) return;
    if (mc_.phase() == TurnPhase::FrameOver && wantsMore && !line_->askedNextRack(mc_)) line_->askNextRack(mc_);
    if (!line_->myTurn(mc_)) {
        planned_ = false;
        return;
    }
    const auto& r = mc_.rulesState();
    const auto& rules = mc_.ruleset();
    switch (mc_.phase()) {
        case TurnPhase::PlaceCueInD:
        case TurnPhase::BallInHandBehindHeadString:
        case TurnPhase::BallInHandAnywhere:
            if (!line_->act(mc_, MatchAction::place(me_.planCuePlacement(rules, r, mc_.table()))))
                line_->act(mc_, MatchAction::place(mc_.geometry().findValidCueBallSpot(mc_.phase() == TurnPhase::BallInHandBehindHeadString,
                                                                                        mc_.phase() == TurnPhase::PlaceCueInD, mc_.table())));
            return;
        case TurnPhase::FoulDecision:
            line_->act(mc_, MatchAction::of(MatchAction::Kind::Foul, static_cast<int>(me_.chooseFoulChoice(rules, r, mc_.table()))));
            return;
        case TurnPhase::PushOutDecision:
            line_->act(mc_, MatchAction::of(MatchAction::Kind::PushOutChoice, me_.choosePlayAfterPushOut(rules, r, mc_.table()) ? 1 : 0));
            return;
        case TurnPhase::BreakDecision:
            line_->act(mc_, MatchAction::of(MatchAction::Kind::Break, static_cast<int>(me_.chooseBreakChoice(rules, r, mc_.table()))));
            return;
        case TurnPhase::Aiming: break;
        default: return;
    }
    if (!planned_) {
        plan_ = me_.plan(rules, mc_.physics(), r, mc_.table());
        plan_.shot.tipOffsetX = std::clamp(plan_.shot.tipOffsetX, -0.4, 0.4);
        planned_ = true;
        aimed_ = 0.0;
    }
    aimed_ += dt;
    const double drawn = 0.5 - 0.5 * std::cos(aimed_ * 3.0);
    net::AimView v{};
    v.shot = plan_.shot;
    v.gap = 0.02 + 0.13 * drawn;
    v.power = plan_.shot.cueSpeed / mc_.geometry().spec().maxCueSpeed * drawn;
    v.pocket = plan_.calledPocket;
    v.cue = static_cast<int>(cues::inHand({r.ruleset == GameRulesetType::Snooker, r.isBreakShot, false, v.shot.elevationDeg,
                                           mc_.geometry().spec().minJumpElevationDeg}));
    line_->show(v);
    if (!plays || aimed_ < aimFor) return;
    line_->act(mc_, MatchAction::play(plan_.shot, plan_.calledPocket));
    planned_ = false;
}

// ============================================================================ rooms
std::optional<net::ServerName> GameApp::roomServer() const {
    for (const std::string& s : {opts_.server, settings_.onlineServer, std::string(kRoomServer)})
        if (auto name = net::parseServer(s)) return name;
    return std::nullopt;
}

std::string GameApp::onlineName() const { return settings_.onlineName.empty() ? tr("Player") : settings_.onlineName; }

std::string GameApp::friendName() const {
    const std::string& n = online_ ? online_->friendName() : friendWas_;
    return n.empty() || !gui_.canShow(n) ? tr("Friend") : n;
}

void GameApp::openOnline(const std::string& news) {
    if (screen_ == Screen::Start) { // The game marked on the home screen
        const bool clock = onlineChoice_.match.shotClock;
        onlineChoice_.match = choice_;
        onlineChoice_.match.play = PlayMode::Local2Player;
        onlineChoice_.match.shotClock = clock;
    }
    onlineChoice_.name = settings_.onlineName;
    onlineChoice_.server = roomServer().has_value();
    menus_.openOnline(news);
    screen_ = Screen::Online;
    cam_.setMode(input::CameraMode::FreeOrbit);
}

void GameApp::keepOnlineChoice() {
    if (settings_.onlineName == onlineChoice_.name && settings_.onlineClock == onlineChoice_.match.shotClock) return;
    settings_.onlineName = onlineChoice_.name;
    settings_.onlineClock = onlineChoice_.match.shotClock;
    settingsDirty_ = true;
    saveSettingsIfDirty();
}

void GameApp::makeRoom() {
    keepOnlineChoice();
    auto line = std::make_unique<net::HostLine>(roomServer());
    hostLine_ = line.get();
    joinedCode_.clear();
    enterRoom(FriendMatch::host(std::move(line), onlineName(), ui::matchConfig(onlineChoice_.match, matchSeed())));
}

void GameApp::joinRoom(const std::string& code) {
    keepOnlineChoice();
    hostLine_ = nullptr;
    joinedCode_ = code;
    enterRoom(FriendMatch::guest(std::make_unique<net::GuestLine>(code, roomServer()), onlineName()));
}

void GameApp::enterRoom(std::unique_ptr<FriendMatch> match) {
    online_ = std::move(match);
    onlineMatches_ = 0;
    roomFor_ = 0.0;
    copiedFor_ = 0.0;
    keepWaiting_ = askLeave_ = false;
    screen_ = Screen::Room;
}

void GameApp::leaveOnline() {
    if (!online_) return;
    friendWas_ = online_->friendName();
    online_->leave();
    online_.reset();
    hostLine_ = nullptr;
    keepWaiting_ = askLeave_ = false;
}

void GameApp::updateOnline(double dt) {
    if (!online_) return;
    gui_.setNames(online_->friendName() + settings_.onlineName);
    const MatchConfig before = mc_.config();
    const TurnPhase phase = mc_.phase();
    online_->setCues(cues::usable(holdings(), settings_.cues));
    online_->setCard(cardWords());
    online_->update(dt, mc_);
    roomFor_ += dt;
    copiedFor_ = std::max(0.0, copiedFor_ - dt);
    if (online_->matchesStarted() != onlineMatches_) {
        onlineMatches_ = online_->matchesStarted();
        careerRival_ = -1, ranked_ = false;
        exercise_.reset();
        leaveStoryMatch();
        paused_ = askLeave_ = false;
        matchBegan(before);
        if (screen_ != Screen::Playing) enterTable();
        else audio_.play(audio::Sfx::UiConfirm, 0.7);
        startEntrance(onlineMatches_ == 1 ? card::Begins::New : card::Begins::Rematch);
    } else if (phase != mc_.phase()) {
        if (mc_.phase() == TurnPhase::Simulating) { // Theirs, while an older shot was being watched
            mc_.replay().stopPlayback();
            winShot_.reset();
        } else if (phase == TurnPhase::FrameOver || phase == TurnPhase::BreakDecision) { // Racked anew, or may be
            winShot_.reset();
            stroke_.resetForNewTurn(0.0);
            aimAtRack();
        }
    }
    if (!online_->lost()) keepWaiting_ = false;
    if (online_->stage() == FriendMatch::Stage::Over && screen_ == Screen::Room) {
        const std::string why = ui::endText(online_->end(), online_->trouble(), online_->friendName().empty() ? "" : friendName(), roomServer().has_value());
        leaveOnline();
        openOnline(why);
    }
}

void GameApp::showMyCue() {
    if (!online_ || !online_->myTurn(mc_)) return;
    net::AimView v{};
    if (humanPlacing()) {
        v.placing = true;
        v.cueBall = {mc_.table().cueBall().pos.x, mc_.table().cueBall().pos.z};
    } else if (mc_.phase() == TurnPhase::Aiming) {
        v.shot = stroke_.previewShot();
        v.shot.elevationDeg = std::clamp(stroke_.effectiveElevationDeg(), 0.0, 90.0);
        v.gap = 0.012 + stroke_.pullBack() * 0.8;
        v.power = std::clamp(stroke_.powerPreview(), 0.0, 1.0);
        v.pocket = mc_.needsCalledPocket() ? mc_.calledPocket() : -1;
        v.cue = static_cast<int>(cueInHand(false).type);
    } else {
        return;
    }
    online_->show(v);
}

// ============================================================================ whose turn, and playing it
bool GameApp::myTurn() const { return online_ ? online_->myTurn(mc_) : mc_.isHumanTurn(); }

bool GameApp::theirTurn() const {
    if (!online_) return mc_.isAITurn();
    return online_->stage() == FriendMatch::Stage::Playing && !isFrameEndPhase(mc_.phase()) && mc_.activePlayer() != online_->seat();
}

AITurn GameApp::theirCue() const {
    if (!online_) return mc_.aiTurn();
    AITurn t{};
    const auto& aim = online_->friendAim();
    if (!theirTurn() || mc_.phase() != TurnPhase::Aiming || !aim || aim->placing) return t;
    t.cueOut = true;
    t.shot = aim->shot;
    t.gap = aim->gap;
    t.power = aim->power;
    return t;
}

std::string GameApp::theirName() const {
    if (online_) return friendName();
    return careerRival_ >= 0 || storyMatch_ || ranked_ ? playerNames()[1] : tr("AI");
}

bool GameApp::act(const MatchAction& action) { return online_ ? online_->act(mc_, action) : apply(mc_, action); }

// ============================================================================ what is on the screen
void GameApp::drawOnlineScreens() {
    if (screen_ == Screen::Online) {
        gui_.setNames(onlineChoice_.name);
        const auto a = menus_.drawOnline(onlineChoice_, gui_);
        if (a.settingsChanged) keepOnlineChoice();
        if (a.makeRoom) makeRoom();
        else if (a.joinRoom) joinRoom(onlineChoice_.code);
        else if (a.mainMenu) goBack();
        return;
    }
    if (!online_) return;
    ui::RoomModel m{};
    m.hosting = online_->hosting();
    m.code = hostLine_ != nullptr ? hostLine_->code() : joinedCode_;
    m.nearOnly = hostLine_ != nullptr && !hostLine_->internet() && (!roomServer() || roomFor_ > 4.0);
    m.copied = copiedFor_ > 0.0;
    m.together = online_->stage() == FriendMatch::Stage::Room;
    m.name = gui_.canShow(onlineName()) ? onlineName() : tr("You");
    m.friendName = m.together ? friendName() : "";
    m.ready = online_->ready();
    m.friendReady = online_->friendReady();
    if (const auto& c = online_->settings()) {
        m.game = text::modeName(c->ruleset);
        m.settings = ui::roomSettings(*c);
    }
    const auto a = menus_.drawRoom(m, gui_);
    if (a.copyCode) {
        ImGui::SetClipboardText(m.code.c_str());
        copiedFor_ = 2.0;
    }
    if (a.ready) online_->setReady(!online_->ready());
    if (a.mainMenu) goBack();
}

void GameApp::goBack() {
    if (screen_ == Screen::Room) {
        leaveOnline();
        openOnline();
        return;
    }
    if (screen_ == Screen::Store) {
        if (menus_.storeAsks()) menus_.stopAsking(); // Only the small window closes
        else screen_ = storeFrom_;
        return;
    }
    if (screen_ == Screen::Story) {
        if (telling_.page() == story::Page::Path) {
            openStories();
        } else { // The place is kept, to go on there
            keepPlace();
            saveStories();
            openStory(telling_.story());
        }
        return;
    }
    if (screen_ == Screen::Card && cardFromStore_) {
        cardFromStore_ = false;
        screen_ = Screen::Store;
        return;
    }
    if (screen_ == Screen::Cues && cuesFromTable_) {
        screen_ = Screen::Playing;
        paused_ = true;
        return;
    }
    if (screen_ == Screen::Online) keepOnlineChoice();
    screen_ = Screen::Start;
}

void GameApp::toMainMenu() {
    putMatchAway();
    leaveOnline();
    paused_ = false;
    trying_.reset();
    screen_ = Screen::Start;
    cam_.setMode(input::CameraMode::FreeOrbit);
}

// A friend who is gone or going, and the player's own way out. Over everything else at the table.
bool GameApp::onlinePanelOpen() const {
    if (!online_ || screen_ != Screen::Playing) return false;
    return askLeave_ || friendMissing();
}

bool GameApp::friendMissing() const {
    if (online_->stage() == FriendMatch::Stage::Over) return mc_.phase() != TurnPhase::MatchOver; // The result says so there
    return online_->lost() && !keepWaiting_;
}

void GameApp::drawOnlinePanel() {
    if (!onlinePanelOpen()) return;
    ui::Notice n{};
    const std::string who = friendName();
    if (online_->stage() == FriendMatch::Stage::Over) {
        n.title = tr("Match ended");
        n.text = ui::endText(online_->end(), online_->trouble(), who, roomServer().has_value());
        n.note = tr("The match has no winner.");
        n.first = tr("Main menu");
        if (menus_.drawNotice(n, gui_) != 0) toMainMenu();
        return;
    }
    if (askLeave_) {
        n.title = tr("Leave the match?");
        n.text = trf("It ends for {0} too, with no winner.", {who});
        n.first = tr("Keep playing");
        n.second = tr("Leave match");
        const int b = menus_.drawNotice(n, gui_);
        if (b == 1) askLeave_ = false;
        else if (b == 2) toMainMenu();
        return;
    }
    const bool mine = online_->ownLineLost();
    n.tone = ui::Notice::Tone::Warning;
    n.title = mine ? tr("Connection lost") : trf("{0} lost connection", {who});
    n.text = mine ? tr("The game keeps trying. The match goes on when you are back.") : trf("The match goes on when {0} is back.", {who});
    n.left = online_->secondsLeft();
    n.total = FriendMatch::kWaitForFriend;
    n.note = tr("Leaving now ends the match with no winner.");
    n.first = tr("Keep waiting");
    n.second = tr("Leave match");
    const int b = menus_.drawNotice(n, gui_);
    if (b == 1) keepWaiting_ = true;
    else if (b == 2) toMainMenu();
}

void GameApp::onlineHud(ui::HudModel& m) const {
    if (!online_) return;
    m.players[static_cast<std::size_t>(1 - online_->seat())].bars = online_->lost() ? 0 : ui::connectionBars(online_->delayMs());
    if (online_->lost()) {
        m.opponentTurn = true; // Nothing to do, whoever's turn it is
        m.aiLine = !keepWaiting_ ? "" : trf("Waiting for {0}", {friendName()}) + "  " + ui::clockText(online_->secondsLeft());
        m.aiProgress = online_->secondsLeft() / FriendMatch::kWaitForFriend;
    }
}

ui::FriendWait GameApp::friendWait() const {
    ui::FriendWait w{friendName(), false, false, online_->stage() == FriendMatch::Stage::Over};
    if (mc_.phase() == TurnPhase::MatchOver) {
        w.asked = online_->ready();
        w.friendAsked = online_->friendReady();
    } else {
        w.asked = online_->askedNextRack(mc_);
        w.friendAsked = online_->friendAskedNextRack(mc_);
    }
    return w;
}

// ============================================================================ pictures
bool GameApp::pumpOnline(const std::function<bool()>& done, double seconds) {
    const auto start = std::chrono::steady_clock::now();
    while (!done()) {
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > seconds) return false;
        updateOnline(1.0 / 60.0);
        if (bot_) bot_->update(1.0 / 60.0);
        std::this_thread::sleep_for(std::chrono::milliseconds(1)); // The line takes real time
    }
    return true;
}

bool GameApp::meetBot(const std::string& name) {
    makeRoom();
    if (!pumpOnline([&] { return !hostLine_->code().empty(); }, 5.0)) return false;
    bot_ = std::make_unique<FriendBot>(std::make_unique<net::GuestLine>(hostLine_->code(), roomServer()), name);
    bot_->wantsMore = false;
    return pumpOnline([&] { return online_ && online_->stage() == FriendMatch::Stage::Room && bot_->line().stage() == FriendMatch::Stage::Room; }, 10.0);
}

void GameApp::setUpOnlinePicture() {
    onlineChoice_.name = text::chinese() ? "阿明" : "Alex";
    const std::string kai = text::chinese() ? "小凯" : "Kai";
    onlineChoice_.match = choice_;
    onlineChoice_.match.play = PlayMode::Local2Player;
    onlineChoice_.match.shotClock = true;
    settings_.onlineName = onlineChoice_.name;
    if (opts_.overlay == "online") {
        onlineChoice_.server = roomServer().has_value();
        onlineChoice_.code = "8K42";
        gui_.setNames(onlineChoice_.name);
        menus_.openOnline();
        screen_ = Screen::Online;
        return;
    }
    if (!meetBot(kai)) {
        TraceLog(LOG_WARNING, "The friend did not come");
        return;
    }
    if (opts_.overlay == "room") {
        online_->setReady(true);
        pumpOnline([&] { return bot_->line().friendReady(); }, 3.0);
        return;
    }
    bot_->wantsMore = true;
    bot_->plays = false;
    online_->setReady(true);
    if (opts_.overlay == "friend_entrance") {
        setUpCardPicture();
        pumpOnline([&] { return online_->matchesStarted() > 0; }, 5.0);
        startEntrance(card::Begins::New);
        entranceFor_ = 2.0;
        return;
    }
    AIPlayer me;
    me.configure(AIDifficulty::Medium, 5);
    const bool result = opts_.overlay == "friend_result";
    if (result) me.configure(AIDifficulty::Pro, 5);
    bot_->aimFor = 0.05;
    const auto play = [&] { // The player's side of it
        if (!online_->myTurn(mc_)) return;
        const auto& r = mc_.rulesState();
        const TurnPhase p = mc_.phase();
        if (ui::isPlacing(p)) act(MatchAction::place(me.planCuePlacement(mc_.ruleset(), r, mc_.table())));
        else if (p == TurnPhase::BreakDecision) act(MatchAction::of(MatchAction::Kind::Break, static_cast<int>(me.chooseBreakChoice(mc_.ruleset(), r, mc_.table()))));
        else if (p == TurnPhase::FoulDecision) act(MatchAction::of(MatchAction::Kind::Foul, static_cast<int>(me.chooseFoulChoice(mc_.ruleset(), r, mc_.table()))));
        else if (p == TurnPhase::PushOutDecision) act(MatchAction::of(MatchAction::Kind::PushOutChoice, me.choosePlayAfterPushOut(mc_.ruleset(), r, mc_.table()) ? 1 : 0));
        else if (p == TurnPhase::Aiming) {
            const auto plan = me.plan(mc_.ruleset(), mc_.physics(), r, mc_.table());
            act(MatchAction::play(plan.shot, plan.calledPocket));
        }
    };
    const bool found = pumpOnline([&] {
        trackMatch();
        winShot_.reset();
        play();
        bot_->plays = result || mc_.rulesState().isBreakShot;
        if (result) {
            if (mc_.phase() == TurnPhase::FrameOver && !online_->askedNextRack(mc_)) online_->askNextRack(mc_);
            return mc_.phase() == TurnPhase::MatchOver && online_->friendReady();
        }
        return theirCue().cueOut && !mc_.rulesState().isBreakShot && theirCue().gap > 0.08 && online_->delayMs() >= 0;
    }, 180.0);
    if (!found) TraceLog(LOG_WARNING, "No such turn came up");
    entranceFor_ = -1.0;
    wonFor_ = card::kWin;
    prevPhase_ = mc_.phase();
    prevTableOpen_ = mc_.rulesState().tableOpen;
    toasts_.clear();
    if (opts_.overlay == "friend_lost") {
        bot_.reset();
        pumpOnline([&] { return online_->lost(); }, 10.0);
        for (int i = 0; i < 70; ++i) { // Time flies, but the line to the room has to keep up
            updateOnline(0.5);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
}

} // namespace snooker::app
