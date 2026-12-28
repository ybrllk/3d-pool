// A match between two copies of the game: both must show the same table after every shot, whatever the
// line between them does, and nothing that comes in may upset them.
#include <catch2/catch_test_macros.hpp>

#include "core/match_action.hpp"
#include "net/friend_match.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <memory>
#include <random>

using namespace snooker;
using net::Bytes;
using net::FriendMatch;
using Kind = MatchAction::Kind;

namespace {

struct Fate {
    double delay = 0.05, jitter = 0.0;
    int lose = 0, repeat = 0; // Percent
};

// Two ends of one line in the same process
struct Wire {
    struct Letter { double due; Bytes text; };
    Fate fate;
    double now[2] = {0.0, 0.0}; // Each end has its own idea of the time
    std::deque<Letter> to[2];
    bool cut = false, gone[2] = {false, false};
    net::Line::Trouble trouble = net::Line::Trouble::None;
    std::minstd_rand dice{7};
    std::size_t biggest = 0;
    int sent = 0;
    int percent() { return static_cast<int>(dice() % 100); }
};

class WireEnd : public net::Line {
public:
    WireEnd(std::shared_ptr<Wire> w, int side) : w_(std::move(w)), side_(side) {}
    void update(double dt) override { w_->now[side_] += dt; }
    bool online() const override { return !w_->cut; }
    bool friendHere() const override { return !w_->cut && !w_->gone[1 - side_]; }
    Trouble trouble() const override { return w_->trouble; }
    void send(const Bytes& m) override {
        w_->biggest = std::max(w_->biggest, m.size());
        ++w_->sent;
        if (!friendHere() || w_->percent() < w_->fate.lose) return;
        auto& box = w_->to[1 - side_];
        double due = w_->now[1 - side_] + w_->fate.delay + w_->fate.jitter * w_->percent() / 100.0;
        if (!box.empty()) due = std::max(due, box.back().due);
        for (int i = w_->percent() < w_->fate.repeat ? 2 : 1; i > 0; --i) box.push_back({due, m});
    }
    bool receive(Bytes& m) override {
        auto& box = w_->to[side_];
        if (box.empty() || box.front().due > w_->now[side_]) return false;
        m = std::move(box.front().text);
        box.pop_front();
        return true;
    }

private:
    std::shared_ptr<Wire> w_;
    int side_;
};

MatchConfig settingsFor(GameRulesetType mode) {
    MatchConfig c{};
    c.ruleset = mode;
    c.bestOfFrames = 3;
    c.targetPoints = 20;
    c.pockets = PocketSize::Standard;
    c.shotClockEnabled = mode != GameRulesetType::Snooker;
    c.rngSeed = 99;
    return c;
}

struct Pair {
    std::shared_ptr<Wire> wire = std::make_shared<Wire>();
    std::unique_ptr<FriendMatch> side[2];
    MatchController match[2];
    double step[2] = {1.0 / 60.0, 1.0 / 60.0};

