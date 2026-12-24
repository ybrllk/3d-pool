#include "app/story/stories.hpp"

namespace snooker::story {

const std::vector<Story>& stories() {
    static const std::vector<Story> all{fourTables(), nightShift(), noName(), otherHand(), newRules(), quietRoom()};
    return all;
}

std::vector<text::Key> titles() {
    std::vector<text::Key> all;
    for (const Story& s : stories()) {
        all.push_back(s.title);
        for (const Chapter& c : s.chapters) {
            all.push_back(c.title);
            for (const Option& o : c.options)
                if (o.label) all.push_back(*o.label);
        }
        for (const Ending& e : s.endings) all.insert(all.end(), {e.choice, e.title});
    }
    return all;
}

} // namespace snooker::story
