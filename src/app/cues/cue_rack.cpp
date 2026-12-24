#include "app/cues/cue_rack.hpp"

#include "app/career/rivals.hpp"

namespace snooker::cues {

bool owned(const career::Progress& p, int style, Type) { // A prize is all four types
    if (style < 0 || style >= kStyles) return false;
    const Style& s = styles()[static_cast<std::size_t>(style)];
    switch (s.how) {
        case How::Free: return true;
        case How::Boss: return p.stageCleared(career::stageOf(s.boss));
        case How::Stars: return p.stars() >= s.stars;
        case How::Coins:
        case How::Gold: break;
    }
    return false;
}

CueSet usable(const career::Progress& p, CueSet chosen) {
    for (int t = 0; t < kTypes; ++t)
        if (int& style = chosen[static_cast<std::size_t>(t)]; !owned(p, style, static_cast<Type>(t))) style = 0;
    return chosen;
}

int bossPrize(int stage) {
    for (int i = 0; i < kStyles; ++i)
        if (const Style& s = styles()[static_cast<std::size_t>(i)]; s.how == How::Boss && career::stageOf(s.boss) == stage) return i;
    return 0;
}

std::optional<Choice> parseChoice(std::string_view words) {
    static constexpr std::array<std::string_view, kTypes> kNames{"play", "break", "jump", "snooker"};
    const auto colon = words.find(':');
    const std::string_view id = words.substr(0, colon);
    Choice c{styleIndex(id), Type::Play};
    if (styles()[static_cast<std::size_t>(c.style)].id != id) return std::nullopt;
    if (colon == std::string_view::npos) return c;
    for (int t = 0; t < kTypes; ++t)
        if (kNames[static_cast<std::size_t>(t)] == words.substr(colon + 1)) return Choice{c.style, static_cast<Type>(t)};
    return std::nullopt;
}

std::string howToGet(const career::Progress& p, int style) {
    if (style < 0 || style >= kStyles || owned(p, style, Type::Play)) return {};
    const Style& s = styles()[static_cast<std::size_t>(style)];
    if (s.how == How::Boss) return text::trf("Beat {0}", {text::tr(career::rivals()[static_cast<std::size_t>(s.boss)].name)});
    if (s.how != How::Stars) return text::tr("In the store soon");
    return s.stars == career::kRivals * 3 ? text::tr("Win every star") : text::trf("Win {0} stars", {std::to_string(s.stars)});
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