    explicit Pair(const MatchConfig& c, Fate f = {}) {
        wire->fate = f;
        side[0] = FriendMatch::host(std::make_unique<WireEnd>(wire, 0), "Ada", c);
        side[1] = FriendMatch::guest(std::make_unique<WireEnd>(wire, 1), "小明");
    }
    void tick() {
        for (int i = 0; i < 2; ++i) side[i]->update(step[i], match[i]);
    }
    void run(double seconds) {
        for (double t = 0.0; t < seconds; t += step[0]) tick();
    }
    template <class F> bool until(F&& done, double seconds = 60.0) {
        for (double t = 0.0; t < seconds; t += step[0]) {
            if (done()) return true;
            tick();
        }
        return done();
    }
    bool begin() {
        if (!until([&] { return side[0]->stage() == FriendMatch::Stage::Room && side[1]->stage() == FriendMatch::Stage::Room; })) return false;
        side[0]->setReady(true), side[1]->setReady(true);
        return until([&] { return side[0]->matchesStarted() == 1 && side[1]->matchesStarted() == 1; });
    }
    bool level() const { return net::pack(match[0].snapshot()) == net::pack(match[1].snapshot()); }
    // Both at rest with nothing on the way
    bool settled() {
        return until([&] {
            const auto rests = [&](int i) { return match[i].phase() != TurnPhase::Simulating; };
            return rests(0) && rests(1) && level() &&
                   (side[0]->myTurn(match[0]) || side[1]->myTurn(match[1]) || isFrameEndPhase(match[0].phase()));
        });
    }
};

// Something to do for the player whose turn it is; mostly sensible, so that balls drop
MatchAction someAction(const MatchController& m, std::minstd_rand& dice) {
    const TurnPhase p = m.phase();
    const auto roll = [&](int n) { return static_cast<int>(dice() % static_cast<unsigned>(n)); };
    if (isPlacementPhase(p))
        return MatchAction::place(m.geometry().findValidCueBallSpot(p == TurnPhase::BallInHandBehindHeadString, p == TurnPhase::PlaceCueInD, m.table()));
    if (p == TurnPhase::PushOutDecision) return MatchAction::of(Kind::PushOutChoice, roll(2));
    if (p == TurnPhase::FoulDecision) return MatchAction::of(Kind::Foul, m.rulesState().lastFoul.replayAvailable ? roll(3) : roll(2));
    if (p == TurnPhase::BreakDecision) {
        int c = roll(4);
        while (!(m.rulesState().breakChoices & (1u << c))) c = (c + 1) % 4;
        return MatchAction::of(Kind::Break, c);
    }
    if (m.canDeclarePushOut() && roll(2) == 0) return MatchAction::of(Kind::PushOut);
    if (m.shotClock().enabled && roll(12) == 0 && !m.shotClock().extensionUsed[static_cast<std::size_t>(m.activePlayer())])
        return MatchAction::of(Kind::MoreTime);
    const auto targets = m.ruleset().legalTargets(m.rulesState(), m.table());
    const Vec3 cue = m.table().cueBall().pos;
    const Vec3 at = targets.empty() ? Vec3{} : m.table().balls[static_cast<std::size_t>(targets[static_cast<std::size_t>(roll(static_cast<int>(targets.size())))])].pos;
    ShotInput s{};
    s.aimYaw = std::atan2(at.x - cue.x, -(at.z - cue.z)) + (roll(100) - 50) * 0.0004;
    s.cueSpeed = m.geometry().spec().maxCueSpeed * (0.25 + 0.0075 * roll(100));
    s.tipOffsetX = (roll(100) - 50) * 0.008, s.tipOffsetY = (roll(100) - 50) * 0.008;
    s.elevationDeg = m.geometry().computeMinCueElevationDeg(m.table(), s.aimYaw);
    return MatchAction::play(s, m.needsCalledPocket() ? roll(6) : -1);
}

// Plays until `actions` have been taken; a rack is given up after `rackLength` of them
void playSome(Pair& p, int actions, int rackLength, std::minstd_rand& dice) {
    int inRack = 0;
    for (int done = 0; done < actions;) {
        REQUIRE(p.settled());
        const TurnPhase ph = p.match[0].phase();
        if (ph == TurnPhase::MatchOver) return;
        if (ph == TurnPhase::FrameOver) {
            const int rack = p.match[0].frameNumber();
            for (int i = 0; i < 2; ++i) p.side[i]->askNextRack(p.match[i]);
            REQUIRE(p.until([&] { return p.match[0].frameNumber() == rack + 1 && p.match[1].frameNumber() == rack + 1; }));
            inRack = 0;
            continue;
        }
        const int who = p.side[0]->myTurn(p.match[0]) ? 0 : 1;
        CHECK_FALSE(p.side[1 - who]->myTurn(p.match[1 - who]));
        const MatchAction a = ++inRack > rackLength ? MatchAction::of(Kind::Concede) : someAction(p.match[who], dice);
        CHECK_FALSE(p.side[1 - who]->act(p.match[1 - who], a)); // Not theirs to do
        if (!p.side[who]->act(p.match[who], a)) {
            CAPTURE(static_cast<int>(a.kind), a.choice, static_cast<int>(ph));
            FAIL("an action that should be allowed was not");
        }
        ++done;
    }
    REQUIRE(p.settled());
}

} // namespace

TEST_CASE("Online: the same match on both sides, in every game", "[online]") {
    const GameRulesetType modes[] = {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::ChineseNineBall, GameRulesetType::Snooker, GameRulesetType::AmericanEightBall};
    for (const auto mode : modes) {
        CAPTURE(static_cast<int>(mode));
        Pair p(settingsFor(mode));
        p.step[1] = 1.0 / 144.0; // Another screen
        REQUIRE(p.begin());
        CHECK(p.side[0]->friendName() == "小明");
        CHECK(p.side[1]->friendName() == "Ada");
        CHECK(p.match[1].config().ruleset == mode);
        std::minstd_rand dice(static_cast<unsigned>(mode) + 1);
        playSome(p, 45, 18, dice);
        CHECK(p.side[0]->corrections() == 0);
        CHECK(p.side[1]->corrections() == 0);
        CHECK(p.wire->biggest < net::kMaxMessage);
    }
}

