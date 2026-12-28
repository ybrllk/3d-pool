// The English and Chinese wording of everything the player reads.
#include "app/career/looks.hpp"
#include "app/career/rivals.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/settings_io.hpp"
#include "app/text/match_text.hpp"
#include "app/text/names.hpp"
#include "app/text/strings.hpp"
#include "app/ui/career_model.hpp"
#include "app/ui/fonts_charset.hpp"
#include "app/ui/hud_layout.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <set>
#include <string>
#include <vector>

using namespace snooker;
using text::Language;

namespace {

struct InLanguage {
    explicit InLanguage(Language l) : before(text::language()) { text::setLanguage(l); }
    ~InLanguage() { text::setLanguage(before); }
    Language before;
};

std::vector<char32_t> codePoints(std::string_view s) {
    std::vector<char32_t> out;
    for (std::size_t i = 0; i < s.size();) {
        const auto b = static_cast<unsigned char>(s[i]);
        const int n = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
        char32_t c = n == 1 ? b : b & (0x7Fu >> n);
        for (int k = 1; k < n; ++k) c = (c << 6) | (static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]) & 0x3Fu);
        out.push_back(c);
        i += static_cast<std::size_t>(n);
    }
    return out;
}

bool hasHan(std::string_view s) {
    const auto c = codePoints(s);
    return std::any_of(c.begin(), c.end(), [](char32_t x) { return x >= 0x4E00 && x < 0xA000; });
}

// Two Latin letters in a row are an English word that was left behind ("D区" is not).
bool hasEnglishWord(std::string_view s) {
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    for (std::size_t i = 1; i < s.size(); ++i)
        if (letter(s[i - 1]) && letter(s[i])) return true;
    return false;
}

std::multiset<std::string> placeholders(std::string_view s) {
    std::multiset<std::string> out;
    for (std::size_t i = 0; i + 2 < s.size(); ++i)
        if (s[i] == '{' && s[i + 2] == '}') out.insert(std::string(s.substr(i, 3)));
    return out;
}

std::vector<FoulCause> everyFoul() {
    std::vector<FoulCause> out;
    for (int c = 1; c <= static_cast<int>(FoulCode::SnookerClockExpired); ++c) {
        const auto code = static_cast<FoulCode>(c);
        int arg = 0;
        if (code == FoulCode::WrongGroupFirst) arg = static_cast<int>(BallGroup::Solid);
        if (code == FoulCode::WrongBallFirst || code == FoulCode::BreakRailsShort) arg = 3;
        if (code == FoulCode::WrongColourFirst || code == FoulCode::WrongColourPotted || code == FoulCode::JumpedBall)
            arg = static_cast<int>(BallColor::Pink);
        out.push_back({code, arg});
    }
    return out;
}

std::vector<BallOn> everyBallOn() {
    std::vector<BallOn> out;
    for (int k = 1; k < static_cast<int>(BallOnKind::Colour); ++k) out.push_back({static_cast<BallOnKind>(k), 3});
    for (int c = static_cast<int>(BallColor::Red); c <= static_cast<int>(BallColor::Black); ++c) out.push_back({BallOnKind::Colour, c});
    return out;
}

// Every kind of line, in every variation the rules use.
std::vector<Notice> everyNotice() {
    std::vector<Notice> out;
    const FoulCause foul{FoulCode::CueBallPotted}, snookerFoul{FoulCode::WrongColourFirst, static_cast<int>(BallColor::Blue)};
    for (int i = 1; i <= static_cast<int>(NoticeId::Last); ++i) {
        Notice n{};
        n.id = static_cast<NoticeId>(i);
        n.player = 1;
        n.foul = i >= static_cast<int>(NoticeId::PlaceToBreakOff) ? snookerFoul : foul;
        if (n.id == NoticeId::EightOnBreak) out.push_back(n), out.back().foul = {};
        n.a = 2;
        n.b = 1;
        n.on = {BallOnKind::Colour, static_cast<int>(BallColor::Red)};
        if (n.id == NoticeId::ToShoot || n.id == NoticeId::Continues) n.on = {BallOnKind::Lowest, 4};
        out.push_back(n);
        if (n.id == NoticeId::EightLoses)
            for (const int how : {0, 1, 2, 3}) out.push_back(n), out.back().a = how;
        if (n.id == NoticeId::RackWon)
            for (const int r : {1, 2, 3, 4, 5}) out.push_back(n), out.back().a = r;
        if (n.id == NoticeId::Continues)
            for (const BallOnKind k : {BallOnKind::OpenTable, BallOnKind::Solids, BallOnKind::Stripes}) out.push_back(n), out.back().on = {k};
        if (n.id == NoticeId::ToShoot) out.push_back(n), out.back().on = {};
        if (n.id == NoticeId::BreakContinues) out.push_back(n), out.back().on = {BallOnKind::AnyColour};
        if (n.id == NoticeId::BallInHand) {
            out.push_back(n), out.back().kitchen = true;
            out.push_back(n), out.back().warned = 0;
            out.push_back(n), out.back().foul = {};
        }
        if (n.id == NoticeId::FoulPoints) out.push_back(n), out.back().secondMiss = true, out.back().freeBall = true;
    }
    return out;
}

