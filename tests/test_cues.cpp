#include "app/app_settings.hpp"
#include "app/cues/cue_art.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/cues/cue_shape.hpp"
#include "app/cues/cue_trial.hpp"
#include "app/cues/cue_styles.hpp"
#include "app/renderer/cue_line.hpp"
#include "app/settings_io.hpp"
#include "app/text/language.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace snooker;
using namespace snooker::cues;
using items::How;

namespace {

int at(std::string_view id) {
    const int i = styleIndex(id);
    REQUIRE(styles()[static_cast<std::size_t>(i)].id == id);
    return i;
}

// Every rival up to and with `rival` beaten once.
career::Progress beatenUpTo(int rival) {
    career::Progress p;
    for (int i = 0; i <= rival; ++i) p.rivals[static_cast<std::size_t>(i)] = {1, 1, false, false};
    return p;
}

career::Progress withStars(int stars) {
    career::Progress p;
    for (auto& r : p.rivals) {
        r.played = r.won = stars > 0 ? 1 : 0;
        r.clean = stars > 1;
        r.run = stars > 2;
        stars -= r.stars();
    }
    return p;
}

const career::Progress kFresh{};

struct InEnglish {
    text::Language was = text::language();
    InEnglish() { text::setLanguage(text::Language::English); }
    ~InEnglish() { text::setLanguage(was); }
};

} // namespace

TEST_CASE("Cues: the styles, each complete", "[cues]") {
    std::set<std::string> ids, english, chinese;
    std::map<items::How, int> had;
    for (int i = 0; i < kStyles; ++i) {
        const Style& s = styles()[static_cast<std::size_t>(i)];
        CAPTURE(s.id);
        CHECK(styleIndex(s.id) == i);
        ids.emplace(s.id);
        english.insert(text::textOf(s.name.index(), text::Language::English));
        chinese.insert(text::textOf(s.name.index(), text::Language::Chinese));
        ++had[s.need.how];
        CHECK((s.need.how == How::Free) == (i == 0));
        if (s.need.how == How::Boss) CHECK(career::isBoss(s.need.value));
        else CHECK((s.need.how == How::Free) == (s.need.value == 0));
        CHECK((s.family == Family::None) == (i == 0));
        CHECK((std::string(familyName(s.family)).empty()) == (i == 0));
    }
    CHECK(ids.size() == kStyles);
    CHECK(english.size() == kStyles);
    CHECK(chinese.size() == kStyles);
    CHECK(styleIndex("nope") == 0);
    CHECK(styleIndex("") == 0);
    CHECK(had[How::Gold] == 9);
    CHECK(had[How::Gold] * 5 <= kStyles * 2); // At least three in five need no money
    CHECK(had[How::Boss] == career::kStages);
    CHECK(had[How::Stars] == 2);
    CHECK(had[How::Chalk] == 6);
    CHECK(had[How::Rank] == 2);
}

TEST_CASE("Cues: two are won by rank, and stay won", "[cues]") {
    const InEnglish english;
    const career::Progress none{};
    const auto with = [&](int points) {
        items::Holdings mine{none};
        mine.rank = points;
        return mine;
    };
    CHECK(rankPrize(rank::Tier::Diamond) == at("space"));
    CHECK(rankPrize(rank::Tier::Master) == at("firebird"));
    CHECK(rankPrize(rank::Tier::Gold) == 0);
    const int diamond = static_cast<int>(rank::Tier::Diamond) * rank::kPerTier;
    for (int t = 0; t < kTypes; ++t) {
        CHECK_FALSE(owned(with(diamond - 1), at("space"), static_cast<Type>(t)));
        CHECK(owned(with(diamond), at("space"), static_cast<Type>(t)));
        CHECK_FALSE(owned(with(diamond), at("firebird"), static_cast<Type>(t)));
    }
    CHECK(howToGet(with(0), at("space"), Type::Play) == "Reach Diamond");
    CHECK(howToGet(with(diamond), at("space"), Type::Play).empty());
    rank::Standing s{.points = diamond};
    for (uint64_t seed = 1; seed < 40; ++seed) rank::book(s, seed, false); // However many matches are lost
    CHECK(owned(with(s.points), at("space"), Type::Play));
}

