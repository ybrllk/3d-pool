#include "app/story/stories.hpp"

namespace snooker::story {

const std::vector<Story>& stories() {
    static const std::vector<Story> all{fourTables()};
    return all;
}

} // namespace snooker::story
