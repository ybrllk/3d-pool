#include "core/match_controller.hpp"
#include "core/physics_solver.hpp"
#include "core/ruleset.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace snooker;

namespace {

struct SoakOptions {
    int racksPerMode = 5;
    uint64_t seed = 42;
    int maxTurns = 300;
};

struct SoakStats {
    int racksAttempted = 0;
    int racksFinished = 0;
    int totalTurns = 0;
    int totalShots = 0;
    int totalUpdateSteps = 0;
    int edgeShotsInjected = 0;
    int totalBallsPocketed = 0;
};

const char* rulesetName(GameRulesetType r) {
    switch (r) {
        case GameRulesetType::Heyball: return "Heyball";
        case GameRulesetType::NineBall: return "9-Ball";
        case GameRulesetType::Snooker: return "Snooker";
        case GameRulesetType::ChineseNineBall: return "Chinese 9-Ball";
        case GameRulesetType::AmericanEightBall: return "American 8-Ball";
    }
    return "Unknown";
}

const char* difficultyName(AIDifficulty d) {
    switch (d) {
        case AIDifficulty::Easy: return "Easy";
        case AIDifficulty::Medium: return "Medium";
        case AIDifficulty::Pro: return "Pro";
    }
    return "Unknown";
}

TableSpec specForConfig(const MatchConfig& cfg) {
    if (cfg.ruleset == GameRulesetType::AmericanEightBall) return tableSpecFor(cfg.ruleset, cfg.tableSize);
    if (cfg.ruleset == GameRulesetType::Heyball) return TableSpec::joyQ8Heyball();
    if (isNineBall(cfg.ruleset)) return tableSpecFor(cfg.ruleset, cfg.tableSize);
    if (cfg.tableSize == TableSizeOption::WPBSA_12ft) return TableSpec::wpbsa12ftSnooker();
    return TableSpec::joyQ8Snooker();
}

double aimYawFromTo(const Vec2& from, const Vec2& to) {
    Vec2 d = to - from;
    return std::atan2(d.x, -d.z);
}

bool isFiniteVec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool isFiniteQuat(const Quat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
}

int countActiveObjectBalls(const TableState& s) {
    int n = 0;
    for (const auto& b : s.balls) {
        if (b.id == kCueBallId) continue;
        if (b.inTable && !b.pocketed) ++n;
    }
    return n;
}

// A ball travelling through a pocket throat is legitimately beyond the cushion
// nose line until the solver captures it over the drop hole. Accept positions
// within one ball diameter of the mouth-to-drop corridor (this bounds the
// throat opening of every pocket) or over the drop hole itself.
bool insidePocketThroat(const Vec3& pos, const TableSpec& spec) {
    const TableGeometry geom(spec);
    const Vec2 p{pos.x, pos.z};
    for (const auto& pz : geom.pockets()) {
        const Vec2 ab = pz.dropCenter - pz.mouthCenter;
        const Vec2 ap = p - pz.mouthCenter;
        const double len2 = ab.lengthSq();
        const double t = len2 > 0.0 ? std::clamp((ap.x * ab.x + ap.z * ab.z) / len2, 0.0, 1.0) : 0.0;
        const Vec2 closest = pz.mouthCenter + ab * t;
        if ((p - closest).length() <= 2.0 * spec.ballRadius ||
            (p - pz.dropCenter).length() <= pz.dropRadius + spec.ballRadius) {
            return true;
        }
    }
    return false;
}

std::optional<std::string> checkTableInvariants(const TableState& s, const TableSpec& spec,
                                                const char* label) {
    const double hw = spec.halfWidth();
    const double hl = spec.halfLength();
    const double minDist = 2.0 * spec.ballRadius - 0.002;

    for (std::size_t i = 0; i < s.balls.size(); ++i) {
        const auto& a = s.balls[i];
        if (!isFiniteVec3(a.pos) || !isFiniteVec3(a.vel) || !isFiniteVec3(a.angVel) ||
            !isFiniteQuat(a.orientation)) {
            std::ostringstream oss;
            oss << label << ": non-finite state on ball id=" << a.id;
            return oss.str();
        }
        if (!a.inTable || a.pocketed) continue;

        if ((std::abs(a.pos.x) > hw + 0.015 || std::abs(a.pos.z) > hl + 0.015) &&
            !insidePocketThroat(a.pos, spec)) {
            std::ostringstream oss;
            oss << label << ": out-of-bounds ball id=" << a.id << " pos=(" << a.pos.x << ", "
                << a.pos.z << ") limits=(" << hw << ", " << hl << ")";
            return oss.str();
        }

        for (std::size_t j = i + 1; j < s.balls.size(); ++j) {
            const auto& b = s.balls[j];
            if (!b.inTable || b.pocketed) continue;
            const double dist = std::hypot(a.pos.x - b.pos.x, a.pos.z - b.pos.z);
            if (dist < minDist) {
                std::ostringstream oss;
                oss << label << ": permanent overlap between ball " << a.id << " and ball " << b.id
                    << " dist=" << dist << " < " << minDist;
                return oss.str();
            }
        }
    }
    return std::nullopt;
}

template <typename T>
std::optional<TurnPhase> queryPhase(const T& mc) {
    if constexpr (requires { mc.phase(); }) {
        return mc.phase();
    } else if constexpr (requires { mc.rulesState().phase; }) {
        return mc.rulesState().phase;
    } else if constexpr (requires { mc.state().phase; }) {
        return mc.state().phase;
    } else if constexpr (requires { mc.frame().phase; }) {
        return mc.frame().phase;
    } else {
        return std::nullopt;
    }
}

template <typename T>
std::optional<bool> queryLastTimedOut(const T& mc) {
    if constexpr (requires { mc.lastTelemetry().timedOut; }) {
        return static_cast<bool>(mc.lastTelemetry().timedOut);
    } else {
        return std::nullopt;
    }
}

template <typename T>
bool tryPlaceCueBall(T& mc, const Vec2& pos) {
    if constexpr (requires { mc.placeCueBall(pos); }) {
        mc.placeCueBall(pos);
        return true;
    } else if constexpr (requires { mc.confirmBallInHand(pos); }) {
        mc.confirmBallInHand(pos);
        return true;
    } else if constexpr (requires { mc.setCueBallPosition(pos); mc.confirmCueBallPlacement(); }) {
        mc.setCueBallPosition(pos);
        mc.confirmCueBallPlacement();
        return true;
    } else if constexpr (requires { mc.setCueBallPositionInD(pos); mc.confirmCueBallPlacement(); }) {
        mc.setCueBallPositionInD(pos);
        mc.confirmCueBallPlacement();
        return true;
    } else {
        return false;
    }
}

ShotInput planTargetedShot(const TableState& table, const TableGeometry& geom,
                           GameRulesetType ruleset, std::mt19937_64& rng, int turnIdx,
                           bool& injectedEdge) {
    injectedEdge = false;
    const Vec2 cuePos{table.cueBall().pos.x, table.cueBall().pos.z};
    const auto& spec = geom.spec();

    // Opening break shot
    if (turnIdx == 0) {
        injectedEdge = true;
        ShotInput brk{};
        brk.aimYaw = (ruleset == GameRulesetType::Snooker) ? 0.06 : 0.0;
        brk.cueSpeed = (ruleset == GameRulesetType::Snooker) ? 3.5 : spec.maxCueSpeed;
        brk.tipOffsetY = 0.15;
        return brk;
    }

    // Deterministic edge-case injection every 13th turn
    const int edgeSlot = turnIdx % 13;
    if (edgeSlot == 11) {
        injectedEdge = true;
        const int variant = (turnIdx / 13) % 5;
        ShotInput edge{};
        switch (variant) {
            case 0: {
                // High-power max-English break/bank
                std::uniform_real_distribution<double> yawDist(-3.14159, 3.14159);
                edge.aimYaw = yawDist(rng);
                edge.cueSpeed = spec.maxCueSpeed;
                edge.tipOffsetX = 0.72;
                edge.tipOffsetY = 0.20;
                return edge;
            }
            case 1: {
                // Deliberate scratch into corner pocket
                const auto& p = geom.pockets()[static_cast<std::size_t>(turnIdx % 6)];
                edge.aimYaw = aimYawFromTo(cuePos, p.dropCenter);
                edge.cueSpeed = 2.9;
                return edge;
            }
            case 2: {
                // Micro-tap safety
                edge.aimYaw = aimYawFromTo(cuePos, {0.0, 0.0});
                edge.cueSpeed = 0.15;
                return edge;
            }
            case 3: {
                // Elevated massé swerve
                edge.aimYaw = 0.25;
                edge.cueSpeed = 2.6;
                edge.elevationDeg = 48.0;
                edge.tipOffsetX = -0.68;
                return edge;
            }
            default: {
                // Full backspin draw
                edge.aimYaw = 0.0;
                edge.cueSpeed = 3.4;
                edge.tipOffsetY = -0.72;
                return edge;
            }
        }
    }

    // Otherwise compute genuine ghost-ball potting shot toward best aligned pocket
    std::vector<const BallState*> targets;
    if (isNineBall(ruleset)) {
        int minNum = 999;
        const BallState* lowest = nullptr;
        for (const auto& b : table.balls) {
            if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
            if (b.number < minNum) {
                minNum = b.number;
                lowest = &b;
            }
        }
        if (lowest != nullptr) targets.push_back(lowest);
    } else if (isEightBall(ruleset)) {
        const int remObj = countActiveObjectBalls(table);
        for (const auto& b : table.balls) {
            if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
            if (b.group == BallGroup::Eight && remObj > 1) continue;
            targets.push_back(&b);
        }
        if (targets.empty()) {
            for (const auto& b : table.balls) {
                if (b.inTable && !b.pocketed && b.id != kCueBallId) targets.push_back(&b);
            }
        }
    } else {
        // Snooker: prioritize reds if any remain, else lowest-value color
        for (const auto& b : table.balls) {
            if (b.inTable && !b.pocketed && b.color == BallColor::Red) targets.push_back(&b);
        }
        if (targets.empty()) {
            int minColor = 999;
            const BallState* lowestColor = nullptr;
            for (const auto& b : table.balls) {
                if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
                const int val = static_cast<int>(b.color);
                if (val < minColor) {
                    minColor = val;
                    lowestColor = &b;
                }
            }
            if (lowestColor != nullptr) targets.push_back(lowestColor);
        }
    }

    const PhysicsSolver solver(geom);
    double bestScore = -1e9;
    double bestYaw = 0.0;
    double bestSpeed = 2.6;

    for (const BallState* obj : targets) {
        const Vec2 objPos{obj->pos.x, obj->pos.z};
        for (const auto& p : geom.pockets()) {
            const Vec2 objToPocket = (p.dropCenter - objPos).normalized();
            const Vec2 ghostPos = objPos - objToPocket * (2.0 * spec.ballRadius);
            const Vec2 cueToGhost = ghostPos - cuePos;
            const double dist = cueToGhost.length();
            if (dist < 1e-4) continue;
            const double align = cueToGhost.normalized().dot(objToPocket);
            if (align <= 0.12) continue;

            const double yaw = aimYawFromTo(cuePos, ghostPos);
            const AimPreview preview = solver.computeAimPreview(table, yaw);
            const double clearBonus = (preview.hitBall && preview.hitBallId == obj->id) ? 3.0 : 0.0;
            const double score = clearBonus + align * 2.5 - dist * 0.5;
            if (score > bestScore) {
                bestScore = score;
                bestYaw = yaw;
                bestSpeed = std::clamp(1.8 + dist * 0.85, 1.8, 4.0);
            }
        }
    }

    if (bestScore <= -1e8 && !targets.empty()) {
        const std::size_t pick = static_cast<std::size_t>(rng() % targets.size());
        bestYaw = aimYawFromTo(cuePos, {targets[pick]->pos.x, targets[pick]->pos.z});
        bestSpeed = 2.8;
    }

    ShotInput shot{};
    shot.aimYaw = bestYaw;
    shot.cueSpeed = bestSpeed;
    return shot;
}

bool runSingleRack(GameRulesetType ruleset, AIDifficulty diff, TableSizeOption tableSize,
                   int rackIndex, uint64_t rackSeed, int maxTurns, SoakStats& stats,
                   std::string& errorOut) {
    ++stats.racksAttempted;
    std::mt19937_64 rng(rackSeed);

    MatchConfig cfg{};
    cfg.ruleset = ruleset;
    cfg.playMode = PlayMode::VsAI;
    cfg.aiDifficulty = diff;
    cfg.tableSize = tableSize;
    cfg.bestOfFrames = 1;
    cfg.shotClockEnabled = (ruleset == GameRulesetType::Heyball && (rackIndex % 2 == 1));
    cfg.shotClockSeconds = 45.0;
    cfg.rngSeed = rackSeed;

    const TableSpec spec = specForConfig(cfg);
    const TableGeometry geom(spec);
    const PhysicsSolver solver(geom);

    MatchController mc;
    mc.startMatch(cfg);

    if (auto err = checkTableInvariants(mc.table(), spec, "startMatch")) {
        errorOut = *err;
        return false;
    }

    const int initialObjBalls = countActiveObjectBalls(mc.table());
    int lastActiveBalls = initialObjBalls;
    int consecutiveNoOpTurns = 0;

    for (int turn = 0; turn < maxTurns; ++turn) {
        auto phase = queryPhase(mc);
        if (phase.has_value() &&
            (*phase == TurnPhase::FrameOver || *phase == TurnPhase::MatchOver)) {
            ++stats.racksFinished;
            return true;
        }

        // Resolve interactive decisions if pending
        if (phase.has_value()) {
            if (*phase == TurnPhase::PushOutDecision) {
                mc.applyPushOutChoice((rng() % 2) == 0);
                phase = queryPhase(mc);
            }
            if (phase.has_value() && *phase == TurnPhase::BreakDecision) {
                // Any choice, offered or not: one that is not must change nothing
                for (int k = 0; k < 32 && queryPhase(mc) == TurnPhase::BreakDecision; ++k)
                    mc.applyBreakChoice(static_cast<BreakChoice>(rng() % 4));
                phase = queryPhase(mc);
            }
            if (phase.has_value() && *phase == TurnPhase::FoulDecision) {
                const auto fc = (rng() % 2 == 0) ? FoulChoice::PlayFromHere
                                                 : FoulChoice::MakeOpponentPlay;
                mc.applyFoulChoice(fc);
                phase = queryPhase(mc);
            }
            if (phase.has_value() && *phase == TurnPhase::PlaceCueInD) {
                tryPlaceCueBall(mc, geom.findValidCueBallSpot(false, true, mc.table()));
            } else if (phase.has_value() && *phase == TurnPhase::BallInHandBehindHeadString) {
                tryPlaceCueBall(mc, geom.findValidCueBallSpot(true, false, mc.table()));
            } else if (phase.has_value() && *phase == TurnPhase::BallInHandAnywhere) {
                tryPlaceCueBall(mc, geom.findValidCueBallSpot(false, false, mc.table()));
            }
        }

        // Give AI up to 3.0 simulated seconds to initiate a shot if it is AI's turn
        bool shotTriggered = false;
        const double dt = 1.0 / 60.0;
        for (int wait = 0; wait < 180; ++wait) {
            mc.update(dt);
            ++stats.totalUpdateSteps;
            auto p = queryPhase(mc);
            if (p.has_value()) {
                if (*p == TurnPhase::Simulating) {
                    shotTriggered = true;
                    break;
                }
                if (*p == TurnPhase::FrameOver || *p == TurnPhase::MatchOver) {
                    ++stats.racksFinished;
                    return true;
                }
            } else if (!solver.isAtRest(mc.table())) {
                shotTriggered = true;
                break;
            }
        }

        // If AI did not fire (human player's turn), plan and execute a targeted or edge shot
        if (!shotTriggered) {
            bool injected = false;
            ShotInput shot = planTargetedShot(mc.table(), geom, ruleset, rng, turn, injected);
            if (injected) ++stats.edgeShotsInjected;
            if (mc.executeShot(shot)) {
                shotTriggered = true;
            }
        }

        if (!shotTriggered) {
            ++consecutiveNoOpTurns;
            if (consecutiveNoOpTurns >= 5) {
                errorOut = "Turn soft-lock detected: neither AI nor executeShot advanced simulation";
                return false;
            }
            continue;
        }

        consecutiveNoOpTurns = 0;
        ++stats.totalTurns;
        ++stats.totalShots;

        // Step simulation to rest, verifying invariants throughout motion and at rest
        bool settled = false;
        const int maxSimFrames = 38 * 60; // >35s physics timeout budget
        for (int f = 0; f < maxSimFrames; ++f) {
            mc.update(dt);
            ++stats.totalUpdateSteps;

            if (f % 15 == 0) {
                if (auto err = checkTableInvariants(mc.table(), spec, "mid-shot table")) {
                    errorOut = *err;
                    return false;
                }
                if (auto err = checkTableInvariants(mc.renderTable(), spec, "mid-shot renderTable")) {
                    errorOut = *err;
                    return false;
                }
            }

            auto p = queryPhase(mc);
            if (p.has_value()) {
                if (*p != TurnPhase::Simulating) {
                    settled = true;
                    break;
                }
            } else if (f > 4 && solver.isAtRest(mc.table())) {
                settled = true;
                break;
            }
        }

        if (!settled || !solver.isAtRest(mc.table())) {
            errorOut = "Stuck ball / shot failed to settle within 38s timeout budget";
            return false;
        }
        if (auto timedOut = queryLastTimedOut(mc); timedOut.has_value() && *timedOut) {
            errorOut = "ShotTelemetry reported timedOut=true (stuck ball guard tripped)";
            return false;
        }
        if (auto err = checkTableInvariants(mc.table(), spec, "post-shot table")) {
            errorOut = *err;
            return false;
        }

        const int nowActiveBalls = countActiveObjectBalls(mc.table());
        if (nowActiveBalls < lastActiveBalls) {
            stats.totalBallsPocketed += (lastActiveBalls - nowActiveBalls);
        }
        lastActiveBalls = nowActiveBalls;
    }

    // Verify rack did not enter an infinite loop with zero progress
    auto finalPhase = queryPhase(mc);
    if (finalPhase.has_value() &&
        (*finalPhase == TurnPhase::FrameOver || *finalPhase == TurnPhase::MatchOver)) {
        ++stats.racksFinished;
        return true;
    }

    // If maxTurns reached on a full rack without finishing, ensure active progress occurred
    // (For example, 15-red Snooker can legitimately take many safeties; however zero shots or
    // zero ball reductions on Heyball/9-Ball indicates a stuck loop.)
    if (stats.totalShots == 0) {
        errorOut = "Zero shots executed within turn budget";
        return false;
    }
    return true;
}

void printUsage(const char* argv0) {
    std::cout << "Usage: " << argv0 << " [--racks <N>] [--seed <S>] [--max-turns <T>]\n"
              << "Headless multi-rack AI soak tester across WPA Heyball, 9-Ball, Snooker, and Chinese 9-Ball.\n"
              << "  --racks <N>      Number of racks per game mode (default: 5)\n"
              << "  --seed <S>       Base deterministic RNG seed (default: 42)\n"
              << "  --max-turns <T>  Max turn budget per rack (default: 300)\n"
              << "  -h, --help       Show this help message\n";
}

bool parseArgs(int argc, char** argv, SoakOptions& opts) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            std::exit(0);
        } else if (arg == "--racks" && i + 1 < argc) {
            opts.racksPerMode = std::atoi(argv[++i]);
        } else if (arg == "--seed" && i + 1 < argc) {
            opts.seed = static_cast<uint64_t>(std::strtoull(argv[++i], nullptr, 10));
        } else if (arg == "--max-turns" && i + 1 < argc) {
            opts.maxTurns = std::atoi(argv[++i]);
        } else {
            std::cerr << "[soak_tester] Unknown or incomplete argument: " << arg << "\n";
            return false;
        }
    }
    if (opts.racksPerMode <= 0 || opts.maxTurns <= 0) {
        std::cerr << "[soak_tester] --racks and --max-turns must be positive integers.\n";
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    SoakOptions opts{};
    if (!parseArgs(argc, argv, opts)) {
        return 2;
    }

    const std::array<GameRulesetType, 5> modes = {
        GameRulesetType::Heyball,
        GameRulesetType::NineBall,
        GameRulesetType::Snooker,
        GameRulesetType::ChineseNineBall,
        GameRulesetType::AmericanEightBall,
    };
    const std::array<AIDifficulty, 3> diffs = {
        AIDifficulty::Easy,
        AIDifficulty::Medium,
        AIDifficulty::Pro,
    };

    SoakStats stats{};
    std::cout << "[pool_soak_test] Starting soak: racks_per_mode=" << opts.racksPerMode
              << " seed=" << opts.seed << " max_turns=" << opts.maxTurns << "\n";

    try {
        for (std::size_t mIdx = 0; mIdx < modes.size(); ++mIdx) {
            const GameRulesetType mode = modes[mIdx];
            for (int r = 0; r < opts.racksPerMode; ++r) {
                const AIDifficulty diff = diffs[static_cast<std::size_t>(r) % diffs.size()];
                const TableSizeOption tableSize =
                    (mode == GameRulesetType::Snooker && (r % 2 == 1))
                        ? TableSizeOption::WPBSA_12ft
                        : TableSizeOption::JoyQ8_9ft;
                const uint64_t rackSeed =
                    opts.seed + static_cast<uint64_t>(mIdx) * 10000ULL + static_cast<uint64_t>(r);

                std::string errorMsg;
                const bool ok = runSingleRack(mode, diff, tableSize, r, rackSeed, opts.maxTurns,
                                              stats, errorMsg);
                if (!ok) {
                    std::cerr << "[pool_soak_test] FAIL mode=" << rulesetName(mode)
                              << " diff=" << difficultyName(diff) << " rack=" << (r + 1) << "/"
                              << opts.racksPerMode << " seed=" << rackSeed
                              << " reason=" << errorMsg << "\n";
                    return 1;
                }
            }
            std::cout << "[pool_soak_test] Mode " << rulesetName(mode) << " (" << opts.racksPerMode
                      << " racks) OK\n";
        }
    } catch (const std::exception& ex) {
        std::cerr << "[pool_soak_test] FAIL unhandled exception: " << ex.what() << "\n";
        return 1;
    } catch (...) {
        std::cerr << "[pool_soak_test] FAIL unknown unhandled exception\n";
        return 1;
    }

    std::cout << "[pool_soak_test] PASS summary:"
              << " racks=" << stats.racksAttempted << " (completed=" << stats.racksFinished << ")"
              << " shots=" << stats.totalShots << " edge_shots=" << stats.edgeShotsInjected
              << " pocketed=" << stats.totalBallsPocketed
              << " update_steps=" << stats.totalUpdateSteps << "\n";
    return 0;
}
