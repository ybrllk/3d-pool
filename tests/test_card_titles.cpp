// What is won for the player's card: the titles, the last 200 shots and the six sides, and their file.
#include "app/card/card_book.hpp"
#include "app/card/how_you_play.hpp"
#include "app/card/titles.hpp"
#include "app/moments/saved_match.hpp"
#include "app/training/progress.hpp"
#include "core/ai_player.hpp"
#include "core/training.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <type_traits>

using namespace snooker;
using namespace snooker::card;
using items::bit;
using items::Deed;

static_assert(std::is_trivially_copyable_v<ShotLog>); // Nothing to allocate during a shot
static_assert(std::is_trivially_copyable_v<Watch>);

namespace {

MatchConfig match(GameRulesetType mode, int bestOf, uint64_t seed) {
    MatchConfig c{};
    c.ruleset = mode;
    c.playMode = PlayMode::Local2Player; // Both sides are played by hand here
    c.pockets = PocketSize::Standard;
    c.bestOfFrames = bestOf;
    c.targetPoints = 20;
    c.rngSeed = seed;
    return c;
}

struct Seat {
    Watch watch;
    ShotLog log;
    uint32_t deeds = 0;
};

// Two computer players at one table, with both seats watched.
struct Table {
    MatchController mc;
    moments::MatchStats stats;
    std::array<Seat, 2> seats;
    std::array<AIPlayer, 2> hands;
    moments::News news{};

