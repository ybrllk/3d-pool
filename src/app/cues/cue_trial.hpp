#pragma once

// "Try on table": the practice game a cue is tried in. Raylib-free and unit-tested.

#include "app/cues/cue_styles.hpp"
#include "app/moments/positions.hpp"
#include "app/ui/home_model.hpp"

namespace snooker::cues {

// The game last chosen, as practice; a snooker cue is tried at Snooker, the others never are.
ui::StartChoice trialChoice(Type type, ui::StartChoice last);

// A full rack for the break cue, and balls spread as by a break for the others.
moments::Position trialTable(Type type, const MatchConfig& practice);

} // namespace snooker::cues
