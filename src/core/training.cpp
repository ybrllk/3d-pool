#include "core/training.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::training {

namespace {

constexpr double kRad = 3.14159265358979323846 / 180.0;
constexpr Goal kPot{.pot = true};
constexpr Goal kPotAndStop{.pot = true, .circle = true};

using enum GameRulesetType;

constexpr std::array<Exercise, kExercises> kList{{
    // Lessons
    {Heyball, kPot, false, 1, {}, 5.0},
    {Heyball, kPotAndStop, false, 1, {}, 0.0, {0.0, -0.2}},
    {Heyball, {.pot = true, .back = 0.15}, false, 1, {}, 0.0, {0.0, -0.4}},
    {Heyball, kPotAndStop, false, 1, {}, 0.0, {0.0, 0.35}},
    {Heyball, {.cushion = true, .right = 0.25, .side = 0.2}, false, 1, {}, 0.0, {0.4, 0.0}},
    {Heyball, {.pot = true, .low = 0.3, .power = 0.4}, false, 1, {}, 0.0, {0.0, -0.4}},
    {Heyball, {.target = true}, false, 1, {}, 0.0},
    // Drills
    {Heyball, kPot, false, kTries, {3, 4, 5}, 5.0},
    {Heyball, kPot, false, kTries, {3, 4, 5}, 5.0},
    {Heyball, kPot, false, kTries, {2, 3, 5}, 4.0},
    {Heyball, kPotAndStop, false, kTries, {3, 4, 5}, 4.0},
    {Heyball, kPotAndStop, false, kTries, {2, 3, 5}, 4.0},
    {Heyball, {.pot = true, .circle = true, .cushion = true}, false, kTries, {2, 3, 5}, 4.0},
    {Heyball, kPot, false, kTries, {1, 2, 3}, 4.0},
    {Heyball, kPot, true, 3, {1, 2, 3}, 4.0},
    {Heyball, kPot, true, 5, {2, 3, 5}, 4.0},
    {Heyball, kPot, true, 7, {3, 5, 7}, 4.0},
    {Snooker, kPot, true, 36, {5, 10, 20}, 4.0},
    {Snooker, kPot, true, 6, {2, 4, 6}, 4.0},
}};

enum Pocket { FarLeft, FarRight, Left, Right, NearLeft, NearRight };

// A pot: the object ball, its pocket, the angle to cut it at (+ sends the ball to the white's right)
// and how far the white is from where it will hit.
struct Pot {
    int ball;
    Vec2 at;
    Pocket pocket;
    double cutDeg;
    double distance;
    Circle circle{}; // Radius 0: none
};

// Five lessons play the same easy straight ball. It is off the line from corner to corner, on which
// a white drawn back hard would drop into the pocket behind.
constexpr Pot kEasy{2, {0.35, -0.45}, FarRight, 0.0, 0.45};

constexpr std::array<Pot, kTries> kStraight{{{1, {0.25, -0.55}, FarRight, 0.0, 0.45},
                                             {2, {-0.22, -0.40}, FarLeft, 0.0, 0.65},
                                             {3, {0.18, -0.20}, FarRight, 0.0, 0.70},
                                             {4, {-0.30, 0.00}, Left, 0.0, 0.55},
                                             {5, {-0.15, -0.15}, FarLeft, 0.0, 0.85}}};
constexpr std::array<Pot, kTries> kAngles{{{1, {0.25, -0.70}, FarRight, 20.0, 0.55},
                                           {2, {-0.25, -0.60}, FarLeft, -30.0, 0.60},
                                           {3, {0.30, -0.85}, FarRight, 40.0, 0.60},
                                           {4, {-0.20, -0.80}, FarLeft, -45.0, 0.70},
                                           {5, {0.35, -0.45}, FarRight, -50.0, 0.65}}};
constexpr std::array<Pot, kTries> kLong{{{1, {0.20, -0.25}, FarRight, 5.0, 1.05},
                                         {2, {-0.20, -0.45}, FarLeft, -10.0, 1.20},
                                         {3, {0.30, -0.60}, FarRight, 15.0, 1.40},
                                         {4, {-0.35, -0.70}, FarLeft, -12.0, 1.50},
                                         {5, {-0.12, -0.20}, FarLeft, 6.0, 1.00}}};
constexpr std::array<Pot, kTries> kStayPut{{{1, {0.28, -0.60}, FarRight, 0.0, 0.40},
                                            {2, {-0.25, -0.50}, FarLeft, 0.0, 0.50},
                                            {3, {0.20, -0.35}, FarRight, 0.0, 0.60},
                                            {4, {-0.28, 0.00}, Left, 0.0, 0.50},
                                            {5, {-0.18, -0.30}, FarLeft, 0.0, 0.75}}};
constexpr std::array<Pot, kTries> kIntoCircle{{{1, {-0.028, -0.200}, FarLeft, -30.0, 0.90, {{0.30, -0.90}, 0.16}},
                                               {2, {0.20, -0.60}, FarRight, -25.0, 0.60, {{-0.15, -0.55}, 0.16}},
                                               {3, {-0.30, -0.70}, FarLeft, 35.0, 0.60, {{0.00, -0.45}, 0.16}},
                                               {4, {0.30, -0.10}, Right, 25.0, 0.55, {{0.30, -0.80}, 0.16}},
                                               {5, {-0.15, -0.45}, FarLeft, 0.0, 0.60, {{0.05, -0.10}, 0.18}}}};
constexpr std::array<Pot, kTries> kOffCushion{{{1, {0.30, -0.80}, FarRight, -35.0, 0.55, {{0.05, -0.45}, 0.22}},
                                               {2, {-0.30, -0.80}, FarLeft, 35.0, 0.55, {{0.15, -0.15}, 0.22}},
                                               {3, {0.35, -0.50}, FarRight, 30.0, 0.55, {{-0.30, -0.80}, 0.22}},
                                               {4, {-0.35, -0.50}, FarLeft, -30.0, 0.55, {{0.00, -0.60}, 0.22}},
                                               {5, {0.20, -0.70}, FarRight, -20.0, 0.60, {{-0.15, -0.45}, 0.22}}}};

struct Placed {
    int ball;
    Vec2 at;
};
constexpr Vec2 kRunWhite{0.0, 0.40};
constexpr std::array<Placed, 3> kRunThree{{{1, {0.30, -0.30}}, {2, {-0.35, -0.70}}, {3, {0.25, -0.95}}}};
constexpr std::array<Placed, 5> kRunFive{{{1, {-0.30, 0.05}}, {2, {0.35, -0.35}}, {3, {-0.20, -0.60}}, {4, {0.20, -0.85}}, {5, {-0.40, -0.95}}}};
constexpr std::array<Placed, 7> kRunSeven{{{1, {0.35, 0.10}}, {2, {-0.35, -0.10}}, {3, {0.10, -0.30}}, {4, {-0.20, -0.55}},
                                           {5, {0.40, -0.65}}, {6, {-0.40, -0.90}}, {7, {0.10, -0.95}}}};

// An empty table with every ball ready to be put on it.
TableState emptyTable(const TableGeometry& g) {
    TableState t = g.createHeyballRack();
    for (auto& b : t.balls) {
        b.inTable = false;
        b.pocketed = true;
    }
    return t;
}

void put(TableState& t, const TableGeometry& g, int ball, const Vec2& at) {
    pool::restoreToSlate(t.balls[static_cast<std::size_t>(ball)], at, g.spec().ballRadius);
}

Vec2 turned(const Vec2& v, double deg) {
    const double c = std::cos(deg * kRad), s = std::sin(deg * kRad);
    return {v.x * c - v.z * s, v.x * s + v.z * c};
}

Layout potLayout(const Pot& p, const TableGeometry& g) {
    Layout l{};
    l.table = emptyTable(g);
    const Vec2 line = (g.pockets()[static_cast<std::size_t>(p.pocket)].mouthCenter - p.at).normalized();
    const Vec2 hit = p.at - line * (2.0 * g.spec().ballRadius);
    put(l.table, g, p.ball, p.at);
    put(l.table, g, kCueBallId, hit - turned(line, -p.cutDeg) * p.distance);
    l.target = p.ball;
    l.aimAt = hit;
    if (p.circle.radius > 0.0) l.circle = p.circle;
    return l;
}

template <std::size_t N>
Layout runLayout(const std::array<Placed, N>& balls, const TableGeometry& g) {
    Layout l{};
    l.table = emptyTable(g);
    for (const Placed& b : balls) put(l.table, g, b.ball, b.at);
    put(l.table, g, kCueBallId, kRunWhite);
    l.target = balls[0].ball;
    l.aimAt = balls[0].at;
    return l;
}

Vec2 whiteOf(const Layout& l) { return {l.table.cueBall().pos.x, l.table.cueBall().pos.z}; }

} // namespace