const std::array<std::string, 2> kGeneric{"Player 1", "Player 2"};
const std::array<std::string, 2> kVsAi{"You", "The Locksmith"};

} // namespace

TEST_CASE("Text table: every label has Chinese, with the same values in it", "[text]") {
    std::set<std::string_view> keys;
    for (const auto& e : text::kStrings) {
        CAPTURE(e.english, e.chinese);
        CHECK(keys.insert(e.english).second);
        CHECK((hasHan(e.chinese) || e.english == "{0} of {1}")); // 3/60
        CHECK_FALSE(hasHan(e.english));
        // Chinese also says how many frames win it, and names the player
        if (e.english == "Best of {0}" || e.english == "Your turn - {1} on") continue;
        CHECK(placeholders(e.english) == placeholders(e.chinese));
    }
}

TEST_CASE("Text table: the fonts hold every character used", "[text]") {
    const auto drawn = [](char32_t c, bool chinese) {
        if (c < 0x100) return c >= 0x20; // The Latin fonts
        if (!chinese) return false;
        for (const unsigned short* r = ui::fonts::kHanRanges; r[0] != 0; r += 2)
            if (c >= r[0] && c <= r[1]) return true;
        return false;
    };
    for (const auto& e : text::kStrings) {
        CAPTURE(e.english, e.chinese);
        for (const char32_t c : codePoints(e.english)) CHECK(drawn(c, false));
        for (const char32_t c : codePoints(e.chinese)) CHECK(drawn(c, true));
    }
    for (const char* s : text::kRackHanzi)
        for (const char32_t c : codePoints(s)) CHECK(drawn(c, true));
    for (const char32_t c : codePoints(text::kChineseName)) CHECK(drawn(c, true));
}

TEST_CASE("Text: values go where the sentence wants them", "[text]") {
    CHECK(text::trf("{0} points to {1}", {"3", "Player 2"}) == "3 points to Player 2");
    CHECK(text::trf("Details: {0}", {"{0} {1}"}) == "Details: {0} {1}"); // A value is not filled in again
    CHECK(std::string(text::tr("goal|Win")) == "Win");                   // The part before the bar is not shown
    CHECK(text::sentence("Stop") == "Stop.");
    const InLanguage zh(Language::Chinese);
    CHECK(text::trf("{0} points to {1}", {"3", "玩家二"}) == "玩家二得3分");
    CHECK(std::string(text::tr("goal|Win")) != text::tr("rack|Win"));
    CHECK(text::sentence("犯规") == "犯规。");
}

TEST_CASE("Match text: every foul, ball on and notice is worded in both languages", "[text]") {
    for (const Language l : {Language::English, Language::Chinese}) {
        const InLanguage in(l);
        const bool zh = l == Language::Chinese;
        const auto names = text::playerNames(PlayMode::Local2Player, AIDifficulty::Easy);
        std::set<std::string> seen;
        const auto check = [&](const std::string& s) {
            CAPTURE(s);
            CHECK_FALSE(s.empty());
            CHECK(hasHan(s) == zh);
            if (zh) CHECK_FALSE(hasEnglishWord(s));
            CHECK(s.find('{') == std::string::npos);
            seen.insert(s);
        };
        for (const FoulCause& f : everyFoul()) check(text::foulText(f));
        for (const BallOn& b : everyBallOn()) check(text::ballOnText(b));
        for (const Notice& n : everyNotice())
            for (const bool placing : {true, false}) check(text::noticeText(n, placing, 1, names));
        CHECK(seen.size() > 70);
        CHECK(text::foulText({}).empty());
        CHECK(text::ballOnText({}).empty());
        CHECK(text::noticeText({}, false, 0, names).empty());
    }
}

