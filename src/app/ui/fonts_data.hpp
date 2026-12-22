#pragma once

// The game's own typefaces, compressed into the executable (see scripts/embed_fonts.sh).
namespace snooker::ui::fonts {

extern const unsigned int kBowlby_compressed_size;
extern const unsigned char kBowlby_compressed_data[];
extern const unsigned int kRubikMedium_compressed_size;
extern const unsigned char kRubikMedium_compressed_data[];
extern const unsigned int kRubikBlack_compressed_size;
extern const unsigned char kRubikBlack_compressed_data[];

extern const unsigned int kHanzi_compressed_size;
extern const unsigned char kHanzi_compressed_data[]; // Only the characters of the 9-ball results

} // namespace snooker::ui::fonts
