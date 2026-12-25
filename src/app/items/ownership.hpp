#pragma once

// The one place that says how a thing is had, a cue or a part of the player's card, and whether the player has it.
// Raylib-free and unit-tested.

#include "app/career/progress.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace snooker::items {

// Chalk is earned by playing, Gold is the Golden Eights of the Steam version, Story the prize of a finished story, Rank of a tier
// once reached.
enum class How : uint8_t { Free, Boss, Stars, Deed, Chalk, Gold, Story, Rank };

struct Need {
    How how = How::Free;
    int value = 0; // The boss (index into career::rivals()), the career stars, the deed, the price, the story (index into story::stories()), or the tier
};

// What the titles that claim skill are given for. Saved by name (card/card_book.cpp).
enum class Deed : uint8_t { Champion, RackRunner, Century, CleanHands, BigGold, GiantKiller, Comeback, StraightShooter };
inline constexpr int kDeeds = 8;
constexpr uint32_t bit(Deed d) { return 1u << static_cast<unsigned>(d); }

// Which item it is, by the words it is saved under: {"cue", "jade", "play"}, {"frame", "walnut"}.
struct Thing {
    std::string_view kind, id, type = {};
};
std::string word(const Thing& t); // "cue:jade:play"

// What was bought, by those words.
class Bought {
public:
    bool has(const Thing& t) const;
    bool add(std::string word); // False when it was there
    const std::vector<std::string>& words() const { return words_; }

private:
    std::vector<std::string> words_;
};

struct Holdings {
    const career::Progress& career;
    uint32_t deeds = 0;             // A bit for each one done
    const Bought* bought = nullptr; // With Chalk
    const Bought* golden = nullptr; // With Golden Eights: the Steam version fills this in
    uint32_t stories = 0;           // A bit for each one finished
    int rank = 0;                   // Points; a tier once reached is never lost
    bool everything = false;        // The test account
};

bool has(const Holdings& mine, const Need& need, const Thing& thing = {});
// "Beat The Landlord", "200 Chalk"; empty for what is had.
std::string howToGet(const Holdings& mine, const Need& need, const Thing& thing = {});
std::string deedRule(Deed d); // The whole of what it takes, in a sentence

} // namespace snooker::items
