// The stories in the game: their pages, a chapter's match from its start to its result, and their file.
#include "app/game_app.hpp"

#include "app/story/people.hpp"
#include "app/text/strings.hpp"
#include "app/user_files.hpp"

#include <algorithm>
#include <utility>

namespace snooker::app {

using story::Page;
using text::tr;
using text::trf;

void GameApp::loadStories(bool automated) {
    if (!opts_.storiesPath.empty()) storiesPath_ = opts_.storiesPath;
    else if (!automated) storiesPath_ = story::progressFile(userDir());
    if (storiesPath_.empty()) return;
    bool unreadable = false, fromBackup = false;
    if (firstTestRun(storiesPath_)) story::saveProgress(devStories(), storiesPath_);
    stories_ = story::loadProgress(storiesPath_, &unreadable, &fromBackup);
    sayRead(unreadable, fromBackup, "Your stories file could not be read. It was kept, and new stories started.");
}

void GameApp::saveStories() {
    if (!std::exchange(storiesDirty_, false) || storiesPath_.empty()) return;
    if (!story::saveProgress(stories_, storiesPath_)) toast(tr("Your stories could not be saved"), ui::ToastKind::Warning, 6.0);
}

// ------------------------------------------------------------------------------------------- the pages
void GameApp::openStories() {
    screen_ = Screen::Stories;
    cam_.setMode(input::CameraMode::FreeOrbit);
    storyScreens_.turned();
}

void GameApp::openStory(int which) {
    storyShown_ = which;
    telling_ = story::Telling(which, stories_);
    showStory();
}

void GameApp::showStory() {
    screen_ = Screen::Story;
    cam_.setMode(input::CameraMode::FreeOrbit);
    storyScreens_.turned();
    layStoryTable();
}

// Where the player is, to go on there. On the path and after the end there is nothing to go on with.
void GameApp::keepPlace() {
    story::Place& kept = stories_.places[static_cast<std::size_t>(telling_.story())];
    const story::Place now = telling_.page() == Page::Path || telling_.page() == Page::End ? story::Place{} : telling_.place();
    const bool turned = now.page != kept.page || now.chapter != kept.chapter;
    storiesDirty_ = storiesDirty_ || now != kept;
    kept = now;
    if (turned) saveStories(); // Lines are written down when the player leaves
}

bool GameApp::storiesMove() const { return settings_.animations && opts_.screenshot.empty(); }
bool GameApp::storyTable() const { return screen_ == Screen::Story && telling_.page() != Page::Path && telling_.page() != Page::End; }

story::At GameApp::nextStoryMatch() const { return story::nextMatch(stories_, telling_.story(), telling_.chosen(), telling_.place().option); }

const moments::SavedMatch* GameApp::keptStoryMatch() const {
    return savedStory_ && savedStory_->story && savedStory_->story->at == nextStoryMatch() ? &*savedStory_ : nullptr;
}

// Behind a scene lies the table of its match.
void GameApp::layStoryTable() {
    if (!storyTable()) return;
    const story::At at = nextStoryMatch();
    const bool played = telling_.page() >= Page::After; // As the match left it
    if (laid_ && laid_->story == at.story && laid_->chapter == at.chapter && (played || (*laid_ == at && !storyResult_))) return;
    const ui::ToastQueue said = toasts_;
    exercise_.reset();
    careerRival_ = -1, ranked_ = false;
    leaveStoryMatch();
    const MatchConfig before = mc_.config();
    if (const story::Bout* b = story::boutAt(at)) {
        const MatchConfig cfg = story::matchFor(*b, b->skill, matchSeed());
        mc_.resumeMatch(cfg, story::startOf(*b, cfg));
    } else {
        mc_.startMatch(story::Solo::match(matchSeed()));
    }
    matchBegan(before);
    laid_ = at;
    toasts_ = said;
}

void GameApp::drawStoriesScreen() {
    storyScreens_.setCovered(showControls_ || showPositions_);
    storyScreens_.setMoving(storiesMove());
    const int was = storyShown_;
    const ui::StoryActions a = storyScreens_.drawStories(stories_, storyShown_, cards_, gui_);
    if (storyShown_ != was) audio_.play(audio::Sfx::UiTick, 0.5);
    if (a.open) {
        openStory(storyShown_);
        audio_.play(audio::Sfx::UiConfirm, 0.7);
    } else if (a.ladder) {
        openCareer();
    } else if (a.home) {
        goBack();
    }
}

void GameApp::drawStoryPage() {
    storyScreens_.setCovered(showControls_ || showPositions_);
    storyScreens_.setMoving(storiesMove());
    std::optional<ui::CardFace> prize;
    if (telling_.page() == Page::End) prize = storyPrize();
    gui_.setNames(settings_.onlineName);
    const ui::StoryActions a = storyScreens_.drawPage({telling_, stories_, keptStoryMatch(), prize ? &*prize : nullptr, storyPrizeNew_}, cards_, gui_);
    const Page page = telling_.page();
    const auto sound = [this](audio::Sfx s) { audio_.play(s, 0.6); };
    if (a.back) return goBack();
    if (page == Page::Path) {
        if (a.choose) telling_.mark(stories_, *a.choose);
        if (a.again) startChapterAgain();
        else if (a.play && telling_.goesOn(stories_)) telling_.goOn(stories_);
        else if (a.play) telling_.play(stories_);
        if (!a.play && !a.again) return;
        sound(audio::Sfx::UiConfirm);
    } else if (a.start) {
        return startStoryMatch(true);
    } else if (a.choose) {
        telling_.choose(*a.choose);
        sound(audio::Sfx::UiConfirm);
    } else if (a.other) {
        telling_.otherEnding();
        sound(audio::Sfx::UiConfirm);
    } else if (a.next && page == Page::End) {
        telling_.toPath(stories_);
        return openStories();
    } else if (a.next) {
        telling_.next();
        sound(audio::Sfx::UiTick);
    } else if (a.skip) {
        telling_.skip();
        sound(audio::Sfx::UiConfirm);
    } else {
        return;
    }
    if (telling_.page() == Page::End && page != Page::End) {
        storyPrizeNew_ = story::end(stories_, telling_.story(), telling_.place().ending);
        storiesDirty_ = true;
        saveStories();
    }
    keepPlace();
    layStoryTable();
}

// The chapter anew: what was left of it is forgotten.
void GameApp::startChapterAgain() {
    story::ChapterRecord& r = stories_.at(telling_.story(), telling_.chosen());
    r.bout = 0;
    r.fouled = r.starred = false;
    storiesDirty_ = true;
    if (savedStory_ && savedStory_->story && savedStory_->story->at.story == telling_.story() && savedStory_->story->at.chapter == telling_.chosen()) {
        savedStory_.reset();
        storyFile_.forget();
    }
    laid_.reset(); // Its table too
    telling_.play(stories_);
}

ui::CardFace GameApp::storyPrize() const {
    ui::CardFace face = myCard(choice_.mode);
    for (const std::string_view word : {telling_.what().prize, telling_.what().prizeTitle})
        if (const auto item = card::itemNamed(word)) face.look[static_cast<std::size_t>(item->first)] = item->second;
    return face;
}

// ------------------------------------------------------------------------------------------- the match
void GameApp::leaveStoryMatch() {
    storyMatch_.reset();
    solo_.reset();
    storyResult_.reset();
    laid_.reset();
}

// The next one of the chapter told, or the one that was left.
void GameApp::startStoryMatch(bool goOn) {
    const story::At at = nextStoryMatch();
    const story::Bout* b = story::boutAt(at);
    const moments::SavedMatch* kept = goOn && b ? keptStoryMatch() : nullptr;
    exercise_.reset();
    careerRival_ = -1, ranked_ = false;
    leaveStoryMatch();
    const MatchConfig before = mc_.config();
    if (!b) {
        const story::Chapter& c = story::chapterAt(at);
        solo_.emplace(StorySolo{at, story::Solo(c.alone, c.third.value)});
        mc_.startMatch(story::Solo::match(matchSeed()));
    } else if (kept) {
        storyMatch_ = kept->story;
        mc_.resumeMatch(kept->config, kept->at);
    } else {
        storyMatch_ = story::Watch{.at = at, .skill = story::skillOf(*b, stories_.at(at.story, at.chapter))};
        const MatchConfig cfg = story::matchFor(*b, storyMatch_->skill, matchSeed());
        mc_.resumeMatch(cfg, story::startOf(*b, cfg));
    }
    matchBegan(before);
    laid_ = at;
    if (kept) {
        goOnFrom(*kept);
    } else {
        prevTableOpen_ = mc_.rulesState().tableOpen; // Old news
        faceBallOn();
    }
    if (solo_) solo_->tries.begun(mc_);
    paused_ = false;
    letGoFirst_ = true; // What pressed the button is not for the table
    enterTable();
}

void GameApp::trackSolo(double dt) {
    if (!solo_ || storyResult_) return;
    switch (solo_->tries.observe(mc_, dt, mc_.replay().isPlaying())) {
        case story::Solo::Event::None: break;
        case story::Solo::Event::Scored: break;
        case story::Solo::Event::Reached: {
            const int points = solo_->tries.points(), third = story::chapterAt(solo_->at).third.value;
            toast(solo_->tries.visit() >= third ? std::string(tr("Chapter won")) : trf("{0} points: the chapter is won. Now for {1}", {std::to_string(points), std::to_string(third)}),
                  ui::ToastKind::Moment, 4.0);
            audio_.play(audio::Sfx::UiConfirm, 0.7);
            break;
        }
        case story::Solo::Event::Missed:
            if (solo_->tries.visit() > 0) toast(trf("{0} in this visit", {std::to_string(solo_->tries.visit())}), ui::ToastKind::Info, 1.6);
            break;
        case story::Solo::Event::SetUp: {
            const MatchConfig before = mc_.config();
            const StorySolo now = *solo_;
            mc_.startMatch(story::Solo::match(matchSeed()));
            matchBegan(before);
            solo_ = now;
            solo_->tries.begun(mc_);
            faceBallOn();
            break;
        }
        case story::Solo::Event::Finished: bookStory(solo_->at, solo_->tries.result()); break;
    }
}

// The hero alone is left: tries are not kept, but a chapter that is won is.
void GameApp::putSoloAway() {
    if (!solo_ || storyResult_) return;
    for (int i = 0; i < 60 * 60 && mc_.phase() == TurnPhase::Simulating; ++i) mc_.update(1.0 / 60.0);
    solo_->tries.observe(mc_, 0.0, true);
    if (solo_->tries.reached()) bookStory(solo_->at, solo_->tries.result());
}

void GameApp::bookStory(const story::At& at, const story::Result& result) {
    const story::News news = story::record(stories_, at.story, at.chapter, at.option, result);
    storyBooked_ = at;
    storyNews_ = news;
    storyResult_ = ui::storyResult(at, stories_, news, result.won);
    if (telling_.story() != at.story || telling_.chosen() != at.chapter) openStoryAt(at);
    if (news.next == story::News::Next::Won) telling_.won();
    storiesDirty_ = true;
    keepPlace(); // Closed now, the story goes on from here
    saveStories();
    payOnceOnly("+{0} Chalk for your stories");
}

void GameApp::openStoryAt(const story::At& at) {
    telling_ = story::Telling(at.story, stories_);
    telling_.mark(stories_, at.chapter);
    telling_.atCard(at.option);
}

void GameApp::storyActions(const ui::MenuActions& a) {
    const int which = telling_.story(), chapter = telling_.chosen();
    if (a.newMatch) {
        startStoryMatch(false);
    } else if (a.easierRival) {
        const std::string rival = playerNames()[1];
        story::ease(stories_, which, chapter);
        storiesDirty_ = true;
        saveStories();
        startStoryMatch(false);
        toast(trf("{0} is a little easier now", {rival}), ui::ToastKind::Info, 3.0);
    } else if (a.goOnWithout) {
        story::goOn(stories_, which, chapter);
        stories_.places[static_cast<std::size_t>(which)] = {};
        storiesDirty_ = true;
        saveStories();
        openStory(which);
    } else if (a.storyOn) {
        showStory();
    } else if (a.storyPath) {
        openStory(which);
    }
}

// ------------------------------------------------------------------------------------------- pictures
void GameApp::setUpStoryPicture() {
    const int which = std::clamp(opts_.story, 0, static_cast<int>(story::stories().size()) - 1);
    const std::string& o = opts_.overlay;
    storyShown_ = which;
    settings_.onlineName = text::chinese() ? "你的名字" : "Your name";
    const auto win = [&](int chapters) {
        for (int c = 0; c < chapters; ++c) stories_.at(which, c) = {.won = true, .clean = c % 2 == 0, .third = c % 3 == 0};
    };
    if (o == "story") return openStories();
    const auto& all = story::stories()[static_cast<std::size_t>(which)].chapters;
    const auto two = std::find_if(all.begin(), all.end(), [](const story::Chapter& c) { return c.options.size() > 1; });
    const int fork = static_cast<int>(two - all.begin());
    int at = opts_.chapter > 0 ? opts_.chapter - 1 : o == "story_ending" || o == "story_end" ? story::kChapters : o == "story_scene" ? 2 : o == "story_choice" ? fork : 4;
    win(at);
    openStory(which);
    if (o == "story_path") return;
    if (o == "story_ending" || o == "story_end") {
        telling_.goOn(stories_);
        if (o == "story_end") {
            telling_.choose(0);
            telling_.skip();
            storyPrizeNew_ = story::end(stories_, which, 0);
        }
    } else {
        telling_.play(stories_);
        if (o == "story_scene") telling_.next();
        else telling_.skip();
        if (telling_.page() == Page::Choice && o != "story_choice") telling_.choose(0);
        while (telling_.page() == Page::Before) telling_.skip();
    }
    layStoryTable();
    if (o == "story_match" || o == "story_result" || o == "story_lost") startStoryMatch(false);
    if (o == "story_result" || o == "story_lost") {
        if (o == "story_lost") stories_.at(which, telling_.chosen()).losses = 2;
        winReplays_ = false;
        if (solo_) bookStory(solo_->at, {o == "story_result", true, false});
        else if (!playOn([&] { return storyResult_.has_value(); }, 4000000, o == "story_result" ? AIDifficulty::Pro : AIDifficulty::Easy)) TraceLog(LOG_WARNING, "No such moment came up");
        prevPhase_ = mc_.phase();
        prevTableOpen_ = mc_.rulesState().tableOpen;
        toasts_.clear();
    }
}

} // namespace snooker::app
