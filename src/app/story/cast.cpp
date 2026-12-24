#include "app/story/cast.hpp"

#include <array>

namespace snooker::story {

const Someone& someone(Who who) {
    using enum AIStyle;
    static constexpr std::array<Someone, kCast> kAll{{
        {"Player"},
        {"Wen Qiao"}, {"Odile Marsh"}, {"Dell Varga"}, {"Tomas Rell"}, {"Kofi Lindqvist"}, {"Juno Vale"},
        {"Teacup Benny", Balanced, 0, true},
        {"Loud Marlow", BigBreaker, 1, true},
        {"Auntie Fen", SafetyPlayer, 2, true},
        {"Quick Dominic", Attacker, 3, true},
        {"The Landlord", PositionPlayer, 4, true},
        {"Ruby Vance", Attacker, 5, true},
        {"Coin-Flip Carlo", Gambler, 6, true},
        {"Mei Harrow", PositionPlayer, 7, true},
        {"Hammer Ostrow", BigBreaker, 8, true},
        {"Captain Sable", SafetyPlayer, 9, true},
        {"Professor Quill", SafetyPlayer, 10, true},
        {"Jet Moreno", Attacker, 11, true},
        {"Lin Ashdown", PositionPlayer, 12, true},
        {"Wildcard Ines", Gambler, 13, true},
        {"Thunder Brandt", BigBreaker, 14, true},
        {"Silk Okoro", PositionPlayer, 15, true},
        {"The Locksmith", SafetyPlayer, 17, true},
        {"Hal Pottinger", Balanced, -1, true},
        {"Dora Finch", PositionPlayer, -1, true},
        {"Bram Teller", Attacker, -1, true},
        {"Rosa Quint", PositionPlayer, -1, true},
        {"The reporter"}, {"The coach"}, {"The sponsor"}, {"Juno’s father"},
    }};
    return kAll[static_cast<std::size_t>(who)];
}

} // namespace snooker::story