TEST_CASE("Cues: what is owned", "[cues]") {
    const InEnglish english;
    const auto ownedSet = [](const career::Progress& p) {
        std::set<std::string> out;
        for (int i = 0; i < kStyles; ++i) {
            const bool first = owned({p}, i, Type::Play);
            for (int t = 1; t < kTypes; ++t) CHECK(owned({p}, i, static_cast<Type>(t)) == first); // A prize is all four
            if (first) out.emplace(styles()[static_cast<std::size_t>(i)].id);
        }
        return out;
    };
    std::set<std::string> want{"house"};
    CHECK(ownedSet({}) == want);
    const std::array<const char*, career::kStages> prizes{"harbour", "rosewood", "carbon", "crown"};
    for (int stage = 0; stage < career::kStages; ++stage) {
        const int boss = (stage + 1) * career::kRivalsPerStage - 1;
        CAPTURE(stage);
        CHECK(bossPrize(stage) == at(prizes[static_cast<std::size_t>(stage)]));
        CHECK(ownedSet(beatenUpTo(boss - 1)) == want);
        want.insert(prizes[static_cast<std::size_t>(stage)]);
        CHECK(ownedSet(beatenUpTo(boss)) == want);
    }
    CHECK(withStars(59).stars() == 59);
    CHECK_FALSE(owned({withStars(39)}, at("orchid"), Type::Play));
    CHECK(owned({withStars(40)}, at("orchid"), Type::Play));
    CHECK_FALSE(owned({withStars(59)}, at("dragon"), Type::Play)); // The hardest to get: three stars against every rival
    CHECK(owned({withStars(60)}, at("dragon"), Type::Play));
    CHECK_FALSE(owned({kFresh}, -1, Type::Play));
    CHECK_FALSE(owned({kFresh}, kStyles, Type::Play));

    CHECK(howToGet({kFresh}, at("house"), Type::Play).empty());
    CHECK(howToGet({kFresh}, at("harbour"), Type::Play) == "Beat The Landlord");
    CHECK(howToGet({kFresh}, at("crown"), Type::Play) == "Beat Grandmaster Yun");
    CHECK(howToGet({kFresh}, at("orchid"), Type::Play) == "Win 40 stars");
    CHECK(howToGet({kFresh}, at("dragon"), Type::Play) == "Win every star");
    CHECK(howToGet({kFresh}, at("jade"), Type::Play) == "200 Chalk");
    CHECK(howToGet({kFresh}, at("porcelain"), Type::Play) == "20 Golden Eights");
    CHECK(howToGet({beatenUpTo(4)}, at("harbour"), Type::Play).empty());
}

TEST_CASE("Cues: the player's four", "[cues]") {
    const int crown = at("crown"), harbour = at("harbour");
    const CueSet wish{crown, harbour, 0, crown};
    CHECK(usable({kFresh}, wish) == CueSet{});
    CHECK(usable({beatenUpTo(4)}, wish) == CueSet{0, harbour, 0, 0});
    CHECK(usable({beatenUpTo(career::kRivals - 1)}, wish) == wish);
    CHECK(usable({kFresh}, CueSet{-3, 99, 0, 0}) == CueSet{});
    // The choice itself is kept, for when the career is back
    app::AppSettings s;
    s.cues = wish;
    CHECK(app::parseSettings(app::serializeSettings(s)).cues == wish);
}

TEST_CASE("Cues: settings", "[cues][settings]") {
    app::AppSettings s;
    CHECK(s.cues == CueSet{});
    s.cues = {at("porcelain"), at("jade"), 0, at("orchid")};
    const std::string file = app::serializeSettings(s);
    CHECK(file.find("cue_play=porcelain\ncue_break=jade\ncue_jump=house\ncue_snooker=orchid\n") != std::string::npos);
    CHECK(app::parseSettings(file).cues == s.cues);

    const std::array<const char*, 5> old{"house", "harbour", "rosewood", "carbon", "crown"};
    for (int i = 0; i < 5; ++i) { // One number for one cue, until 2026-12
        const int now = at(old[static_cast<std::size_t>(i)]);
        CHECK(app::parseSettings("[looks]\ncue=" + std::to_string(i) + "\n").cues == CueSet{now, now, now, now});
    }
    for (const char* bad : {"cue=9", "cue=-1", "cue=x", "cue_play=zzz", "cue_jump=", "cue_jump=3"}) {
        CAPTURE(bad);
        std::vector<std::string> warnings;
        CHECK(app::parseSettings(std::string("[looks]\n") + bad + "\n", &warnings).cues == CueSet{});
        CHECK(warnings.size() == 1);
    }
    s.cues = {99, -1, 2, 0};
    CHECK(app::sanitized(s).cues == CueSet{0, 0, 2, 0});
}

