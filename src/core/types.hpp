#pragma once

#include "core/det_math.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace snooker {

// ---------------------------------------------------------------------------
// Basic 3D Math Types (double precision for deterministic physics)
// ---------------------------------------------------------------------------
struct Vec2 {
    double x = 0.0;
    double z = 0.0;

    constexpr Vec2 operator+(const Vec2& o) const { return {x + o.x, z + o.z}; }
    constexpr Vec2 operator-(const Vec2& o) const { return {x - o.x, z - o.z}; }
    constexpr Vec2 operator*(double s) const { return {x * s, z * s}; }
    constexpr Vec2 operator/(double s) const { return {x / s, z / s}; }
    Vec2& operator+=(const Vec2& o) { x += o.x; z += o.z; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; z -= o.z; return *this; }
    Vec2& operator*=(double s) { x *= s; z *= s; return *this; }

    double dot(const Vec2& o) const { return x * o.x + z * o.z; }
    double lengthSq() const { return x * x + z * z; }
    double length() const { return std::sqrt(lengthSq()); }
    Vec2 normalized() const {
        double l = length();
        return (l > 1e-12) ? Vec2{x / l, z / l} : Vec2{0.0, 0.0};
    }
};

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    constexpr Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator-() const { return {-x, -y, -z}; }
    constexpr Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    constexpr Vec3 operator/(double s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(double s) { x *= s; y *= s; z *= s; return *this; }

    double dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross(const Vec3& o) const {
        return {
            y * o.z - z * o.y,
            z * o.x - x * o.z,
            x * o.y - y * o.x
        };
    }
    double lengthSq() const { return x * x + y * y + z * z; }
    double length() const { return std::sqrt(lengthSq()); }
    Vec3 normalized() const {
        double l = length();
        return (l > 1e-12) ? Vec3{x / l, y / l, z / l} : Vec3{0.0, 0.0, 0.0};
    }
};

struct Quat {
    double w = 1.0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    void normalize() {
        double n = std::sqrt(w * w + x * x + y * y + z * z);
        if (n > 1e-12) {
            w /= n; x /= n; y /= n; z /= n;
        } else {
            w = 1.0; x = y = z = 0.0;
        }
    }

    static Quat fromAxisAngle(const Vec3& axis, double angleRad) {
        Vec3 u = axis.normalized();
        double half = 0.5 * angleRad;
        double s = dm::sin(half);
        Quat q{dm::cos(half), u.x * s, u.y * s, u.z * s};
        q.normalize();
        return q;
    }

    static Quat slerp(const Quat& a, const Quat& b, double t) {
        t = std::clamp(t, 0.0, 1.0);
        Quat qa = a;
        Quat qb = b;
        qa.normalize();
        qb.normalize();

        double dot = qa.w * qb.w + qa.x * qb.x + qa.y * qb.y + qa.z * qb.z;
        if (dot < 0.0) {
            qb.w = -qb.w;
            qb.x = -qb.x;
            qb.y = -qb.y;
            qb.z = -qb.z;
            dot = -dot;
        }

        if (dot > 0.9995) {
            Quat res{
                qa.w + t * (qb.w - qa.w),
                qa.x + t * (qb.x - qa.x),
                qa.y + t * (qb.y - qa.y),
                qa.z + t * (qb.z - qa.z)
            };
            res.normalize();
            return res;
        }

        double theta0 = dm::acos(std::clamp(dot, -1.0, 1.0));
        double sinTheta0 = dm::sin(theta0);
        double s0 = dm::sin((1.0 - t) * theta0) / sinTheta0;
        double s1 = dm::sin(t * theta0) / sinTheta0;
        Quat res{
            s0 * qa.w + s1 * qb.w,
            s0 * qa.x + s1 * qb.x,
            s0 * qa.y + s1 * qb.y,
            s0 * qa.z + s1 * qb.z
        };
        res.normalize();
        return res;
    }