TEST_CASE("Online: a line that loses, repeats and delays messages", "[online]") {
    Pair p(settingsFor(GameRulesetType::NineBall), Fate{0.12, 0.3, 15, 15});
    REQUIRE(p.begin());
    std::minstd_rand dice(5);
    playSome(p, 30, 12, dice);
    CHECK(p.side[0]->corrections() + p.side[1]->corrections() == 0);
}

TEST_CASE("Online: a match to its end, and another", "[online]") {
    Pair p(settingsFor(GameRulesetType::Heyball));
    REQUIRE(p.begin());
    std::minstd_rand dice(3);
    const int first = p.match[0].rulesState().breaker;
    playSome(p, 1000, 3, dice);
    REQUIRE(p.match[0].phase() == TurnPhase::MatchOver);
    CHECK(p.match[1].matchWinner() == p.match[0].matchWinner());
    p.side[1]->setReady(true);
    p.run(3.0);
    CHECK(p.side[0]->matchesStarted() == 1); // One is not enough
    CHECK(p.side[0]->friendReady());
    p.side[0]->setReady(true);
    REQUIRE(p.until([&] { return p.side[0]->matchesStarted() == 2 && p.side[1]->matchesStarted() == 2; }));
    CHECK(p.match[0].rulesState().breaker == 1 - first);
    playSome(p, 6, 10, dice);
    CHECK(p.level());
}

TEST_CASE("Online: a lost line stops the match and it goes on after", "[online]") {
    Pair p(settingsFor(GameRulesetType::Heyball));
    REQUIRE(p.begin());
    std::minstd_rand dice(8);
    playSome(p, 6, 50, dice);
    const int who = p.side[0]->myTurn(p.match[0]) ? 0 : 1;
    MatchAction a = someAction(p.match[who], dice);
    while (a.kind != Kind::Shot) {
        REQUIRE(p.side[who]->act(p.match[who], a));
        REQUIRE(p.settled());
        if (!p.side[who]->myTurn(p.match[who])) return;
        a = someAction(p.match[who], dice);
    }
    REQUIRE(p.side[who]->act(p.match[who], a));
    p.run(0.2);
    p.wire->cut = true; // In the middle of the shot
    for (auto& box : p.wire->to) box.clear();
    p.run(20.0);
    for (int i = 0; i < 2; ++i) {
        CHECK(p.side[i]->lost());
        CHECK(p.side[i]->ownLineLost());
        CHECK_FALSE(p.side[i]->myTurn(p.match[i]));
        CHECK(p.side[i]->secondsLeft() < 101.0);
        CHECK(p.side[i]->secondsLeft() > 99.0);
    }
    const double clock = p.match[who].shotClockRemaining();
    p.run(10.0);
    CHECK(p.match[who].shotClockRemaining() == clock);
    p.wire->cut = false;
    REQUIRE(p.until([&] { return !p.side[0]->lost() && !p.side[1]->lost(); }));
    REQUIRE(p.settled());
    playSome(p, 6, 50, dice);
    CHECK(p.side[0]->corrections() + p.side[1]->corrections() == 0);
}

TEST_CASE("Online: without the friend the match ends with no winner", "[online]") {
    Pair p(settingsFor(GameRulesetType::Heyball));
    REQUIRE(p.begin());
    p.wire->gone[1] = true;
    for (double t = 0.0; t < 119.0; t += 0.02) p.side[0]->update(0.02, p.match[0]);
    CHECK(p.side[0]->stage() == FriendMatch::Stage::Playing);
    for (double t = 0.0; t < 3.0; t += 0.02) p.side[0]->update(0.02, p.match[0]);
    CHECK(p.side[0]->end() == FriendMatch::End::FriendGone);
    CHECK(p.match[0].matchWinner() == -1);
}

TEST_CASE("Online: a friend who says nothing counts as gone", "[online]") {
    Pair p(settingsFor(GameRulesetType::Heyball));
    REQUIRE(p.begin());
    for (double t = 0.0; t < 8.0; t += 0.02) p.side[0]->update(0.02, p.match[0]); // Their game hangs
    CHECK(p.side[0]->lost());
    CHECK_FALSE(p.side[0]->ownLineLost());
}

