// The player's card in the game: what it is given for, and its file.
#include "app/game_app.hpp"

#include "app/career/rivals.hpp"
#include "app/text/names.hpp"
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
    bool unreadable = false, fromBackup = false;
    const auto book = card::loadBook(cardPath_, &unreadable, &fromBackup);
    if (book) cardBook_ = *book;
    sayRead(unreadable, fromBackup, "Your card file could not be read. It was kept, and a new one started.");
    giveTitles(card::adopt(cardBook_, progress_, trained_, book ? nullptr : &records_));
    saveCard();
}

void GameApp::openCard() {
    screen_ = Screen::Card;
    ui::chooseCardPart(holdings(), settings_.card, cardShown_, card::Part::Frame);
    cardName_ = settings_.onlineName;
    menus_.openCard();
    cam_.setMode(input::CameraMode::FreeOrbit);
}

ui::CardFace GameApp::myCard(GameRulesetType game) const {
    ui::CardFace f{};
    f.look = card::usable(holdings(), settings_.card);
    f.cue.type = cardCue(game);
    f.cue.style = cues::usable(holdings(), settings_.cues)[static_cast<std::size_t>(f.cue.type)];
    f.name = gui_.canShow(onlineName()) ? onlineName() : tr("Player");
    f.rank = myRank();
    f.time = emblemTime();
    return f;
}

ui::CardFace GameApp::friendCard(GameRulesetType game) const {
    ui::CardFace f{};
    const net::CardWords& words = online_->friendCard();
    for (int p = 0; p < card::kParts; ++p) // What this copy does not know is the plain one
        f.look[static_cast<std::size_t>(p)] = card::itemIndex(static_cast<card::Part>(p), words[static_cast<std::size_t>(p)]);
    f.cue.type = cardCue(game);
    f.cue.style = theirCues()[static_cast<std::size_t>(f.cue.type)];
    f.name = friendName();
    f.rank = rank::placeNamed(words.back());
    f.time = emblemTime();
    return f;
}

net::CardWords GameApp::cardWords() const {
    net::CardWords words{};
    const card::Look look = card::usable(holdings(), settings_.card);
    for (std::size_t p = 0; p < look.size(); ++p) words[p] = card::itemsOf(static_cast<card::Part>(p))[static_cast<std::size_t>(look[p])].id;
    if (const auto place = myRank()) words.back() = rank::word(*place);
    return words;
}

void GameApp::drawCardScreen() {
    gui_.setNames(menus_.typing() ? cardName_ : settings_.onlineName);
    const ui::CardFace face = myCard(choice_.mode);
    ui::CardScreen m{holdings(), settings_.card, face.cue, face.name, ui::cardFigures(records_), card::howYouPlay(cardBook_.shots), cardFromStore_, face.rank, face.time};
    const auto a = menus_.drawCard(m, cardShown_, cardName_, cards_, gui_);
    if (a.card) settings_.card = *a.card;
    if (a.settingsChanged) settings_.onlineName = cardName_;
    if (a.card || a.settingsChanged) {
        settingsDirty_ = true;
        saveSettingsIfDirty();
        audio_.play(audio::Sfx::UiConfirm, 0.7);
    }
    if (a.store) openStore(ui::storeAt(ui::StoreTab::Card, static_cast<int>(cardShown_.part), cardShown_.item).value_or(ui::StoreChoice{}));
    else if (a.mainMenu) goBack();
}

int GameApp::cardSeat() const {
    if (online_) return online_->seat();
    return mc_.config().playMode == PlayMode::VsAI && !drilling() && !storyMatch_ && !lagging() ? 0 : -1;
}

int GameApp::paySeat() const { return storyMatch_ ? 0 : cardSeat(); }

void GameApp::watchForCard(const moments::News& news) {
    if (storyMatch_) { // Pays, but says nothing about how the player plays: the racks may start half won
        card::ShotLog apart;
        cardWatch_.observe(mc_, stats_, news, apart);
        if (news.rackOver) payRack(news, cardWatch_.rackJustRun());
    }
    if (cardSeat() < 0) return;
    if (mc_.phase() == TurnPhase::Simulating) cardDirty_ = true;
    giveTitles(cardWatch_.observe(mc_, stats_, news, cardBook_.shots));
    if (!news.rackOver) return;
    saveCard();
    payRack(news, cardWatch_.rackJustRun());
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

static_assert(card::kEntrance == net::FriendMatch::kMeeting && card::kParts + 1 == std::tuple_size_v<net::CardWords>);

void GameApp::startEntrance(card::Begins how) {
    if (card::hasEntrance(mc_.config(), how, online_ != nullptr, settings_.entrances)) entranceFor_ = 0.0;
}

bool GameApp::anythingHeld() const {
    for (int key = KEY_SPACE; key <= KEY_KB_MENU; ++key)
        if (IsKeyDown(key)) return true;
    for (const int button : {MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT, MOUSE_BUTTON_MIDDLE})
        if (IsMouseButtonDown(button)) return true;
    const input::PadFrame& pad = pad_.frame();
    return pad.pull > 0.1 || pad.push > 0.1 || std::any_of(pad.down.begin(), pad.down.end(), [](bool down) { return down; });
}

bool GameApp::updateEntrance(double dt, bool pressed) {
    if (letGoFirst_) letGoFirst_ = anythingHeld();
    if (!entranceOn()) return false;
    for (const bool down : pad_.frame().pressed) pressed = pressed || down;
    pressed = pressed || ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Space, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    if (entranceDrawn_) entranceFor_ += dt; // Not while it is still being painted
    const bool friendPlays = online_ && mc_.phase() == TurnPhase::Simulating;
    if (!pressed && !friendPlays && entranceFor_ < card::kEntrance) return false;
    entranceFor_ = -1.0;
    letGoFirst_ = pressed;
    return pressed;
}

void GameApp::drawEntrance() {
    const MatchConfig& played = lagging() ? afterLag_ : mc_.config();
    const ui::CardFace mine = myCard(played.ruleset);
    ui::Menus::EntranceScreen m{mine, nullptr, {}, {}, std::string(text::modeName(played.ruleset)) + "  ·  " + ui::roomSettings(played), entranceFor_};
    m.name = playerNames()[1];
    if (careerRival_ >= 0) m.line = tr(career::rivals()[static_cast<std::size_t>(careerRival_)].intro);
    if (ranked_) m.rank = rank::placeOf(rankedAt_);
    std::optional<ui::CardFace> theirs;
    if (online_) m.theirs = &theirs.emplace(friendCard(played.ruleset));
    const float width = ui::entranceLayout(static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()), gui_.scale(), online_ != nullptr).mine.w;
    const bool ready = cards_.ready(mine, width); // Both are asked, so that both are painted at once
    entranceDrawn_ = (!theirs || cards_.ready(*theirs, width)) && ready;
    if (entranceDrawn_) menus_.drawEntrance(m, cards_, gui_);
}