    // Integrate quaternion by angular velocity vector omega (rad/s) over dt
    void integrate(const Vec3& omega, double dt) {
        double speed = omega.length();
        if (speed < 1e-10 || dt <= 0.0) return;
        double halfAngle = 0.5 * speed * dt;
        double s = dm::sin(halfAngle) / speed;
        Quat dq{dm::cos(halfAngle), omega.x * s, omega.y * s, omega.z * s};
        // q_new = dq * q
        Quat res{
            dq.w * w - dq.x * x - dq.y * y - dq.z * z,
            dq.w * x + dq.x * w + dq.y * z - dq.z * y,
            dq.w * y - dq.x * z + dq.y * w + dq.z * x,
            dq.w * z + dq.x * y - dq.y * x + dq.z * w
        };
        res.normalize();
        *this = res;
    }
};

// ---------------------------------------------------------------------------
// Ball Identity, Groups & WPBSA Values
// ---------------------------------------------------------------------------
enum class BallColor : uint8_t {
    Cue = 0,
    Red = 1,
    Yellow = 2,
    Green = 3,
    Brown = 4,
    Blue = 5,
    Pink = 6,
    Black = 7
};

enum class BallGroup : uint8_t {
    Cue = 0,
    Solid = 1,
    Stripe = 2,
    Eight = 3,
    Nine = 4,
    SnookerRed = 5,
    SnookerColor = 6
};

constexpr int ballPointValue(BallColor c) {
    switch (c) {
        case BallColor::Cue:    return 0;
        case BallColor::Red:    return 1;
        case BallColor::Yellow: return 2;
        case BallColor::Green:  return 3;
        case BallColor::Brown:  return 4;
        case BallColor::Blue:   return 5;
        case BallColor::Pink:   return 6;
        case BallColor::Black:  return 7;
    }
    return 0;
}

constexpr bool isColorBall(BallColor c) {
    return c == BallColor::Yellow || c == BallColor::Green ||
           c == BallColor::Brown  || c == BallColor::Blue  ||
           c == BallColor::Pink   || c == BallColor::Black;
}

// Standard 22-ball indexing:
// Snooker: 0 = Cue, 1..15 = Reds, 16 = Yellow, 17 = Green, 18 = Brown, 19 = Blue, 20 = Pink, 21 = Black
// Heyball: 0 = Cue, 1..7 = Solids, 8 = Eight, 9..15 = Stripes (16..21 inactive)
// 9-Ball:  0 = Cue, 1..9 = Object balls (10..21 inactive)
constexpr int kMaxBalls = 22;
constexpr int kCueBallId = 0;
constexpr int kFirstRedId = 1;
constexpr int kLastRedId = 15;
constexpr int kYellowId = 16;
constexpr int kGreenId = 17;
constexpr int kBrownId = 18;
constexpr int kBlueId = 19;
constexpr int kPinkId = 20;
constexpr int kBlackId = 21;

struct BallState {
    int id = 0;
    BallColor color = BallColor::Red;
    int number = 0;                         // 0=cue, 1..15 pool, 1..21 snooker
    BallGroup group = BallGroup::SnookerRed;
    Vec3 pos{};          // Center position (meters); resting on slate => pos.y == radius
    Vec3 vel{};          // Linear velocity (m/s)
    Vec3 angVel{};       // Angular velocity (rad/s)
    Quat orientation{};  // Visual orientation quaternion
    bool pocketed = false;
    bool inTable = true; // False if removed from play (e.g. practice drill / unused pool slots)
    int pocketIndex = -1;
    double dropAnim = 0.0; // 0 = on slate, 0..1 = falling into pocket
    Vec3 pocketEntryVel{}; // Preserved linear velocity upon crossing pocket drop shelf
};

// ---------------------------------------------------------------------------
// Table & Physics Specification (Default = JOY Q8 9-Foot Heyball)
// ---------------------------------------------------------------------------
// Which kind of table it is: the pockets are cut for it, and the renderer builds its cabinet.
enum class TableKind : uint8_t { Chinese, American, Snooker };

struct TableSpec {
    TableKind kind = TableKind::Chinese;

    // Playing surface between cushion noses (meters)
    double playWidth = 1.260;    // 1,260 mm JOY Q8 playing width
    double playLength = 2.540;   // 2,540 mm JOY Q8 playing length

    // Outer cabinet dimensions & vertical references (meters, slate top at y = 0)
    double outerWidth = 1.540;   // 1,540 mm JOY Q8 cabinet width
    double outerLength = 2.820;  // 2,820 mm JOY Q8 cabinet length
    double totalHeight = 0.850;  // 850 mm JOY Q8 total height
    double railTopY = 0.050;     // 50 mm cushion rail height above slate
    double floorY = -0.800;      // Floor level below slate top