TEST_CASE("Online: leaving ends it for both", "[online]") {
    Pair p(settingsFor(GameRulesetType::Snooker));
    REQUIRE(p.begin());
    p.side[1]->leave();
    CHECK(p.side[1]->end() == FriendMatch::End::YouLeft);
    p.run(1.0);
    CHECK(p.side[0]->end() == FriendMatch::End::FriendLeft);
    CHECK_FALSE(p.side[0]->act(p.match[0], MatchAction::of(Kind::Concede)));
}

TEST_CASE("Online: the room is free again when the friend goes", "[online]") {
    Pair p(settingsFor(GameRulesetType::Snooker));
    REQUIRE(p.until([&] { return p.side[0]->stage() == FriendMatch::Stage::Room; }));
    p.side[0]->setReady(true);
    p.wire->gone[1] = true;
    for (int i = 0; i < 10; ++i) p.side[0]->update(0.02, p.match[0]);
    CHECK(p.side[0]->stage() == FriendMatch::Stage::Waiting);
    CHECK_FALSE(p.side[0]->ready());
    p.wire->to[0].clear(), p.wire->to[1].clear();
    p.side[1] = FriendMatch::guest(std::make_unique<WireEnd>(p.wire, 1), "Bo");
    p.wire->gone[1] = false;
    REQUIRE(p.begin());
    CHECK(p.side[0]->friendName() == "Bo");
}

TEST_CASE("Online: only the player at the table calls the clock", "[online]") {
    Pair p(settingsFor(GameRulesetType::Heyball));
    REQUIRE(p.begin());
    REQUIRE(p.settled());
    const int who = p.side[0]->myTurn(p.match[0]) ? 0 : 1;
    p.step[1 - who] = 2.0 * p.step[who]; // The friend's clock runs out much earlier
    p.run(30.0 * p.step[0] / p.step[who]);
    CHECK(p.match[1 - who].shotClockRemaining() == 0.0);
    CHECK_FALSE(p.match[1 - who].rulesState().lastFoul.occurred);
    p.step[1 - who] = p.step[who];
    REQUIRE(p.until([&] { return p.match[0].rulesState().lastFoul.occurred && p.match[1].rulesState().lastFoul.occurred; }));
    REQUIRE(p.settled());
    CHECK(p.match[0].activePlayer() == 1 - who);
}

TEST_CASE("Online: a friend's word about the balls is not taken for ever", "[online]") {
    // Two whole copies always agree. One that says otherwise shot after shot has been changed
    for (const bool racks : {false, true}) {
        CAPTURE(racks);
        Pair p(settingsFor(GameRulesetType::Snooker));
        REQUIRE(p.begin());
        std::minstd_rand dice(4);
        playSome(p, 4, 50, dice);
        const auto over = [&] { return p.side[0]->stage() == FriendMatch::Stage::Over || p.side[1]->stage() == FriendMatch::Stage::Over; };
        for (int turns = 0; turns < 400 && !over(); ++turns) {
            if (isFrameEndPhase(p.match[0].phase())) {
                REQUIRE(p.match[0].phase() == TurnPhase::FrameOver);
                playSome(p, 1, 50, dice);
                continue;
            }
            const int who = p.side[0]->myTurn(p.match[0]) ? 0 : 1;
            const MatchAction a = someAction(p.match[who], dice);
            if (a.kind == Kind::Shot && who == 0) {
                MatchSnapshot s = p.match[0].snapshot();
                if (racks) s.framesWon[0] += 2; // Won on the way
                else s.rules.snooker.scores[0] += 7;
                p.match[0].adopt(s);
            }
            REQUIRE(p.side[who]->act(p.match[who], a));
            p.until([&] { return over() || (p.match[0].phase() != TurnPhase::Simulating && p.match[1].phase() != TurnPhase::Simulating &&
                                            (p.side[0]->myTurn(p.match[0]) || p.side[1]->myTurn(p.match[1]))); });
        }
        CHECK(p.side[1]->end() == FriendMatch::End::OutOfStep);
        CHECK(p.side[1]->corrections() == (racks ? 0 : FriendMatch::kMostCorrections));
        if (racks) CHECK(p.match[1].snapshot().framesWon[0] + p.match[1].snapshot().framesWon[1] <= 1);
    }
}