TEST_CASE("Match text: placement hints go once the cue ball is down, and names are used", "[text][ui]") {
    using text::noticeText;
    const Notice brk{.id = NoticeId::ToBreak, .player = 0};
    CHECK(noticeText(brk, true, 0, kGeneric) == "Player 1 to break - place the cue ball behind the head string");
    CHECK(noticeText(brk, false, 0, kGeneric) == "Player 1 to break");
    CHECK(noticeText(brk, false, 0, kVsAi) == "You to break");
    CHECK(noticeText(brk, false, 0, {"", ""}) == "Player 1 to break");
    const Notice hand{.id = NoticeId::BallInHand, .player = 1, .foul = {FoulCode::NoRail}, .kitchen = true};
    CHECK(noticeText(hand, true, 1, kGeneric) == "No rail after contact - Player 2 has ball in hand behind the head string");
    CHECK(noticeText(hand, false, 1, kVsAi) == "No rail after contact - The Locksmith to shoot");
    CHECK(noticeText({.id = NoticeId::PlaceToBreakOff}, false, 1, kGeneric) == "Player 2 to break off");
    CHECK(noticeText({.id = NoticeId::ColoursDrill}, false, 0, kGeneric) == "Colours Clearance Drill - Yellow on");
    CHECK(noticeText({.id = NoticeId::SoloPractice}, false, 0, kGeneric) == "Solo Practice");
    CHECK(noticeText({.id = NoticeId::RespottedBlack}, false, 0, kGeneric) == "SCORES TIED - Re-Spotted Black!");
    CHECK(noticeText({.id = NoticeId::PlaceInD, .player = 1}, false, 1, kGeneric) == "Player 2 to play");
    const Notice turn{.id = NoticeId::TurnWithOn, .player = 0, .on = {BallOnKind::Colour, static_cast<int>(BallColor::Red)}};
    CHECK(noticeText(turn, false, 0, kVsAi) == "Your turn - Red on");
    CHECK(noticeText(turn, false, 0, kGeneric) == "Player 1's turn - Red on");
    Notice points{.id = NoticeId::FoulPoints, .player = 1, .foul = {FoulCode::CueBallPotted}, .a = 4};
    CHECK(noticeText(points, false, 1, kVsAi).ends_with(" (+4 pts to The Locksmith)"));
    points.player = 0;
    CHECK(noticeText(points, false, 0, kVsAi).ends_with(" (+4 pts to you)"));
    // A verb that goes with "You"
    CHECK(noticeText({.id = NoticeId::EightWins, .player = 0}, false, 0, kVsAi) == "8-ball potted - You win the rack!");
    CHECK(noticeText({.id = NoticeId::EightWins, .player = 1}, false, 0, kVsAi) == "8-ball potted - The Locksmith wins the rack!");
    CHECK(noticeText({.id = NoticeId::BallInHand, .player = 0}, true, 0, kVsAi) == "You have ball in hand");
}

TEST_CASE("Changing the language rewords a match that is already on", "[text]") {
    const Notice n{.id = NoticeId::ToShoot, .player = 1, .on = {BallOnKind::Lowest, 3}};
    const auto line = [&] {
        const char* rival = text::tr(career::rivals()[17].name);
        return text::noticeText(n, false, 1, text::playerNames(PlayMode::VsAI, AIDifficulty::Easy, rival));
    };
    CHECK(line() == "The Locksmith to shoot - Lowest: 3");
    {
        const InLanguage zh(Language::Chinese);
        CHECK(line() == "轮到锁匠击球，打3号球");
        CHECK(ui::matchHeader(GameRulesetType::NineBall, PlayMode::VsAI, 5, n.on) == "九球  ·  5局3胜  ·  打3号球");
    }
    CHECK(line() == "The Locksmith to shoot - Lowest: 3");
}

