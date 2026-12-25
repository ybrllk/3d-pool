// Chalk and the store in the game: what is paid and when, and the file.
#include "app/game_app.hpp"

#include "app/text/strings.hpp"
#include "app/user_files.hpp"

namespace snooker::app {

using text::tr;
using text::trf;

void GameApp::loadPurse(bool automated) {
    if (!opts_.chalkPath.empty()) pursePath_ = opts_.chalkPath;
    else if (!automated) pursePath_ = store::purseFile(userDir());
    if (pursePath_.empty()) return;
    bool unreadable = false, fromBackup = false;
    if (auto purse = store::loadPurse(pursePath_, &unreadable, &fromBackup)) purse_ = std::move(*purse);
    else if (firstTestRun(pursePath_)) purse_.chalk = kDevChalk;
    sayRead(unreadable, fromBackup, "Your Chalk file could not be read. It was kept, and a new one started.");
    payOnceOnly("+{0} Chalk for what you have already done");
}

void GameApp::savePurse() {
    if (!pursePath_.empty() && !store::savePurse(purse_, pursePath_)) toast(tr("Your Chalk could not be saved"), ui::ToastKind::Warning, 6.0);
}

void GameApp::payRack(const moments::News& news, bool cleared) {
    store::Rack rack = store::finishedRack(mc_, paySeat(), online_ != nullptr, cleared);
    rack.balls = news.balls[static_cast<std::size_t>(paySeat())];
    rack.byOwnPot = rack.won && news.decidingBall >= 0;
    if (storyMatch_)
        if (const story::Bout* bout = story::boutAt(storyMatch_->at)) rack.shortened = bout->start != story::Start::Rack;
    if (ranked_) rack.ranked = rank::placeOf(rankedAt_).tier;
    rackChalk_ = store::payFor(rack);
    if (!store::bookRack(purse_, mc_.config().rngSeed, mc_.frameNumber(), rackChalk_.sum())) {
        rackChalk_ = {};
        return;
    }
    matchChalk_ += rackChalk_.sum();
    savePurse();
}

void GameApp::payOnceOnly(text::Key words) {
    const int chalk = store::bookOnceOnly(purse_, progress_, trained_, stories_.chaptersWon()).sum();
    if (chalk == 0) return;
    toast(trf(words, {std::to_string(chalk)}), ui::ToastKind::Moment, 6.0);
    savePurse();
}

int GameApp::clothOnTable() const {
    if (clothOnShow()) return ui::storeNumber(storeShown_);
    return triedCloth_.value_or(career::usableLook(holdings(), settings_.cloth));
}

void GameApp::wearCloth() {
    triedCloth_.reset();
    applyLooks();
}

void GameApp::tryCloth(int look) {
    if (!canTryCue()) return;
    ui::StartChoice c = choice_;
    c.play = PlayMode::FreePractice;
    putMatchAway();
    careerRival_ = -1, ranked_ = false;
    beginMatch(ui::matchConfig(c, matchSeed()));
    triedCloth_ = look;
    applyLooks();
    paused_ = false;
    enterTable();
}

void GameApp::openStore(ui::StoreChoice on) {
    if (screen_ == Screen::Card && cardFromStore_) cardFromStore_ = false; // Back leads where it did
    else storeFrom_ = screen_;
    storeShown_ = on;
    screen_ = Screen::Store;
    menus_.openStore();
    cam_.setMode(input::CameraMode::FreeOrbit);
}

void GameApp::drawStoreScreen() {
    gui_.setNames(settings_.onlineName);
    const ui::CardFace face = myCard(choice_.mode);
    ui::StoreScreen m{holdings(), settings_};
    m.chalk = purse_.chalk;
    m.canTry = canTryCue();
    m.goesBack = storeFrom_ != Screen::Start;
    m.face = &face;
    if (storeShown_.tab == ui::StoreTab::Cues) m.cues[static_cast<std::size_t>(storeShown_.part)] = cueViews_.of(static_cast<cues::Type>(storeShown_.part));
    if (storeShown_.tab == ui::StoreTab::Sets)
        for (const cues::Type t : {cues::Type::Play, cues::Type::Break, cues::Type::Snooker}) m.cues[static_cast<std::size_t>(t)] = cueViews_.of(t);
    const auto a = menus_.drawStore(m, storeShown_, cards_, gui_);
    if (a.buy) buyInStore(*a.buy);
    if (a.useAllCues) pickCues(ui::useAllFour(holdings(), settings_.cues, ui::storeNumber(storeShown_)));
    if (a.useGood) useFromStore();
    if (a.tryGood) lookAtGood();
    else if (a.mainMenu) goBack();
}

void GameApp::buyInStore(const ui::StoreAsk& ask) {
    switch (store::buy(purse_, holdings(), ui::offerOf(ask), pursePath_)) {
        case store::Sale::Done: audio_.play(audio::Sfx::UiConfirm, 1.0); break; // Its button says "Use" now
        case store::Sale::NotSaved: toast(tr("Nothing was bought: your Chalk could not be saved"), ui::ToastKind::Warning, 6.0); break;
        case store::Sale::Owned:
        case store::Sale::TooLittle:
        case store::Sale::NotForChalk: break; // The window does not offer it
    }
}

void GameApp::useFromStore() {
    ui::useGood(holdings(), settings_, storeShown_);
    settingsDirty_ = true;
    saveSettingsIfDirty();
    audio_.play(audio::Sfx::UiConfirm, 0.7);
}

void GameApp::lookAtGood() {
    const int number = ui::storeNumber(storeShown_);
    switch (storeShown_.tab) {
        case ui::StoreTab::Cues: tryCue({number, static_cast<cues::Type>(storeShown_.part)}); break;
        case ui::StoreTab::Sets: tryCue({store::sets()[static_cast<std::size_t>(number)].style, cues::Type::Play}); break;
        case ui::StoreTab::Tables: tryCloth(number); break;
        case ui::StoreTab::Card:
            cardFromStore_ = storeFrom_ != Screen::Card;
            openCard();
            cardShown_ = {static_cast<card::Part>(storeShown_.part), number}; // Only looked at: nothing on the card changes
            break;
    }
}

void GameApp::setUpStorePicture() {
    using ui::StoreTab;
    const std::string& o = opts_.overlay;
    purse_.chalk = o == "store_short" ? 450 : 2450;
    purse_.bought.add("cue:honey:play");
    settings_.onlineName = text::chinese() ? "你的名字" : "Your name";
    settings_.card = {0, 0, 0, 0, 0};
    const auto on = [](StoreTab tab, int part, int number) { return ui::storeAt(tab, part, number).value_or(ui::StoreChoice{}); };
    const auto cue = cues::parseChoice(opts_.cue.empty() ? (o == "store_gold" ? "ember" : "jade") : opts_.cue).value_or(cues::Choice{});
    openStore(o == "store_card"     ? on(StoreTab::Card, static_cast<int>(card::Part::Background), card::itemIndex(card::Part::Background, "lanterns"))
              : o == "store_tables" ? on(StoreTab::Tables, 0, career::lookIndex(opts_.cloth.empty() ? "midnight" : opts_.cloth))
              : o == "store_sets"   ? on(StoreTab::Sets, 0, 1)
                                    : on(StoreTab::Cues, static_cast<int>(cue.type), cue.style));
    if (o == "store_ask" || o == "store_short") menus_.askFor(ui::storeAsk(storeShown_, o == "store_short"));
}

} // namespace snooker::app
