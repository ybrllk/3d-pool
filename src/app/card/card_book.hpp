#pragma once

// What the player has won for their card and how they play, in a file of its own like the records.
// Raylib-free and unit-tested.

#include "app/card/how_you_play.hpp"
#include "app/items/ownership.hpp"
#include "app/moments/records.hpp"
#include "app/training/progress.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace snooker::card {

struct Book {
    uint32_t deeds = 0; // items::bit of each; once won, a title stays won
    ShotLog shots;
};

// What the career and the drills deserve that is not in the book yet. `old`, only at the first start with a
// card: records from before there were titles.
uint32_t adopt(const Book& book, const career::Progress& career, const training::Progress& trained, const moments::Records* old);

std::string serializeBook(const Book& book);
std::optional<Book> parseBook(std::string_view text); // Nothing when it is not a complete file

std::filesystem::path bookFile(const std::filesystem::path& userDir);
bool saveBook(const Book& book, const std::filesystem::path& path);
// The file's, else its backup's, else nothing, with an unreadable one set aside.
std::optional<Book> loadBook(const std::filesystem::path& path, bool* unreadable = nullptr, bool* fromBackup = nullptr);

} // namespace snooker::card