namespace {

// Radius (m) of the cue as drawn until December 2026, at a distance from its tip. What stands behind the white is worked
// out for a cue of this size (core/cue_room.hpp), so no other may be larger anywhere.
double formerRadius(double x) {
    constexpr double sections[][4] = {
        {0.000, 0.011, 0.0063, 0.0064}, {0.011, 0.036, 0.0065, 0.0065}, {0.036, 0.740, 0.0065, 0.0104}, {0.740, 0.757, 0.0110, 0.0110},
        {0.757, 1.020, 0.0110, 0.0124}, {1.020, 1.027, 0.0126, 0.0126}, {1.027, 1.268, 0.0127, 0.0127}, {1.268, 1.275, 0.0128, 0.0128},
        {1.275, 1.380, 0.0128, 0.0138}, {1.380, 1.388, 0.0139, 0.0139}, {1.388, 1.455, 0.0139, 0.0145}, {1.455, 1.470, 0.0142, 0.0138}};
    for (const auto& s : sections)
        if (x <= s[1]) return s[2] + (s[3] - s[2]) * (x - s[0]) / (s[1] - s[0]);
    return 0.0;
}

// Share of the pixels that differ clearly.
double difference(const Picture& a, const Picture& b) {
    REQUIRE(a.rgba.size() == b.rgba.size());
    std::size_t n = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4)
        n += std::abs(a.rgba[i] - b.rgba[i]) + std::abs(a.rgba[i + 1] - b.rgba[i + 1]) + std::abs(a.rgba[i + 2] - b.rgba[i + 2]) > 30;
    return static_cast<double>(n) * 4.0 / static_cast<double>(a.rgba.size());
}

double metal(const Picture& p) {
    std::size_t n = 0;
    for (std::size_t i = 3; i < p.rgba.size(); i += 4) n += p.rgba[i] == kMetal;
    return static_cast<double>(n) * 4.0 / static_cast<double>(p.rgba.size());
}

} // namespace

TEST_CASE("Cues: none is drawn longer or wider than the one the game reckons with", "[cues]") {
    for (int t = 0; t < kTypes; ++t) {
        const Type type = static_cast<Type>(t);
        CAPTURE(t);
        CHECK(length(type) == (type == Type::Jump ? 1.04 : 1.47));
        double worst = -1.0;
        for (int mm = 0; mm <= 1500; ++mm) {
            const double x = mm * 0.001;
            worst = std::max(worst, radius(type, x) - formerRadius(x));
            CHECK((radius(type, x) > 0.0) == (x <= length(type) + 1e-12));
        }
        CHECK(worst <= 1e-9);
        double at = 0.0; // The parts follow each other without a gap
        for (const Part& p : parts(type)) {
            CHECK(p.from == at);
            CHECK(p.to > p.from);
            at = p.to;
        }
        CHECK(at == length(type));
    }
    CHECK(radius(Type::Snooker, 0.0) < radius(Type::Play, 0.0)); // The small tip
    CHECK(radius(Type::Play, 0.3) < radius(Type::Break, 0.3));   // The slim shaft
}

TEST_CASE("Cues: the picture goes round the right way", "[cues]") {
    CHECK(pictureRow(0.75) == 50.0 / 80.0);          // On top: the row the patterns are painted on
    CHECK(pictureRow(0.85) < pictureRow(0.75));      // Seen from the side with the tip on the left, what is painted above is above
    CHECK(pictureRow(0.0) - pictureRow(1.0) == 1.0); // Once round
}

