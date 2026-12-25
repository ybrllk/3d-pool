#pragma once

// The test account (--dev): every cue, cloth and card item is owned, every rival and chapter is open, and there is
// Chalk to spend. It keeps files of its own, so the player's progress stays as it is. Only builds made for testing
// have it (CMake: POOL_DEV_ACCOUNT); in a game for sale it would give everything away. Raylib-free and unit-tested.

#include "app/career/progress.hpp"
#include "app/story/progress.hpp"

#include <filesystem>

namespace snooker::app {

#ifdef POOL_DEV_ACCOUNT
inline constexpr bool kDevAccount = true;
#else
inline constexpr bool kDevAccount = false;
#endif

std::filesystem::path accountDir(const std::filesystem::path& userDir, bool dev);

// What it starts with.
inline constexpr int kDevChalk = 100'000;
career::Progress devCareer(); // Everyone beaten once, no harder star won
story::Progress devStories(); // Every chapter skipped as far as the last

} // namespace snooker::app
