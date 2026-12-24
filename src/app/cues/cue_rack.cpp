#include "app/cues/cue_rack.hpp"

#include "app/career/rivals.hpp"

namespace snooker::cues {

namespace {
constexpr std::array<std::string_view, kTypes> kTypeWords{"play", "break", "jump", "snooker"}; // Saved: never change one
const Style& styleAt(int style) { return styles()[static_cast<std::size_t>(style)]; }
} // namespace

items::Thing thing(int style, Type type) { return {"cue", styleAt(style).id, kTypeWords[static_cast<std::size_t>(type)]}; }

bool owned(const items::Holdings& mine, int style, Type type) { // A prize is all four types, a sale one of them
    return style >= 0 && style < kStyles && items::has(mine, styleAt(style).need, thing(style, type));
}

CueSet usable(const items::Holdings& mine, CueSet chosen) {
    for (int t = 0; t < kTypes; ++t)
        if (int& style = chosen[static_cast<std::size_t>(t)]; !owned(mine, style, static_cast<Type>(t))) style = 0;
    return chosen;
}

int bossPrize(int stage) {
    for (int i = 0; i < kStyles; ++i)
        if (const items::Need& n = styles()[static_cast<std::size_t>(i)].need; n.how == items::How::Boss && career::stageOf(n.value) == stage) return i;
    return 0;
}

int rankPrize(rank::Tier tier) {
    for (int i = 0; i < kStyles; ++i)
        if (const items::Need& n = styles()[static_cast<std::size_t>(i)].need; n.how == items::How::Rank && n.value == static_cast<int>(tier)) return i;
    return 0;
}

std::optional<Choice> parseChoice(std::string_view words) {
    const auto colon = words.find(':');
    const std::string_view id = words.substr(0, colon);
    Choice c{styleIndex(id), Type::Play};
    if (styles()[static_cast<std::size_t>(c.style)].id != id) return std::nullopt;
    if (colon == std::string_view::npos) return c;
    for (int t = 0; t < kTypes; ++t)
        if (kTypeWords[static_cast<std::size_t>(t)] == words.substr(colon + 1)) return Choice{c.style, static_cast<Type>(t)};
    return std::nullopt;
}

std::string howToGet(const items::Holdings& mine, int style, Type type) {
    return style >= 0 && style < kStyles ? items::howToGet(mine, styleAt(style).need, thing(style, type)) : std::string{};
}

CueSet known(const CueSet& styles) {
    CueSet k = styles;
    for (int& s : k)
        if (s < 0 || s >= kStyles) s = 0;
    return k;
}

Type inHand(const Moment& m) {
    if (m.snooker) return Type::Snooker;
    if (m.lag) return Type::Play;
    if (m.breakShot) return Type::Break;
    return m.raisedDeg >= m.jumpDeg ? Type::Jump : Type::Play;
}

int rivalStyle(int rival) {
    static constexpr std::array<std::string_view, career::kRivals> kStyle{
        "honey", "ember",   "porcelain", "voltage",   "", // Back Room; the bosses' follow from the prizes
        "lacquer", "jade",  "glacier",   "bluestain", "", // City League
        "ember", "nightdrive", "porcelain", "orchid", "", // National Tour
        "lacquer", "jade",  "glacier",   "voltage",   ""};// The Masters
    if (rival < 0 || rival >= career::kRivals) return 0;
    if (career::isBoss(rival)) return bossPrize(career::stageOf(rival));
    return styleIndex(kStyle[static_cast<std::size_t>(rival)]);
}

int computerStyle(AIDifficulty level) {
    switch (level) {
        case AIDifficulty::Easy: break;
        case AIDifficulty::Medium: return styleIndex("bluestain");
        case AIDifficulty::Pro: return styleIndex("honey");
    }
    return 0;
}

} // namespace snooker::cues