TEST_CASE("Cues: the painted handles", "[cues]") {
    constexpr int w = 512;
    for (const Type type : {Type::Play, Type::Jump, Type::Snooker}) {
        std::vector<Picture> all;
        for (int i = 0; i < kStyles; ++i) {
            CAPTURE(styles()[static_cast<std::size_t>(i)].id, static_cast<int>(type));
            const Picture p = paintHandle(i, type, w);
            REQUIRE(p.w == w);
            REQUIRE(p.h == w / 8);
            REQUIRE(p.rgba.size() == static_cast<std::size_t>(p.w) * static_cast<std::size_t>(p.h) * 4);
            CHECK(paintHandle(i, type, w).rgba == p.rgba);
            // It closes round the cue: the last row goes on into the first as any row does into the next
            const auto step = [&](int a, int b) {
                double sum = 0.0;
                for (int x = 0; x < p.w * 4; ++x)
                    if (x % 4 != 3) sum += std::abs(p.rgba[static_cast<std::size_t>(a * p.w * 4 + x)] - p.rgba[static_cast<std::size_t>(b * p.w * 4 + x)]);
                return sum / (p.w * 3);
            };
            double most = 0.0;
            for (int y = 1; y < p.h; ++y) most = std::max(most, step(y - 1, y));
            CHECK(step(p.h - 1, 0) <= most + 2.0);
            std::size_t between = 0; // Finishes only mix at edges
            for (std::size_t k = 3; k < p.rgba.size(); k += 4) between += p.rgba[k] != kLacquer && p.rgba[k] != kWrap && p.rgba[k] != kGilt && p.rgba[k] != kMetal;
            CHECK(between * 4 < p.rgba.size() / 5);
            for (const Picture& other : all) CHECK(difference(p, other) > 0.10);
            all.push_back(p);
        }
    }
    CHECK(paintHandle(at("porcelain"), Type::Break, w).rgba == paintHandle(at("porcelain"), Type::Play, w).rgba);
    CHECK(metal(paintHandle(at("crown"), Type::Play, w)) > 0.20);
    CHECK(metal(paintHandle(at("carbon"), Type::Play, w)) == 0.0);
    const Picture ash = paintAsh(w);
    CHECK(ash.h == w / 8);
    CHECK(paintAsh(w).rgba == ash.rgba);
    CHECK(metal(ash) == 0.0);
    CHECK(paintHandle(-1, Type::Play, 64).rgba == paintHandle(0, Type::Play, 64).rgba); // Unknown: the house cue
}

TEST_CASE("Cues: some styles are painted up to the tip", "[cues]") {
    constexpr int w = 512;
    const auto share = [](const Picture& p, auto is) {
        std::size_t n = 0;
        for (std::size_t i = 0; i < p.rgba.size(); i += 4) n += is(p.rgba[i], p.rgba[i + 1], p.rgba[i + 2]);
        return static_cast<double>(n) * 4.0 / static_cast<double>(p.rgba.size());
    };
    const auto black = [](int r, int g, int b) { return std::max({r, g, b}) <= 0x60 && std::max({r, g, b}) - std::min({r, g, b}) <= 12; };
    const auto red = [](int r, int g, int b) { return r > 90 && g < r / 3 && b < r / 3; };
    const auto gold = [](int r, int g, int b) { return r > 140 && g > r / 2 && b < g; };
    for (int i = 0; i < kStyles; ++i) CHECK(ownFront(i) == (i == at("carbon") || i == at("dragon") || i == at("seams") || i == at("space")));
    CHECK_FALSE(ownFront(-1));
    CHECK_FALSE(ownFront(kStyles));
    for (const Type type : {Type::Play, Type::Break, Type::Jump, Type::Snooker}) {
        CAPTURE(static_cast<int>(type));
        const Picture carbon = paintFront(at("carbon"), type, w), dragon = paintFront(at("dragon"), type, w);
        for (const Picture* p : {&carbon, &dragon}) {
            CHECK(p->w == w);
            CHECK(p->h == w / 8);
        }
        CHECK(paintFront(at("dragon"), type, w).rgba == dragon.rgba);
        // Black all over, but not one flat black
        CHECK(share(carbon, black) == 1.0);
        CHECK(share(paintHandle(at("carbon"), type, w), black) == 1.0);
        CHECK(share(carbon, [](int r, int, int) { return r < 0x14; }) > 0.10);
        CHECK(share(carbon, [](int r, int, int) { return r > 0x24; }) > 0.10);
        // The dragon lies on both parts, gold on red
        for (const Picture& p : {dragon, paintHandle(at("dragon"), type, w)}) {
            CHECK(share(p, red) > 0.30);
            CHECK(share(p, gold) > 0.15);
        }
    }
}