    // Official Pool / Heyball Ball (57.15 mm diameter, 170 g)
    double ballRadius = 0.028575;
    double ballMass = 0.170;

    // Pool markings (head string & foot spot, +Z = head, -Z = foot)
    double headStringZ = +0.635; // 635 mm from head cushion (+1.270)
    double footSpotZ = -0.635;   // 635 mm from foot cushion (-1.270)
    // Break box: how far the cue ball must stay from both side cushions when placed behind the head
    // string. 0 = anywhere behind it.
    double breakBoxSideGap = 0.0;

    // Baulk & D markings (proportionally scaled on JOY Q8; exact WPBSA on 12ft)
    double baulkFromCushion = 0.525; // Baulk line at +0.745 m on JOY Q8
    double dRadius = 0.207;          // 207 mm D radius on JOY Q8
    double blackFromTop = 0.231;     // Black spot at -1.039 m on JOY Q8

    // Cushion & Pocket geometry (JOY Q8 tight rounded snooker-cut jaws)
    double cushionHeight = 0.0365;      // WPA nose height: 63.9% of the 57.15 mm ball
    double cornerKnuckleRadius = 0.040; // 40 mm C1-tangent corner knuckle radius
    double cornerMouthWidth = 0.085;    // 85 mm tight JOY Q8 corner pocket opening
    double middleKnuckleRadius = 0.030; // 30 mm C1-tangent side knuckle radius
    // Chinese 8-ball tables measure the mouth as the shortest gap between the cushion noses. Makers
    // list the waist (side) pocket wider than the corner: 84/86, 85/88 mm. CBSA publishes no figure.
    double middleMouthWidth = 0.088;    // 88 mm JOY-style waist pocket opening
    // The slate is rounded off where it meets each drop hole. A ball whose centre is within this
    // distance of the hole edge rests on the curve and rolls in, as on a real table.
    double pocketEdgeRadius = 0.010;
    // Jaw facings behind each knuckle, measured from the pocket's centre line. Positive flares the
    // throat open behind the jaws (rounded snooker-style cut); negative narrows it toward the
    // hole like a WPA pool cut (corner 142 deg = -7, side 104 deg = -14).
    double cornerJawFlareDeg = 6.0;
    double middleJawFlareDeg = 4.0;
    // Shelf from the mouth line to the front edge of the drop hole. A negative corner shelf
    // places the hole just clear of the knuckles (the tight JOY cut).
    double cornerShelf = -1.0;
    double middleShelf = 0.006;

    // Physics parameters
    double gravity = 9.81;
    double muSlide = 0.20;        // Ball-cloth sliding friction
    double muRoll = 0.012;        // Ball-cloth rolling resistance
    // Vertical (side) spin decay: alpha = 2.5 * muSpin * g / R. 0.0127 ~= (4/9) * R_pool, giving
    // ~11 rad/s^2 (pooltool / Marlow). The old 0.044 gave ~38 rad/s^2 and erased side before the rail.
    double muSpin = 0.0127;
    double eBallBall = 0.95;      // Ball-ball normal restitution (phenolic resin)
    // Ball-ball friction falls with the sliding speed at the contact (Alciatore's fit to measured
    // throw, "The Illustrated Principles of Pool and Billiards" TP A.14):
    //   mu(v) = muBBa + muBBb * exp(-muBBc * v),  v = relative tangential speed (m/s).
    // ~0.11 for a slow cut, ~0.06 at 0.5 m/s, ~0.02 at 2 m/s: throw is largest on slow stun shots.
    double muBBa = 9.951e-3;
    double muBBb = 0.108;
    double muBBc = 1.088;
    double muBallBall(double slideSpeed) const { return muBBa + muBBb * dm::exp(-muBBc * slideSpeed); }
    // Cushion: energetic restitution and nose friction for the stepped nose-contact impact
    // (Mathavan et al. 2010). Calibrated so a rolling ball leaves the rail at ~0.89 of its speed
    // and, once its old topspin has dragged it back to rolling, keeps ~0.57; angled shots come
    // off wider than they went in (30 deg -> ~37 deg), as on a real K-66 cushion.
    double eCushion = 0.92;
    double muCushion = 0.14;      // Cushion tangential friction (running/check side)
    // Jump shots. An elevated cue drives the ball into the slate, which throws it back up with
    // this fraction of the impulse's downward part, and the slate's grip slows the ball, so it
    // leaves at roughly half the cue elevation. Landings bounce with eSlateBounce (pool ball on
    // cloth-covered slate) until the hop is under ~1 mm.
    double eSlateStrike = 0.35;
    double eSlateBounce = 0.50;
    double minHopSpeed = 0.15;    // m/s; slower vertical speeds just settle on the slate
    double minJumpElevationDeg = 25.0; // Player's cue elevation from which a stroke can jump
    double squirtFactor = 0.024;  // Cue tip squirt/deflection scale
    double swerveFactor = 0.22;   // Elevated-cue swerve coupling scale
    double cueMass = 0.540;       // ~19 oz tournament pool cue
    double maxCueSpeed = 10.5;    // m/s (supports 10 m/s power break shots)