const Exercise& exercise(int id) { return kList[static_cast<std::size_t>(std::clamp(id, 0, kExercises - 1))]; }

Layout layoutOf(int id, int attempt, const TableGeometry& g) {
    const auto i = static_cast<std::size_t>(std::clamp(attempt, 0, kTries - 1));
    // Where the white meets the easy ball, and the way it was going
    const Layout easy = potLayout(kEasy, g);
    const Vec2 hit = easy.aimAt, way = (hit - whiteOf(easy)).normalized();
    Layout l = easy;
    switch (id) {
        case 0: return l;
        case 1: l.circle = Circle{hit, 0.12}; return l;
        case 2: return l;
        case 3: l.circle = Circle{hit + way * 0.38, 0.22}; return l;
        case 4:
            l = {};
            l.table = emptyTable(g);
            put(l.table, g, kCueBallId, {-0.25, -0.20});
            l.aimAt = {-0.25, -1.0};
            return l;
        case 5: return l;
        case 6:
            l = {};
            l.table = emptyTable(g);
            put(l.table, g, kCueBallId, {0.0, 0.50});
            put(l.table, g, 8, {0.0, 0.10});
            put(l.table, g, 1, {0.0, -0.55});
            l.target = 1;
            l.aimAt = {0.0, -0.55};
            return l;
        case 7: return potLayout(kStraight[i], g);
        case 8: return potLayout(kAngles[i], g);
        case 9: return potLayout(kLong[i], g);
        case 10:
            l = potLayout(kStayPut[i], g);
            l.circle = Circle{l.aimAt, 0.09};
            return l;
        case 11: return potLayout(kIntoCircle[i], g);
        case 12: return potLayout(kOffCushion[i], g);
        case 13:
            l = {};
            l.table = g.createHeyballRack(1 + i); // The ball in front does not matter, the rest is shuffled
            l.aimAt = {0.0, g.spec().footSpotZ};
            return l;
        case 14: return runLayout(kRunThree, g);
        case 15: return runLayout(kRunFive, g);
        case 16: return runLayout(kRunSeven, g);
        case 17:
        case 18: {
            l = {};
            l.table = g.createPracticeDrill(id == 17 ? PracticeDrill::LineUpDrill : PracticeDrill::ColorsClearance);
            if (id == 18) put(l.table, g, kCueBallId, {-0.05, 0.42}); // From the D the yellow has no easy pocket
            const Vec3 at = l.table.balls[id == 17 ? kFirstRedId : kYellowId].pos;
            l.aimAt = {at.x, at.z};
            return l;
        }
        default: return l;
    }
}

