#include "app/story/telling.hpp"

#include <algorithm>
#include <utility>

namespace snooker::story {

const std::vector<Line>* linesAt(int story, const Place& p) {
    const Story& s = stories()[static_cast<std::size_t>(story)];
    const Chapter& c = s.chapters[static_cast<std::size_t>(p.chapter)];
    const Option& o = c.options[static_cast<std::size_t>(std::clamp(p.option, 0, static_cast<int>(c.options.size()) - 1))];
    switch (p.page) {
        case Page::Scene: return &c.scene;
        case Page::Before: return &o.before;
        case Page::After: return &o.after;
        case Page::EndScene: return &s.endings[static_cast<std::size_t>(p.ending)].scene;
        default: return nullptr;
    }
}

const std::vector<Line>* Telling::lines() const { return linesAt(story_, place_); }

const Line* Telling::line() const {
    const auto* all = lines();
    return all && place_.line < static_cast<int>(all->size()) ? &(*all)[static_cast<std::size_t>(place_.line)] : nullptr;
}

void Telling::turn(Page page) {
    place_.page = page;
    place_.line = 0;
    if (const auto* all = lines(); all && all->empty()) skip();
}

void Telling::toPath(const Progress& progress) {
    const Place kept = progress.places[static_cast<std::size_t>(story_)];
    place_ = {};
    place_.chapter = kept.page != Page::Path ? kept.chapter : std::min(progress.next(story_), kChapters - 1);
}

void Telling::mark(const Progress& progress, int chapter) {
    if (place_.page == Page::Path && chapter >= 0 && chapter < kChapters && progress.open(story_, chapter)) place_.chapter = chapter;
}

void Telling::play(const Progress& progress) {
    const ChapterRecord& r = progress.at(story_, place_.chapter);
    place_.option = 0;
    if (r.bout > 0) { // Between two matches
        place_.option = r.choice;
        turn(Page::Card);
    } else {
        turn(Page::Scene);
    }
}

bool Telling::goesOn(const Progress& progress) const {
    const Place& kept = progress.places[static_cast<std::size_t>(story_)];
    if (kept.page != Page::Path && kept.chapter == place_.chapter) return true;
    if (progress.at(story_, place_.chapter).bout > 0) return true;
    return place_.chapter == kChapters - 1 && progress.at(story_, place_.chapter).won && !progress.finished(story_); // The end is still to be chosen
}

void Telling::goOn(const Progress& progress) {
    const Place& kept = progress.places[static_cast<std::size_t>(story_)];
    if (kept.page != Page::Path && kept.chapter == place_.chapter) place_ = kept;
    else if (progress.at(story_, place_.chapter).bout > 0) play(progress);
    else if (goesOn(progress)) turn(Page::EndChoice);
}

void Telling::next() {
    if (const auto* all = lines(); all && place_.line + 1 < static_cast<int>(all->size())) ++place_.line;
    else skip();
}

void Telling::skip() {
    switch (place_.page) {
        case Page::Scene:
            if (chapter().options.size() > 1) turn(Page::Choice);
            else turn(Page::Before);
            break;
        case Page::Before: turn(Page::Card); break;
        case Page::After:
            if (place_.chapter == kChapters - 1) turn(Page::EndChoice);
            else place_ = {.chapter = place_.chapter + 1};
            break;
        case Page::EndScene: turn(Page::End); break;
        case Page::End: place_ = {.chapter = place_.chapter}; break;
        case Page::Path:
        case Page::Choice:
        case Page::Card:
        case Page::EndChoice: break; // These ask for more than going on
    }
}

void Telling::choose(int which) {
    if (which < 0 || which > 1) return;
    if (place_.page == Page::Choice) {
        place_.option = which;
        turn(Page::Before);
    } else if (place_.page == Page::EndChoice) {
        place_.ending = which;
        turn(Page::EndScene);
    }
}

void Telling::atCard(int option) {
    place_.option = option;
    turn(Page::Card);
}

void Telling::otherEnding() {
    if (place_.page == Page::End) turn(Page::EndChoice);
}

void Telling::won() { turn(Page::After); }

Turning::Does Turning::update(bool down, double dt) {
    since_ += dt;
    const bool was = std::exchange(down_, down);
    if (!down) {
        letGo_ = true;
        held_ = 0.0;
        return Does::Nothing;
    }
    if (!letGo_) return Does::Nothing;
    if (!was) {
        held_ = 0.0;
        return Does::Next;
    }
    const double before = std::exchange(held_, held_ + dt);
    return before < kHold && held_ >= kHold ? Does::Skip : Does::Nothing;
}

} // namespace snooker::story
