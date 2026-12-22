#pragma once

// The game's public name, in one place: change it here and the window title, the title screen,
// the table's nameplates, the settings file header and the usage text follow.
// Never put a real maker's, federation's or competitor's name here or in any text the player
// sees; scripts/check_branding.py (run by ctest) fails the build's tests if one creeps in.
namespace snooker::app::brand {

inline constexpr const char* kName = "Black Eight";
inline constexpr const char* kTitle = "BLACK EIGHT";                           // Title screen
inline constexpr const char* kTagline = "CHINESE 8-BALL  ·  9-BALL  ·  SNOOKER"; // Under the title
inline constexpr const char* kNameplate = "BLACK EIGHT"; // Table plates (letters in glyphDistance)

} // namespace snooker::app::brand
