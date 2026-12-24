#include "app/cues/cue_styles.hpp"

#include "app/career/rivals.hpp"

namespace snooker::cues {

const std::array<Style, kStyles>& styles() {
    constexpr auto boss = [](int stage) { return (stage + 1) * career::kRivalsPerStage - 1; };
    static const std::array<Style, kStyles> list{{
        {"house", "House cue", Family::None, How::Free},
        {"bluestain", "Blue stain", Family::Club, How::Coins},
        {"honey", "Honey maple", Family::Club, How::Coins},
        {"harbour", "Harbour", Family::Club, How::Boss, boss(0)},
        {"rosewood", "Rosewood", Family::Club, How::Boss, boss(1)},
        {"ember", "Ember", Family::Classic, How::Gold},
        {"jade", "Jade", Family::Classic, How::Coins},
        {"glacier", "Glacier", Family::Modern, How::Coins},
        {"carbon", "Carbon", Family::Modern, How::Boss, boss(2)},
        {"porcelain", "Blue porcelain", Family::Eastern, How::Gold},
        {"lacquer", "Red lacquer", Family::Eastern, How::Gold},
        {"nightdrive", "Night drive", Family::Neon, How::Gold},
        {"voltage", "Voltage", Family::Neon, How::Gold},
        {"orchid", "Orchid", Family::Royal, How::Stars, -1, 40},
        {"crown", "Champion's crown", Family::Royal, How::Boss, boss(3)},
        {"dragon", "Golden dragon", Family::Eastern, How::Stars, -1, career::kRivals * 3},
    }};
    return list;
}

int styleIndex(std::string_view id) {
    for (int i = 0; i < kStyles; ++i)
        if (styles()[static_cast<std::size_t>(i)].id == id) return i;
    return 0;
}

const char* familyName(Family f) {
    using text::tr;
    switch (f) {
        case Family::None: break;
        case Family::Club: return tr("cue|Club");
        case Family::Classic: return tr("Classic");
        case Family::Modern: return tr("Modern");
        case Family::Eastern: return tr("Eastern craft");
        case Family::Neon: return tr("Neon");
        case Family::Royal: return tr("Royal");
    }
    return "";
}

const char* typeName(Type t) {
    using text::tr;
    switch (t) {
        case Type::Play: break;
        case Type::Break: return tr("cue|Break");
        case Type::Jump: return tr("cue|Jump");
        case Type::Snooker: return tr("cue|Snooker");
    }
    return tr("cue|Playing");
}

} // namespace snooker::cues