TEST_CASE("Chinese reaches the menus, the career and the result panels", "[text][ui]") {
    const InLanguage zh(Language::Chinese);
    std::vector<std::string> all;
    for (const GameRulesetType mode : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::Snooker, GameRulesetType::ChineseNineBall, GameRulesetType::AmericanEightBall}) {
        all.push_back(text::modeName(mode));
        all.push_back(ui::modeBlurb(mode));
    }
    CHECK(all.front().find(' ') == std::string::npos); // The home screen splits English names on it
    for (const GameRulesetType mode : ui::kHomeModes)
        for (const PlayMode play : {PlayMode::Local2Player, PlayMode::VsAI, PlayMode::FreePractice}) {
            ui::StartChoice c{};
            c.mode = mode;
            c.play = play;
            for (const int tile : ui::homeTiles(c)) {
                all.push_back(ui::homeOption(c, tile).label);
                all.push_back(ui::homeOption(c, tile).value);
            }
        }
    for (const auto& r : career::rivals()) {
        all.push_back(text::tr(r.name));
        all.push_back(text::tr(r.intro));
        all.push_back(career::styleName(r.style));
    }
    for (int s = 0; s < career::kStages; ++s) all.push_back(career::stageName(s));
    for (std::size_t i = 0; i < career::kLooks; ++i) all.push_back(text::tr(career::cloths()[i].name));
    for (int i = 0; i < cues::kStyles; ++i) {
        const cues::Style& s = cues::styles()[static_cast<std::size_t>(i)];
        all.push_back(text::tr(s.name));
        if (s.family != cues::Family::None) all.push_back(cues::familyName(s.family));
        if (s.need.how != items::How::Free) all.push_back(cues::howToGet({career::Progress{}}, i, cues::Type::Play));
    }
    for (int t = 0; t < cues::kTypes; ++t) all.push_back(cues::typeName(static_cast<cues::Type>(t)));
    for (const RackResult r : {RackResult::BigGold, RackResult::SmallGold, RackResult::Win, RackResult::ThreeFouls, RackResult::Conceded})
        all.push_back(ui::rackResultText(r).name);
    for (const BreakChoice c : {BreakChoice::Play, BreakChoice::MakeBreakerPlay, BreakChoice::Rebreak, BreakChoice::MakeBreakerRebreak})
        all.push_back(ui::breakChoiceLabel(c, "玩家一"));
    for (const int n : {0, 2}) all.push_back(ui::weakBreakReason(n));
    all.push_back(ui::foulPointsText(1, "玩家一"));
    all.push_back(ui::snookerLine(12, 135));
    all.push_back(ui::foulCountTag(2));
    for (const auto what : {ui::WonWhat::Rack, ui::WonWhat::Frame, ui::WonWhat::Match}) all.push_back(ui::winnerText("你", what));
    for (const std::string& s : all) {
        CAPTURE(s);
        CHECK(hasHan(s));
        CHECK_FALSE(hasEnglishWord(s));
    }
}

TEST_CASE("English results agree with 'You'", "[text][ui]") {
    CHECK(ui::winnerText("You", ui::WonWhat::Rack) == "You win the rack");
    CHECK(text::trf("{0}, your choice:", {"You"}) == "Your choice:");
    CHECK(text::trf("{0}, your choice:", {"Player 2"}) == "Player 2, your choice:");
    CHECK(ui::winnerText("Player 2", ui::WonWhat::Match) == "Player 2 wins the match");
    CHECK(ui::winnerText("Player 2", ui::WonWhat::Match, true) == "Player 2 wins the match on a foul point");
    CHECK(ui::breakChoiceLabel(BreakChoice::MakeBreakerPlay, "You") == "You play on");
    CHECK(ui::breakChoiceLabel(BreakChoice::MakeBreakerRebreak, "Player 1") == "Player 1 breaks again");
}

TEST_CASE("Language: the system's until the player picks one, and a damaged choice counts as none", "[text][settings]") {
    CHECK(text::languageOfLocale("zh_CN.UTF-8") == Language::Chinese);
    CHECK(text::languageOfLocale("zh-Hant-TW") == Language::Chinese);
    CHECK(text::languageOfLocale("zh") == Language::Chinese);
    CHECK(text::languageOfLocale("en_US.UTF-8") == Language::English);
    CHECK(text::languageOfLocale("zha_CN") == Language::English); // Zhuang
    CHECK(text::languageOfLocale("C") == Language::English);
    CHECK(text::languageOfLocale("") == Language::English);

    using text::LanguageChoice;
    CHECK(text::resolve(LanguageChoice::Chinese) == Language::Chinese);
    CHECK(text::resolve(LanguageChoice::English) == Language::English);
    CHECK(text::resolve(LanguageChoice::System) == text::systemLanguage());

    CHECK(app::AppSettings{}.language == LanguageChoice::System);
    CHECK(app::parseSettings("[graphics]\nquality=Low\n").language == LanguageChoice::System); // Saved before there was a choice
    for (const LanguageChoice c : {LanguageChoice::System, LanguageChoice::English, LanguageChoice::Chinese}) {
        app::AppSettings s{};
        s.language = c;
        CHECK(app::parseSettings(app::serializeSettings(s)).language == c);
    }
    std::vector<std::string> warnings;
    CHECK(app::parseSettings("[ui]\nlanguage=klingon\n", &warnings).language == LanguageChoice::System);
    CHECK(warnings.size() == 1);
}