TEST_CASE("Online: where the tables differ the shooter's is taken", "[online]") {
    Pair p(settingsFor(GameRulesetType::Snooker));
    REQUIRE(p.begin());
    std::minstd_rand dice(4);
    playSome(p, 4, 50, dice);
    for (int left = 3; left > 0;) {
        if (isFrameEndPhase(p.match[0].phase())) { // Lost on misses: on to the next frame
            REQUIRE(p.match[0].phase() == TurnPhase::FrameOver);
            playSome(p, 1, 50, dice);
            continue;
        }
        const int who = p.side[0]->myTurn(p.match[0]) ? 0 : 1;
        const MatchAction a = someAction(p.match[who], dice);
        if (a.kind == Kind::Shot) { // The other one has the cue ball a millimetre off
            MatchSnapshot s = p.match[1 - who].snapshot();
            s.table.cueBall().pos.x += s.table.cueBall().pos.x > 0.0 ? -1e-3 : 1e-3;
            p.match[1 - who].adopt(s);
            --left;
        }
        REQUIRE(p.side[who]->act(p.match[who], a));
        REQUIRE(p.settled());
    }
    CHECK(p.side[0]->corrections() + p.side[1]->corrections() >= 2);
    playSome(p, 5, 50, dice);
}

TEST_CASE("Online: a match goes on the same from what is handed over", "[online]") {
    // Nothing the rules remember may be missing from the message
    for (const auto mode : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::ChineseNineBall, GameRulesetType::Snooker, GameRulesetType::AmericanEightBall}) {
        CAPTURE(static_cast<int>(mode));
        MatchConfig c = settingsFor(mode);
        c.clockIsCalled = true;
        std::minstd_rand dice(static_cast<unsigned>(mode) + 11);
        MatchController a, b;
        a.startMatch(c);
        const auto play = [](MatchController& m, const MatchAction& x) {
            const bool ok = apply(m, x);
            while (m.phase() == TurnPhase::Simulating) m.update(0.05);
            return ok;
        };
        for (int i = 0; i < 60 && a.phase() != TurnPhase::MatchOver; ++i) {
            if (i % 6 == 0) {
                b.startMatch(c);
                while (b.frameNumber() < a.frameNumber()) { // Same rack: the number is not in the message
                    b.concedeFrame();
                    b.startNextFrame();
                }
                const auto s = net::unpackSnapshot(net::pack(a.snapshot()), b);
                REQUIRE(s.has_value());
                b.adopt(*s);
            }
            const MatchAction x = a.phase() == TurnPhase::FrameOver ? MatchAction::of(Kind::NextRack)
                                  : i % 25 == 24                    ? MatchAction::of(Kind::Concede)
                                                                    : someAction(a, dice);
            if (a.phase() == TurnPhase::FrameOver) break;
            REQUIRE(play(a, x));
            REQUIRE(play(b, x));
            REQUIRE(net::pack(a.snapshot()) == net::pack(b.snapshot()));
        }
    }
}

TEST_CASE("Online: the friend's aim is seen", "[online]") {
    Pair p(settingsFor(GameRulesetType::Heyball));
    REQUIRE(p.begin());
    REQUIRE(p.settled());
    const int who = p.side[0]->myTurn(p.match[0]) ? 0 : 1;
    const Vec2 spot = p.match[who].geometry().findValidCueBallSpot(true, false, p.match[who].table()) + Vec2{0.1, 0.05};
    net::AimView v{};
    v.placing = true;
    v.cueBall = spot;
    REQUIRE(p.until([&] {
        if (p.side[who]->myTurn(p.match[who])) p.side[who]->show(v);
        return std::abs(p.match[1 - who].table().cueBall().pos.x - spot.x) < 1e-4;
    }, 2.0));
    REQUIRE(p.side[who]->act(p.match[who], MatchAction::place(spot)));
    v.placing = false;
    v.shot.aimYaw = 3.1;
    v.power = 0.4;
    v.gap = 0.1;
    REQUIRE(p.until([&] {
        p.side[who]->show(v);
        const auto& seen = p.side[1 - who]->friendAim();
        return seen && std::abs(seen->shot.aimYaw - 3.1) < 1e-3 && std::abs(seen->power - 0.4) < 1e-3;
    }, 2.0));
    v.shot.aimYaw = -3.1; // The short way round
    for (int i = 0; i < 20; ++i) {
        p.side[who]->show(v);
        p.tick();
        CHECK(std::abs(p.side[1 - who]->friendAim()->shot.aimYaw) > 3.0);
    }
    CHECK(p.side[who]->friendAim() == std::nullopt);
    CHECK(p.side[0]->delayMs() >= 80);
    CHECK(p.side[0]->delayMs() < 200);
}

