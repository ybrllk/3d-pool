// Chalk and the store in the game: what is paid and when, and the file.
#include "app/game_app.hpp"

#include "app/text/strings.hpp"
#include "app/user_files.hpp"

namespace snooker::app {

using text::tr;
using text::trf;

void GameApp::loadPurse(bool automated) {
    if (!opts_.chalkPath.empty()) pursePath_ = opts_.chalkPath;
    else if (!automated) pursePath_ = store::purseFile(userDataDir());
    if (pursePath_.empty()) return;
    bool unreadable = false;
    if (auto purse = store::loadPurse(pursePath_, &unreadable)) purse_ = std::move(*purse);
    if (unreadable) toast(tr("Your Chalk file could not be read. It was kept, and a new one started."), ui::ToastKind::Warning, 8.0);
    payOnceOnly("+{0} Chalk for what you have already done");
}

void GameApp::savePurse() {
    if (!pursePath_.empty() && !store::savePurse(purse_, pursePath_)) toast(tr("Your Chalk could not be saved"), ui::ToastKind::Warning, 6.0);
}

void GameApp::payRack(bool cleared) {
    rackChalk_ = store::payFor(store::finishedRack(mc_, cardSeat(), online_ != nullptr, cleared));
    if (!store::bookRack(purse_, mc_.config().rngSeed, mc_.frameNumber(), rackChalk_.sum())) {
        rackChalk_ = {};
        return;
    }
    matchChalk_ += rackChalk_.sum();
    savePurse();
}

void GameApp::payOnceOnly(text::Key words) {
    const int chalk = store::bookOnceOnly(purse_, progress_, trained_).sum();
    if (chalk == 0) return;
    toast(trf(words, {std::to_string(chalk)}), ui::ToastKind::Moment, 6.0);
    savePurse();
}

int GameApp::clothOnTable() const { return triedCloth_.value_or(career::usableLook(holdings(), settings_.cloth)); }

void GameApp::tryCloth(int look) {
    if (!canTryCue()) return;
    ui::StartChoice c = choice_;
    c.play = PlayMode::FreePractice;
    putMatchAway();
    careerRival_ = -1;
    beginMatch(ui::matchConfig(c, matchSeed()));
    triedCloth_ = look;
    applyLooks();
    paused_ = false;
    enterTable();
}

} // namespace snooker::app
