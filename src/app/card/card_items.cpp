#include "app/card/card_items.hpp"

#include "app/career/rivals.hpp"

#include <algorithm>

namespace snooker::card {

namespace {

using items::Deed;
using items::How;
using items::Need;

constexpr int kSable = 2 * career::kRivalsPerStage - 1, kYun = career::kRivals - 1; // The bosses of the City League and the Masters
constexpr Need by(Deed d) { return {How::Deed, static_cast<int>(d)}; }

constexpr std::array kFrames{
    Item{"plain", "frame|Plain", {}},
    Item{"walnut", "Walnut", {How::Chalk, 250}},
    Item{"rail", "Rail", {How::Chalk, 400}},
    Item{"silver", "Silver", {How::Boss, kSable}},
    Item{"gold", "Gold", {How::Boss, kYun}},
    Item{"brass", "Brass lamp", {How::Story, 0}},
    Item{"mended", "Mended", {How::Story, 3}},
    Item{"porcelain", "Porcelain", {How::Gold, 20}},
    Item{"neon", "Neon tube", {How::Gold, 20}},
    Item{"rank", "Rank", {}},
    Item{"lacquer", "Lacquer", {How::Chalk, 400}},
    Item{"glass", "Cut glass", {How::Gold, 20}},
    Item{"scales", "Golden scales", {How::Gold, 20}},
};
constexpr std::array kBackgrounds{
    Item{"red", "Club red", {}},
    Item{"green", "Table green", {}},
    Item{"night", "Night blue", {How::Chalk, 200}},
    Item{"rack", "The rack", {How::Chalk, 300}},
    Item{"chalkdust", "Chalk dust", {How::Chalk, 300}},
    Item{"spotlight", "Spotlight", {How::Stars, career::kRivals * 3}},
    Item{"firstlight", "First light", {How::Story, 1}},
    Item{"quietroom", "Quiet room", {How::Story, 5}},
    Item{"lanterns", "Lantern street", {How::Gold, 20}},
    Item{"city", "City at night", {How::Gold, 20}},
    Item{"rank", "Rank banner", {}},
    Item{"ink", "Ink mountains", {How::Chalk, 400}},
    Item{"sky", "Falling stars", {How::Chalk, 400}},
    Item{"blossom", "Plum blossom", {How::Gold, 20}},
    Item{"thunder", "Thunder", {How::Gold, 20}},
    Item{"koi", "Koi pond", {How::Gold, 20}},
};
constexpr std::array kTitleItems{
    Item{"newhere", "New Here", {}},
    Item{"champion", "Champion", by(Deed::Champion)},
    Item{"rackrunner", "Rack Runner", by(Deed::RackRunner)},
    Item{"century", "Century Maker", by(Deed::Century)},
    Item{"cleanhands", "Clean Hands", by(Deed::CleanHands)},
    Item{"biggold", "title|Big Gold", by(Deed::BigGold)},
    Item{"giantkiller", "Giant Killer", by(Deed::GiantKiller)},
    Item{"comeback", "Comeback Kid", by(Deed::Comeback)},
    Item{"straightshooter", "Straight Shooter", by(Deed::StraightShooter)},
    Item{"keeper", "Keeper of the Hall", {How::Story, 0}},
    Item{"earlybird", "Early Bird", {How::Story, 1}},
    Item{"nobody", "Nobody", {How::Story, 2}},
    Item{"secondwind", "Second Wind", {How::Story, 3}},
    Item{"localnow", "Local Now", {How::Story, 4}},
    Item{"donotdisturb", "Do Not Disturb", {How::Story, 5}},
    Item{"nightowl", "Night Owl", {How::Chalk, 100}},
    Item{"chalkthief", "Chalk Thief", {How::Chalk, 100}},
    Item{"loudbreaker", "Loud Breaker", {How::Chalk, 100}},
    Item{"onemore", "Just One More", {How::Chalk, 100}},
    Item{"tablehog", "Table Hog", {How::Chalk, 150}},
    Item{"luckybounce", "Lucky Bounce", {How::Chalk, 150}},
    Item{"blamescloth", "Blames the Cloth", {How::Chalk, 150}},
    Item{"sincelunch", "Undefeated Since Lunch", {How::Chalk, 150}},
};
constexpr std::array kBalls{ // The 8 first, the ball of the game's name
    Item{"8", "The {0}", {}},  Item{"1", "The {0}", {}},  Item{"2", "The {0}", {}},  Item{"3", "The {0}", {}},  Item{"4", "The {0}", {}},
    Item{"5", "The {0}", {}},  Item{"6", "The {0}", {}},  Item{"7", "The {0}", {}},  Item{"9", "The {0}", {}},  Item{"10", "The {0}", {}},
    Item{"11", "The {0}", {}}, Item{"12", "The {0}", {}}, Item{"13", "The {0}", {}}, Item{"14", "The {0}", {}}, Item{"15", "The {0}", {}},
    Item{"dots", "Six dots", {How::Chalk, 150}},
    Item{"marble", "Marble", {How::Chalk, 250}},
    Item{"moon", "Moon", {How::Chalk, 250}},
    Item{"black", "Snooker black", by(Deed::Century)},
    Item{"gold8", "Gold 8", {How::Boss, kYun}},
    Item{"blank", "No number", {How::Story, 2}},
    Item{"twosides", "Two sides", {How::Story, 4}},
    Item{"porcelain", "Porcelain", {How::Gold, 20}},
};
constexpr std::array kEntrances{
    Item{"shine", "Shine", {}},
    Item{"ballfirst", "Ball first", {}},
    Item{"chalkcloud", "Chalk cloud", {How::Chalk, 300}},
    Item{"thebreak", "The break", {How::Chalk, 400}},
    Item{"crowned", "Crowned", {How::Boss, kYun}},
    Item{"neon", "Neon flicker", {How::Gold, 20}},
    Item{"lanterns", "Lanterns", {How::Gold, 20}},
};

} // namespace

std::span<const Item> itemsOf(Part part) {
    switch (part) {
        case Part::Frame: return kFrames;
        case Part::Background: return kBackgrounds;
        case Part::Title: return kTitleItems;
        case Part::Ball: return kBalls;
        case Part::Entrance: return kEntrances;
    }
    return kFrames;
}

int itemIndex(Part part, std::string_view id) {
    const auto all = itemsOf(part);
    const auto it = std::find_if(all.begin(), all.end(), [id](const Item& i) { return i.id == id; });
    return it == all.end() ? 0 : static_cast<int>(it - all.begin());
}

std::string itemName(Part part, int item) {
    const auto all = itemsOf(part);
    if (item < 0 || item >= static_cast<int>(all.size())) item = 0;
    const Item& it = all[static_cast<std::size_t>(item)];
    return text::trf(it.name, {std::string(it.id)}); // Only the numbered balls have a place for it
}

bool isSkill(int title) {
    const auto all = itemsOf(Part::Title);
    if (title < 0 || title >= static_cast<int>(all.size())) return false;
    const How how = all[static_cast<std::size_t>(title)].need.how;
    return how == How::Deed || how == How::Story;
}

int titleFor(items::Deed deed) {
    const auto all = itemsOf(Part::Title);
    const auto it = std::find_if(all.begin(), all.end(), [deed](const Item& i) { return i.need.how == How::Deed && i.need.value == static_cast<int>(deed); });
    return it == all.end() ? 0 : static_cast<int>(it - all.begin());
}

const char* partName(Part part) {
    using text::tr;
    switch (part) {
        case Part::Frame: return tr("card|Frame");
        case Part::Background: return tr("card|Background");
        case Part::Title: return tr("card|Title");
        case Part::Ball: return tr("card|Ball");
        case Part::Entrance: return tr("card|Entrance");
    }
    return "";
}

std::optional<std::pair<Part, int>> itemNamed(std::string_view word) {
    for (int p = 0; p < kParts; ++p) {
        const auto part = static_cast<Part>(p);
        for (int i = 0; i < static_cast<int>(itemsOf(part).size()); ++i)
            if (items::word(thing(part, i)) == word) return std::pair{part, i};
    }
    return std::nullopt;
}

items::Thing thing(Part part, int item) {
    static constexpr std::array<std::string_view, kParts> kWords{"frame", "background", "title", "ball", "entrance"}; // Saved: never change one
    return {kWords[static_cast<std::size_t>(part)], itemsOf(part)[static_cast<std::size_t>(item)].id};
}

bool owned(const items::Holdings& mine, Part part, int item) {
    return items::has(mine, itemsOf(part)[static_cast<std::size_t>(item)].need, thing(part, item));
}

Look known(Look look) {
    for (int p = 0; p < kParts; ++p)
        if (int& i = look[static_cast<std::size_t>(p)]; i < 0 || i >= static_cast<int>(itemsOf(static_cast<Part>(p)).size())) i = 0;
    return look;
}

Look usable(const items::Holdings& mine, Look chosen) {
    chosen = known(chosen);
    for (int p = 0; p < kParts; ++p) {
        int& i = chosen[static_cast<std::size_t>(p)];
        if (!owned(mine, static_cast<Part>(p), i)) i = 0;
    }
    return chosen;
}

} // namespace snooker::card