TEST_CASE("Cues: the small pictures", "[cues]") {
    const std::clock_t start = std::clock(); // The work, not the time: other programs may be busy
    int painted = 0;
    for (int i = 0; i < kStyles; ++i)
        for (const Type type : {Type::Play, Type::Snooker}) {
            const Picture p = sideView(i, type, 256);
            ++painted;
            CHECK(p.w == 256);
            CHECK(p.h == 32);
            CHECK(p.rgba[3] == 0);                                                                      // A clear corner
            CHECK(p.rgba[static_cast<std::size_t>((p.h / 2 * p.w + p.w / 2) * 4 + 3)] == 255);          // A solid middle
        }
    CHECK(static_cast<double>(std::clock() - start) / CLOCKS_PER_SEC < painted / 30.0); // Thirty in a second, about 9 ms each here
}

TEST_CASE("Cues: which one is picked up", "[cues]") {
    const auto pool = [](bool breakShot, double raised) { return inHand({false, breakShot, false, raised, 25.0}); };
    CHECK(pool(true, 0.0) == Type::Break);
    CHECK(pool(true, 40.0) == Type::Break); // Whatever the raise
    CHECK(pool(false, 0.0) == Type::Play);
    CHECK(pool(false, 24.9) == Type::Play);
    CHECK(pool(false, 25.0) == Type::Jump);
    CHECK(pool(false, 60.0) == Type::Jump);
    CHECK(inHand({false, true, true, 0.0, 25.0}) == Type::Play); // The lag comes before the break
    CHECK(inHand({false, false, false, 28.0, 30.0}) == Type::Play);
    for (const bool breakShot : {false, true})
        for (const double raised : {0.0, 40.0}) CHECK(inHand({true, breakShot, false, raised, 25.0}) == Type::Snooker);
}

TEST_CASE("Cues: what the others play with", "[cues]") {
    std::set<int> seen;
    for (int i = 0; i < career::kRivals; ++i) {
        CAPTURE(i);
        const int style = rivalStyle(i);
        CHECK((style >= 0 && style < kStyles));
        CHECK(style != at("dragon")); // Only the player can have it
        if (career::isBoss(i)) CHECK(style == bossPrize(career::stageOf(i)));
        else CHECK(styles()[static_cast<std::size_t>(style)].need.how != How::Boss); // Theirs are for the bosses
        if (i > 0) CHECK(style != rivalStyle(i - 1));
        seen.insert(style);
    }
    CHECK(seen.size() >= 12);
    CHECK(rivalStyle(-1) == 0);
    CHECK(rivalStyle(career::kRivals) == 0);
    CHECK(computerStyle(AIDifficulty::Easy) == at("house"));
    CHECK(computerStyle(AIDifficulty::Medium) == at("bluestain"));
    CHECK(computerStyle(AIDifficulty::Pro) == at("honey"));
}

TEST_CASE("Cues: a cue by its words", "[cues][cli]") {
    CHECK(parseChoice("jade") == Choice{at("jade"), Type::Play});
    CHECK(parseChoice("jade:jump") == Choice{at("jade"), Type::Jump});
    CHECK(parseChoice("house:snooker") == Choice{0, Type::Snooker});
    for (const char* bad : {"", "nope", "jade:", "jade:cue", ":jump"}) CHECK_FALSE(parseChoice(bad).has_value());
}

