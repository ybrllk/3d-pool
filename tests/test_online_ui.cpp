// The online screens without a window: layouts, typing, words, settings and keys.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/input/esc_router.hpp"
#include "app/launch_options.hpp"
#include "app/settings_io.hpp"
#include "app/ui/online_model.hpp"
#include "net/room_line.hpp"

#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace snooker;
using Catch::Approx;
using net::FriendMatch;
using net::Line;

namespace {
struct Size { float w, h; };
const std::vector<Size> kSizes{{1024, 768}, {1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1080}, {3840, 2160}};
bool inside(const ui::UiRect& r, const ui::UiRect& in) { return r.x >= in.x && r.y >= in.y && r.right() <= in.right() + 0.01f && r.bottom() <= in.bottom() + 0.01f; }
} // namespace

TEST_CASE("Play a friend: everything fits at common sizes", "[online][ui]") {
    for (const Size z : kSizes) {
        CAPTURE(z.w, z.h);
        const float s = ui::uiScale(z.w, z.h);
        const ui::OnlineLayout l = ui::onlineLayout(z.w, z.h, s);
        CHECK(l.steam.right() == Approx(l.codes.x));
        CHECK(l.codes.right() == Approx(z.w));
        CHECK(l.bar.bottom() == Approx(z.h));
        CHECK(inside(l.card, l.steam));
        CHECK(inside(l.make, l.codes));
        for (std::size_t i = 0; i < l.boxes.size(); ++i) {
            CHECK(inside(l.boxes[i], l.codes));
            CHECK(l.boxes[i].w >= 55.0f * s);
            CHECK(l.boxes[i].right() < (i + 1 < l.boxes.size() ? l.boxes[i + 1].x : l.join.x));
        }
        CHECK(inside(l.join, l.codes));
        CHECK(l.boxes[0].y > l.make.bottom() + 40.0f * s);        // "Got a code?" between them
        CHECK(l.bar.y - l.boxes[0].bottom() >= 100.0f * s);       // What went wrong below
        REQUIRE(l.tiles.size() == static_cast<std::size_t>(ui::kOnlineTiles));
        for (const auto& t : l.tiles) CHECK((inside(t, l.bar) && t.w >= 200.0f * s));
    }
}

TEST_CASE("The room: code, players and Ready fit at common sizes", "[online][ui]") {
    for (const Size z : kSizes) {
        CAPTURE(z.w, z.h);
        const float s = ui::uiScale(z.w, z.h);
        const ui::RoomLayout l = ui::roomLayout(z.w, z.h, s);
        CHECK(l.code[0].x > 0.0f);
        CHECK(z.w - l.code[5].right() > 250.0f * s); // For the line about the network
        CHECK(l.copy.y > l.code[0].bottom());
        CHECK(l.ball >= 50.0f * s);
        CHECK(l.ballY - l.ball > l.copy.bottom());
        CHECK(l.nameY > l.ballY + l.ball);
        CHECK(l.stateY + 22.0f * s <= l.bar.y);
        CHECK(l.ballX[0] - l.ball > 0.0f);
        CHECK(l.ballX[1] + l.ball < z.w);
        CHECK(inside(l.ready, l.bar));
    }
}

TEST_CASE("The settings of a room", "[online][ui]") {
    ui::StartChoice c{};
    c.shotClock = true;
    c.play = PlayMode::VsAI; // Whatever the home screen was left at
    std::set<std::string> games;
    for (int i = 0; i < 5; ++i) {
        CHECK(ui::onlineOption(c, "", 0).index == i);
        games.insert(ui::onlineOption(c, "", 0).value);
        for (int t = 1; t < ui::kNameTile; ++t) CHECK(ui::onlineOption(c, "", t).enabled == (t != 3 || c.mode != GameRulesetType::Snooker)); // No clock there
        ui::stepOnlineOption(c, 0, 1);
    }
    CHECK(games == std::set<std::string>{"Chinese 8-Ball", "American 8-Ball", "9-Ball", "Chinese 9-Ball", "Snooker"});
    CHECK(ui::onlineOption(c, "", 0).index == 0);
    CHECK(c.play == PlayMode::Local2Player);
    CHECK(ui::onlineOption(c, "", ui::kNameTile).value == "Player");
    CHECK(ui::onlineOption(c, "Kai", ui::kNameTile).value == "Kai");
    CHECK(ui::roomSettings(ui::matchConfig(c, 1)) == "Best of 3  \u00b7  Standard pockets  \u00b7  45 s a shot");
    ui::stepOnlineOption(c, 3, 1);
    CHECK(ui::roomSettings(ui::matchConfig(c, 1)) == "Best of 3  \u00b7  Standard pockets");
    ui::stepOnlineOption(c, 0, -1);
    CHECK(ui::matchConfig(c, 1).ruleset == GameRulesetType::Snooker);
    CHECK(ui::roomSettings(ui::matchConfig(c, 1)).find("table") == std::string::npos); // Every game has its one table
    CHECK(ui::matchConfig(c, 1).tableSize == TableSizeOption::WPBSA_12ft);
    ui::stepOnlineOption(c, 0, -1);
    CHECK(ui::matchConfig(c, 1).ruleset == GameRulesetType::ChineseNineBall);
    CHECK(ui::roomSettings(ui::matchConfig(c, 1)).find("First to 30") == 0);
}

