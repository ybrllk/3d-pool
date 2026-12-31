#pragma once

// Files of assets/table, put into the program while it is built (cmake/embed.cmake).

#include <cstdint>
#include <span>

namespace snooker::renderer::table_files {

std::span<const uint8_t> chinese_pro(); // A model of each table for each size of its pockets
std::span<const uint8_t> chinese_club();
std::span<const uint8_t> chinese_standard();
std::span<const uint8_t> snooker_pro();
std::span<const uint8_t> snooker_club();
std::span<const uint8_t> snooker_standard();
std::span<const uint8_t> american_pro();
std::span<const uint8_t> american_club();
std::span<const uint8_t> american_standard();
std::span<const uint8_t> wood(); // Pictures (PNG): colour, and in the alpha how high the surface stands
std::span<const uint8_t> mahogany();
std::span<const uint8_t> leather();
std::span<const uint8_t> silver();

} // namespace snooker::renderer::table_files
