// The player's rank in the game: its file, ranked matches, and what one changed.
#include "app/game_app.hpp"

#include "app/text/strings.hpp"
#include "app/ui/rank_view.hpp"
#include "app/user_files.hpp"

#include <utility>

namespace snooker::app {

using text::tr;

void GameApp::loadRank(bool automated) {
    if (!opts_.rankPath.empty()) rankPath_ = opts_.rankPath;
    else if (!automated) rankPath_ = rank::file(userDataDir());
    if (!rankPath_.empty()) {
        bool unreadable = false, fromBackup = false;
        rank_ = rank::load(rankPath_, &unreadable, &fromBackup);
        sayRead(unreadable, fromBackup, "Your rank file could not be read. It was kept, and a new one started.");
    }
    if (!keepMatches_) return;
    rankedFile_ = moments::MatchFile(opts_.matchPath.empty() ? moments::savedRankedMatchFile(userDataDir()) : std::filesystem::path(opts_.matchPath + ".ranked"));
    savedRanked_ = rankedFile_.load();
    if (savedRanked_ && (savedRanked_->story || savedRanked_->rival >= 0 || !rank::fits(savedRanked_->config))) savedRanked_.reset();
}

// The unfinished one goes on: a match that is being lost cannot be swapped for another.
void GameApp::startRankedMatch() {
    if (savedRanked_) {
        const bool another = savedRanked_->config.ruleset != ui::playedMode(choice_);
        resumeSavedMatch(true);
        if (another) toast(tr("First, your unfinished ranked match"), ui::ToastKind::Info, 4.0);
        return;
    }
    careerRival_ = -1;
    ranked_ = true;
    rankedAt_ = rank_.points;
    openMatch(rank::matchFor(ui::playedMode(choice_), choice_.table, rank_.points, rank::nextSeed(rank_)));
    keepRankedFromHere();
}

// Once it is known who breaks, a ranked match waits when it is left, also before the first shot.
void GameApp::keepRankedFromHere() {
    if (!ranked_ || lagging()) return;
    keeper_.begin(mc_, true);
    keeper_.touch();
}

void GameApp::bookRank() {
    if (!ranked_) return;
    rankChange_ = rank::book(rank_, mc_.config().rngSeed, mc_.matchWinner() == 0);
    rankFor_ = 0.0;
    rankSaid_ = !rankChange_;
    if (rankChange_ && !rankPath_.empty() && !rank::save(rank_, rankPath_)) toast(tr("Your rank could not be saved"), ui::ToastKind::Warning, 6.0);
}

// Before the result. True while it is on the screen.
bool GameApp::drawRankNews() {
    if (rankSaid_ || !rankChange_ || mc_.phase() != TurnPhase::MatchOver || replaying()) return false;
    if (!settings_.animations && rankFor_ < ui::kRankShow - 2.0) rankFor_ = ui::kRankShow - 2.0; // Counted already
    const bool counting = !ui::rankShow(*rankChange_, rankFor_).counted;
    rankSaid_ = ui::drawRankChange(*rankChange_, rankFor_, emblemTime(), cards_, gui_);
    if (rankFor_ == 0.0 && rankChange_->won) audio_.play(audio::Sfx::UiConfirm, 0.8);
    const auto before = ui::rankShow(*rankChange_, rankFor_);
    if (opts_.screenshot.empty()) rankFor_ += uiDt_; // A picture is of one moment
    const auto now = ui::rankShow(*rankChange_, rankFor_);
    if (now.points != before.points && now.points / 5 != before.points / 5) audio_.play(audio::Sfx::UiTick, 0.5);
    if (before.sinceNew < 0.0 && now.sinceNew >= 0.0) audio_.play(audio::Sfx::PocketDrop, rankChange_->newTier() ? 1.0 : 0.6);
    if (counting && rankSaid_ && rankFor_ < 2.0) { // The first press only ends the counting
        rankSaid_ = false;
        rankFor_ = ui::kRankIn + 0.35 + ui::kRankCount;
    }
    return !rankSaid_;
}

void GameApp::setUpRankPicture() {
    rank_ = {.points = 1445, .inARow = 2, .played = 74, .won = 49, .last = 1}; // Jade III
    choice_.play = PlayMode::VsAI;
    choice_.ranked = true;
    const std::string& which = opts_.overlay;
    if (which == "ranks" || which == "rank_home") return;
    if (which == "rank_unfinished") keepMatches_ = true;
    startMatch(choice_);
    screen_ = Screen::Playing;
    if (which == "rank_entrance") {
        startEntrance(card::Begins::New);
        entranceFor_ = 2.0;
        return;
    }
    if (which == "rank_unfinished") {
        if (!playOn([&] { keepMatch(); return mc_.frameNumber() == 2 && mc_.phase() == TurnPhase::Aiming && myTurn() && !mc_.rulesState().isBreakShot; }, 4000000, AIDifficulty::Pro))
            TraceLog(LOG_WARNING, "No such moment came up");
        toMainMenu();
        toasts_.clear();
        return;
    }
    if (!playOn([&] { trackMatch(); return mc_.phase() == TurnPhase::MatchOver; }, 4000000, AIDifficulty::Pro)) TraceLog(LOG_WARNING, "No such moment came up");
    toasts_.clear();
    prevTableOpen_ = mc_.rulesState().tableOpen;
    winShot_.reset();
    rankChange_ = which == "rank_lost" ? rank::Change{false, 1445, 1430, 0} : which == "rank_new" ? rank::Change{true, 1470, 1510, 3} : rank::Change{true, 1445, 1485, 3};
    rankSaid_ = false;
    rankFor_ = 3.2;
}

double GameApp::emblemTime() const { return settings_.animations && opts_.screenshot.empty() ? uiClock_ : 5.0; }

std::optional<rank::Place> GameApp::myRank() const { return rank_.played > 0 ? std::optional(rank::placeOf(rank_.points)) : std::nullopt; }

} // namespace snooker::app
