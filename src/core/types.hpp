#pragma once

#include <array>
#include <cmath>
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

    // Integrate quaternion by angular velocity vector omega (rad/s) over dt
    void integrate(const Vec3& omega, double dt) {
        double speed = omega.length();
        if (speed < 1e-10 || dt <= 0.0) return;
        double halfAngle = 0.5 * speed * dt;
        double s = std::sin(halfAngle) / speed;
        Quat dq{std::cos(halfAngle), omega.x * s, omega.y * s, omega.z * s};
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
// WPBSA Ball Identity & Values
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

constexpr const char* ballColorName(BallColor c) {
    switch (c) {
        case BallColor::Cue:    return "Cue";
        case BallColor::Red:    return "Red";
        case BallColor::Yellow: return "Yellow";
        case BallColor::Green:  return "Green";
        case BallColor::Brown:  return "Brown";
        case BallColor::Blue:   return "Blue";
        case BallColor::Pink:   return "Pink";
        case BallColor::Black:  return "Black";
    }
    return "Unknown";
}

constexpr bool isColorBall(BallColor c) {
    return c == BallColor::Yellow || c == BallColor::Green ||
           c == BallColor::Brown  || c == BallColor::Blue  ||
           c == BallColor::Pink   || c == BallColor::Black;
}

// Standard 22-ball indexing:
// 0 = Cue, 1..15 = Reds, 16 = Yellow, 17 = Green, 18 = Brown, 19 = Blue, 20 = Pink, 21 = Black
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
    Vec3 pos{};          // Center position (meters); resting on slate => pos.y == radius
    Vec3 vel{};          // Linear velocity (m/s)
    Vec3 angVel{};       // Angular velocity (rad/s)
    Quat orientation{};  // Visual orientation quaternion
    bool pocketed = false;
    bool inTable = true; // False if removed from play (e.g. practice drill)
    int pocketIndex = -1;
    double dropAnim = 0.0; // 0 = on slate, 0..1 = falling into pocket
};

// ---------------------------------------------------------------------------
// Official WPBSA International Competition Table & Physics Constants
// ---------------------------------------------------------------------------
struct TableSpec {
    // Playing surface between cushion faces (meters)
    double playWidth = 1.778;    // 5 ft 10 in
    double playLength = 3.569;   // 11 ft 8.5 in

    // Official Snooker Ball
    double ballRadius = 0.02625; // 52.5 mm diameter
    double ballMass = 0.142;     // 142 g

    // Baulk & D markings
    double baulkFromCushion = 0.737; // 29 in
    double dRadius = 0.292;          // 11.5 in
    double blackFromTop = 0.324;     // 12.75 in

    // Cushion & Pocket geometry (WPBSA tournament tight curved jaws)
    double cushionHeight = 0.0365;    // ~0.70 * diameter (matches rubber nose height)
    double cornerKnuckleRadius = 0.050;
    double cornerMouthWidth = 0.086;  // 86 mm tournament corner pocket opening
    double middleKnuckleRadius = 0.045;
    double middleMouthWidth = 0.089;  // 89 mm tournament middle pocket opening

    // Physics parameters (tournament Strachan No. 10 baize, Aramith Tournament 1G balls)
    double gravity = 9.81;
    double muSlide = 0.20;        // Ball-cloth sliding friction
    double muRoll = 0.0115;       // Ball-cloth rolling resistance (fast tournament cloth)
    double muSpin = 0.044;        // Vertical (side) spin decay friction on cloth
    double eBallBall = 0.935;     // Ball-ball normal restitution
    double muBallBall = 0.055;    // Ball-ball friction (cut & spin throw)
    double eCushion = 0.78;       // Cushion normal restitution
    double muCushion = 0.14;      // Cushion tangential friction (running/check side)
    double squirtFactor = 0.024;  // Cue tip squirt/deflection scale (stiff ash snooker cue)
    double swerveFactor = 0.22;   // Elevated-cue swerve coupling scale
    double cueMass = 0.510;       // ~18 oz standard ash snooker cue
    double maxCueSpeed = 6.2;     // m/s (strong snooker power break / deep screw)

    // Derived helpers
    double halfWidth() const { return playWidth * 0.5; }
    double halfLength() const { return playLength * 0.5; }
    double baulkLineZ() const { return halfLength() - baulkFromCushion; } // +1.0475
    double blackSpotZ() const { return -halfLength() + blackFromTop; }    // -1.4605
    double pinkSpotZ() const { return -halfLength() * 0.5; }              // -0.89225
    double ballInertia() const { return 0.4 * ballMass * ballRadius * ballRadius; }
};

// ---------------------------------------------------------------------------
// Shot Input (Fully Deterministic Shot Specification)
// ---------------------------------------------------------------------------
struct ShotInput {
    double aimYaw = 0.0;        // Radians: 0 = straight along -Z (baulk -> black), + = clockwise (right)
    double elevationDeg = 0.0;  // Degrees above horizontal (0..60)
    double cueSpeed = 1.5;      // Tip speed at impact (m/s), clamped to [0.05, maxCueSpeed]
    double tipOffsetX = 0.0;    // Normalized [-0.75, +0.75] of ballRadius (+ = right side)
    double tipOffsetY = 0.0;    // Normalized [-0.75, +0.75] of ballRadius (+ = top, - = screw)
};

// ---------------------------------------------------------------------------
// Simulation Events (Consumed by Rules Engine & Future V2 Audio)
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

struct ShotTelemetry {
    std::vector<ImpactEvent> events;
    int firstHitBallId = -1;
    std::vector<int> pocketedBallIds;
    bool cueBallPocketed = false;
    bool touchingBallMoved = false;
    double duration = 0.0;
};

} // namespace snooker