    explicit Table(const MatchConfig& c, double one = 1.0, double two = 1.0) {
        hands[0].configure(one, AIStyle::Balanced, 7);
        hands[1].configure(two, AIStyle::Balanced, 8);
        mc.startMatch(c);
        for (int s = 0; s < 2; ++s) seats[static_cast<std::size_t>(s)].watch.begin(mc, s, seats[static_cast<std::size_t>(s)].log);
    }
    void look() {
        const moments::News n = stats.observe(mc);
        if (n.rackOver) news = n;
        for (Seat& s : seats) s.deeds |= s.watch.observe(mc, stats, n, s.log);
    }
    // One decision, and the shot to its end
    void step() {
        const RulesState r = mc.rulesState();
        AIPlayer& hand = hands[static_cast<std::size_t>(mc.activePlayer())];
        news = {};
        if (r.phase == TurnPhase::FrameOver) mc.startNextFrame();
        else if (isPlacementPhase(r.phase)) REQUIRE(mc.placeCueBall(hand.planCuePlacement(mc.ruleset(), r, mc.table())));
        else if (r.phase == TurnPhase::FoulDecision) mc.applyFoulChoice(hand.chooseFoulChoice(mc.ruleset(), r, mc.table()));
        else if (r.phase == TurnPhase::BreakDecision) mc.applyBreakChoice(hand.chooseBreakChoice(mc.ruleset(), r, mc.table()));
        else if (r.phase == TurnPhase::PushOutDecision) mc.applyPushOutChoice(hand.choosePlayAfterPushOut(mc.ruleset(), r, mc.table()));
        else {
            const auto plan = hand.plan(mc.ruleset(), mc.physics(), r, mc.table());
            if (plan.pushOut) mc.declarePushOut();
            mc.setCalledPocket(plan.calledPocket);
            REQUIRE(mc.executeShot(plan.shot));
        }
        look();
        while (mc.phase() == TurnPhase::Simulating) {
            mc.update(1.0 / 60.0);
            look();
        }
    }
};

uint32_t down(const TableState& t) {
    uint32_t mask = 0;
    for (int id = 1; id < kMaxBalls; ++id)
        if (const BallState& b = t.balls[static_cast<std::size_t>(id)]; b.pocketed || !b.inTable) mask |= 1u << id;
    return mask;
}

Shot shot(bool tried, bool made, bool far = false, Shot::Next next = Shot::Next::None) {
    Shot s{};
    s.tried = tried, s.made = made, s.far = far, s.next = next;
    return s;
}

Score side(const ShotLog& log, Side s) { return howYouPlay(log)[static_cast<std::size_t>(s)]; }

struct TempDir {
    std::filesystem::path path;
    explicit TempDir(const char* name) : path(std::filesystem::temp_directory_path() / name) { std::filesystem::remove_all(path); }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

} // namespace

TEST_CASE("Titles: a rack counts as run only with every ball in the one visit", "[card]") {
    // At a real table, against a count kept by hand
    for (const GameRulesetType mode : {GameRulesetType::Heyball, GameRulesetType::NineBall}) {
        CAPTURE(static_cast<int>(mode));
        int runs = 0, others = 0;
        for (uint64_t seed = mode == GameRulesetType::NineBall ? 2 : 1; seed <= 12 && (runs == 0 || others == 0); ++seed) { // Until one comes along
            Table t(match(mode, 7, seed));
            std::array<bool, 2> had{};
            int visitor = -1;
            uint32_t before = 0;
            while (t.mc.phase() != TurnPhase::MatchOver) {
                const RulesState r = t.mc.rulesState();
                const uint32_t start = down(t.mc.table());
                if (r.phase == TurnPhase::Aiming && visitor != r.activePlayer) visitor = r.activePlayer, before = start;
                const bool shoots = r.phase == TurnPhase::Aiming;
                t.step();
                if (!shoots) {
                    if (r.phase == TurnPhase::FrameOver) visitor = -1;
                    continue;
                }
                const RulesState& now = t.mc.rulesState();
                if (t.news.rackOver) {
                    const uint32_t after = down(t.mc.table()), inVisit = after & ~before;
                    uint32_t need = 0x3FE; // 1 to 9
                    if (mode == GameRulesetType::Heyball) {
                        need = 1u << 8;
                        for (int id = 1; id <= 15; ++id)
                            if (t.mc.table().balls[static_cast<std::size_t>(id)].group == now.playerGroup[static_cast<std::size_t>(std::max(0, t.news.winner))]) need |= 1u << id;
                    }
                    const bool run = t.news.winner == visitor && !now.lastFoul.occurred && (inVisit & need) == need;
                    if (run) had[static_cast<std::size_t>(visitor)] = true, ++runs;
                    else ++others;
                    visitor = -1;
                } else if (now.activePlayer != visitor || now.lastFoul.occurred || now.phase == TurnPhase::PushOutDecision) {
                    visitor = -1;
                }
            }
            for (const std::size_t s : {0u, 1u}) CHECK(((t.seats[s].deeds & bit(Deed::RackRunner)) != 0) == had[s]);
        }
        CHECK(runs > 0); // Or this proves nothing
        CHECK(others > 0);
    }
}

TEST_CASE("Titles: the balls a run takes", "[card]") {
    MatchController mc;
    mc.startMatch(match(GameRulesetType::Heyball, 3, 5));
    TableState t = mc.table();
    uint32_t solids = 0;
    for (int id = 1; id <= 15; ++id) {
        BallState& b = t.balls[static_cast<std::size_t>(id)];
        if (b.group == BallGroup::Solid || b.group == BallGroup::Eight) b.pocketed = true, solids |= 1u << id;
    }
    using R = GameRulesetType;
    CHECK(ranRack(R::Heyball, BallGroup::Solid, t, 0));
    CHECK(ranRack(R::AmericanEightBall, BallGroup::Solid, t, 0));
    CHECK(ranRack(R::Heyball, BallGroup::Solid, t, ~solids)); // The other player's balls do not matter
    for (int id = 1; id <= 15; ++id)
        if ((solids >> id) & 1u) CHECK_FALSE(ranRack(R::Heyball, BallGroup::Solid, t, 1u << id)); // One was down already
    CHECK_FALSE(ranRack(R::Heyball, BallGroup::Stripe, t, 0));
    CHECK_FALSE(ranRack(R::Heyball, BallGroup::Cue, t, 0)); // Never chose: the 8 went down too soon
    CHECK_FALSE(ranRack(R::Snooker, BallGroup::Cue, t, 0));

    mc.startMatch(match(GameRulesetType::NineBall, 3, 5));
    t = mc.table();
    for (int id = 1; id <= 9; ++id) t.balls[static_cast<std::size_t>(id)].pocketed = id != 4;
    CHECK_FALSE(ranRack(R::NineBall, BallGroup::Cue, t, 0)); // The 9 early
    t.balls[4].pocketed = true;
    CHECK(ranRack(R::NineBall, BallGroup::Cue, t, 0));
    CHECK_FALSE(ranRack(R::NineBall, BallGroup::Cue, t, 1u << 1));
}

TEST_CASE("Titles: what a won match is worth", "[card]") {
    const auto worth = [](PlayMode play, AIDifficulty ai, bool rival, int bestOf, bool points, int fouls, bool behind) {
        MatchConfig c = match(points ? GameRulesetType::ChineseNineBall : GameRulesetType::Heyball, bestOf, 1);
        c.playMode = play, c.aiDifficulty = ai;
        if (rival) c.aiPersona = AIPersona{1.0, AIStyle::Balanced};
        return wonWith(c, points, fouls, behind);
    };
    constexpr auto AI = PlayMode::VsAI, Friend = PlayMode::Local2Player;
    constexpr auto Pro = AIDifficulty::Pro, Easy = AIDifficulty::Easy;
    CHECK(worth(AI, Easy, false, 3, false, 1, false) == 0);
    CHECK(worth(AI, Easy, false, 3, false, 0, false) == bit(Deed::CleanHands));
    CHECK(worth(AI, Easy, false, 1, false, 0, false) == 0); // One rack is not enough
    CHECK(worth(AI, Easy, false, 1, true, 0, false) == bit(Deed::CleanHands)); // First to 20
    CHECK(worth(Friend, Easy, false, 5, false, 0, false) == bit(Deed::CleanHands));
    CHECK(worth(AI, Pro, false, 3, false, 2, false) == bit(Deed::GiantKiller));
    CHECK(worth(AI, Pro, false, 1, false, 2, false) == 0);
    CHECK(worth(AI, Pro, true, 3, false, 2, false) == 0); // A career rival is not Pro
    CHECK(worth(Friend, Pro, false, 3, false, 2, false) == 0);
    CHECK(worth(AI, Easy, false, 5, false, 2, true) == bit(Deed::Comeback));
    CHECK(worth(AI, Pro, false, 5, false, 0, true) == (bit(Deed::CleanHands) | bit(Deed::GiantKiller) | bit(Deed::Comeback)));
}

TEST_CASE("Titles: a comeback, kept through closing the game, and none after a restarted rack", "[card]") {
    for (const bool restarted : {false, true}) {
        CAPTURE(restarted);
        Table t(match(GameRulesetType::Heyball, 5, 3), 1.0, 0.0);
        const auto giveAway = [&](int loser) {
            if (t.mc.phase() == TurnPhase::FrameOver) t.mc.startNextFrame();
            t.look();
            while (t.mc.activePlayer() != loser || t.mc.phase() == TurnPhase::Simulating) t.step();
            t.mc.concedeFrame();
            t.look();
        };
        giveAway(0);
        CHECK(t.seats[0].deeds == 0);
        giveAway(0);
        REQUIRE(t.mc.framesWon() == std::array<int, 2>{0, 2});

        // Closed and opened again
        const auto saved = moments::unpackMatch(moments::packMatch({t.mc.config(), -1, t.mc.standing(), t.stats, t.seats[0].watch}));
        REQUIRE(saved);
        REQUIRE(saved->watch);
        t.seats[0].watch = *saved->watch;
        if (restarted) {
            t.mc.startNextFrame();
            t.look();
            t.mc.restartFrame();
            t.stats.restartRack();
            t.seats[0].watch.restarted();
        }
        while (t.mc.phase() != TurnPhase::MatchOver) giveAway(1);
        REQUIRE(t.mc.matchWinner() == 0);
        CHECK(((t.seats[0].deeds & bit(Deed::Comeback)) != 0) == !restarted);
        if (restarted) CHECK(t.seats[0].deeds == 0);
        CHECK(t.seats[1].deeds == 0);
    }
}

TEST_CASE("Titles: a rack run after a restart is known, but brings no title", "[card]") {
    std::array<int, 2> run{};
    for (const bool restarted : {false, true}) {
        Table t(match(GameRulesetType::NineBall, 15, 2));
        if (restarted)
            for (Seat& s : t.seats) s.watch.restarted();
        while (t.mc.phase() != TurnPhase::MatchOver) {
            t.step();
            for (const Seat& s : t.seats) run[restarted ? 1 : 0] += s.watch.rackJustRun() ? 1 : 0;
        }
        CHECK((((t.seats[0].deeds | t.seats[1].deeds) & bit(Deed::RackRunner)) != 0) == !restarted);
    }
    CHECK(run[0] > 0);
    CHECK(run[0] == run[1]);
}

TEST_CASE("Titles: a visit that was closed in the middle still counts whole", "[card]") {
    // Every rack here is watched twice: straight through, and by a watch that is written down and read after every shot
    int runs = 0;
    for (uint64_t seed = 1; seed <= 8 && runs == 0; ++seed) {
        Table t(match(GameRulesetType::Heyball, 7, seed));
        while (t.mc.phase() != TurnPhase::MatchOver) {
            t.step();
            if (t.mc.phase() == TurnPhase::MatchOver) break;
            const auto saved = moments::unpackMatch(moments::packMatch({t.mc.config(), -1, t.mc.standing(), t.stats, t.seats[0].watch}));
            REQUIRE(saved);
            t.seats[0].watch = *saved->watch;
        }
        Table same(match(GameRulesetType::Heyball, 7, seed));
        while (same.mc.phase() != TurnPhase::MatchOver) same.step();
        CHECK(same.seats[0].deeds == t.seats[0].deeds);
        CHECK(same.seats[0].log == t.seats[0].log);
        runs += (t.seats[0].deeds & bit(Deed::RackRunner)) != 0;
    }
    CHECK(runs > 0);
}

TEST_CASE("An unfinished match from before there were cards still opens", "[card][saved]") {
    MatchController mc;
    mc.startMatch(match(GameRulesetType::Heyball, 3, 5));
    const std::string file = moments::packMatch({mc.config(), -1, mc.standing(), {}, std::nullopt}); // As it was written then
    const auto saved = moments::unpackMatch(file);
    REQUIRE(saved);
    CHECK_FALSE(saved->watch);
    CHECK(moments::packMatch({mc.config(), -1, mc.standing(), {}, Watch{}}).size() > file.size());
}

TEST_CASE("Titles: a Big Gold, and a break of a hundred", "[card]") {
    for (const uint32_t which : {bit(Deed::BigGold), bit(Deed::Century)}) {
        const bool gold = which == bit(Deed::BigGold);
        int seen = 0;
        for (uint64_t seed = 9; seed <= 60 && seen == 0; ++seed) {
            if (gold) {
                Table t(match(GameRulesetType::ChineseNineBall, 1, seed));
                std::array<bool, 2> had{};
                while (t.mc.phase() != TurnPhase::MatchOver) {
                    t.step();
                    if (t.news.rackOver && t.mc.rulesState().rackResult == RackResult::BigGold) had[static_cast<std::size_t>(t.news.winner)] = true, ++seen;
                }
                for (const std::size_t s : {0u, 1u}) CHECK(((t.seats[s].deeds & which) != 0) == had[s]);
            } else { // A top player on the line-up, with every miss taken back
                MatchConfig c = training::matchFor(17, 0);
                c.playMode = PlayMode::FreePractice;
                Table t(c);
                t.hands[0].configure(1.0, AIStyle::Balanced, seed); // Another try, should this one end up with no shot on
                const auto& f = t.mc.rulesState().snooker;
                for (int i = 0; i < 150 && f.currentBreak < 100; ++i) {
                    const int before = f.currentBreak;
                    REQUIRE(t.mc.phase() == TurnPhase::Aiming);
                    CHECK((t.seats[0].deeds & which) == 0);
                    t.step();
                    if (f.currentBreak <= before) REQUIRE(t.mc.undoPracticeShot());
                }
                if (f.currentBreak < 100) continue;
                ++seen;
                CHECK((t.seats[0].deeds & which) != 0);
                CHECK(t.seats[1].deeds == 0);
            }
        }
        CAPTURE(gold);
        CHECK(seen > 0);
    }
}

TEST_CASE("Shots: which were tried as a pot, and how long they were", "[card]") {
    MatchController mc;
    mc.startMatch(match(GameRulesetType::Heyball, 3, 5));
    const TableGeometry& g = mc.geometry();
    const Vec2 corner = g.pockets()[0].mouthCenter;
    const Vec2 ball = corner * 0.5; // On the line from the middle of the table
    const Vec2 to = (corner - ball) / (corner - ball).length();
    const auto turned = [&](double degrees) {
        const double a = degrees * 3.14159265358979 / 180.0;
        return Vec2{to.x * std::cos(a) - to.z * std::sin(a), to.x * std::sin(a) + to.z * std::cos(a)};
    };
    const double pocketAway = (corner - ball).length();
    const Vec2 near = ball - to * 0.3;
    CHECK(readShot(g, near, ball, to).tried);
    CHECK(readShot(g, near, ball, turned(4.5)).tried);
    CHECK(readShot(g, near, ball, turned(-4.5)).tried);
    CHECK_FALSE(readShot(g, near, ball, turned(12.0)).tried);
    CHECK_FALSE(readShot(g, near, ball, turned(180.0 + 25.0)).tried);
    CHECK(readShot(g, near, ball, to).far == (0.3 + pocketAway > kFar));
    CHECK(readShot(g, ball - to * (kFar - pocketAway + 0.01), ball, to).far);
    CHECK_FALSE(readShot(g, ball - to * (kFar - pocketAway - 0.01), ball, to).far);
}

TEST_CASE("Shots: a match writes down what each player did, and nothing of the other's", "[card]") {
    for (const GameRulesetType mode : {GameRulesetType::Heyball, GameRulesetType::Snooker}) {
        Table t(match(mode, mode == GameRulesetType::Snooker ? 1 : 3, 9), 0.7, 0.7);
        int tried = 0, missed = 0, safe = 0, followed = 0;
        for (int i = 0; i < 90 && t.mc.phase() != TurnPhase::MatchOver; ++i) t.step();
        for (const std::size_t s : {0u, 1u}) {
            const auto p = t.stats.player(static_cast<int>(s));
            const ShotLog& log = t.seats[s].log;
            CHECK(log.size() == p.shots + (mode == GameRulesetType::Snooker ? 0 : p.breaks));
            int made = 0, breaks = 0;
            for (int i = 0; i < log.size(); ++i) {
                const Shot& x = log.at(i);
                CHECK((!x.made || x.tried || x.breakShot));
                made += x.made && !x.breakShot;
                breaks += x.breakShot;
                tried += x.tried, missed += x.tried && !x.made;
                safe += x.next != Shot::Next::None && !x.made;
                followed += x.made && x.next == Shot::Next::Potted;
                CHECK((x.next != Shot::Next::Pending || i == log.size() - 1));
                if (x.made && !x.breakShot && i + 1 < log.size() && x.next != Shot::Next::None) CHECK((x.next == Shot::Next::Potted) == log.at(i + 1).made);
            }
            CHECK(made == p.pots);
            CHECK(breaks == (mode == GameRulesetType::Snooker ? 0 : p.breaks));
        }
        CHECK(tried > 10);
        CHECK(missed > 0);
        CHECK(safe > 0);
        CHECK(followed > 0);
    }
}

TEST_CASE("Shots: the last 200 are kept", "[card]") {
    ShotLog log;
    for (int i = 0; i < kShotsKept + 1; ++i) {
        Shot s = shot(true, i != 0);
        s.balls = i % 3;
        log.add(s);
    }
    CHECK(log.size() == kShotsKept);
    CHECK(log.at(0).made); // The miss at the start has gone
    CHECK(log.at(0).balls == 1);
    CHECK(log.at(kShotsKept - 1).balls == kShotsKept % 3);
}

TEST_CASE("How you play: each side, from known shots", "[card]") {
    ShotLog log;
    const auto fill = [&](int n, const Shot& s) { for (int i = 0; i < n; ++i) log.add(s); };
    fill(6, shot(true, true, false, Shot::Next::Potted));
    fill(3, shot(true, false, true));
    CHECK_FALSE(side(log, Side::Potting).known()); // Nine
    fill(1, shot(true, true, true, Shot::Next::Missed));
    CHECK(side(log, Side::Potting).known());
    CHECK(side(log, Side::Potting).value == 70);
    CHECK(side(log, Side::Long).shots == 4);
    CHECK(side(log, Side::Long).value == 25);
    CHECK(side(log, Side::Position).shots == 7);
    CHECK(side(log, Side::Position).value == 86); // 6 of 7
    fill(3, shot(false, false, false, Shot::Next::Missed)); // Safe
    fill(1, shot(false, false, false, Shot::Next::Potted)); // Not so safe
    fill(1, shot(false, false, false, Shot::Next::Pending));
    CHECK(side(log, Side::Safety).shots == 4);
    CHECK(side(log, Side::Safety).value == 75);
    CHECK(side(log, Side::Potting).shots == 10); // None of those was a try
    Shot b{};
    b.breakShot = true;
    for (const int balls : {0, 1, 2, 3}) {
        b.balls = balls, b.made = balls > 0;
        log.add(b);
    }
    CHECK(side(log, Side::Break).shots == 4);
    CHECK(side(log, Side::Break).value == 63); // 0, 50, 100, 100
    CHECK(side(log, Side::Potting).shots == 10);
    Shot last = shot(true, true);
    last.matchPoint = true;
    log.add(last), last.made = false, log.add(last);
    CHECK(side(log, Side::Nerve).shots == 2);
    CHECK(side(log, Side::Nerve).value == 50);
    for (const Score& s : howYouPlay(ShotLog{})) CHECK((s.shots == 0 && s.value == 0 && !s.known()));
}

TEST_CASE("Card book: written and read, and never half read", "[card]") {
    Book b{};
    b.deeds = bit(Deed::Century) | bit(Deed::Comeback);
    for (int i = 0; i < 230; ++i) {
        Shot s = shot(i % 2 == 0, i % 4 == 0, i % 5 == 0, static_cast<Shot::Next>(i % 4));
        s.breakShot = i % 7 == 0, s.matchPoint = i % 11 == 0, s.balls = i % 4;
        b.shots.add(s);
    }
    const std::string file = serializeBook(b);
    const auto back = parseBook(file);
    REQUIRE(back);
    CHECK(back->deeds == b.deeds);
    CHECK(back->shots == b.shots);
    CHECK(serializeBook(*back) == file);
    CHECK(file.find("titles=century,comeback") != std::string::npos);
    CHECK(parseBook(serializeBook({}))->shots.size() == 0);
    for (std::size_t cut = 0; cut + 2 < file.size(); cut += 7) CHECK_FALSE(parseBook(file.substr(0, cut)));
    for (const char* wrong : {"[card]\nversion=2\ntitles=\nshots=\n\n[end]\n", "[card]\nversion=1\ntitles=wizard\nshots=\n\n[end]\n",
                              "[card]\nversion=1\ntitles=\nshots=12\n\n[end]\n", "[card]\nversion=1\ntitles=\nshots=zzz\n\n[end]\n",
                              "[card]\nversion=1\ntitles=\nshots=fff\n\n[end]\n", "[card]\nversion=1\nshots=\n\n[end]\n", ""})
        CHECK_FALSE(parseBook(wrong));

    const TempDir dir("pool_card_book");
    const auto path = bookFile(dir.path);
    bool unreadable = true;
    CHECK(loadBook(path, &unreadable) == std::nullopt);
    CHECK_FALSE(unreadable);
    REQUIRE(saveBook(b, path));
    CHECK(loadBook(path)->shots == b.shots);
    std::ofstream(path) << "rubbish";
    std::filesystem::path bak = path;
    bak += ".bak";
    std::filesystem::remove(bak);
    CHECK(loadBook(path, &unreadable) == std::nullopt);
    CHECK(unreadable);
}

TEST_CASE("Titles: an old career is given what it deserves, once", "[card]") {
    career::Progress career;
    moments::Records records;
    training::Progress trained;
    Book b{};
    // What is new is only told: whoever announces it books it
    const auto given = [&](const moments::Records* old) {
        const uint32_t before = b.deeds, fresh = adopt(b, career, trained, old);
        CHECK(b.deeds == before);
        b.deeds |= fresh;
        return fresh;
    };
    CHECK(given(&records) == 0);
    records.highBreak = 99;
    records.racksCleared = 12; // Kept too loosely to say
    CHECK(given(&records) == 0);
    records.highBreak = 100;
    CHECK(given(nullptr) == 0); // Not a first start: matches say so themselves
    CHECK(given(&records) == bit(Deed::Century));
    CHECK(given(&records) == 0);
    for (int i = 0; i < career::kRivals; ++i) {
        CHECK(given(nullptr) == 0);
        career.rivals[static_cast<std::size_t>(i)] = {1, 1, false, false};
    }
    CHECK(given(nullptr) == bit(Deed::Champion));
    for (int id = training::kLessons; id < training::kExercises; ++id) {
        CHECK(given(nullptr) == 0);
        trained.best[static_cast<std::size_t>(id - training::kLessons)] = training::exercise(id).most;
    }
    REQUIRE(trained.stars() == 36);
    CHECK(given(nullptr) == bit(Deed::StraightShooter));
    CHECK(b.deeds == (bit(Deed::Champion) | bit(Deed::Century) | bit(Deed::StraightShooter)));
}