TEST_CASE("Online: nonsense from the line does no harm", "[online]") {
    Pair p(settingsFor(GameRulesetType::ChineseNineBall));
    REQUIRE(p.begin());
    std::minstd_rand dice(21);
    playSome(p, 3, 50, dice);
    REQUIRE(p.settled());
    // Bytes at random, and real messages with a byte changed or missing
    WireEnd friendEnd(p.wire, 1);
    const Bytes snapshot = net::pack(p.match[1].snapshot());
    for (int i = 0; i < 4000; ++i) {
        Bytes m;
        if (i % 2 == 0) {
            m.resize(dice() % 90);
            for (auto& b : m) b = static_cast<uint8_t>(dice());
            if (!m.empty()) m[0] = static_cast<uint8_t>(dice() % 5); // Not Leave
        } else {
            m = snapshot;
            m[dice() % m.size()] ^= static_cast<uint8_t>(1u << (dice() % 8));
            if (dice() % 3 == 0) m.resize(dice() % m.size());
            const auto s = net::unpackSnapshot(m, p.match[0]);
            if (s) { // Whatever gets through can be played on from
                MatchController c;
                c.startMatch(p.match[0].config());
                c.adopt(*s);
                CHECK(c.rulesState().activePlayer >= 0);
                if (i % 200 == 1 && playerToAct(c) >= 0) apply(c, MatchAction::of(Kind::Concede));
            }
            continue;
        }
        friendEnd.send(m);
        p.tick();
    }
    CHECK(net::unpackSnapshot(snapshot, p.match[0]).has_value());
    CHECK_FALSE(net::unpackAction(Bytes{}).has_value());
    // Actions that no player could take
    MatchController m;
    m.startMatch(settingsFor(GameRulesetType::Heyball));
    m.placeCueBall(m.geometry().findValidCueBallSpot(true, false, m.table()));
    ShotInput s{};
    s.cueSpeed = 50.0;
    CHECK_FALSE(apply(m, MatchAction::play(s)));
    s.cueSpeed = std::nan("");
    CHECK_FALSE(apply(m, MatchAction::play(s)));
    s.cueSpeed = 2.0;
    s.tipOffsetX = 3.0;
    CHECK_FALSE(apply(m, MatchAction::play(s)));
    CHECK_FALSE(apply(m, MatchAction::place({0.0, 0.0})));
    CHECK_FALSE(apply(m, MatchAction::of(Kind::Foul, 1)));
    CHECK_FALSE(apply(m, MatchAction::of(Kind::NextRack)));
    CHECK(m.phase() == TurnPhase::Aiming);
}

TEST_CASE("Online: names are made fit to show", "[online]") {
    CHECK(net::cleanName("  Kai  Lee ") == "Kai Lee");
    CHECK(net::cleanName("小明") == "小明");
    CHECK(net::cleanName("a\nb\x01\x7F\xFF\xC3") == "ab");
    CHECK(net::cleanName("\xE2\x80\xAE" "abc") == "abc"); // Would turn the line around
    CHECK(net::cleanName("一二三四五六七八九十一二三四") == "一二三四五六七八九十一二");
    CHECK(net::cleanName("\xC0\xAF").empty());
    CHECK(net::cleanName("").empty());
}

TEST_CASE("Online: a friend who leaves the room makes way for another", "[online]") {
    Pair p(settingsFor(GameRulesetType::Heyball));
    REQUIRE(p.until([&] { return p.side[0]->stage() == FriendMatch::Stage::Room && p.side[1]->stage() == FriendMatch::Stage::Room; }));
    p.side[0]->setReady(true);
    p.side[1]->leave();
    REQUIRE(p.until([&] { return p.side[0]->stage() == FriendMatch::Stage::Waiting; }, 3.0));
    CHECK(p.side[0]->friendName().empty());
    CHECK_FALSE(p.side[0]->ready());
    p.wire->to[0].clear();
    p.side[1] = FriendMatch::guest(std::make_unique<WireEnd>(p.wire, 1), "Bo");
    REQUIRE(p.until([&] { return p.side[0]->stage() == FriendMatch::Stage::Room; }));
    CHECK(p.side[0]->friendName() == "Bo");
    CHECK(p.begin());
}

