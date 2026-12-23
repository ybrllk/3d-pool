#include "app/moments/positions.hpp"

#include "app/user_files.hpp"
#include "net/codec.hpp"

#include <utility>

namespace snooker::moments {

namespace {

// Change the last figure whenever a field is added, removed or means something else
constexpr uint64_t kVersion = 0x3130'5344'4C4C'4142ULL; // "BALLDS01"

struct Parts {
    net::Bytes settings, snapshot;
};

template <class A> void fields(A& a, Parts& p) {
    a.blob(p.settings);
    a.blob(p.snapshot);
}

uint64_t checksum(std::span<const uint8_t> bytes) { // FNV-1a
    uint64_t h = 0xCBF29CE484222325ULL;
    for (const uint8_t b : bytes) h = (h ^ b) * 0x100000001B3ULL;
    return h;
}

MatchConfig practiceOn(const MatchConfig& c) {
    MatchConfig p{};
    p.ruleset = c.ruleset;
    p.tableSize = c.tableSize;
    p.pockets = c.pockets;
    p.rngSeed = c.rngSeed;
    p.playMode = PlayMode::FreePractice;
    return p;
}

} // namespace

bool canKeepPosition(const MatchController& match) {
    const TurnPhase ph = match.phase();
    return !match.config().drill && !match.config().lag && !match.rulesState().isBreakShot && (ph == TurnPhase::Aiming || isPlacementPhase(ph));
}

Position positionOf(const MatchController& match) { return {practiceOn(match.config()), match.snapshot()}; }

std::string packPosition(const Position& p) {
    MatchConfig sent = p.table;
    sent.playMode = PlayMode::Local2Player;
    Parts parts{net::pack(sent), net::pack(p.at)};
    net::Writer body;
    fields(body, parts);
    net::Writer head;
    head.bits(kVersion);
    head.bits(checksum(body.out));
    head.out.insert(head.out.end(), body.out.begin(), body.out.end());
    return {head.out.begin(), head.out.end()};
}

std::optional<Position> unpackPosition(const std::string& file) {
    constexpr std::size_t kHead = 16;
    if (file.size() < kHead) return std::nullopt;
    const std::span all(reinterpret_cast<const uint8_t*>(file.data()), file.size());
    net::Reader head(all.first(kHead));
    uint64_t version = 0, sum = 0;
    head.bits(version), head.bits(sum);
    if (version != kVersion || sum != checksum(all.subspan(kHead))) return std::nullopt;
    net::Reader body(all.subspan(kHead));
    Parts parts{};
    fields(body, parts);
    if (!body.done()) return std::nullopt;
    const auto settings = net::unpackSettings(parts.settings);
    if (!settings) return std::nullopt;
    Position p{practiceOn(*settings), {}};
    MatchController like; // Knows which ball is which
    like.startMatch(p.table);
    const auto snapshot = net::unpackSnapshot(parts.snapshot, like);
    if (!snapshot || !like.setUpPractice(*snapshot)) return std::nullopt;
    p.at = *snapshot;
    return p;
}

std::filesystem::path PositionBook::file(int place) const { return folder_ / ("position" + std::to_string(place + 1) + ".sav"); }

void PositionBook::open(std::filesystem::path folder) {
    folder_ = std::move(folder);
    places_ = {};
    if (folder_.empty()) return;
    for (int i = 0; i < kPlaces; ++i)
        if (const auto f = app::readFileOrBackup(file(i), [](const std::string& t) { return unpackPosition(t).has_value(); }))
            places_[static_cast<std::size_t>(i)] = unpackPosition(*f);
}

bool PositionBook::keep(int place, const Position& p) {
    places_[static_cast<std::size_t>(place)] = p;
    return folder_.empty() || app::writeFileSafely(file(place), packPosition(p));
}

void PositionBook::forget(int place) {
    places_[static_cast<std::size_t>(place)].reset();
    if (folder_.empty()) return;
    std::error_code ignored;
    for (const char* end : {".bak", ""}) { // The file last: losing the power in between leaves nothing older behind
        std::filesystem::path p = file(place);
        p += end;
        std::filesystem::remove(p, ignored);
    }
}

} // namespace snooker::moments
