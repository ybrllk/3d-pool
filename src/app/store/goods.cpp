#include "app/store/goods.hpp"

#include "app/card/card_items.hpp"
#include "app/career/looks.hpp"
#include "app/cues/cue_rack.hpp"

#include <algorithm>
#include <utility>

namespace snooker::store {

namespace {

using items::How;
using items::Thing;

int valueOf(const Thing& t) {
    const Good* g = find(items::word(t));
    return g ? g->need.value : 0;
}

int sum(const std::vector<Thing>& parts) {
    int n = 0;
    for (const Thing& t : parts) n += valueOf(t);
    return n;
}

// `price` of `whole` for the `left` of it, to the nearest step and at least one.
int share(int price, int whole, int left, How coin) {
    const int step = coin == How::Gold ? kGoldStep : 10;
    return std::clamp((2 * price * left + whole * step) / (2 * whole * step) * step, step, std::max(step, left));
}

bool isFour(const Offer& o) { return std::all_of(o.parts.begin(), o.parts.end(), [](const Thing& t) { return t.kind == "cue"; }); }

// These parts of the offer without its own price. In a set the cues are taken as all four.
int apart(const Offer& o, const std::vector<Thing>& parts) {
    if (isFour(o)) return sum(parts);
    std::vector<Thing> cues, others;
    for (const Thing& t : parts) (t.kind == "cue" ? cues : others).push_back(t);
    const int alone = sum(cues);
    if (cues.size() < 2) return alone + sum(others);
    const Offer four = allFour(cues::styleIndex(cues[0].id));
    return share(four.price, sum(four.parts), alone, four.coin) + sum(others);
}

Set make(std::string_view id, text::Key name, std::string_view style, std::vector<Thing> others, int price) {
    const int n = cues::styleIndex(style);
    Offer o = allFour(n);
    o.parts.insert(o.parts.end(), others.begin(), others.end());
    if (price > 0) o.price = price;
    return {id, name, n, std::move(o)};
}

} // namespace

const std::vector<Good>& goods() {
    static const std::vector<Good> list = [] {
        std::vector<Good> all;
        for (int s = 0; s < cues::kStyles; ++s)
            for (int t = 0; t < cues::kTypes; ++t) all.push_back({cues::thing(s, static_cast<cues::Type>(t)), cues::styles()[static_cast<std::size_t>(s)].need});
        for (int p = 0; p < card::kParts; ++p) {
            const auto part = static_cast<card::Part>(p);
            for (int i = 0; i < static_cast<int>(card::itemsOf(part).size()); ++i) all.push_back({card::thing(part, i), card::itemsOf(part)[static_cast<std::size_t>(i)].need});
        }
        for (int l = 0; l < career::kLooks; ++l) all.push_back({career::clothThing(l), career::cloths()[static_cast<std::size_t>(l)].need});
        return all;
    }();
    return list;
}

const Good* find(std::string_view word) {
    const auto it = std::find_if(goods().begin(), goods().end(), [word](const Good& g) { return items::word(g.thing) == word; });
    return it == goods().end() ? nullptr : &*it;
}

Offer one(const Thing& thing) {
    const Good* g = find(items::word(thing));
    if (!g || (g->need.how != How::Chalk && g->need.how != How::Gold)) return {};
    return {{thing}, g->need.how, g->need.value};
}

Offer allFour(int style) {
    Offer o{};
    for (int t = 0; t < cues::kTypes; ++t) {
        const Offer cue = one(cues::thing(style, static_cast<cues::Type>(t)));
        if (cue.parts.empty()) return {};
        o.parts.push_back(cue.parts[0]);
        o.coin = cue.coin;
    }
    o.price = o.coin == How::Gold ? 60 : 600;
    return o;
}

const std::vector<Set>& sets() {
    static const std::vector<Set> list{
        make("regular", "Club regular", "bluestain", {{"frame", "walnut"}, {"background", "chalkdust"}, {"entrance", "chalkcloud"}}, 1100),
        make("porcelain", "Blue porcelain", "porcelain", {{"frame", "porcelain"}, {"ball", "porcelain"}}, 80),
        make("neon", "Neon nights", "nightdrive", {{"frame", "neon"}, {"background", "city"}, {"entrance", "neon"}}, 100),
        make("lanterns", "Lantern street", "lacquer", {{"background", "lanterns"}, {"entrance", "lanterns"}}, 80),
        make("ember", "Ember", "ember", {}, 0),
        make("voltage", "Voltage", "voltage", {}, 0),
    };
    return list;
}

std::vector<Thing> missing(const items::Holdings& mine, const Offer& offer) {
    std::vector<Thing> left;
    for (const Thing& t : offer.parts) {
        const Good* g = find(items::word(t));
        if (g && !items::has(mine, g->need, t)) left.push_back(t);
    }
    return left;
}

int priceOf(const items::Holdings& mine, const Offer& offer) {
    const std::vector<Thing> left = missing(mine, offer);
    if (left.size() < 2) return sum(left);
    return share(offer.price, apart(offer, offer.parts), apart(offer, left), offer.coin);
}

int oneByOne(const items::Holdings& mine, const Offer& offer) { return apart(offer, missing(mine, offer)); }

} // namespace snooker::store
