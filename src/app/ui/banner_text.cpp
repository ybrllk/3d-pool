#include "app/ui/banner_text.hpp"

#include <algorithm>
#include <cctype>

namespace snooker::ui {

namespace {

void replaceAll(std::string& s, const std::string& from, const std::string& to) {
    if (from.empty()) return;
    for (std::size_t pos = s.find(from); pos != std::string::npos; pos = s.find(from, pos + to.size()))
        s.replace(pos, from.size(), to);
}

std::string lowerCopy(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void trimSeparators(std::string& s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '-' || s.back() == ','))
        s.pop_back();
    std::size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '-')) ++start;
    s.erase(0, start);
}

} // namespace

std::string groupAssignedText(const std::string& name, bool solids) {
    return name + (name == "You" ? " are on " : " is on ") + (solids ? "solids" : "stripes");
}

std::string presentBanner(const std::string& raw, bool placing, int activePlayer,
                          const std::array<std::string, 2>& names) {
    std::string s = raw;
    const std::string who = "Player " + std::to_string(std::clamp(activePlayer, 0, 1) + 1);
    if (!placing) {
        // Known ruleset phrasings first (keeps the useful part of the sentence)
        replaceAll(s, " to break - place the cue ball behind the head string", " to break");
        replaceAll(s, " has ball in hand behind the head string", " to shoot");
        replaceAll(s, " has ball in hand", " to shoot");
        replaceAll(s, "Place cue ball in the D to break off", who + " to break off");
        replaceAll(s, "Place cue ball in D (", "(");
        // Anything else that still asks to place the cue ball: cut it off
        const std::string low = lowerCopy(s);
        std::size_t cut = low.find("place the cue ball");
        if (cut == std::string::npos) cut = low.find("place cue ball");
        if (cut != std::string::npos) s.erase(cut);
        replaceAll(s, " - (", " - ");
        replaceAll(s, "(", "");
        replaceAll(s, ")", "");
        trimSeparators(s);
        if (s.empty() || s.back() == '!') s += s.empty() ? who + " to shoot" : "";
    }
    for (int i = 0; i < 2; ++i) {
        const std::string& n = names[static_cast<std::size_t>(i)];
        const std::string generic = "Player " + std::to_string(i + 1);
        if (n.empty() || n == generic) continue;
        if (n == "You") replaceAll(s, generic + "'s", "Your");
        replaceAll(s, generic, n);
    }
    return s;
}

} // namespace snooker::ui