TEST_CASE("Every place on the online screen can be reached without a mouse", "[online][ui][pad]") {
    int f = ui::stepOnlineFocus(ui::kFocusNone, 1);
    CHECK(f == ui::kOnMake);
    std::set<int> seen{f};
    for (int i = 0; i < 12; ++i) seen.insert(f = ui::stepOnlineFocus(f, 1));
    CHECK(seen.size() == static_cast<std::size_t>(ui::kOnTiles + ui::kOnlineTiles));
    for (int i = 0; i < 12; ++i) f = ui::stepOnlineFocus(f, -1);
    CHECK(f == ui::kOnMake);
}

TEST_CASE("Typing a room code", "[online][ui]") {
    std::string code;
    for (const char c : std::string("k-4 2o0q!i1xz9")) ui::typeCode(code, static_cast<unsigned char>(c)); // O, 0, I and 1 are in no code
    CHECK(code == "K42QXZ");
    CHECK(net::tidyCode(code) == code);
    ui::typeCode(code, 'A');
    CHECK(code.size() == net::kCodeLength);
    ui::eraseLast(code);
    CHECK(code == "K42QX");
    ui::typeCode(code, 0x5C0F);
    ui::typeCode(code, 0);
    CHECK(code == "K42QX");

    // With a controller
    std::string wheel;
    ui::turnLetter(wheel, 1, ui::codeLetters());
    CHECK(wheel == "A");
    ui::turnLetter(wheel, -1, ui::codeLetters());
    CHECK(wheel == "9");
    ui::turnLetter(wheel, 1, ui::codeLetters());
    ui::turnLetter(wheel, 1, ui::codeLetters());
    CHECK(wheel == "B");
    for (int i = 0; i < 9; ++i) ui::addLetter(wheel, net::kCodeLength, ui::codeLetters());
    CHECK(wheel == "BAAAAA");
}

TEST_CASE("Typing a name", "[online][ui]") {
    std::string n;
    ui::typeName(n, ' ');
    CHECK(n.empty());
    for (const unsigned c : {0x5C0Fu, 0x660Eu, unsigned(' '), unsigned(' '), unsigned('B'), 0xF6u, 0x07u, 0x1F600u}) ui::typeName(n, c);
    CHECK(n == "\u5c0f\u660e B\u00f6");
    CHECK(net::cleanName(n) == n);
    CHECK(ui::characters(n) == 5);
    ui::eraseLast(n);
    CHECK(ui::characters(n) == 4);
    for (int i = 0; i < 30; ++i) ui::typeName(n, 'x');
    CHECK(ui::characters(n) == net::kNameLength);
    ui::turnLetter(n, 1, ui::nameLetters());
    CHECK(n.back() == 'y');
    std::string han = "\u5c0f";
    ui::turnLetter(han, 1, ui::nameLetters()); // Not on the wheel: starts it
    CHECK(han == "A");
    ui::addLetter(han, 12, ui::nameLetters());
    CHECK(han == "Aa");
    std::string none;
    ui::eraseLast(none);
    CHECK(none.empty());
}

TEST_CASE("Every way a room or a match can end says why", "[online][ui]") {
    using End = FriendMatch::End;
    for (const End e : {End::FriendLeft, End::FriendGone, End::OtherVersion, End::OutOfStep}) CHECK_FALSE(ui::endText(e, Line::Trouble::None, "Kai", true).empty());
    CHECK(ui::endText(End::FriendLeft, Line::Trouble::None, "Kai", true) == "Kai has left.");
    CHECK(ui::endText(End::FriendLeft, Line::Trouble::None, "", true) == "Your friend has left.");
    for (const auto t : {Line::Trouble::NoServer, Line::Trouble::NoRoom, Line::Trouble::RoomFull, Line::Trouble::Refused, Line::Trouble::RoomClosed})
        CHECK_FALSE(ui::endText(End::LineTrouble, t, "", true).empty());
    CHECK(ui::endText(End::LineTrouble, Line::Trouble::NoRoom, "", false).find("Wi-Fi") != std::string::npos);
    CHECK(ui::endText(End::LineTrouble, Line::Trouble::NoRoom, "", true).find("Wi-Fi") == std::string::npos);
    CHECK(ui::endText(End::YouLeft, Line::Trouble::None, "Kai", true).empty());
}

