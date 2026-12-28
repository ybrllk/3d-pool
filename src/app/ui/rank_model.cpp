#include "app/ui/rank_model.hpp"

#include "app/text/names.hpp"
#include "app/text/strings.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::ui {

using rank::Tier;
using text::tr;
using text::trf;

float rankFill(const rank::Place& p) { return p.division == 0 ? 1.0f : static_cast<float>(p.points) / static_cast<float>(rank::kDivision); }

std::string rankPoints(const rank::Place& p) {
    return p.division == 0 ? trf("{0} points", {std::to_string(p.points)}) : std::to_string(p.points) + " / " + std::to_string(rank::kDivision);
}

RankCard rankCard(const rank::Standing& s, const moments::SavedMatch* unfinished) {
    RankCard c{};
    c.place = rank::placeOf(s.points);
    c.name = rank::placeName(c.place);
    c.fill = rankFill(c.place);
    c.points = rankPoints(c.place);
    c.stakes = trf("Win +{0}", {std::to_string(rank::forWin(s.inARow + 1))}) + "  \u00b7  " + trf("Loss -{0}", {std::to_string(rank::forLoss(s.tier()))});
    if (unfinished) {
        const HomeCard about = homeCard(false, unfinished, unfinished->config.ruleset);
        c.game = text::modeName(unfinished->config.ruleset), c.score = about.score;
    }
    return c;
}

StartChoice rankedChoiceOf(const moments::SavedMatch& match, StartChoice c) {
    const StartChoice of = choiceOf(match, c);
    c.mode = of.mode;
    c.chineseNine = of.chineseNine;
    c.americanEight = of.americanEight;
    c.play = PlayMode::VsAI;
    c.ranked = true;
    return c;
}

std::string rankLine(const rank::Change& c) {
    const rank::Place p = rank::placeOf(c.after);
    const int d = c.after - c.before;
    return (d >= 0 ? "+" : "") + std::to_string(d) + "  \u00b7  " + rank::placeName(p) + "  " + rankPoints(p);
}

RankShow rankShow(const rank::Change& c, double t) {
    RankShow r{};
    r.in = static_cast<float>(std::clamp(t / kRankIn, 0.0, 1.0));
    const auto shownAt = [&](double at) {
        const double k = std::clamp((at - kRankIn - 0.35) / kRankCount, 0.0, 1.0), eased = k * k * (3.0 - 2.0 * k);
        return c.before + static_cast<int>(std::lround(eased * (c.after - c.before)));
    };
    r.points = shownAt(t);
    r.place = rank::placeOf(r.points);
    r.counted = t >= kRankIn + 0.35 + kRankCount;
    if (!c.newDivision() || c.after < c.before) return r;
    // When the new place came up: the count only rises, so halving finds it
    const rank::Place now = rank::placeOf(c.after);
    const auto there = [&](double at) {
        const rank::Place p = rank::placeOf(shownAt(at));
        return p.tier == now.tier && p.division == now.division;
    };
    if (!there(t)) return r;
    double lo = 0.0, hi = kRankIn + 0.35 + kRankCount;
    for (int i = 0; i < 30; ++i) {
        const double mid = 0.5 * (lo + hi);
        (there(mid) ? hi : lo) = mid;
    }
    r.sinceNew = std::max(0.0, t - hi);
    if (c.newTier()) r.flash = static_cast<float>(std::clamp(1.0 - r.sinceNew / 0.7, 0.0, 1.0));
    return r;
}

namespace {
float part(int n) { // The same place for the same number, every time
    const auto x = static_cast<uint32_t>(n) * 2654435761u;
    return static_cast<float>((x ^ (x >> 15)) % 10007u) / 10007.0f;
}
} // namespace

Aura auraOf(Tier tier, double t) {
    Aura a{};
    const auto add = [&](Mote m) {
        if (a.count < static_cast<int>(a.motes.size()) && m.alpha > 0.01f) a.motes[static_cast<std::size_t>(a.count++)] = m;
    };
    const auto cycle = [&](int i, double length) { // 0 to 1, each from a place of its own
        const double p = t / length + part(i * 7 + 3);
        return static_cast<float>(p - std::floor(p));
    };
    const auto rising = [&](int many, Mote::Kind kind, double length, float size, float wide) {
        for (int i = 0; i < many; ++i) {
            const float at = cycle(i, length * (0.8 + 0.5 * part(i + 50))), side = 2.0f * part(i * 3 + 11) - 1.0f;
            add({kind, side * wide + 0.03f * std::sin(6.283f * (at + part(i))), 0.40f - 0.95f * at, size * (0.6f + 0.8f * part(i + 90)), std::sin(3.1416f * at) * 0.9f, 360.0f * at * (side > 0.0f ? 1.0f : -1.0f)});
        }
    };
    const auto twinkling = [&](int many, float size) {
        for (int i = 0; i < many; ++i) {
            const float angle = 6.283f * (static_cast<float>(i) + 0.6f * part(i + 5)) / static_cast<float>(many), r = 0.30f + 0.18f * part(i + 21), at = cycle(i, 2.2 + 1.4 * part(i + 33));
            add({Mote::Kind::Star, r * std::cos(angle), r * std::sin(angle), size * (0.5f + 0.9f * part(i + 71)) * std::sin(3.1416f * at), std::sin(3.1416f * at), 20.0f * (part(i) - 0.5f)});
        }
    };
    const float breath = 0.5f + 0.5f * static_cast<float>(std::sin(t * 1.7));
    switch (tier) {
        case Tier::Chalk: rising(7, Mote::Kind::Dust, 5.0, 0.018f, 0.34f); break;
        case Tier::Bronze: a.light = 0.16f + 0.05f * breath; break;
        case Tier::Silver:
            a.light = 0.24f + 0.08f * breath;
            twinkling(4, 0.055f);
            break;
        case Tier::Gold:
            a.light = 0.38f + 0.12f * breath, a.rays = 8;
            twinkling(7, 0.065f);
            break;
        case Tier::Jade:
            a.light = 0.42f + 0.12f * breath, a.rays = 6;
            rising(10, Mote::Kind::Petal, 4.4, 0.036f, 0.40f);
            break;
        case Tier::Diamond:
            a.light = 0.46f + 0.14f * breath, a.rays = 10;
            twinkling(12, 0.085f);
            break;
        case Tier::Master:
            a.light = 0.54f + 0.16f * breath, a.rays = 12;
            rising(12, Mote::Kind::Spark, 2.8, 0.026f, 0.38f);
            twinkling(6, 0.075f);
            break;
        case Tier::BlackEight:
            a.light = 0.62f + 0.18f * breath, a.rays = 16;
            rising(20, Mote::Kind::Spark, 2.4, 0.030f, 0.44f);
            twinkling(8, 0.085f);
            break;
    }
    a.turn = static_cast<float>(std::fmod(t * 9.0, 360.0));
    return a;
}

} // namespace snooker::ui
