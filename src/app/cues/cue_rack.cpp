#include "app/cues/cue_rack.hpp"

#include "app/career/rivals.hpp"

namespace snooker::cues {

bool owned(const career::Progress& p, int style, Type) { // A prize is all four types
    if (style < 0 || style >= kStyles) return false;
    const Style& s = styles()[static_cast<std::size_t>(style)];
    switch (s.how) {
        case How::Free: return true;
        case How::Boss: return p.stageCleared(career::stageOf(s.boss));
        case How::AllStars: return p.stars() == career::kRivals * 3;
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

std::string howToGet(const career::Progress& p, int style) {
    if (style < 0 || style >= kStyles || owned(p, style, Type::Play)) return {};
    const Style& s = styles()[static_cast<std::size_t>(style)];
    if (s.how == How::Boss) return text::trf("Beat {0}", {text::tr(career::rivals()[static_cast<std::size_t>(s.boss)].name)});
    return s.how == How::AllStars ? text::tr("Win every star") : text::tr("In the store soon");
}

} // namespace snooker::cues
