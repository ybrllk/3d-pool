#include "app/text/strings.hpp"

namespace snooker::text {

namespace {

// The table says "{0} wins the rack"; a player called "You" wins it with another verb.
void agree(std::string& s) {
    static constexpr std::string_view kVerbs[][2] = {{"You wins ", "You win "},     {"You is ", "You are "},
                                                     {"You has ", "You have "},     {"You plays ", "You play "},
                                                     {"You breaks ", "You break "}, {"You continues ", "You continue "},
                                                     {"You chooses ", "You choose "}, {"You, your ", "Your "}};
    for (const auto& v : kVerbs)
        if (const auto at = s.find(v[0]); at != std::string::npos) s.replace(at, v[0].size(), v[1]);
}

} // namespace

const char* textOf(std::size_t index, Language l) {
    const Entry& e = kStrings[index];
    if (l == Language::Chinese) return e.chinese.data(); // Both are whole string literals
    const auto bar = e.english.find('|');
    return bar == std::string_view::npos ? e.english.data() : e.english.data() + bar + 1;
}

const char* tr(Key k) { return textOf(k.index(), language()); }

std::string trf(Key k, std::initializer_list<std::string> values) {
    std::string out;
    for (const char* p = tr(k); *p != '\0'; ++p) {
        const auto n = static_cast<std::size_t>(p[0] == '{' && p[1] >= '0' && p[1] <= '9' && p[2] == '}' ? p[1] - '0' : 99);
        if (n < values.size()) {
            out += values.begin()[n];
            p += 2;
        } else {
            out += *p;
        }
    }
    if (language() == Language::English) agree(out);
    return out;
}

std::string sentence(const std::string& s) { return s + (chinese() ? "。" : "."); }

} // namespace snooker::text
