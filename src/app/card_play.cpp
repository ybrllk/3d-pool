// The player's card in the game: what it is given for, and its file.
#include "app/game_app.hpp"

#include "app/text/strings.hpp"
#include "app/user_files.hpp"

#include <algorithm>
#include <utility>

namespace snooker::app {

using text::tr;
using text::trf;

void GameApp::loadCard(bool automated) {
    if (!opts_.cardPath.empty()) cardPath_ = opts_.cardPath;
    else if (!automated) cardPath_ = card::bookFile(userDataDir());
    if (cardPath_.empty()) return;
    bool unreadable = false;
    const auto book = card::loadBook(cardPath_, &unreadable);
    if (book) cardBook_ = *book;
    if (unreadable) toast(tr("Your card file could not be read. It was kept, and a new one started."), ui::ToastKind::Warning, 8.0);
    giveTitles(card::adopt(cardBook_, progress_, trained_, book ? nullptr : &records_));
    saveCard();
}

int GameApp::cardSeat() const {
    if (online_) return online_->seat();
    return mc_.config().playMode == PlayMode::VsAI && !exercise_ && !lagging() ? 0 : -1;
}

void GameApp::watchForCard(const moments::News& news) {
    if (cardSeat() < 0) return;
    if (mc_.phase() == TurnPhase::Simulating) cardDirty_ = true;
    giveTitles(cardWatch_.observe(mc_, stats_, news, cardBook_.shots));
    if (news.rackOver) saveCard();
}

void GameApp::giveTitles(uint32_t deeds) {
    for (int d = 0; d < items::kDeeds; ++d) {
        const auto deed = static_cast<items::Deed>(d);
        if ((deeds & ~cardBook_.deeds & items::bit(deed)) == 0) continue;
        toast(trf("New title: {0}", {card::itemName(card::Part::Title, card::titleFor(deed))}), ui::ToastKind::Moment, 6.0);
        cardDirty_ = true;
    }
    cardBook_.deeds |= deeds;
}

void GameApp::saveCard() {
    if (!std::exchange(cardDirty_, false) || cardPath_.empty()) return;
    if (!card::saveBook(cardBook_, cardPath_)) toast(tr("Your card could not be saved"), ui::ToastKind::Warning, 6.0);
}

} // namespace snooker::app
