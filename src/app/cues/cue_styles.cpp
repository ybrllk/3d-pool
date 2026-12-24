#include "app/cues/cue_styles.hpp"

#include "app/career/rivals.hpp"
#include "app/rank/rank.hpp"

namespace snooker::cues {

const std::array<Style, kStyles>& styles() {
    using items::How;
    constexpr auto boss = [](int stage) { return (stage + 1) * career::kRivalsPerStage - 1; };
    static const std::array<Style, kStyles> list{{
        {"house", "House cue", Family::None, {}},
        {"bluestain", "Blue stain", Family::Club, {How::Chalk, 200}},
        {"honey", "Honey maple", Family::Club, {How::Chalk, 200}},
        {"harbour", "Harbour", Family::Club, {How::Boss, boss(0)}},
        {"rosewood", "Rosewood", Family::Club, {How::Boss, boss(1)}},
        {"ember", "Ember", Family::Classic, {How::Gold, 20}},
        {"jade", "Jade", Family::Classic, {How::Chalk, 200}},
        {"glacier", "Glacier", Family::Modern, {How::Chalk, 200}},
        {"carbon", "Carbon", Family::Modern, {How::Boss, boss(2)}},
        {"porcelain", "Blue porcelain", Family::Eastern, {How::Gold, 20}},
        {"lacquer", "Red lacquer", Family::Eastern, {How::Gold, 20}},
        {"nightdrive", "Night drive", Family::Neon, {How::Gold, 20}},
        {"voltage", "Voltage", Family::Neon, {How::Gold, 20}},
        {"orchid", "Orchid", Family::Royal, {How::Stars, 40}},
        {"crown", "Champion's crown", Family::Royal, {How::Boss, boss(3)}},
        {"river", "River", Family::Classic, {How::Chalk, 200}},
        {"slipstream", "Slipstream", Family::Modern, {How::Chalk, 200}},
        {"steel", "Folded steel", Family::Modern, {How::Gold, 20}},
        {"seams", "Golden seams", Family::Eastern, {How::Gold, 20}},
        {"koi", "Two koi", Family::Eastern, {How::Gold, 20}},
        {"glass", "Stained glass", Family::Royal, {How::Gold, 20}},
        {"space", "Deep space", Family::Neon, {How::Rank, static_cast<int>(rank::Tier::Diamond)}},
        {"firebird", "Firebird", Family::Royal, {How::Rank, static_cast<int>(rank::Tier::Master)}},
        {"dragon", "Golden dragon", Family::Eastern, {How::Stars, career::kRivals * 3}},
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
