// The game's own update: which build asks, and when it may close to make room for the new one.
#include "app/game_app.hpp"

#include "app/text/strings.hpp"
#include "app/update/windows_update.hpp"

namespace snooker::app {

using text::tr;
using update::Stage;

void GameApp::setUpUpdates() {
    if (!opts_.screenshot.empty()) { // Pictures of it
        const auto show = [&](Stage s, float done) { menus_.setUpdate({s, 13, done}); };
        if (opts_.overlay == "update") show(Stage::Offered, 0.0f);
        if (opts_.overlay == "update_loading") show(Stage::Loading, 0.64f);
        if (opts_.overlay == "update_failed") show(Stage::Failed, 0.0f);
    }
    if (update::kRelease <= 0 || opts_.e2eSuite || !opts_.screenshot.empty()) return;
    auto web = update::windowsWeb(update::kSite, 443, true);
    auto pc = update::windowsPc();
    const auto exe = update::ownExe();
    if (web && pc && !exe.empty()) updater_ = std::make_unique<update::Updater>(update::kRelease, exe, std::move(web), std::move(pc));
}

bool GameApp::changingOver() const {
    if (!updater_) return false;
    const Stage s = updater_->shown().stage;
    return s == Stage::Starting || s == Stage::Started;
}

void GameApp::updateUpdates() {
    if (!updater_) return;
    const bool home = screen_ == Screen::Start;
    if (!home) updateGoesOn_ = false; // Gone to play: it waits for another press
    if (home) updater_->atHome(GetTime());
    const update::Shown u = updater_->shown();
    menus_.setUpdate(u);
    if (u.stage == Stage::Loaded && updateGoesOn_ && !opening_ && !showControls_) {
        saveSettingsIfDirty(); // All that the new one is about to read
        saveCard();
        saveStories();
        for (moments::MatchFile* f : {&matchFile_, &rankedFile_, &storyFile_}) f->settled();
        updater_->goOn();
    }
    if (u.stage == Stage::Failed && !updateFailed_) toast(tr("The new version could not be installed. It is on the website."), ui::ToastKind::Warning, 6.0);
    updateFailed_ = u.stage == Stage::Failed;
    if (u.stage == Stage::Started) quit_ = true;
}

void GameApp::pressUpdate() {
    if (!updater_) return;
    if (updater_->shown().stage == Stage::Failed) return update::openSite();
    updateGoesOn_ = true;
    updater_->press();
}

} // namespace snooker::app
