#pragma once

#include <cstdint>
#include <string_view>

namespace snooker::text {

enum class Language : uint8_t { English, Chinese };

// The language everything is worded in. Only the thread that draws reads or sets it.
Language language();
void setLanguage(Language l);
inline bool chinese() { return language() == Language::Chinese; }

// Saved as "auto" until the player picks one.
enum class LanguageChoice : uint8_t { System, English, Chinese };
Language resolve(LanguageChoice c);
// Chinese when the operating system is set to any kind of Chinese.
Language systemLanguage();
Language languageOfLocale(std::string_view locale); // "zh_CN.UTF-8" -> Chinese

} // namespace snooker::text
