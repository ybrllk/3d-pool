#pragma once

// The game's own typefaces, compressed into the executable (see scripts/embed_fonts.sh).
namespace snooker::ui::fonts {

extern const unsigned int kBowlby_compressed_size;
extern const unsigned char kBowlby_compressed_data[];
extern const unsigned int kRubikMedium_compressed_size;
extern const unsigned char kRubikMedium_compressed_data[];
extern const unsigned int kRubikBlack_compressed_size;
extern const unsigned char kRubikBlack_compressed_data[];

// Chinese, cut to the characters in fonts_charset.hpp: Douyin Sans for titles and names, Noto Sans SC for the rest.
extern const unsigned int kTitleSC_compressed_size;
extern const unsigned char kTitleSC_compressed_data[];
extern const unsigned int kTextSC_compressed_size;
extern const unsigned char kTextSC_compressed_data[];

} // namespace snooker::ui::fonts