MatchConfig matchFor(int id, int attempt) {
    MatchConfig c{};
    c.ruleset = exercise(id).balls;
    c.playMode = PlayMode::Local2Player;
    c.tableSize = TableSizeOption::JoyQ8_9ft;
    c.pockets = PocketSize::Standard;
    c.bestOfFrames = 1;
    c.rngSeed = 1;
    c.drill = layoutOf(id, attempt, TableGeometry(tableSpecFor(c.ruleset, c.tableSize, c.pockets))).table;
    return c;
}

bool isGood(int id, const Layout& l, const ShotInput& shot, const ShotTelemetry& t, const TableState& after, bool foul,
            double maxCueSpeed) {
    const Goal& g = exercise(id).goal;
    if (foul || t.miscue || t.cueBallPocketed || t.ballOffTable || t.timedOut) return false;
    if (g.pot && t.pocketedBallIds.empty()) return false;
    if (g.target) { // A way round off a cushion is not what is being taught
        if (t.firstHitBallId != l.target) return false;
        for (const ImpactEvent& e : t.events) {
            if (e.type == ImpactType::BallBall) break;
            if ((e.type == ImpactType::BallCushion || e.type == ImpactType::BallJaw) && e.ballA == kCueBallId) return false;
        }
    }
    if (g.side > 0.0 && shot.tipOffsetX < g.side) return false;
    if (g.low > 0.0 && -shot.tipOffsetY < g.low) return false;
    if (shot.cueSpeed < g.power * maxCueSpeed) return false;
    if (g.cushion) {
        bool met = t.firstHitBallId < 0; // With no ball to hit, any cushion will do
        bool touched = false;
        for (const ImpactEvent& e : t.events) {
            if (e.type == ImpactType::BallBall && (e.ballA == kCueBallId || e.ballB == kCueBallId)) met = true;
            touched = touched || (met && e.type == ImpactType::BallCushion && e.ballA == kCueBallId);
        }
        if (!touched) return false;
    }
    const Vec2 white{after.cueBall().pos.x, after.cueBall().pos.z};
    const Vec2 way = (l.aimAt - whiteOf(l)).normalized();
    if (g.back > 0.0 && (l.aimAt - white).dot(way) < g.back) return false;
    if (g.right > 0.0) {
        const Vec2 side{-way.z, way.x};
        const auto first = std::find_if(t.events.begin(), t.events.end(), [](const ImpactEvent& e) {
            return e.type == ImpactType::BallCushion && e.ballA == kCueBallId;
        });
        if (first == t.events.end()) return false;
        const Vec2 off{first->position.x, first->position.z};
        // Aimed off to one side it would drift there with no spin at all
        if (std::abs((off - whiteOf(l)).dot(side)) > g.right || (white - off).dot(side) < g.right) return false;
    }
    return !g.circle || (l.circle && l.circle->holds(white));
}

int starsFor(int id, int score) {
    int n = 0;
    if (!isLesson(id))
        for (const int at : exercise(id).starsAt) n += score >= at ? 1 : 0;
    return n;
}

Session::Next Session::shotDone(bool good, int potted, bool tableClear) {
    if (finished_) return Next::Finished;
    const Exercise& e = exercise(id_);
    if (!good) ++misses_;
    if (isLesson(id_)) {
        score_ = good ? 1 : 0;
        finished_ = good;
        return good ? Next::Finished : Next::SetUp;
    }
    if (e.run) {
        if (good) score_ += potted;
        finished_ = !good || tableClear;
        return finished_ ? Next::Finished : Next::PlayOn;
    }
    tries_.push_back(good);
    score_ += good ? 1 : 0;
    finished_ = static_cast<int>(tries_.size()) >= kTries;
    return finished_ ? Next::Finished : Next::SetUp;
}

} // namespace snooker::training