bool GameApp::winCardReady() {
    const float s = gui_.scale();
    return cards_.ready(myCard(mc_.config().ruleset), ui::winLayout(static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()), s, ui::Menus::resultWidth(true, s)).card.w);
}

bool GameApp::cardAtResult() const {
    return mc_.phase() == TurnPhase::MatchOver && !lagging() && !drilling() && cardSeat() >= 0 && mc_.matchWinner() == cardSeat();
}

void GameApp::setUpCardPicture() {
    using card::Part;
    for (auto& r : progress_.rivals) r = {1, 1, true, true};
    cardBook_.deeds = (1u << items::kDeeds) - 1u;
    records_ = {.bestRun = 9, .highBreak = 87, .played = 142, .won = 91, .racksCleared = 12};
    for (int i = 0; i < card::kShotsKept; ++i) { // An ordinary good evening
        card::Shot s{};
        s.breakShot = i % 9 == 0;
        s.balls = s.breakShot ? 1 + (i / 9) % 2 : 0;
        s.tried = !s.breakShot && i % 7 != 0;
        s.far = i % 3 == 0;
        s.made = s.tried && (s.far ? i % 5 < 3 : i % 5 < 4);
        s.matchPoint = i % 6 == 0;
        s.next = s.made || !s.tried ? (i % 8 < 5 ? card::Shot::Next::Potted : card::Shot::Next::Missed) : card::Shot::Next::None;
        cardBook_.shots.add(s);
    }
    settings_.card = {card::itemIndex(Part::Frame, "gold"), 0, card::titleFor(items::Deed::RackRunner), 0, 0};
    const cues::Choice cue = cues::parseChoice(opts_.cue.empty() ? "crown" : opts_.cue).value_or(cues::Choice{});
    settings_.cues = {cue.style, cue.style, cue.style, cue.style};
    settings_.onlineName = text::chinese() ? "你的名字" : "Your name";
    gui_.setNames(settings_.onlineName);
    if (screen_ != Screen::Card) { // At the table: still, at a good moment
        if (opts_.overlay == "entrance") {
            startCareerMatch(9); // Captain Sable
            startEntrance(card::Begins::New);
            entranceFor_ = 2.0;
        }
        return;
    }
    openCard();
    const auto show = [&](Part part, int item) {
        ui::chooseCardPart(holdings(), settings_.card, cardShown_, part);
        ui::chooseCardItem(holdings(), settings_.card, cardShown_, item);
    };
    show(Part::Frame, settings_.card[0]);
    if (opts_.overlay == "card_back") menus_.openCard(true);
    if (opts_.overlay == "card_backgrounds") show(Part::Background, card::itemIndex(Part::Background, "spotlight"));
    struct Pair { std::string_view overlay, frame, background; };
    for (const Pair& p : {Pair{"card_rank", "rank", "rank"}, {"card_ink", "gold", "ink"}, {"card_koi", "rank", "koi"}, {"card_sky", "rank", "sky"}, {"card_blossom", "lacquer", "blossom"}, {"card_thunder", "rank", "thunder"}})
        if (opts_.overlay == p.overlay) {
            rank_ = {.points = opts_.overlay == "card_rank" ? 1890 : 1220, .inARow = 2, .played = 40, .won = 28};
            for (const Part part : {Part::Frame, Part::Background}) settings_.card[static_cast<std::size_t>(part)] = card::itemIndex(part, part == Part::Frame ? p.frame : p.background);
            for (const Part part : {Part::Frame, Part::Background}) purse_.bought.add(items::word(card::thing(part, settings_.card[static_cast<std::size_t>(part)])));
            show(Part::Background, settings_.card[1]);
        }
    if (opts_.overlay == "card_titles") show(Part::Title, card::titleFor(items::Deed::GiantKiller));
    if (opts_.overlay == "card_balls") show(Part::Ball, card::itemIndex(Part::Ball, "gold8"));
    if (opts_.overlay == "card_entrances") show(Part::Entrance, card::itemIndex(Part::Entrance, "crowned"));
}

} // namespace snooker::app
