#include "app/update/release.hpp"

#include <algorithm>

namespace snooker::update {

namespace {

constexpr std::string_view kSpace = " \t\r\n";

// What follows "key" and its colon.
std::optional<std::string_view> after(std::string_view text, std::string_view key) {
    const std::string quoted = '"' + std::string(key) + '"';
    std::size_t at = text.find(quoted);
    if (at == std::string_view::npos) return std::nullopt;
    at = text.find_first_not_of(kSpace, at + quoted.size());
    if (at == std::string_view::npos || text[at] != ':') return std::nullopt;
    at = text.find_first_not_of(kSpace, at + 1);
    if (at == std::string_view::npos) return std::nullopt;
    return text.substr(at);
}

bool digit(char c) { return c >= '0' && c <= '9'; }

std::optional<uint64_t> wholeNumber(std::string_view text, std::string_view key, uint64_t most) {
    const auto v = after(text, key);
    if (!v) return std::nullopt;
    uint64_t n = 0;
    std::size_t i = 0;
    for (; i < v->size() && digit((*v)[i]); ++i) {
        n = n * 10 + static_cast<uint64_t>((*v)[i] - '0');
        if (n > most) return std::nullopt;
    }
    if (i == 0 || i == v->size() || (kSpace.find((*v)[i]) == std::string_view::npos && (*v)[i] != ',' && (*v)[i] != '}')) return std::nullopt;
    return n > 0 ? std::optional(n) : std::nullopt;
}

} // namespace

std::optional<Release> parseRelease(std::string_view answer) {
    if (answer.size() > kLongestAnswer) return std::nullopt;
    const std::size_t first = answer.find_first_not_of(kSpace), last = answer.find_last_not_of(kSpace);
    if (first == std::string_view::npos || answer[first] != '{' || answer[last] != '}') return std::nullopt;
    const auto number = wholeNumber(answer, "number", 999'999), size = wholeNumber(answer, "size", 300'000'000);
    const auto hash = after(answer, "sha256");
    if (!number || !size || !hash || hash->size() < 66 || hash->front() != '"' || (*hash)[65] != '"') return std::nullopt;
    const std::string_view hex = hash->substr(1, 64);
    if (!std::all_of(hex.begin(), hex.end(), [](char c) { return digit(c) || (c >= 'a' && c <= 'f'); })) return std::nullopt;
    return Release{static_cast<int>(*number), *size, std::string(hex)};
}

} // namespace snooker::update
