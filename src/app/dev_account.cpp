#include "app/dev_account.hpp"

namespace snooker::app {

std::filesystem::path accountDir(const std::filesystem::path& userDir, bool dev) { return dev ? userDir / "test-account" : userDir; }

career::Progress devCareer() {
    career::Progress p;
    for (career::RivalRecord& r : p.rivals) r.played = r.won = 1;
    return p;
}

story::Progress devStories() {
    story::Progress p;
    for (int s = 0; s < story::kStories; ++s)
        for (int c = 0; c + 1 < story::kChapters; ++c) p.at(s, c).passed = true;
    return p;
}

} // namespace snooker::app
