#pragma once

// The stories themselves, one file each.

#include "app/story/story.hpp"

namespace snooker::story {

Story fourTables();

std::vector<text::Key> titles(); // Everything of them that is set in the lettering of titles

} // namespace snooker::story
