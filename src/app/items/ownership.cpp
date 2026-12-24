#include "app/items/ownership.hpp"

#include "app/career/rivals.hpp"
#include "app/text/strings.hpp"

namespace snooker::items {

using text::tr;
using text::trf;

namespace {

std::string beat(int rival) { return trf("Beat {0}", {tr(career::rivals()[static_cast<std::size_t>(rival)].name)}); }

std::string deedShort(Deed d) {
    switch (d) {
        case Deed::Champion: return beat(career::kRivals - 1);
        case Deed::RackRunner: return tr("Clear a rack");
        case Deed::Century: return tr("Break of 100");
        case Deed::CleanHands: return tr("Win without a foul");
        case Deed::BigGold: return tr("Score a Big Gold");
        case Deed::GiantKiller: return tr("Beat Pro");
        case Deed::Comeback: return tr("Win from two down");
        case Deed::StraightShooter: return tr("Every drill star");
    }
    return {};
}

} // namespace

bool has(const Holdings& mine, const Need& need) {
    switch (need.how) {
        case How::Free: return true;
        case How::Boss: return mine.career.stageCleared(career::stageOf(need.value));
        case How::Stars: return mine.career.stars() >= need.value;
        case How::Deed: return (mine.deeds & bit(static_cast<Deed>(need.value))) != 0;
        case How::Chalk:
        case How::Gold:
        case How::Story: break;
    }
    return false;
}

std::string howToGet(const Holdings& mine, const Need& need) {
    if (has(mine, need)) return {};
    switch (need.how) {
        case How::Free: break;
        case How::Boss: return beat(need.value);
        case How::Stars:
            return need.value == career::kRivals * 3 ? tr("Win every star") : trf("Win {0} stars", {std::to_string(need.value)});
        case How::Deed: return deedShort(static_cast<Deed>(need.value));
        case How::Chalk:
        case How::Gold: return tr("In the store soon");
        case How::Story: return tr("In a story soon");
    }
    return {};
}

std::string deedRule(Deed d) {
    switch (d) {
        case Deed::Champion: return tr("Beat Grandmaster Yun, the last rival of the career.");
        case Deed::RackRunner: return tr("In one visit, pot your seven balls and the 8, or at 9-ball all nine balls.");
        case Deed::Century: return tr("Make a break of 100 or more at snooker.");
        case Deed::CleanHands: return tr("Win a match of best of 3 or longer without a foul.");
        case Deed::BigGold: return tr("Win a rack with a Big Gold in Chinese 9-ball.");
        case Deed::GiantKiller: return tr("Beat the Pro computer, best of 3 or longer.");
        case Deed::Comeback: return tr("Win a match after being two racks behind.");
        case Deed::StraightShooter: return tr("Win all 36 stars in the drills.");
    }
    return {};
}

} // namespace snooker::items
