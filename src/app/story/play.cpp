#include "app/story/play.hpp"

#include <algorithm>
#include <span>
#include <utility>

namespace snooker::story {

namespace {

struct Placed {
    int ball;
    Vec2 at;
};
// The end of a rack of 8-ball: the player's solids and the 8 can all be potted, the rival's stripes are no harder.
constexpr std::array<Placed, 10> kFourEach{{{kCueBallId, {0.02, 0.38}}, {1, {0.34, 0.08}}, {2, {-0.36, -0.28}}, {3, {0.16, -0.62}}, {4, {-0.24, -0.92}}, {8, {0.10, -0.90}},
                                            {9, {0.42, -0.42}}, {10, {-0.44, 0.40}}, {11, {-0.12, 0.88}}, {12, {-0.40, -0.66}}}};
// Snooker, on the full-size table: loose reds round the pink and the black. Placed so that a good player makes about 18 from here.
constexpr std::array<Placed, 6> kFiveReds{{{kCueBallId, {-0.15, -1.04}}, {1, {0.66, -1.17}}, {2, {-0.40, -1.37}}, {3, {0.17, -1.16}}, {4, {-0.02, -1.05}}, {5, {0.34, -1.04}}}};

TableState tableOf(Start start, const TableGeometry& g) {
    const bool pool = start == Start::FourEach;
    TableState t = pool ? g.createHeyballRack() : g.createSnookerRack();
    const std::span<const Placed> placed = pool ? std::span<const Placed>(kFourEach) : std::span<const Placed>(kFiveReds);
    for (auto& b : t.balls)
        if (pool || b.id <= kLastRedId) b.inTable = false, b.pocketed = true;
    for (const Placed& p : placed) pool::restoreToSlate(t.balls[static_cast<std::size_t>(p.ball)], p.at, g.spec().ballRadius);
    return t;
}

int racksBefore(const Bout& b) { return b.racks[0] + b.racks[1]; }

} // namespace

const Chapter& chapterAt(const At& at) { return stories()[static_cast<std::size_t>(at.story)].chapters[static_cast<std::size_t>(at.chapter)]; }

const Option& optionAt(const At& at) {
    const auto& all = chapterAt(at).options;
    return all[static_cast<std::size_t>(std::clamp(at.option, 0, static_cast<int>(all.size()) - 1))];
}

const Bout* boutAt(const At& at) {
    if (at.story < 0 || at.story >= static_cast<int>(stories().size()) || at.chapter < 0 || at.chapter >= kChapters || at.option < 0 ||
        at.option >= static_cast<int>(chapterAt(at).options.size()))
        return nullptr;
    const auto& bouts = optionAt(at).bouts;
    return at.bout >= 0 && at.bout < static_cast<int>(bouts.size()) ? &bouts[static_cast<std::size_t>(at.bout)] : nullptr;
}

At nextMatch(const Progress& progress, int story, int chapter, int option) {
    const ChapterRecord& r = progress.at(story, chapter);
    const At at{story, chapter, option, r.choice == option ? r.bout : 0};
    return boutAt(at) ? at : At{story, chapter, option, 0};
}

MatchConfig matchFor(const Bout& b, double skill, uint64_t seed) {
    MatchConfig c{};
    c.ruleset = b.game;
    c.playMode = PlayMode::VsAI;
    c.aiPersona = AIPersona{skill, someone(b.rival).style};
    c.tableSize = tournamentSize(b.game);
    c.pockets = b.pockets;
    if (b.game == GameRulesetType::ChineseNineBall) c.targetPoints = b.length;
    else c.bestOfFrames = b.length;
    c.shotClockEnabled = b.clock > 0;
    if (b.clock > 0) c.shotClockSeconds = b.clock;
    c.firstBreaker = b.rivalBreaks ? 1 : 0;
    c.rngSeed = seed;
    return c;
}

MatchStanding startOf(const Bout& b, const MatchConfig& match) {
    MatchController fresh;
    fresh.startMatch(match);
    MatchStanding s = fresh.standing();
    s.frameNumber = 1 + racksBefore(b);
    s.now.framesWon = s.framesWonBefore = b.racks;
    s.clockLeft = match.shotClockSeconds;
    RulesState& r = s.now.rules;
    if (b.start == Start::FourEach) {
        s.now.table = tableOf(b.start, fresh.geometry());
        r.phase = TurnPhase::Aiming;
        r.activePlayer = 0;
        r.isBreakShot = r.tableOpen = false;
        r.playerGroup = {BallGroup::Solid, BallGroup::Stripe};
        r.notice = {.id = NoticeId::ToPlay, .player = 0};
    } else if (b.start == Start::FiveReds) {
        MatchConfig there = match;
        there.drill = tableOf(b.start, fresh.geometry());
        MatchController laid;
        laid.startMatch(there);
        s.now = laid.snapshot();
        s.now.framesWon = b.racks;
        r.shotClock = fresh.rulesState().shotClock;
        r.snooker.threeMissRuleEnabled = true;
        r.snooker.notice = r.notice = {.id = NoticeId::ToPlay, .player = 0};
    }
    if (b.game == GameRulesetType::Snooker) r.scores = r.snooker.scores = b.points;
    return s;
}

void restartRack(MatchController& match, const Bout& b) {
    const MatchConfig config = match.config();
    if (match.frameNumber() == 1 + racksBefore(b)) match.resumeMatch(config, startOf(b, config));
    else match.restartFrame();
}

double powerLimit(const Bout& b, const RulesState& rules) { return rules.isBreakShot ? b.breakPower : b.power; }

void Watch::observe(const moments::News& news, const moments::MatchStats& stats) {
    if (!news.rackOver) return;
    const int fouls = stats.player(0).fouls;
    cleanBefore = cleanFrame;
    cleanFrame = cleanFrame || (news.winner == 0 && fouls == foulsBefore);
    foulsBefore = fouls;
}

void Watch::restarted(const moments::MatchStats& stats, bool over) {
    if (over) cleanFrame = cleanBefore;
    foulsBefore = stats.player(0).fouls;
}

Result Watch::result(const MatchController& match, const moments::MatchStats& stats) const {
    const moments::PlayerStats me = stats.player(0);
    const Star& star = chapterAt(at).third;
    Result r{match.matchWinner() == 0, me.fouls == 0, false};
    switch (star.kind) {
        case Star::Kind::Run: r.third = me.bestRun >= star.value; break;
        case Star::Kind::Break: r.third = me.highBreak >= star.value; break;
        case Star::Kind::CleanFrame: r.third = cleanFrame; break;
    }
    return r;
}

bool fits(const Watch& watch, const MatchConfig& m) {
    const Bout* b = boutAt(watch.at);
    if (!b) return false;
    const MatchConfig like = matchFor(*b, watch.skill, m.rngSeed);
    return m.playMode == like.playMode && m.ruleset == like.ruleset && m.pockets == like.pockets && // On any table: snooker was once played on the 9-ft one
           (b->game == GameRulesetType::ChineseNineBall ? m.targetPoints == like.targetPoints : m.bestOfFrames == like.bestOfFrames) &&
           m.shotClockEnabled == like.shotClockEnabled && (!like.shotClockEnabled || m.shotClockSeconds == like.shotClockSeconds);
}

// ------------------------------------------------------------------------------------------- alone
MatchConfig Solo::match(uint64_t seed) {
    MatchConfig c{};
    c.ruleset = GameRulesetType::Snooker;
    c.playMode = PlayMode::Local2Player;
    c.tableSize = tournamentSize(c.ruleset);
    c.pockets = PocketSize::Standard;
    c.bestOfFrames = 1;
    c.rngSeed = seed;
    c.drill = tableOf(Start::FiveReds, TableGeometry(tableSpecFor(c.ruleset, c.tableSize, c.pockets)));
    return c;
}

void Solo::begun(const MatchController& match) {
    visit_ = 0;
    pause_ = 0.0;
    last_ = match.phase();
}

Solo::Event Solo::observe(const MatchController& match, double dt, bool held) {
    if (pause_ > 0.0) {
        if (!held) pause_ -= dt;
        if (pause_ > 0.0) return Event::None;
        pause_ = 0.0;
        return finished() ? Event::Finished : Event::SetUp;
    }
    const TurnPhase now = match.phase(), before = std::exchange(last_, now);
    if (before != TurnPhase::Simulating || now == TurnPhase::Simulating || finished()) return Event::None;
    const RulesState& r = match.rulesState();
    const bool scored = !r.lastFoul.occurred && r.snooker.highestBreak[0] > visit_; // Of this frame, which is this visit
    fouled_ = fouled_ || r.lastFoul.occurred;
    const bool missing = !reached();
    if (scored) visit_ = r.snooker.highestBreak[0];
    if (scored && now == TurnPhase::Aiming && r.activePlayer == 0) return missing && reached() ? Event::Reached : Event::Scored;
    best_ = std::max(best_, visit_);
    ++tries_;
    pause_ = r.lastFoul.occurred ? kFoulPause : kPause;
    return Event::Missed;
}

} // namespace snooker::story
