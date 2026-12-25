#include "app/items/ownership.hpp"

#include "app/career/rivals.hpp"
#include "app/rank/rank.hpp"
#include "app/story/story.hpp"
#include "app/text/strings.hpp"

#include <algorithm>
#include <utility>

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

std::string word(const Thing& t) {
    std::string w(t.kind);
    for (const std::string_view part : {t.id, t.type})
        if (!part.empty()) w.append(1, ':').append(part);
    return w;
}

bool Bought::has(const Thing& t) const { // Asked every frame of a match, so nothing is put together here
    const auto next = [](std::string_view& rest) {
        const std::size_t colon = rest.find(':');
        const std::string_view part = rest.substr(0, colon);
        rest = colon == std::string_view::npos ? std::string_view{} : rest.substr(colon + 1);
        return part;
    };
    return std::any_of(words_.begin(), words_.end(), [&](std::string_view w) { return next(w) == t.kind && next(w) == t.id && w == t.type; });
}

bool Bought::add(std::string word) {
    if (std::find(words_.begin(), words_.end(), word) != words_.end()) return false;
    words_.push_back(std::move(word));
    return true;
}

bool has(const Holdings& mine, const Need& need, const Thing& thing) {
    if (mine.everything) return true;
    switch (need.how) {
        case How::Free: return true;
        case How::Boss: return mine.career.stageCleared(career::stageOf(need.value));
        case How::Stars: return mine.career.stars() >= need.value;
        case How::Deed: return (mine.deeds & bit(static_cast<Deed>(need.value))) != 0;
        case How::Chalk: return mine.bought && mine.bought->has(thing);
        case How::Gold: return mine.golden && mine.golden->has(thing);
        case How::Rank: return static_cast<int>(rank::placeOf(mine.rank).tier) >= need.value;
        case How::Story: return (mine.stories >> need.value & 1u) != 0;
    }
    return false;
}

std::string howToGet(const Holdings& mine, const Need& need, const Thing& thing) {
    if (has(mine, need, thing)) return {};
    switch (need.how) {
        case How::Free: break;
        case How::Boss: return beat(need.value);
        case How::Stars:
            return need.value == career::kRivals * 3 ? tr("Win every star") : trf("Win {0} stars", {std::to_string(need.value)});
        case How::Deed: return deedShort(static_cast<Deed>(need.value));
        case How::Chalk: return trf("{0} Chalk", {std::to_string(need.value)});
        case How::Gold: return trf("{0} Golden Eights", {std::to_string(need.value)});
        case How::Rank: return trf("Reach {0}", {rank::tierName(static_cast<rank::Tier>(need.value))});
        case How::Story: {
            const auto& all = story::stories();
            const auto s = static_cast<std::size_t>(need.value);
            return s < all.size() ? trf("Finish {0}", {tr(all[s].title)}) : std::string();
        }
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