    bool isJoyQ8 = true;

    // Derived helpers
    double halfWidth() const { return playWidth * 0.5; }
    double halfLength() const { return playLength * 0.5; }
    double baulkFromHead() const { return baulkFromCushion; }
    double baulkLineZ() const { return halfLength() - baulkFromCushion; }
    double brownSpotZ() const { return baulkLineZ(); }
    double blueSpotZ() const { return 0.0; }
    double pinkSpotZ() const { return -halfLength() * 0.5; }
    double blackSpotZ() const { return -halfLength() + blackFromTop; }
    double ballInertia() const { return 0.4 * ballMass * ballRadius * ballRadius; }

    // Static tournament table presets
    static inline TableSpec joyQ8Heyball() {
        return TableSpec{};
    }

    static inline TableSpec joyQ8NineBall() {
        return joyQ8Heyball();
    }

    // American pool: the 100 x 50 in WPA tournament table, a wider rail, and the straight-cut
    // pockets of the WPA specification (4.5 in corners, 5 in sides; withPocketSize narrows them).
    static inline TableSpec americanNineFoot() {
        TableSpec s = joyQ8Heyball();
        s.kind = TableKind::American;
        s.playWidth = 1.270;
        s.outerWidth = 1.600;
        s.outerLength = 2.870;
        s.totalHeight = 0.825;     // Bed at 30.5 in: WPA asks for 29.25 to 31 in
        s.floorY = -0.775;
        s.cornerMouthWidth = 0.1143;
        s.middleMouthWidth = 0.1270;
        s.cornerKnuckleRadius = 0.010;
        s.middleKnuckleRadius = 0.008;
        s.cornerJawFlareDeg = -7.0;    // 142 deg corner cut
        s.middleJawFlareDeg = -14.0;   // 104 deg side cut
        s.cornerShelf = 0.028;         // WPA: 1 to 2.25 in
        s.middleShelf = 0.006;         // WPA: 0 to 0.375 in
        s.isJoyQ8 = false;
        return s;
    }

    static inline TableSpec joyQ8Snooker() {
        TableSpec s = joyQ8Heyball();
        s.ballRadius = 0.02625;    // 52.5 mm official snooker ball
        s.ballMass = 0.142;        // 142 g
        s.cushionHeight = 0.03675; // Snooker nose at 7R/5 above the slate (0.70 * 52.5 mm)
        s.eBallBall = 0.945;
        s.eCushion = 0.88;         // Snooker cushions are a touch deader than pool
        s.muRoll = 0.0115;
        s.cueMass = 0.510;         // ~18 oz ash snooker cue
        s.maxCueSpeed = 7.5;
        s.isJoyQ8 = true;
        return s;
    }