TEST_CASE("Online: both screens see the end of every shot, also on a PC that runs behind", "[online]") {
    // The figures and the sounds of a match come from watching it frame by frame
    MatchConfig c = settingsFor(GameRulesetType::Snooker);
    c.bestOfFrames = 15; // Random shots lose frames on misses: enough of them for all the shots
    Pair p(c);
    REQUIRE(p.begin());
    std::minstd_rand dice{5};
    int shots = 0, ends[2] = {0, 0}, inARow = 0, last = -1;
    TurnPhase before[2] = {p.match[0].phase(), p.match[1].phase()};
    const auto move = [&](int i) {
        p.side[i]->update(p.step[i], p.match[i]);
        const TurnPhase now = p.match[i].phase();
        if (before[i] == TurnPhase::Simulating && now != TurnPhase::Simulating) ++ends[i];
        before[i] = now;
    };
    const auto resting = [&] { return p.level() && p.match[0].phase() != TurnPhase::Simulating && p.match[1].phase() != TurnPhase::Simulating; };
    for (int i = 0; i < 60 * 1200 && (shots < 40 || !resting()); ++i) {
        move(0);
        if (i % 2 == 0) move(1); // Half as fast: the next shot is there before the last one has ended
        for (int k = 0; k < 2 && p.match[k].phase() == TurnPhase::FrameOver; ++k) p.side[k]->askNextRack(p.match[k]);
        for (int k = 0; k < 2 && shots < 40; ++k) {
            if (!p.side[k]->myTurn(p.match[k]) || p.match[k].phase() == TurnPhase::Simulating) continue;
            if (!p.side[k]->act(p.match[k], someAction(p.match[k], dice))) continue;
            before[k] = p.match[k].phase();
            if (before[k] != TurnPhase::Simulating) continue;
            ++shots;
            inARow += k == 0 && last == 0;
            last = k;
        }
    }
    CHECK(shots == 40);
    CHECK(inARow > 0); // Else nothing was ever waiting
    CHECK(ends[0] == shots);
    CHECK(ends[1] == shots);
}

TEST_CASE("Online: each sees the other's cues", "[online][cues]") {
    using net::CueStyles;
    Fate fate{};
    SECTION("on a good line") {}
    SECTION("on a line that loses messages") { fate.lose = 40; }
    Pair p(settingsFor(GameRulesetType::Heyball), fate);
    const CueStyles ada{1, 2, 3, 4}, ming{99, -1, 0, 3};
    p.side[0]->setCues(ada), p.side[1]->setCues(ming);
    REQUIRE(p.begin());
    const auto seen = [&](const CueStyles& a, const CueStyles& b) {
        return p.side[0]->cues() == a && p.side[1]->friendCues() == a && p.side[1]->cues() == b && p.side[0]->friendCues() == b;
    };
    CHECK(seen(ada, ming));

    // Others, picked in the middle of the match, wait for the next one
    const CueStyles later{5, 5, 5, 5}, too{6, 7, 8, 9};
    p.side[0]->setCues(later), p.side[1]->setCues(too);
    p.run(5.0);
    CHECK(seen(ada, ming));
    std::minstd_rand dice{3};
    for (int rack = 0; rack < 3 && p.match[0].phase() != TurnPhase::MatchOver; ++rack) playSome(p, 1, 0, dice);
    REQUIRE(p.match[0].phase() == TurnPhase::MatchOver);
    CHECK(seen(ada, ming));
    p.side[0]->setReady(true);
    p.side[0]->setCues({0, 0, 0, 0}); // Ready is ready: this comes too late
    p.run(2.0);
    p.side[1]->setReady(true);
    REQUIRE(p.until([&] { return p.side[0]->matchesStarted() == 2 && p.side[1]->matchesStarted() == 2; }));
    CHECK(seen(later, too));
}

TEST_CASE("Online: the cue in the friend's hand goes with their aim", "[online][cues]") {
    net::AimView v{};
    for (int type = 0; type < 4; ++type) {
        v.cue = type;
        const auto back = net::unpackAim(net::pack(v));
        REQUIRE(back.has_value());
        CHECK(back->cue == type);
    }
    CHECK_FALSE(v == net::AimView{});
    v.cue = 4;
    CHECK_FALSE(net::unpackAim(net::pack(v)).has_value());
}

