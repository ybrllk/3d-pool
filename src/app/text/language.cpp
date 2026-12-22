#include "app/text/language.hpp"

#include <cstdlib>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace snooker::text {

namespace {
Language current = Language::English;
}

Language language() { return current; }
void setLanguage(Language l) { current = l; }

Language resolve(LanguageChoice c) {
    if (c == LanguageChoice::System) return systemLanguage();
    return c == LanguageChoice::Chinese ? Language::Chinese : Language::English;
}

Language languageOfLocale(std::string_view locale) {
    const bool zh = locale.size() >= 2 && (locale[0] == 'z' || locale[0] == 'Z') && (locale[1] == 'h' || locale[1] == 'H');
    const bool ends = locale.size() == 2 || (locale.size() > 2 && (locale[2] == '_' || locale[2] == '-' || locale[2] == '.'));
    return zh && ends ? Language::Chinese : Language::English;
}

Language systemLanguage() {
#ifdef _WIN32
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE ? Language::Chinese : Language::English;
#else
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) // The first one that is set decides
        if (const char* v = std::getenv(name); v != nullptr && *v != '\0') return languageOfLocale(v);
    return Language::English;
#endif
}

} // namespace snooker::text
