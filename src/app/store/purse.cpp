#include "app/store/purse.hpp"

#include "app/user_files.hpp"

#include <array>
#include <charconv>
#include <utility>

namespace snooker::store {

namespace {

template <class T> bool readWhole(std::string_view v, T most, T& out) {
    const auto r = std::from_chars(v.data(), v.data() + v.size(), out);
    return r.ec == std::errc() && r.ptr == v.data() + v.size() && out >= T{0} && out <= most;
}

bool readPaid(std::string_view words, std::array<PaidRack, 4>& paid) { // match:rack,match:rack...
    for (std::size_t i = 0; i < paid.size(); ++i) {
        const std::size_t comma = words.find(',');
        const std::string_view w = words.substr(0, comma);
        const std::size_t colon = w.find(':');
        if ((comma == std::string_view::npos) != (i + 1 == paid.size()) || colon == std::string_view::npos ||
            !readWhole(w.substr(0, colon), UINT64_MAX, paid[i].match) || !readWhole(w.substr(colon + 1), kMostChalk, paid[i].rack)) return false;
        if (comma != std::string_view::npos) words = words.substr(comma + 1);
    }
    return true;
}

bool readBought(std::string_view words, items::Bought& bought) {
    while (!words.empty()) {
        const std::size_t comma = words.find(',');
        const std::string_view w = words.substr(0, comma);
        const Good* g = find(w);
        if (!g || g->need.how != items::How::Chalk || !bought.add(std::string(w))) return false;
        words = comma == std::string_view::npos ? std::string_view{} : words.substr(comma + 1);
    }
    return true;
}

} // namespace

Sale buy(Purse& purse, const items::Holdings& mine, const Offer& offer, const std::filesystem::path& file) {
    if (offer.parts.empty() || offer.coin != items::How::Chalk) return Sale::NotForChalk;
    const std::vector<items::Thing> parts = missing(mine, offer);
    if (parts.empty()) return Sale::Owned;
    const int price = priceOf(mine, offer);
    if (price > purse.chalk) return Sale::TooLittle;
    Purse after = purse;
    after.chalk -= price;
    for (const items::Thing& t : parts) after.bought.add(items::word(t));
    if (!file.empty() && !savePurse(after, file)) return Sale::NotSaved;
    purse = std::move(after);
    return Sale::Done;
}

std::string serializePurse(const Purse& p) {
    std::string out = "[chalk]\nversion=1\nchalk=" + std::to_string(p.chalk) + "\nbought=";
    bool first = true;
    for (const std::string& w : p.bought.words()) {
        if (!std::exchange(first, false)) out += ',';
        out += w;
    }
    out += "\npaid_racks=";
    for (std::size_t i = 0; i < p.paid.size(); ++i) out += (i > 0 ? "," : "") + std::to_string(p.paid[i].match) + ':' + std::to_string(p.paid[i].rack);
    out += "\npaid_stars=" + std::to_string(p.stars) +
           "\npaid_lessons=" + std::to_string(p.lessons) + "\npaid_drill_stars=" + std::to_string(p.drillStars) +
           "\npaid_chapters=" + std::to_string(p.chapters);
    return out + "\n\n[end]\n"; // A file without it was cut off
}

std::optional<Purse> parsePurse(std::string_view text) {
    static constexpr std::array<std::string_view, 8> kKeys{"version", "chalk", "bought", "paid_racks", "paid_stars", "paid_lessons", "paid_drill_stars", "paid_chapters"};
    constexpr unsigned kAll = (1u << kKeys.size()) - 1u, kSinceStories = 1u << 7; // A file from before the stories has no chapters
    Purse out{};
    unsigned seen = 0;
    bool ended = false;
    while (!text.empty()) {
        const std::size_t nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty() || line == "[chalk]") continue;
        if (line == "[end]") {
            ended = true;
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) return std::nullopt;
        const std::string_view key = line.substr(0, eq), value = line.substr(eq + 1);
        std::size_t k = 0;
        while (k < kKeys.size() && kKeys[k] != key) ++k;
        bool good = false;
        switch (k) {
            case 0: good = value == "1"; break;
            case 1: good = readWhole(value, kMostChalk, out.chalk); break;
            case 2: good = readBought(value, out.bought); break;
            case 3: good = readPaid(value, out.paid); break;
            case 4: good = readWhole(value, kMostChalk, out.stars); break;
            case 5: good = readWhole(value, kMostChalk, out.lessons); break;
            case 6: good = readWhole(value, kMostChalk, out.drillStars); break;
            case 7: good = readWhole(value, kMostChalk, out.chapters); break;
            default: break;
        }
        if (!good || (seen >> k & 1u) != 0) return std::nullopt;
        seen |= 1u << k;
    }
    return ended && (seen | kSinceStories) == kAll ? std::optional(std::move(out)) : std::nullopt;
}

std::filesystem::path purseFile(const std::filesystem::path& userDir) {
    return userDir.empty() ? std::filesystem::path("3d-pool-chalk.ini") : userDir / "chalk.ini";
}

bool savePurse(const Purse& purse, const std::filesystem::path& path) { return app::writeFileSafely(path, serializePurse(purse)); }

std::optional<Purse> loadPurse(const std::filesystem::path& path, bool* unreadable, bool* fromBackup) {
    const auto text = app::readFileOrSetAside(path, [](const std::string& t) { return parsePurse(t).has_value(); }, unreadable, fromBackup);
    return text ? parsePurse(*text) : std::nullopt;
}

} // namespace snooker::store