TEST_CASE("Online: the friend is seen changing to the jump cue and back", "[online][cues]") {
    Pair p(settingsFor(GameRulesetType::NineBall));
    REQUIRE(p.begin());
    REQUIRE(p.settled());
    const int who = p.side[0]->myTurn(p.match[0]) ? 0 : 1;
    std::minstd_rand dice(5);
    while (p.match[who].phase() != TurnPhase::Aiming) {
        REQUIRE(p.side[who]->act(p.match[who], someAction(p.match[who], dice)));
        REQUIRE(p.settled());
    }
    for (const auto& [raised, cue] : {std::pair{3.0, 0}, {40.0, 2}, {3.0, 0}}) { // Within one turn
        net::AimView v{};
        v.shot.elevationDeg = raised;
        v.cue = cue;
        for (int i = 0; i < 90; ++i) p.side[who]->show(v), p.tick();
        const auto seen = p.side[1 - who]->friendAim();
        REQUIRE(seen.has_value());
        CHECK(std::abs(seen->shot.elevationDeg - raised) < 1.0);
        CHECK(seen->cue == cue);
    }
}

TEST_CASE("Online: each sees the other's card", "[online][card]") {
    Fate fate{};
    SECTION("on a good line") {}
    SECTION("on a line that loses messages") { fate.lose = 40; }
    Pair p(settingsFor(GameRulesetType::Heyball), fate);
    const net::CardWords ada{"gold", "lanterns", "rackrunner", "8", "crowned"};
    // Nonsense, nothing, and more than any word has: those parts are the plain ones
    const net::CardWords odd{"sil ver\n", "", std::string(25, 'a'), std::string(300, 'b'), "\xE5\xB0\x8F"};
    p.side[0]->setCard(ada), p.side[1]->setCard(odd);
    REQUIRE(p.begin());
    CHECK(p.side[1]->friendCard() == ada);
    CHECK(p.side[0]->friendCard() == net::CardWords{});
    CHECK(p.side[0]->friendName() == "小明");
}

TEST_CASE("Online: another friend does not get the last one's card", "[online][card]") {
    Pair p(settingsFor(GameRulesetType::Heyball));
    p.side[1]->setCard({"gold", "", "", "", ""});
    REQUIRE(p.until([&] { return p.side[0]->stage() == FriendMatch::Stage::Room; }));
    CHECK(p.side[0]->friendCard()[0] == "gold");
    p.wire->gone[1] = true;
    for (int i = 0; i < 10; ++i) p.side[0]->update(0.02, p.match[0]);
    CHECK(p.side[0]->friendCard() == net::CardWords{});
}

TEST_CASE("Online: the clock waits for the entrance before the first match only", "[online][card]") {
    Pair p(settingsFor(GameRulesetType::Heyball));
    const double full = settingsFor(GameRulesetType::Heyball).shotClockSeconds;
    REQUIRE(p.until([&] { return p.side[0]->stage() == FriendMatch::Stage::Room && p.side[1]->stage() == FriendMatch::Stage::Room; }));
    p.side[0]->setReady(true), p.side[1]->setReady(true);
    double played[2] = {0.0, 0.0}; // Each since it began there, which is not the same moment
    while (played[0] < 4.0 || played[1] < 4.0) {
        p.tick();
        for (int i = 0; i < 2; ++i) {
            if (p.side[i]->matchesStarted() == 0) continue;
            played[i] += p.step[i];
            if (played[i] < FriendMatch::kMeeting) REQUIRE(p.match[i].shotClockRemaining() == full);
        }
    }
    REQUIRE(p.settled());
    p.run(3.0);
    const int who = p.side[0]->myTurn(p.match[0]) ? 0 : 1;
    CHECK(p.match[who].shotClockRemaining() < full - 1.0);
    std::minstd_rand dice{3};
    for (int rack = 0; rack < 3 && p.match[0].phase() != TurnPhase::MatchOver; ++rack) playSome(p, 1, 0, dice);
    REQUIRE(p.match[0].phase() == TurnPhase::MatchOver);
    p.side[0]->setReady(true), p.side[1]->setReady(true);
    REQUIRE(p.until([&] { return p.side[0]->matchesStarted() == 2 && p.side[1]->matchesStarted() == 2; }));
    p.run(1.5);
    const int next = p.side[0]->myTurn(p.match[0]) ? 0 : 1;
    CHECK(p.match[next].shotClockRemaining() < full - 1.0);
}
