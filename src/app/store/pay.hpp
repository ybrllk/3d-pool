#pragma once

// What playing pays in Chalk. Raylib-free and unit-tested.

#include "app/career/progress.hpp"
#include "app/rank/rank.hpp"
#include "app/store/purse.hpp"
#include "app/training/progress.hpp"
#include "core/match_controller.hpp"

#include <optional>

namespace snooker::store {

// A finished rack, from one player's side.
struct Rack {
    MatchConfig match{};
    bool online = false;   // Against a friend, who sits at another PC
    bool won = false;
    bool cleared = false;  // As for the title Rack Runner
    int highBreak = 0;     // Snooker
    int balls = 0;         // Potted fairly by this player
    bool byOwnPot = false; // Won with it, not by the other's foul
    bool shortened = false; // It began half played, as in some chapters
    bool givenUp = false;  // By either
    std::optional<rank::Tier> ranked{}; // A ranked match, by the tier it is played in
};
Rack finishedRack(const MatchController& match, int seat, bool online, bool cleared);

struct RackPay {
    int rack = 0, clearance = 0, bigBreak = 0;
    int sum() const { return rack + clearance + bigBreak; }
};
// A lost rack pays by the balls potted in it, and so does one that a friend threw away: otherwise the quickest
// way to Chalk would be to lose. Nothing in practice, with two at one PC, or for a rack given up.
RackPay payFor(const Rack& r);

// Puts it in the purse. False, and nothing is paid, when that rack of that match was paid before: it was
// played again, or the match was continued from before its end.
bool bookRack(Purse& purse, uint64_t match, int rack, int chalk);

inline constexpr int kChapterChalk = 40;
// What has come new of the rewards that are paid once.
struct OnceOnly {
    int stars = 0, lessons = 0, drillStars = 0, chapters = 0;
    int sum() const { return 15 * stars + 10 * (lessons + drillStars) + kChapterChalk * chapters; }
};
OnceOnly bookOnceOnly(Purse& purse, const career::Progress& career, const training::Progress& trained, int storyChapters);

} // namespace snooker::store