TEST_CASE("Words and signs at the table", "[online][ui]") {
    CHECK(ui::clockText(83.2) == "1:24");
    CHECK(ui::clockText(120.0) == "2:00");
    CHECK(ui::clockText(-3.0) == "0:00");
    CHECK(ui::connectionBars(-1) == 0);
    CHECK(ui::connectionBars(20) == 4);
    CHECK(ui::connectionBars(2000) == 1);
    CHECK(ui::friendLine(TurnPhase::Aiming, "Kai") == "Kai is lining up");
    CHECK(ui::friendLine(TurnPhase::PlaceCueInD, "Kai") == "Kai is placing the cue ball");
    CHECK(ui::friendLine(TurnPhase::BreakDecision, "Kai") == "Kai is choosing");
    CHECK(ui::friendLine(TurnPhase::Simulating, "Kai").empty());

    // The same over a screen that hides the table
    ShotClockState clock{};
    CHECK(ui::matchLine(true, TurnPhase::Aiming, "Kai", clock) == "Your turn");
    CHECK(ui::matchLine(false, TurnPhase::Aiming, "Kai", clock) == "Kai is lining up");
    CHECK(ui::matchLine(false, TurnPhase::Simulating, "Kai", clock) == "The match goes on while this is open.");
    CHECK(ui::matchLine(true, TurnPhase::MatchOver, "Kai", clock) == "Match over");
    clock.enabled = true, clock.remainingSeconds = 22.4;
    CHECK(ui::matchLine(true, TurnPhase::Aiming, "Kai", clock) == "Your turn  \u00b7  23 s");
    CHECK(ui::matchLine(false, TurnPhase::Aiming, "Kai", clock) == "Kai is lining up  \u00b7  23 s");
    CHECK(ui::matchLine(false, TurnPhase::Simulating, "Kai", clock) == "The match goes on while this is open."); // It stands still then
    ui::FriendWait w{"Kai", false, false, false};
    CHECK(ui::waitText(w, true).empty());
    w.friendAsked = true;
    CHECK(ui::waitText(w, true) == "Kai wants a rematch");
    CHECK(ui::waitText(w, false) == "Kai is ready");
    w.asked = true;
    CHECK(ui::waitText(w, true) == "Waiting for Kai");
    w.gone = true;
    CHECK(ui::waitText(w, true) == "Kai has left.");
}

TEST_CASE("Online settings are kept, and nonsense in the file is not", "[online][settings]") {
    using namespace snooker::app;
    AppSettings s{};
    s.onlineName = "\u5c0f\u660e";
    s.onlineServer = "rooms.example.org:4000";
    s.onlineClock = false;
    const AppSettings back = parseSettings(serializeSettings(s));
    CHECK(back.onlineName == s.onlineName);
    CHECK(back.onlineServer == s.onlineServer);
    CHECK_FALSE(back.onlineClock);
    std::vector<std::string> warnings;
    const AppSettings bad = parseSettings("[online]\nname=Bartholomewson\nserver=not a server\n", &warnings);
    CHECK(ui::characters(bad.onlineName) == net::kNameLength);
    CHECK(bad.onlineServer.empty());
    CHECK(warnings.size() == 1);
    s.onlineName = "a\nserver=evil:1"; // Can not write a line of its own
    CHECK(parseSettings(serializeSettings(s)).onlineServer == "rooms.example.org:4000");

    LaunchOptions o{};
    std::string prog = "3d-pool", flag = "--server", good = "localhost:5000", wrong = "a b";
    char* yes[] = {prog.data(), flag.data(), good.data()};
    CHECK(parseLaunchOptions(3, yes, o).empty());
    CHECK(o.server == good);
    char* no[] = {prog.data(), flag.data(), wrong.data()};
    CHECK_FALSE(parseLaunchOptions(3, no, o).empty());
}

TEST_CASE("Esc ends typing before it leaves the online screen", "[online][ui]") {
    input::EscContext c{};
    c.career = true;
    c.typing = true;
    CHECK(input::routeEscape(c) == input::EscAction::None);
    c.typing = false;
    CHECK(input::routeEscape(c) == input::EscAction::GoHome);
}
