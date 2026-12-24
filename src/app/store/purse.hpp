#pragma once

// The player's Chalk and what it bought, in one file of its own, so that no crash can take the one without
// giving the other. Raylib-free and unit-tested.

#include "app/items/ownership.hpp"
#include "app/store/goods.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace snooker::store {

inline constexpr int kMostChalk = 999'999'999;

struct PaidRack {
    uint64_t match = 0; // By its seed
    int rack = 0;       // The last one paid
};

struct Purse {
    int chalk = 0;
    items::Bought bought;
    // Paid already: racks of the last few matches, newest first (one can be put away while another is played)...
    std::array<PaidRack, 4> paid{};
    // ... and how many of what is paid once
    int stars = 0, lessons = 0, drillStars = 0, chapters = 0;
};

enum class Sale : uint8_t { Done, Owned, TooLittle, NotForChalk, NotSaved };
// Pays what is missing of the offer with the purse's Chalk. Unless it says Done nothing has changed, neither
// in the purse nor in the file. An empty path keeps no file. `mine.bought` is this purse's.
Sale buy(Purse& purse, const items::Holdings& mine, const Offer& offer, const std::filesystem::path& file);

std::string serializePurse(const Purse& purse);
// Nothing when it is not a complete file, or holds something that Chalk does not buy.
std::optional<Purse> parsePurse(std::string_view text);

std::filesystem::path purseFile(const std::filesystem::path& userDir);
bool savePurse(const Purse& purse, const std::filesystem::path& path);
// The file's, else its backup's, else nothing, with an unreadable one set aside.
std::optional<Purse> loadPurse(const std::filesystem::path& path, bool* unreadable = nullptr, bool* fromBackup = nullptr);

} // namespace snooker::store
