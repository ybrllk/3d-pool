#include "app/moments/saved_match.hpp"

#include "app/career/rivals.hpp"
#include "app/user_files.hpp"
#include "net/codec.hpp"

#include <chrono>
#include <utility>

namespace snooker::moments {

namespace {

// Change the last figure whenever a field is added, removed or means something else
constexpr uint64_t kVersion = 0x3230'4843'5441'4D42ULL; // "BMATCH02"
constexpr uint64_t kBefore = 0x3130'4843'5441'4D42ULL;  // "BMATCH01": what follows the figures stood there or not, without a word
constexpr int64_t kMost = 1000000;

struct Parts {
    PlayMode play = PlayMode::VsAI;
    AIDifficulty ai = AIDifficulty::Medium;
    net::Bytes settings, snapshot;
};

template <class A> void fields(A& a, SavedMatch& m, Parts& p) {
    a.choice(p.play, PlayMode::VsAI);
    a.choice(p.ai, AIDifficulty::Pro);
    a.whole(m.rival, -1, career::kRivals - 1);
    a.blob(p.settings);
    a.blob(p.snapshot);
    a.whole(m.at.frameNumber, 1, kMost), a.whole(m.at.frameBreaker, 0, 1);
    for (int& n : m.at.pointsBefore) a.whole(n, -kMost, kMost);
    for (int& n : m.at.framesWonBefore) a.whole(n, 0, kMost);
    a.real(m.at.clockLeft, 1e4);
    m.stats.fields(a);
}

uint64_t checksum(std::span<const uint8_t> bytes) { // FNV-1a
    uint64_t h = 0xCBF29CE484222325ULL;
    for (const uint8_t b : bytes) h = (h ^ b) * 0x100000001B3ULL;
    return h;
}

std::string sealed(uint64_t version, const net::Bytes& body) {
    net::Writer head;
    head.bits(version);
    head.bits(checksum(body));
    head.out.insert(head.out.end(), body.begin(), body.end());
    return {head.out.begin(), head.out.end()};
}

Parts partsOf(const SavedMatch& m) { return {m.config.playMode, m.config.aiDifficulty, net::pack(m.config), net::pack(m.at.now)}; }

// What may follow, each with a word whether it does.
template <class A> void rest(A& a, SavedMatch& m) {
    bool watch = m.watch.has_value(), story = m.story.has_value(), shot = m.shot.has_value();
    a.flag(watch);
    if (watch) (m.watch ? *m.watch : m.watch.emplace()).fields(a);
    a.whole(m.chalk, 0, kMost);
    a.flag(story);
    if (story) (m.story ? *m.story : m.story.emplace()).fields(a);
    a.flag(shot);
    if (!shot) return;
    net::Bytes bytes = m.shot ? net::pack(*m.shot) : net::Bytes{};
    a.blob(bytes);
    if (!m.shot) m.shot = net::unpackAction(bytes);
}

} // namespace

std::optional<RunningShot> savedShot(const MatchController& match) {
    if (match.phase() != TurnPhase::Simulating) return std::nullopt;
    const StruckShot& s = match.struck();
    return RunningShot{s.from, MatchAction::play(s.shot, s.from.now.rules.calledPocket)};
}

bool canKeep(const MatchController& match) {
    const MatchConfig& c = match.config();
    return !match.isPractice() && !c.drill && !c.lag && !c.clockIsCalled && match.phase() != TurnPhase::MatchOver;
}

std::string packMatch(SavedMatch m) {
    Parts p = partsOf(m);
    net::Writer body;
    fields(body, m, p);
    rest(body, m);
    return sealed(kVersion, body.out);
}

std::string packAsBefore(SavedMatch m) {
    Parts p = partsOf(m);
    net::Writer body;
    fields(body, m, p);
    if (m.watch) m.watch->fields(body), body.whole(m.chalk, 0, kMost);
    if (m.watch && m.story) m.story->fields(body);
    return sealed(kBefore, body.out);
}

std::optional<SavedMatch> unpackMatch(const std::string& file) {
    constexpr std::size_t kHead = 16;
    if (file.size() < kHead) return std::nullopt;
    const std::span all(reinterpret_cast<const uint8_t*>(file.data()), file.size());
    net::Reader head(all.first(kHead));
    uint64_t version = 0, sum = 0;
    head.bits(version), head.bits(sum);
    if ((version != kVersion && version != kBefore) || sum != checksum(all.subspan(kHead))) return std::nullopt;

    net::Reader body(all.subspan(kHead));
    SavedMatch m{};
    Parts p{};
    fields(body, m, p);
    if (version == kVersion) {
        rest(body, m);
    } else {
        if (body.more()) m.watch.emplace().fields(body);
        if (body.more()) body.whole(m.chalk, 0, kMost);
        if (body.more()) m.story.emplace().fields(body);
    }
    if (m.shot && m.shot->kind != MatchAction::Kind::Shot) return std::nullopt;
    if (!body.done() || p.play == PlayMode::FreePractice) return std::nullopt;
    const auto settings = net::unpackSettings(p.settings);
    if (!settings) return std::nullopt;
    m.config = *settings;
    m.config.clockIsCalled = false;
    m.config.playMode = p.play;
    m.config.aiDifficulty = p.ai;
    if (m.rival >= 0) { // The rival as they are now: another version of the game may have moved them
        const MatchConfig now = career::matchFor(m.rival, m.config.rngSeed);
        if (p.play != PlayMode::VsAI || now.ruleset != m.config.ruleset) return std::nullopt;
        m.config.aiPersona = now.aiPersona;
    }
    if (m.story) {
        if (m.rival >= 0 || !story::fits(*m.story, m.config)) return std::nullopt; // Of a chapter that has changed since
        m.config.aiPersona = AIPersona{m.story->skill, story::someone(story::boutAt(m.story->at)->rival).style};
    }
    MatchController like; // Knows which ball is which
    like.startMatch(m.config);
    const auto snapshot = net::unpackSnapshot(p.snapshot, like);
    if (!snapshot || snapshot->matchWinner >= 0) return std::nullopt;
    m.at.now = *snapshot;
    if (m.shot && m.at.now.rules.phase != TurnPhase::Aiming) return std::nullopt;
    return m;
}

void MatchKeeper::begin(const MatchController& match, bool resumed) {
    started_ = resumed;
    touched_ = false;
    phase_ = match.phase();
    player_ = match.activePlayer();
    frame_ = match.frameNumber();
}

MatchKeeper::Do MatchKeeper::observe(const MatchController& match) {
    const TurnPhase before = std::exchange(phase_, match.phase());
    const int player = std::exchange(player_, match.activePlayer()), frame = std::exchange(frame_, match.frameNumber());
    if (phase_ == TurnPhase::Simulating) {
        started_ = true;
        return before != phase_ && canKeep(match) ? Do::Save : Do::Nothing;
    }
    if (!started_) return Do::Nothing;
    const bool changed = phase_ != before || player_ != player || frame_ != frame;
    if (!std::exchange(touched_, false) && !changed) return Do::Nothing;
    if (phase_ == TurnPhase::MatchOver) return Do::Forget;
    return canKeep(match) ? Do::Save : Do::Nothing;
}

std::optional<SavedMatch> MatchFile::load() const {
    if (path_.empty()) return std::nullopt;
    const auto file = app::readFileOrBackup(path_, [](const std::string& f) { return unpackMatch(f).has_value(); });
    return file ? unpackMatch(*file) : std::nullopt;
}

bool MatchFile::settled(bool wait) {
    if (writing_.valid() && (wait || writing_.wait_for(std::chrono::seconds(0)) == std::future_status::ready))
        failed_ = !writing_.get() || failed_;
    return !std::exchange(failed_, false);
}

void MatchFile::save(std::string file) {
    if (path_.empty()) return;
    if (writing_.valid()) failed_ = !writing_.get() || failed_;
    writing_ = std::async(std::launch::async, [path = path_, text = std::move(file)] { return app::writeFileSafely(path, text); });
}

void MatchFile::forget() {
    if (path_.empty()) return;
    if (writing_.valid()) writing_.wait();
    std::error_code ignored;
    for (const char* end : {".bak", ""}) { // The file last: losing the power in between leaves nothing older behind
        std::filesystem::path p = path_;
        p += end;
        std::filesystem::remove(p, ignored);
    }
}

std::filesystem::path savedMatchFile(const std::filesystem::path& userDir) {
    return userDir.empty() ? std::filesystem::path("3d-pool-match.sav") : userDir / "match.sav";
}

std::filesystem::path savedStoryMatchFile(const std::filesystem::path& userDir) {
    return userDir.empty() ? std::filesystem::path("3d-pool-story.sav") : userDir / "story.sav";
}

std::filesystem::path savedRankedMatchFile(const std::filesystem::path& userDir) {
    return userDir.empty() ? std::filesystem::path("3d-pool-ranked.sav") : userDir / "ranked.sav";
}

} // namespace snooker::moments
