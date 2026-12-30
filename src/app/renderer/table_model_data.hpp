#pragma once

// Files of assets/table, put into the program while it is built (cmake/embed.cmake).

#include <cstdint>
#include <span>

namespace snooker::renderer::table_files {

std::span<const uint8_t> pro();
std::span<const uint8_t> club();
std::span<const uint8_t> standard();
std::span<const uint8_t> wood(); // Pictures (PNG): colour, and in the alpha how high the surface stands
std::span<const uint8_t> leather();
std::span<const uint8_t> silver();

} // namespace snooker::renderer::table_files
