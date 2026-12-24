#include "net/codec.hpp"

#include <algorithm>
#include <cstdint>

namespace snooker::net {

namespace {

constexpr int64_t kPoints = 1000000;

template <class A, class V> void vec(A& a, V& v, double limit) {
    a.real(v.x, limit);
    if constexpr (requires { v.y; }) a.real(v.y, limit);
    a.real(v.z, limit);
}

template <class A, class B> void ballFields(A& a, B& b) {
    vec(a, b.pos, 20.0);
    vec(a, b.vel, 100.0);
    vec(a, b.angVel, 1e5);
    a.real(b.orientation.w, 1.01), a.real(b.orientation.x, 1.01), a.real(b.orientation.y, 1.01), a.real(b.orientation.z, 1.01);
    vec(a, b.pocketEntryVel, 100.0);
    a.real(b.dropAnim, 10.0);
    a.flag(b.pocketed), a.flag(b.inTable);
    a.whole(b.pocketIndex, -1, 5);
}

template <class A, class T> void tableFields(A& a, T& t) {
    for (auto& b : t.balls) ballFields(a, b);
    a.real(t.simTime, 1e9);
}

template <class A, class C> void causeFields(A& a, C& c) {
    a.choice(c.code, FoulCode::SnookerClockExpired);
    a.whole(c.arg, 0, 99);
}

template <class A, class N> void noticeFields(A& a, N& n) {
    a.choice(n.id, NoticeId::ToPlay);
    a.whole(n.player, -1, 1);
    causeFields(a, n.foul);
    a.choice(n.on.kind, BallOnKind::Colour);
    a.whole(n.on.value, -1, kMaxBalls);
    a.whole(n.a, -kPoints, kPoints), a.whole(n.b, -kPoints, kPoints);
    a.whole(n.warned, -1, 1);
    a.flag(n.kitchen), a.flag(n.secondMiss), a.flag(n.freeBall);
}

template <class A, class P> void two(A& a, P& pair) {
    a.whole(pair[0], -kPoints, kPoints), a.whole(pair[1], -kPoints, kPoints);
}

template <class A, class F> void snookerFields(A& a, F& f) {
    a.whole(f.activePlayer, 0, 1);
    two(a, f.scores), two(a, f.highestBreak);
    a.whole(f.currentBreak, 0, kPoints);
    a.choice(f.ballOn, BallOnType::SpecificColor);
    a.choice(f.specificColorOn, BallColor::Black), a.choice(f.nominatedColor, BallColor::Black);
    a.flag(f.manualNomination), a.flag(f.freeBallActive);
    a.whole(f.freeBallNominatedId, -1, kMaxBalls - 1);
    a.flag(f.isRespottedBlack), a.flag(f.isBreakOffShot);
    a.choice(f.phase, TurnPhase::MatchOver);
    a.flag(f.lastFoul.occurred), a.whole(f.lastFoul.penaltyPoints, 0, 100);
    causeFields(a, f.lastFoul.cause);
    a.flag(f.lastFoul.isMissEligible), a.flag(f.lastFoul.cueInOff), a.flag(f.lastFoul.freeBallAvailable);
    a.flag(f.lastFoul.frameForfeitedByThreeMisses), a.flag(f.lastFoul.twoMissWarning);
    a.whole(f.lastFoul.offenderPlayer, 0, 1);
    a.flag(f.touching.isTouching), a.whole(f.touching.ballId, -1, kMaxBalls - 1);
    a.choice(f.touching.color, BallColor::Black), a.flag(f.touching.isBallOn);
    a.whole(f.consecutiveMisses, 0, 1000);
    a.flag(f.threeMissRuleEnabled), a.flag(f.wasSnookeredBeforeShot);
    a.whole(f.frameWinner, -1, 1);
    noticeFields(a, f.notice);
    tableFields(a, f.preShotTable);
    a.choice(f.preShotBallOn, BallOnType::SpecificColor), a.choice(f.preShotSpecificColor, BallColor::Black);
}

// A field added to RulesState goes here too; the matches in test_online.cpp fail without it.
// Everything in RulesState but the settings and the clock's time, which each side counts for itself
template <class A, class R> void rulesFields(A& a, R& r) {
    a.choice(r.phase, TurnPhase::MatchOver);
    a.whole(r.activePlayer, 0, 1), a.whole(r.breaker, 0, 1);
    two(a, r.scores);
    a.flag(r.lastFoul.occurred), a.whole(r.lastFoul.penaltyPoints, 0, 100), a.whole(r.lastFoul.offender, -1, 1);
    causeFields(a, r.lastFoul.cause);
    a.flag(r.lastFoul.replayAvailable), a.flag(r.lastFoul.freeBallAvailable);
    a.whole(r.frameWinner, -1, 1);
    noticeFields(a, r.notice);
    a.flag(r.isBreakShot), a.flag(r.tableOpen);
    a.choice(r.playerGroup[0], BallGroup::SnookerColor), a.choice(r.playerGroup[1], BallGroup::SnookerColor);
    two(a, r.consecutiveFouls);
    a.whole(r.ballOnId, -1, kMaxBalls - 1);
    a.flag(r.pushOutAvailable), a.flag(r.pushOutDeclared), a.whole(r.pushOutShooter, -1, 1);
    a.whole(r.calledPocket, -1, 5);
    two(a, r.carriedPoints), two(a, r.rackPoints), two(a, r.rackFouls);
    a.whole(r.targetPoints, 0, kPoints);
    a.choice(r.rackResult, RackResult::Conceded);
    a.whole(r.resultPoints, 0, kPoints);
    a.flag(r.goldRun), a.flag(r.fullTableVisit);
    a.whole(r.breakChoices, 0, 15), a.whole(r.breakCrossings, 0, kMaxBalls);
    a.whole(r.reracks, 0, kPoints), a.whole(r.weakBreaks, 0, kPoints);
    a.bits(r.rackSeed);
    a.flag(r.shotClock.extensionUsed[0]), a.flag(r.shotClock.extensionUsed[1]);
}

template <class A, class S> void snapshotFields(A& a, S& s) {
    tableFields(a, s.table);
    rulesFields(a, s.rules);
    if (s.rules.ruleset == GameRulesetType::Snooker) snookerFields(a, s.rules.snooker);
    two(a, s.framesWon);
    a.whole(s.matchWinner, -1, 1);
}

template <class A, class S> void actionFields(A& a, S& x) {
    using Kind = MatchAction::Kind;
    a.choice(x.kind, Kind::Last);
    if (x.kind == Kind::Place || x.kind == Kind::TimeFoul) vec(a, x.pos, 20.0);
    if (x.kind == Kind::Shot) {
        a.real(x.shot.aimYaw, 1e4), a.real(x.shot.elevationDeg, 90.0), a.real(x.shot.cueSpeed, 100.0);
        a.real(x.shot.tipOffsetX, 1.0), a.real(x.shot.tipOffsetY, 1.0);
        a.whole(x.pocket, -1, 5);
    }
    if (x.kind == Kind::PushOutChoice || x.kind == Kind::Foul || x.kind == Kind::Break) a.whole(x.choice, 0, 3);
}

template <class A, class V> void aimFields(A& a, V& v) {
    a.rough(v.shot.aimYaw, 1e4), a.rough(v.shot.elevationDeg, 90.0);
    a.rough(v.shot.tipOffsetX, 1.0), a.rough(v.shot.tipOffsetY, 1.0);
    a.rough(v.gap, 2.0), a.rough(v.power, 1.01);
    a.flag(v.placing);
    a.rough(v.cueBall.x, 20.0), a.rough(v.cueBall.z, 20.0);
    a.whole(v.pocket, -1, 5);
    a.whole(v.cue, 0, 3);
}

template <class A, class C> void settingsFields(A& a, C& c) {
    a.choice(c.ruleset, GameRulesetType::ChineseNineBall);
    a.choice(c.tableSize, TableSizeOption::WPBSA_12ft);
    a.choice(c.pockets, PocketSize::Standard);
    a.whole(c.bestOfFrames, 1, 99), a.whole(c.targetPoints, 1, 1000);
    a.flag(c.shotClockEnabled), a.real(c.shotClockSeconds, 600.0);
    a.bits(c.rngSeed), a.whole(c.firstBreaker, 0, 1);
}

} // namespace

Bytes pack(const MatchConfig& c) { Writer w; settingsFields(w, c); return std::move(w.out); }
Bytes pack(const MatchAction& x) { Writer w; actionFields(w, x); return std::move(w.out); }
Bytes pack(const MatchSnapshot& s) { Writer w; snapshotFields(w, s); return std::move(w.out); }
Bytes pack(const AimView& v) { Writer w; aimFields(w, v); return std::move(w.out); }

std::optional<MatchConfig> unpackSettings(std::span<const uint8_t> in) {
    Reader r(in);
    MatchConfig c{};
    settingsFields(r, c);
    if (!r.done() || c.shotClockSeconds < 5.0) return std::nullopt;
    c.playMode = PlayMode::Local2Player;
    c.clockIsCalled = true;
    return c;
}

std::optional<MatchAction> unpackAction(std::span<const uint8_t> in) {
    Reader r(in);
    MatchAction x{};
    actionFields(r, x);
    return r.done() ? std::optional(x) : std::nullopt;
}

std::optional<MatchSnapshot> unpackSnapshot(std::span<const uint8_t> in, const MatchController& match) {
    MatchSnapshot s = match.snapshot(); // Keeps what is not sent: which ball is which, the settings
    for (std::size_t i = 0; i < s.table.balls.size(); ++i) { // A match just begun has no table before the shot yet
        BallState& before = s.rules.snooker.preShotTable.balls[i];
        const BallState& ball = s.table.balls[i];
        before.id = ball.id, before.number = ball.number, before.group = ball.group, before.color = ball.color;
    }
    Reader r(in);
    snapshotFields(r, s);
    if (!r.done() || s.rules.phase == TurnPhase::Simulating || s.rules.snooker.phase == TurnPhase::Simulating) return std::nullopt;
    // A finished rack has a winner, and so has a finished match
    if (isFrameEndPhase(s.rules.phase) && s.rules.frameWinner < 0 && s.matchWinner < 0) return std::nullopt;
    if ((s.rules.phase == TurnPhase::MatchOver) != (s.matchWinner >= 0)) return std::nullopt;
    return s;
}

std::optional<AimView> unpackAim(std::span<const uint8_t> in) {
    Reader r(in);
    AimView v{};
    aimFields(r, v);
    if (!r.done() || v.gap < 0.0 || v.power < 0.0 || v.shot.elevationDeg < 0.0) return std::nullopt;
    return v;
}

CardWords cleanCard(const CardWords& card) {
    CardWords out{};
    const auto good = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
    for (std::size_t i = 0; i < card.size(); ++i)
        if (card[i].size() <= kCardWordBytes && std::all_of(card[i].begin(), card[i].end(), good)) out[i] = card[i];
    return out;
}

std::string cleanName(const std::string& name) {
    std::string out;
    std::size_t length = 0;
    for (std::size_t i = 0; i < name.size() && length < kNameLength;) {
        const auto lead = static_cast<unsigned char>(name[i]);
        const std::size_t n = lead < 0x80 ? 1 : lead >= 0xC2 && lead < 0xE0 ? 2 : lead >= 0xE0 && lead < 0xF0 ? 3 : lead >= 0xF0 && lead < 0xF5 ? 4 : 0;
        uint32_t c = n == 1 ? lead : lead & (0x7Fu >> n);
        bool whole = n > 0 && i + n <= name.size();
        for (std::size_t k = 1; whole && k < n; ++k) {
            const auto next = static_cast<unsigned char>(name[i + k]);
            whole = (next & 0xC0) == 0x80;
            c = (c << 6) | (next & 0x3F);
        }
        if (!whole) { ++i; continue; }
        const bool hidden = c < 0x20 || (c >= 0x7F && c < 0xA1) || c == 0xAD || (c >= 0x0300 && c < 0x0370) || (c >= 0x200B && c < 0x2010) ||
                            (c >= 0x2028 && c < 0x2030) || (c >= 0x2060 && c < 0x2070) || (c >= 0xD800 && c < 0xE000) || c == 0xFEFF ||
                            (c >= 0xFE00 && c < 0xFE10) || (n == 3 && c < 0x800) || c >= 0xE0000;
        if (!hidden && !(c == ' ' && (out.empty() || out.back() == ' '))) {
            out.append(name, i, n);
            ++length;
        }
        i += n;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

} // namespace snooker::net