    static inline TableSpec wpbsa12ftSnooker() {
        TableSpec s{};
        s.kind = TableKind::Snooker;
        s.playWidth = 1.778;       // 5 ft 10 in
        s.playLength = 3.569;      // 11 ft 8.5 in
        s.outerWidth = 2.118;
        s.outerLength = 3.909;
        s.totalHeight = 0.900;
        s.railTopY = 0.050;
        s.floorY = -0.860;
        s.ballRadius = 0.02625;    // 52.5 mm diameter
        s.ballMass = 0.142;        // 142 g
        s.headStringZ = +1.0475;
        s.footSpotZ = -0.89225;
        s.baulkFromCushion = 0.737; // 29 in
        s.dRadius = 0.292;          // 11.5 in
        s.blackFromTop = 0.324;     // 12.75 in
        s.cushionHeight = 0.03675;  // Nose at 7R/5 above the slate (0.70 * diameter)
        s.cornerKnuckleRadius = 0.050;
        s.cornerMouthWidth = 0.086; // 86 mm tournament corner pocket opening
        s.middleKnuckleRadius = 0.045;
        s.middleMouthWidth = 0.089; // 89 mm tournament middle pocket opening
        s.muRoll = 0.0115;
        s.eBallBall = 0.945;
        s.eCushion = 0.88;
        s.cueMass = 0.510;
        s.maxCueSpeed = 7.5;
        s.isJoyQ8 = false;
        return s;
    }
};

// ---------------------------------------------------------------------------
// Shot Input (Fully Deterministic Shot Specification)
// ---------------------------------------------------------------------------
struct ShotInput {
    double aimYaw = 0.0;        // Radians: 0 = straight along -Z (baulk -> foot), + = clockwise (right)
    double elevationDeg = 0.0;  // Degrees above horizontal (0..60)
    double cueSpeed = 1.5;      // Tip speed at impact (m/s), clamped to [0.05, maxCueSpeed]
    double tipOffsetX = 0.0;    // In ball radii, up to 0.75 (+ = right side); too far out slips, see miscue.hpp
    double tipOffsetY = 0.0;    // In ball radii, up to 0.75 (+ = top, - = screw)
};

// ---------------------------------------------------------------------------
// Simulation Events (Consumed by Rules Engine, Replay & Audio)
// ---------------------------------------------------------------------------
enum class ImpactType : uint8_t {
    CueStrike,
    BallBall,
    BallCushion,
    BallJaw,
    BallPocketed
};

struct ImpactEvent {
    ImpactType type = ImpactType::BallBall;
    double time = 0.0;
    int ballA = -1;
    int ballB = -1;         // Second ball id or pocket index
    double impulse = 0.0;   // Magnitude (N*s) for velocity-scaled audio / rules
    Vec3 position{};
};

struct TableState {
    std::array<BallState, kMaxBalls> balls{};
    double simTime = 0.0;

    BallState& cueBall() { return balls[kCueBallId]; }
    const BallState& cueBall() const { return balls[kCueBallId]; }
};

// The cue ball in the air, as jump_watch.hpp follows it through one shot.
struct JumpWatch {
    int ballId = -1;           // The ball it jumped over, by the snooker definition; -1: none
    // Working state
    bool done = false;         // Nothing later in the shot can change the answer
    bool contact = false;      // It has hit its first ball...
    bool above = false;        // ...from above
    uint32_t over = 0;         // Bit per ball it is over right now
    Vec2 travel{};             // Its way when it hit its first ball
    Vec3 vel{};                // Its velocity at the last look
    std::size_t seenEvents = 0;
};

struct ShotTelemetry {
    std::vector<ImpactEvent> events;
    int firstHitBallId = -1;
    std::vector<int> pocketedBallIds;
    uint32_t objectBallsHitRailMask = 0;      // Bit (1u << ballId) for object balls contacting rail/jaw
    uint32_t pastHeadStringMask = 0;          // Bit per object ball that was at least half over the head string
    uint32_t offTableMask = 0;                // Bit per ball that left the table
    bool cushionHitAfterFirstContact = false; // True if any ball hits rail/jaw after firstHitBallId != -1
    bool cueBallPocketed = false;
    bool touchingBallMoved = false;
    bool ballOffTable = false;
    double duration = 0.0;                    // Synced with simulatedSeconds
    double simulatedSeconds = 0.0;
    bool timedOut = false;
    bool miscue = false;                      // The cue tip slipped
    JumpWatch jump{};

    void reset() {
        events.clear();
        pocketedBallIds.clear();
        firstHitBallId = -1;
        objectBallsHitRailMask = 0;
        pastHeadStringMask = 0;
        offTableMask = 0;
        cushionHitAfterFirstContact = false;
        cueBallPocketed = false;
        touchingBallMoved = false;
        ballOffTable = false;
        duration = 0.0;
        simulatedSeconds = 0.0;
        timedOut = false;
        miscue = false;
        jump = {};
    }
};

} // namespace snooker