TEST_CASE("Cues: numbers from the line that are no style", "[cues][online]") {
    CHECK(known({99, -1, 0, 3}) == CueSet{0, 0, 0, 3});
    CHECK(known({kStyles - 1, kStyles, 1, 2}) == CueSet{kStyles - 1, 0, 1, 2});
}

TEST_CASE("Cues: the table one is tried on", "[cues]") {
    ui::StartChoice last{};
    last.play = PlayMode::VsAI;
    for (const GameRulesetType mode : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::Snooker})
        for (int t = 0; t < kTypes; ++t) {
            CAPTURE(static_cast<int>(mode), t);
            last.mode = mode;
            const Type type = static_cast<Type>(t);
            const ui::StartChoice c = trialChoice(type, last);
            const bool snooker = type == Type::Snooker;
            CHECK(c.play == PlayMode::FreePractice);
            CHECK(c.mode == (snooker ? GameRulesetType::Snooker : mode == GameRulesetType::Snooker ? GameRulesetType::Heyball : mode));

            for (const uint64_t seed : {1u, 42u, 77u}) {
                const moments::Position p = trialTable(type, ui::matchConfig(c, seed));
                CHECK(p.table.playMode == PlayMode::FreePractice);
                CHECK(p.at.rules.isBreakShot == (type == Type::Break));
                if (type == Type::Break) continue;
                CHECK(p.at.rules.phase == TurnPhase::Aiming);
                CHECK(pool::isOnTable(p.at.table.cueBall()));
                MatchController full;
                full.startMatch(p.table);
                int moved = 0, left = 0;
                for (std::size_t i = 1; i < p.at.table.balls.size(); ++i) {
                    if (!pool::isOnTable(p.at.table.balls[i])) continue;
                    ++left;
                    if ((p.at.table.balls[i].pos - full.table().balls[i].pos).length() > 0.05) ++moved;
                }
                CHECK(moved >= 6);
                CHECK(left >= 6);
                CHECK(full.setUpPractice(p.at));
            }
        }
}

TEST_CASE("Cues: every style glows in a colour of its own", "[cues]") {
    for (int i = 0; i < kStyles; ++i) {
        CAPTURE(i);
        const Rgb c = glowColour(i);
        CHECK(std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}) > 30);
    }
    const Rgb porcelain = glowColour(styleIndex("porcelain")), jade = glowColour(styleIndex("jade"));
    CHECK((porcelain.b > porcelain.r && porcelain.b > porcelain.g));
    CHECK((jade.g > jade.r && jade.g > jade.b));
}

TEST_CASE("The cue's shadow is cast from where the cue is drawn", "[cues][light]") {
    using namespace snooker::renderer;
    const Vec3 ball{0.1, 0.0285, 0.5};
    const double R = 0.0285;
    for (const Type type : {Type::Play, Type::Break, Type::Jump, Type::Snooker})
        for (const double yaw : {0.0, 0.7, -2.4, 3.1})
            for (const double elev : {2.0, 35.0, 70.0}) {
                CuePose pose;
                pose.aimYaw = yaw, pose.elevationDeg = elev, pose.pullBack = 0.12;
                pose.tipOffsetX = 0.3, pose.tipOffsetY = -0.4;
                pose.choice.type = type;
                const CueLine line = cueLine(ball, R, pose);
                CHECK(std::abs(line.forward.length() - 1.0) < 1e-9);
                CHECK(std::abs(line.forward.dot(line.right)) < 1e-9);
                // On the way forward the tip meets the ball, after the pull and the 6 mm in front of it
                CHECK(std::abs((line.tip + line.forward * 0.126 - ball).length() - R) < 1e-9);
                const CueShade shade = cueShade(ball, R, pose, 2);
                CHECK((shade.tip - line.tip).length() < 1e-9);
                CHECK(std::abs((shade.butt - shade.tip).length() - length(type)) < 1e-9);
                CHECK(shade.butt.y > shade.tip.y);
                CHECK(shade.tipRadius == radius(type, 0.0));
                CHECK(shade.buttRadius > shade.tipRadius);
            }
    CHECK(cueShade(ball, R, {}, 0).tipRadius == 0.0); // Low has no shadow of the cue, Medium has
    CHECK(cueShade(ball, R, {}, 1).tipRadius > 0.0);
}
