// The game checking itself: --e2e-suite. Not a part of the game; it drives it from the inside.
#include "app/game_app.hpp"
#include "app/rooms/room_looks.hpp"

#include "app/cues/cue_trial.hpp"
#include "app/ui/rank_view.hpp"
#include "app/ui/theme.hpp"
#include "app/cues/cue_rack.hpp"

#include "app/friend_bot.hpp"

#include "app/branding.hpp"
#include "app/gl_probe.hpp"
#include "app/match_seed.hpp"
#include "app/ui/hud_layout.hpp"

#include "app/input/aim_helper.hpp"
#include "app/input/cursor_policy.hpp"
#include "app/input/pad_play.hpp"
#include "app/input/pad_reader.hpp"
#include "app/ui/pad_symbols.hpp"
#include "app/settings_io.hpp"
#include "app/text/match_text.hpp"
#include "app/text/names.hpp"
#include "app/story/stories.hpp"
#include "app/text/strings.hpp"
#include "app/user_files.hpp"
#include "app/update/sha256.hpp"
#include "net/codec.hpp"
#include "core/miscue.hpp"
#include "core/ruleset.hpp"

#include <imgui.h>
#include <imgui_internal.h> // The E2E suite asks where the menu marker is
#include <raylib.h>
#include <raymath.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <thread>
#include <utility>

namespace snooker::app {

namespace {

using pool::isOnTable;
using text::tr;
using text::trf;

bool isPlacement(TurnPhase p) { return ui::isPlacing(p); }

} // namespace

// ============================================================================ E2E suite
// Built-in GUI verification (PROJECT.md section 4): shader/context, mode switching, the four
// camera modes with a damped orbit sweep, a live shot driven through the stroke controller,
// borderless fullscreen + resize sync, and frame-pacing telemetry.
class E2ESuite {
public:
    explicit E2ESuite(GameApp& app) : app_(app) {}

    int run() {
        std::printf("[e2e] start %dx%d\n", GetScreenWidth(), GetScreenHeight());
        frames(8);
        checkViewport("startup");
        const std::pair<const char*, void (E2ESuite::*)()> stages[] = {
            {"modes", &E2ESuite::modes},
            {"weak break", &E2ESuite::weakBreak},
            {"foul question", &E2ESuite::foulQuestion},
            {"languages", &E2ESuite::languages},
            {"qualities", &E2ESuite::qualities},
            {"cameras", &E2ESuite::cameras},
            {"rooms", &E2ESuite::roomsStage},
            {"shot", &E2ESuite::shot},
            {"controller", &E2ESuite::controller},
            {"opponent", &E2ESuite::opponent},
            {"cues", &E2ESuite::cueInHand},
            {"tried cues", &E2ESuite::triedCues},
            {"cues screen", &E2ESuite::cuesScreen},
            {"card", &E2ESuite::cardScreen},
            {"entrances", &E2ESuite::entrances},
            {"opening", &E2ESuite::openingStage},
            {"ranked", &E2ESuite::rankedStage},
            {"moments", &E2ESuite::moments},
            {"lag", &E2ESuite::lagForTheBreak},
            {"unfinished match", &E2ESuite::unfinishedMatch},
            {"update", &E2ESuite::updateStage},
            {"chalk", &E2ESuite::chalk},
            {"store", &E2ESuite::storeScreen},
            {"stories", &E2ESuite::storiesStage},
            {"moving balls", &E2ESuite::movingBalls},
            {"training", &E2ESuite::training},
            {"online", &E2ESuite::online},
            {"fullscreen", &E2ESuite::fullscreen},
        };
        const std::string only = "," + app_.opts_.e2eStages + ",";
        int ran = 0;
        for (const auto& [name, checks] : stages) {
            if (!app_.opts_.e2eStages.empty() && only.find(std::string(",") + name + ",") == std::string::npos) continue;
            std::printf("[e2e] %.0f s: %s\n", GetTime(), name);
            std::fflush(stdout);
            const std::size_t from = app_.frameMs_.size();
            (this->*checks)();
            ++ran;
            const auto slowest = std::max_element(app_.frameMs_.begin() + static_cast<std::ptrdiff_t>(from), app_.frameMs_.end());
            if (slowest != app_.frameMs_.end() && *slowest > 500.0) std::printf("[e2e]   its frame %td took %.0f ms\n", slowest - app_.frameMs_.begin() - static_cast<std::ptrdiff_t>(from), *slowest);
        }
        check(mode_, ran > 0, "stages by these names");
        app_.scriptedInput_ = false;
        const bool ok = viewport_.failed == 0 && mode_.failed == 0 && camera_.failed == 0 && shot_.failed == 0 &&
                        full_.failed == 0;
        writeTelemetry();
        std::printf("[e2e] %s  viewport %d/%d  mode %d/%d  camera %d/%d  shot %d/%d  fullscreen %d/%d  frames %zu\n",
                    ok ? "PASS" : "FAIL", viewport_.passed, viewport_.passed + viewport_.failed, mode_.passed,
                    mode_.passed + mode_.failed, camera_.passed, camera_.passed + camera_.failed, shot_.passed,
                    shot_.passed + shot_.failed, full_.passed, full_.passed + full_.failed, app_.frameMs_.size());
        return ok ? 0 : 1;
    }

private:
    struct Group {
        int passed = 0;
        int failed = 0;
        std::vector<std::string> errors;
    };

    void check(Group& g, bool cond, const std::string& what) {
        if (cond) {
            ++g.passed;
        } else {
            ++g.failed;
            g.errors.push_back(what);
            std::printf("[e2e] FAIL: %s\n", what.c_str());
        }
    }

    // The player's card: on its screen, before a match and beside the result
    struct CardHands { // What a player does, by controller, keys and mouse
        E2ESuite& e;
        input::PadRaw raw{};
        explicit CardHands(E2ESuite& suite) : e(suite) {
            raw.connected = true;
            raw.style = input::PadStyle::Xbox;
        }
        void feed(int n) {
            input::PadRaws all{};
            all[0] = raw;
            e.app_.scriptedPad_ = all;
            e.frames(n);
        }
        void press(input::PadButton b) {
            for (const bool down : {true, false}) {
                raw.set(b, down);
                feed(2);
            }
        }
        void key(ImGuiKey k) {
            for (const ImGuiKey down : {k, ImGuiKey_None}) { // Only what the menus listen to gets through
                e.app_.gui_.holdKey(down);
                e.frames(2);
            }
        }
        void write(const char* text) {
            ImGui::GetIO().AddInputCharactersUTF8(text);
            e.frames(3);
        }
        void click(const ui::UiRect& r) {
            e.app_.scriptedPad_.reset();
            for (const bool down : {false, true, false}) { // Raylib cannot be told of a press
                e.app_.gui_.scriptMouse(ui::ImGuiRaylibBackend::Mouse{r.x + r.w * 0.5f, r.y + r.h * 0.5f, down});
                e.frames(2);
            }
            e.app_.gui_.scriptMouse({});
        }
    };

    void cardScreen() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "card: " + what); };
        using card::Part;
        using input::PadButton;
        using Screen = GameApp::Screen;
        GameApp& a = app_;
        CardHands hands(*this);
        const AppSettings before = a.settings_;
        const career::Progress progress = a.progress_;
        const card::Book book = a.cardBook_;
        a.settings_.card = {};
        a.settings_.onlineName = "Ada";
        a.cardBook_.deeds = items::bit(items::Deed::RackRunner);
        a.paused_ = false;
        a.toMainMenu();
        a.scriptedInput_ = false;
        const auto layout = [&] {
            const float w = static_cast<float>(GetScreenWidth()), h = static_cast<float>(GetScreenHeight());
            return ui::cardLayout(w, h, ui::uiScale(w, h), static_cast<int>(card::itemsOf(a.cardShown_.part).size()), 0.0f);
        };
        const auto mine = [&](Part p) { return a.settings_.card[static_cast<std::size_t>(p)]; };

        hands.feed(3);
        for (int i = 0; i < 3; ++i) hands.press(PadButton::Up); // To the chips along the top
        for (int i = 0; i < 8; ++i) hands.press(PadButton::Left); // Wherever the marker was left the last time
        for (int i = 0; i < 2; ++i) hands.press(PadButton::Right);
        hands.press(PadButton::A);
        ok(a.screen_ == Screen::Card && a.cardShown_ == ui::CardChoice{Part::Frame, 0}, "opens from the home screen on the frame in use");
        hands.press(PadButton::Right);
        ok(a.cardShown_.item == 1 && mine(Part::Frame) == 0, "one that is not owned is only looked at");
        hands.press(PadButton::Down);
        hands.press(PadButton::Right);
        ok(a.cardShown_ == ui::CardChoice{Part::Background, 1} && mine(Part::Background) == 1, "one that is owned is on the card at once");
        hands.press(PadButton::Down);
        const int runner = card::titleFor(items::Deed::RackRunner);
        for (int i = 0; i < runner; ++i) hands.press(PadButton::Right);
        ok(mine(Part::Title) == runner, "a title that was won");
        hands.press(PadButton::X);
        frames(30);
        ok(a.menus_.cardTurned(), "X turns it over");
        hands.press(PadButton::Y);
        frames(30);
        ok(!a.menus_.cardTurned() && a.menus_.cardMoving(), "Y shows how it comes in, from the front");
        for (const double end = GetTime() + 20.0; a.menus_.cardMoving() && GetTime() < end;) frames(1); // It takes its time, however fast the PC draws
        ok(!a.menus_.cardMoving(), "which ends");
        hands.press(PadButton::A);
        ok(a.menus_.typing(), "A writes the name");
        hands.press(PadButton::Up);
        hands.press(PadButton::A);
        ok(!a.menus_.typing() && a.settings_.onlineName != "Ada" && !a.settings_.onlineName.empty(), "with the controller too: " + a.settings_.onlineName);
        hands.press(PadButton::B);
        ok(a.screen_ == Screen::Start, "B goes home");

        a.scriptedPad_.reset();
        hands.raw.connected = false;
        frames(3);
        a.settings_.onlineName = "Ada";
        a.openCard();
        frames(3);
        hands.click(layout().parts[static_cast<std::size_t>(Part::Ball)]);
        ok(a.cardShown_.part == Part::Ball, "a part is picked with the mouse");
        hands.click(layout().strip[2]);
        ok(mine(Part::Ball) == 2, "and a ball");
        hands.click(layout().turnOver);
        frames(30);
        ok(a.menus_.cardTurned(), "the button turns it over");
        hands.click(layout().card);
        frames(30);
        ok(!a.menus_.cardTurned(), "and so does the card itself");
        hands.click(layout().entrance);
        ok(a.menus_.cardMoving(), "the button plays the entrance");
        hands.click(layout().rename);
        ok(a.menus_.typing() && !a.menus_.cardMoving(), "a click writes the name");
        for (int i = 0; i < 3; ++i) hands.key(ImGuiKey_Backspace);
        hands.write("Te T");
        hands.key(ImGuiKey_T);
        ok(a.screen_ == Screen::Card && a.cardShown_.part == Part::Ball && !a.menus_.cardTurned(), "letters are only letters while it is written");
        hands.key(ImGuiKey_Enter);
        ok(!a.menus_.typing() && a.settings_.onlineName == net::cleanName("Te T"), "Enter ends it");
        hands.key(ImGuiKey_Enter);
        for (int i = 0; i < 12; ++i) hands.key(ImGuiKey_Backspace);
        hands.key(ImGuiKey_Enter);
        ok(a.myCard(a.choice_.mode).name == tr("Player"), "no name at all is Player");
        hands.key(ImGuiKey_T);
        frames(30);
        ok(a.menus_.cardTurned(), "the T key");
        hands.key(ImGuiKey_E);
        ok(a.menus_.cardMoving(), "the E key");
        hands.key(ImGuiKey_UpArrow);
        ok(a.cardShown_.part == Part::Title && a.cardShown_.item == runner, "up goes back to the title in use");

        // Titles out of the career and the drills
        a.cardBook_.deeds = 0;
        a.toasts_.clear();
        for (auto& r : a.progress_.rivals) r.won = 1;
        a.giveTitles(card::adopt(a.cardBook_, a.progress_, a.trained_, nullptr));
        ok((a.cardBook_.deeds & items::bit(items::Deed::Champion)) != 0 && !a.toasts_.toasts().empty() && a.cardDirty_, "a title is announced and will be saved");
        a.toasts_.clear();

        // Every label has room in a small window, and so has a name of the most letters
        const int w = GetScreenWidth(), h = GetScreenHeight();
        const text::Language language = text::language();
        SetWindowSize(1024, 576);
        frames(40, 0.03);
        for (const text::Language l : {text::Language::English, text::Language::Chinese}) {
            a.newLanguage_ = l;
            frames(3);
            const float s = a.gui_.scale();
            const ui::CardLayout at = layout();
            const auto fits = [&](ImFont* font, float size, float room, const char* label) {
                const float need = ui::theme::textWidth(font, size * s, label);
                ok(need <= room, std::string("room for \"") + label + "\" at 1024x576");
            };
            const float pad = 28.0f * s;
            for (const char* label : {tr("Change name  (Enter)"), tr("Name done  (Enter)")}) fits(a.gui_.bold(), 25.0f, at.rename.w - pad, label);
            fits(a.gui_.bold(), 25.0f, at.turnOver.w - pad, tr("Turn over  (T)"));
            fits(a.gui_.bold(), 25.0f, at.entrance.w - pad, tr("Play entrance  (E)"));
            fits(a.gui_.body(), 23.0f, at.home.w - pad, tr("Home"));
            for (int p = 0; p < card::kParts; ++p) {
                fits(a.gui_.body(), 24.0f, at.parts[static_cast<std::size_t>(p)].w - pad, card::partName(static_cast<Part>(p)));
                if (static_cast<Part>(p) == Part::Title) continue; // In two lines
                for (int i = 0; i < static_cast<int>(card::itemsOf(static_cast<Part>(p)).size()); ++i)
                    fits(a.gui_.bold(), 21.0f, at.strip[0].w - pad, card::itemName(static_cast<Part>(p), i).c_str());
            }
            for (const char* name : {"WWWWWWWWWWWW", "国国国国国国国国国国国国"}) {
                a.settings_.onlineName = name;
                frames(4);
                ok(a.myCard(a.choice_.mode).name == name, std::string("a long name is shown: ") + name);
                ok(a.cards_.nameSize() >= 16.0f, std::string("and large enough to read: ") + name);
            }
        }
        a.newLanguage_ = language;
        SetWindowSize(w, h);
        frames(40, 0.03);
        a.settings_ = before;
        a.progress_ = progress;
        a.cardBook_ = book;
        a.scriptedInput_ = true;
        a.screen_ = Screen::Playing;
        a.startMatch(a.choice_);
        frames(2);
    }

    // For a stage of many frames that judges what happens and not how it looks: they are drawn in a fraction of the time.
    class PlainPictures {
    public:
        explicit PlainPictures(GameApp& app) : app_(app), was_(app.settings_.quality) { use(GraphicsQuality::Low); }
        ~PlainPictures() { use(was_); }
        PlainPictures(const PlainPictures&) = delete;
        PlainPictures& operator=(const PlainPictures&) = delete;

    private:
        void use(GraphicsQuality q) {
            app_.settings_.quality = q;
            app_.applyQuality();
        }
        GameApp& app_;
        GraphicsQuality was_;
    };

    // Every kind of match has its room, and the player can pick another one for it
    void roomsStage() {
        using rooms::Place, rooms::Room;
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "rooms: " + what); };
        GameApp& a = app_;
        const PlainPictures plain(a);
        const AppSettings before = a.settings_;
        a.settings_.rooms = {};
        const int compiled = a.scene_.shaderCompiles();
        const auto in = [&](Place place, Room room, const char* what) {
            a.paused_ = false;
            a.enterTable();
            frames(2);
            ok(a.place() == place && a.scene_.room() == room, what);
        };
        ui::StartChoice c{};
        a.startMatch(c);
        in(Place::Quick, Room::Club, "two players at one PC: the club");
        c.play = PlayMode::FreePractice;
        a.startMatch(c);
        in(Place::Practice, Room::Loft, "practice: the loft");
        a.startExercise(0);
        in(Place::Training, Room::Studio, "a lesson: the studio");
        for (const auto& [rival, room] : {std::pair{0, Room::Club}, std::pair{5, Room::Loft}, std::pair{10, Room::Arena}, std::pair{19, Room::Arena}}) {
            a.startCareerMatch(rival);
            in(Place::Career, room, "the career goes from the club to the arena");
        }
        const story::Progress stories = a.stories_;
        a.openStory(0);
        a.startStoryMatch(false);
        in(Place::Story, Room::Club, "a story: the club");
        a.stories_ = stories;
        a.toMainMenu();
        const rank::Standing standing = a.rank_;
        c.play = PlayMode::VsAI;
        c.ranked = true;
        a.startMatch(c);
        in(Place::Ranked, Room::Arena, "a ranked match: the arena");
        ok(a.watched(), "with people round it");
        frames(1);
        const auto onScreen = [&] { return a.boardShown_ && a.boardShown_->match && a.boardShown_->names == a.playerNames() && a.boardShown_->score == a.mc_.matchScore() && !a.boardShown_->length.empty(); };
        ok(onScreen(), "both names and the score on the screens at its ends");
        if (a.boardShown_) a.boardShown_->score = {8, 8};
        frames(1);
        ok(onScreen(), "painted again when the score is another");
        const auto quiet = [&] {
            const audio::RoomLevels playing = a.roomSound_.levels(1.0, 1.0);
            return !a.entranceOn() && playing.air > 0.0f && playing.music < 0.01f && playing.hall < 0.05f;
        };
        for (const double end = GetTime() + 30.0; !quiet() && GetTime() < end;) frames(1); // Once the entrance is over
        ok(quiet(), "who are quiet while somebody is at the table");

        // Picked in the pause menu, it is there at once and for this kind of match alone
        a.paused_ = true;
        a.scriptedInput_ = false;
        CardHands hands(*this);
        frames(3);
        hands.click(a.menus_.roomTiles()[static_cast<std::size_t>(Room::Studio)]);
        ok(a.paused_ && a.scene_.room() == Room::Studio && a.settings_.rooms[static_cast<std::size_t>(Place::Ranked)] == Room::Studio, "a click on a picture changes it behind the menu");
        a.applyQuality();
        frames(2);
        ok(a.scene_.room() == Room::Studio, "and another quality keeps it");
        checkViewport("pause menu with the rooms");
        a.scriptedInput_ = true;
        a.paused_ = false;
        a.rank_ = standing;
        a.toMainMenu();
        a.savedRanked_.reset();
        c = {};
        a.startMatch(c);
        in(Place::Quick, Room::Club, "the others stay as they were");
        rooms::pickEverywhere(a.settings_.rooms, Room::Plain);
        frames(2);
        ok(a.scene_.room() == Room::Plain, "one room everywhere");
        rooms::pickEverywhere(a.settings_.rooms, Room::Arena);
        frames(1);
        a.screen_ = GameApp::Screen::Store;
        a.storeShown_ = {.tab = ui::StoreTab::Tables};
        ok(a.clothOnShow() && a.room() == Room::Plain, "but in the store a cloth is seen by itself");
        a.screen_ = GameApp::Screen::Playing;
        a.storeShown_ = {};
        rooms::pickEverywhere(a.settings_.rooms, Room::Plain);
        frames(1);
        ok(a.scene_.shaderCompiles() == compiled && renderer::takeGlError() == 0, "with the shader there was, and no graphics error");

        // Painted while the player was in the menus, a room is there at once
        for (int r = 0; r < rooms::kRooms; ++r) a.scene_.expectRoom(static_cast<Room>(r));
        for (const double end = GetTime() + 20.0; !a.scene_.roomPainted(Room::Club) && GetTime() < end;) frames(1);
        ok(a.scene_.roomPainted(Room::Club), "the pictures are painted ahead");
        a.scene_.setRoom(Room::Plain);
        const double entering = GetTime();
        a.scene_.setRoom(Room::Club);
        const double took = (GetTime() - entering) * 1000.0;
        ok(took < 250.0, "and going there waits for none: " + std::to_string(took) + " ms");
        const GraphicsQuality quality = a.settings_.quality;
        for (const GraphicsQuality q : {quality == GraphicsQuality::Low ? GraphicsQuality::High : GraphicsQuality::Low, quality}) {
            a.settings_.quality = q;
            a.applyQuality();
            frames(1);
            ok(a.scene_.roomPainted(Room::Club), "and stay when the graphics setting changes");
        }
        a.settings_.rooms = before.rooms;
        frames(2);
    }

    // A ranked match: it waits when it is left, cannot be swapped or rehearsed, and counts once
    void rankedStage() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "ranked: " + what); };
        GameApp& a = app_;
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "3d-pool-e2e-ranked";
        std::filesystem::remove_all(dir, ec);
        const ui::StartChoice home = a.choice_;
        a.keepMatches_ = true;
        a.scriptedInput_ = true;
        a.paused_ = false;
        a.rankPath_ = rank::file(dir);
        a.rankedFile_ = moments::MatchFile(moments::savedRankedMatchFile(dir));
        a.savedRanked_.reset();
        a.rank_ = {.points = 290, .inARow = 1, .played = 12, .won = 9, .last = 1};
        const bool ordinary = a.saved_.has_value();
        a.choice_ = {};
        a.choice_.play = PlayMode::VsAI;
        a.choice_.ranked = true;
        a.startMatch(a.choice_);
        a.enterTable();
        frames(3);
        ok(a.ranked_ && rank::fits(a.mc_.config()) && a.playerNames()[1] == "Chalk I", "the rival is as good as the player's rank");
        ok(!a.canRestart() && !a.canOpenPositions(), "no second try at a rack, and no rehearsal");
        const MatchConfig first = a.mc_.config();
        a.toMainMenu();
        frames(2);
        ok(a.savedRanked_ && a.savedRanked_->config.rngSeed == first.rngSeed, "left before the first shot, it waits too");
        a.savedRanked_.reset(); // As when it was left in the lag
        a.startMatch(a.choice_);
        a.enterTable();
        frames(3);
        ok(a.mc_.config().rngSeed == first.rngSeed && a.mc_.config().aiPersona->style == first.aiPersona->style, "and the rival cannot be changed for another");
        const bool there = a.playOn([&] { return a.humanPlacing() || a.humanCanShoot(); }, 400000);
        a.autoPlaceCueBall();
        ShotInput s{};
        s.aimYaw = a.stroke_.aimYaw();
        s.cueSpeed = 3.0;
        ok(there && a.mc_.executeShot(s), "a shot is played");
        frames(3);
        a.toMainMenu();
        frames(3);
        const net::Bytes left = net::pack(a.mc_.snapshot());
        ok(a.savedRanked_ && a.saved_.has_value() == ordinary, "it waits in a place of its own");
        a.rankedFile_.settled();
        a.savedRanked_ = a.rankedFile_.load(); // As after starting the game again
        ok(a.savedRanked_ && rank::fits(a.savedRanked_->config), "and is read back");
        a.choice_.mode = GameRulesetType::Snooker;
        a.startMatch(a.choice_);
        a.enterTable();
        ok(net::pack(a.mc_.snapshot()) == left && a.choice_.mode == GameRulesetType::Heyball && a.choice_.ranked, "another one cannot be started before it");
        ok(a.mc_.config().aiPersona && a.mc_.config().aiPersona->skill == rank::skillAt(290), "against the same rival");
        const bool over = a.playOn([&] {
            a.trackMatch();
            a.keepMatch();
            return a.mc_.phase() == TurnPhase::MatchOver;
        }, 400000, AIDifficulty::Pro);
        const bool won = a.mc_.matchWinner() == 0;
        ok(over && a.rank_.played == 13 && a.rank_.points == (won ? 325 : 290) && !a.savedRanked_, "it counts, and no longer waits");
        ok(rank::load(a.rankPath_) == a.rank_, "the file has it");
        a.rankChange_ = rank::Change{true, 290, 325, 2};
        a.rankSaid_ = false;
        a.rankFor_ = 0.0;
        a.winShot_.reset();
        frames(4);
        ok(!a.rankSaid_ && a.rankFor_ > 0.0, "the rank is shown before the result");
        a.rankFor_ = ui::kRankShow;
        frames(2);
        ok(a.rankSaid_, "and makes way for it");
        a.startMatch(a.choice_);
        ok(a.ranked_ && !a.rankChange_, "a rematch counts too");
        const int before = a.rank_.points;
        a.rank_.last = 1; // These runs deal every match alike
        a.act(MatchAction::of(MatchAction::Kind::Concede));
        for (int i = 0; i < 4 && a.mc_.phase() != TurnPhase::MatchOver; ++i) {
            a.trackMatch();
            a.act(MatchAction::of(MatchAction::Kind::NextRack));
            a.act(MatchAction::of(MatchAction::Kind::Concede));
        }
        a.trackMatch();
        ok(a.mc_.phase() == TurnPhase::MatchOver && a.rank_.inARow == 0 && a.rank_.points <= before && a.rank_.played == 14, "giving up is a loss");
        a.rankedFile_.settled();
        a.rankedFile_ = moments::MatchFile();
        a.savedRanked_.reset();
        a.rank_ = {};
        a.rankPath_.clear();
        a.keepMatches_ = false;
        a.choice_ = home;
        a.startMatch(a.choice_);
        frames(2);
        ok(!a.ranked_, "the next match is an ordinary one");
        std::filesystem::remove_all(dir, ec);
    }

    // The way in, and from one screen to the next
    void openingStage() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "opening: " + what); };
        using input::PadButton;
        using Screen = GameApp::Screen;
        using Kind = ui::Wipe::Kind;
        GameApp& a = app_;
        const PlainPictures plain(a);
        CardHands hands(*this);
        const ui::StartChoice home = a.choice_;
        const bool on = std::exchange(a.settings_.animations, true), entrances = std::exchange(a.settings_.entrances, false);
        a.scriptedInput_ = false;
        a.choice_ = ui::StartChoice{};
        a.toMainMenu();
        frames(3);
        hands.raw.connected = true;
        hands.feed(2);
        a.startOpening();
        a.scene_.setRoom(rooms::Room::Club); // Whatever was there before
        const int laid = a.tablesLaid_;
        frames(40);
        ok(a.scene_.room() == rooms::Room::Plain, "a dark room behind the name");
        ok(a.opening_ && a.opening_->stage() == opening::Opening::Stage::Waiting, "it waits");
        hands.press(PadButton::A);
        ok(a.opening_ && a.opening_->stage() == opening::Opening::Stage::Breaking, "a button breaks the rack");
        int n = 0;
        while (a.opening_ && ++n < 400) frames(1);
        ok(!a.opening_ && n > 60 && n < 170, "and the home screen follows by itself, after " + std::to_string(n) + " pictures");
        ok(a.screen_ == Screen::Start && a.wipe_.kind == Kind::Open && a.tablesLaid_ == laid, "with nothing on it chosen, behind the 8");
        frames(40);
        ok(!a.wipe_.on(), "which goes away");
        a.startOpening();
        frames(3);
        hands.press(PadButton::A);
        hands.press(PadButton::A);
        ok(!a.opening_ && a.screen_ == Screen::Start, "a second press ends it at once and chooses nothing");
        frames(40);

        a.wipesOn_ = true;
        a.shown_ = a.shownNow();
        a.openStore();
        frames(1);
        ok(a.wipe_.kind == Kind::None, "nothing moves for what the game did itself");
        a.toMainMenu();
        frames(1);
        hands.raw.connected = true;
        hands.feed(3);
        for (int i = 0; i < 3; ++i) hands.press(PadButton::Up);
        hands.press(PadButton::Down);
        for (int i = 0; i < 20 && a.screen_ == Screen::Start; ++i) hands.press(i % 2 == 0 ? PadButton::A : PadButton::Down);
        ok(a.screen_ == Screen::Playing && a.wipe_.kind == Kind::Ball && a.wipe_.ball == ui::Wipe::Ball::Eight, "the 8 rolls into a match");
        const double yaw = a.stroke_.aimYaw();
        hands.raw.set(PadButton::Right, true);
        frames(10);
        ok(a.wipe_.on() && a.stroke_.aimYaw() == yaw, "the table waits for it");
        hands.raw.set(PadButton::Right, false);
        hands.feed(1);
        for (int i = 0; i < 90 && a.wipe_.on(); ++i) frames(1);
        ok(!a.wipe_.on(), "and it goes by");
        hands.press(PadButton::Menu);
        ok(a.paused_, "then the menu opens as always");
        a.paused_ = false;
        a.startMatch(a.choice_);
        frames(1);
        ok(!a.wipe_.on(), "none for a match the game began");
        a.wipe_ = ui::ballWipe(a.mc_.config().ruleset);
        a.wipes_.takePicture();
        frames(5);
        hands.press(PadButton::Menu);
        ok(!a.wipe_.on() && !a.paused_, "a button ends the ball and does nothing else");
        a.settings_.animations = false;
        a.toMainMenu();
        frames(3);
        for (int i = 0; i < 20 && a.screen_ == Screen::Start; ++i) hands.press(i % 2 == 0 ? PadButton::A : PadButton::Down);
        ok(a.screen_ == Screen::Playing && !a.wipe_.on(), "none when it is switched off");
        a.wipesOn_ = false;
        a.settings_.animations = on;
        a.settings_.entrances = entrances;
        a.choice_ = home;
        a.scriptedPad_.reset();
        a.scriptedInput_ = true;
        frames(2);
    }

    void entrances() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "entrance: " + what); };
        using input::PadButton;
        using Screen = GameApp::Screen;
        GameApp& a = app_;
        const PlainPictures plain(a);
        CardHands hands(*this);
        const ui::StartChoice home = a.choice_;
        const bool on = a.settings_.entrances;
        a.settings_.entrances = true;
        a.scriptedInput_ = false;
        a.choice_ = ui::StartChoice{};
        a.choice_.play = PlayMode::VsAI;
        a.choice_.shotClock = true;
        const auto play = [&] { // From the home screen
            a.paused_ = false;
            a.toMainMenu();
            hands.raw.connected = true;
            hands.feed(3);
            for (int i = 0; i < 3; ++i) hands.press(PadButton::Up); // The marker may be on any of it: to the top, then onto the games
            hands.press(PadButton::Down);
            for (int i = 0; i < 20 && a.screen_ == Screen::Start; ++i) hands.press(i % 2 == 0 ? PadButton::A : PadButton::Down);
        };
        const auto alone = [&] { // The controller put away
            a.scriptedPad_.reset();
            hands.raw.connected = false;
            frames(3);
            a.paused_ = false;
        };
        play();
        ok(a.screen_ == Screen::Playing && a.entranceOn(), "a match against the computer begins with it");
        const double clock = a.mc_.shotClockRemaining();
        frames(60);
        ok(a.entranceOn() && a.mc_.shotClockRemaining() == clock && a.mc_.table().simTime == 0.0, "the match and its clock wait");
        ok(!a.paused_ && a.overlayOpen(), "nothing else is open");
        hands.press(PadButton::Menu);
        ok(!a.entranceOn() && !a.paused_, "a button ends it and does nothing else");
        hands.press(PadButton::Menu);
        ok(a.paused_, "the next one opens the menu");
        a.paused_ = false;

        play();
        alone();
        hands.key(ImGuiKey_Space);
        ok(!a.entranceOn() && !a.stroke_.strokeArmed() && a.mc_.phase() != TurnPhase::Simulating, "Space ends it without a shot");
        play();
        alone();
        hands.click({0.0f, 0.0f, static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight())});
        ok(!a.entranceOn() && !a.stroke_.strokeArmed() && a.mc_.phase() != TurnPhase::Simulating, "and so does a click");
        for (int i = 0; i < 12 && (i == 0 || !a.myTurn()); ++i) play(); // Until the player breaks
        const auto held = [&] { return std::array{a.stroke_.aimYaw(), a.mc_.table().cueBall().pos.x, a.mc_.table().cueBall().pos.z}; };
        const auto was = held();
        hands.raw.set(PadButton::Right, true);
        hands.feed(20);
        ok(!a.entranceOn() && a.myTurn() && held() == was, "one held down moves neither the aim nor the white");
        hands.raw.set(PadButton::Right, false);
        hands.feed(3);
        hands.raw.set(PadButton::Right, true);
        hands.feed(20);
        ok(held() != was, "until it is pressed again");
        hands.raw.set(PadButton::Right, false);
        play();
        alone();
        const auto ends = [&] { // The card may still be on its way to the screen
            for (int i = 0; i < 900 && a.entranceOn(); ++i) frames(1);
            return !a.entranceOn();
        };
        ok(ends(), "left alone it ends by itself");
        frames(30);
        ok(a.mc_.shotClockRemaining() < clock || a.mc_.isAITurn() || a.humanPlacing(), "and the match goes on");

        a.lags_ = true;
        play();
        ok(a.entranceOn() && a.lagging(), "it comes before the lag");
        ok(ends(), "and ends");
        a.beginMatch(a.afterLag_);
        frames(2);
        ok(!a.entranceOn(), "and not again after it");
        a.lags_ = false;

        a.settings_.entrances = false;
        const std::string named = std::exchange(a.settings_.onlineName, "王小明"); // Not in the game's own words
        play();
        ok(a.screen_ == Screen::Playing && !a.entranceOn(), "none when it is switched off");
        ok(a.myCard(a.choice_.mode).name == "王小明", "the name is ready for the win all the same");
        a.settings_.onlineName = named;
        a.settings_.entrances = true;
        for (const PlayMode mode : {PlayMode::FreePractice, PlayMode::Local2Player}) {
            a.choice_.play = mode;
            play();
            ok(a.screen_ == Screen::Playing && !a.entranceOn(), "none in practice or for two at one PC");
        }
        a.choice_.play = PlayMode::VsAI;

        // The match won, and lost
        alone();
        a.choice_.bestOf = 1;
        const auto finish = [&](int winner) {
            a.startMatch(a.choice_);
            a.screen_ = Screen::Playing;
            const bool over = a.playOn([&] { return a.mc_.phase() == TurnPhase::MatchOver; }, 4000000, winner == 0 ? AIDifficulty::Pro : AIDifficulty::Easy) && a.mc_.matchWinner() == winner;
            a.winShot_.reset();
            return over;
        };
        const auto until = [&](int winner) {
            a.choice_.ai = winner == 0 ? AIDifficulty::Easy : AIDifficulty::Pro;
            for (int i = 0; i < 12; ++i)
                if (finish(winner)) return true;
            return false;
        };
        if (!until(0)) ok(false, "a match is won");
        ok(a.seen_ == rooms::Event::Match, "the room sees who won");
        for (int i = 0; i < 300 && a.wonFor_ == 0.0; ++i) frames(1);
        ok(a.cardAtResult() && a.wonFor_ > 0.0 && a.wonFor_ < card::kWin, "a match won brings it in beside the result");
        hands.raw.connected = true;
        hands.feed(3);
        hands.press(PadButton::Left); // The first press after a mouse only shows the marker
        hands.press(PadButton::A);
        ok(a.mc_.phase() != TurnPhase::MatchOver && !a.entranceOn() && !a.cardAtResult(), "a rematch begins without an entrance");
        alone();
        if (!until(1)) ok(false, "a match is lost");
        frames(3);
        ok(!a.cardAtResult(), "a match lost has no card");
        a.settings_.entrances = false;
        if (!until(0)) ok(false, "another match is won");
        frames(2);
        ok(a.cardAtResult() && a.wonFor_ == card::kWin, "switched off, it is there but still");

        a.settings_.entrances = on;
        a.choice_ = home;
        a.scriptedInput_ = true;
        a.paused_ = false;
        a.screen_ = Screen::Playing;
        a.startMatch(a.choice_);
        frames(2);
    }

    // The computer's turn: seen, skipped with a controller, and over
    void opponent() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "opponent: " + what); };
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        app_.cam_.setMode(input::CameraMode::CueAim);
        app_.startCareerMatch(9);
        ok(app_.playUntil([](const AITurn& t) { return !t.cueOut && t.progress > 0.0; }, 200000), "its turn comes");
        frames(2);
        ok(!app_.humanCanShoot() && !app_.opponentShot(), "it studies the table first");
        frames(24);
        ok(app_.cam_.onTv(), "seen by the TV camera");
        const bool tv = std::exchange(app_.settings_.tvCamera, false);
        int n = 0;
        for (; n < 60 * 9 && !app_.opponentShot(); ++n) frames(1);
        const auto shot = app_.opponentShot();
        ok(shot.has_value(), "its cue comes out");
        if (!shot) {
            app_.settings_.tvCamera = tv;
            return;
        }
        frames(55);
        const double beside = std::abs(input::CameraRig::angleDelta(app_.cam_.yaw(), shot->aimYaw));
        ok(beside > 0.2 && beside < 0.8, "the camera stands beside it without the TV camera");
        app_.settings_.tvCamera = tv;
        ok(app_.mc_.phase() == TurnPhase::Aiming && !app_.mc_.aiTurn().hitting, "it is still practising");
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int count) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(count);
        };
        app_.scriptedInput_ = false;
        feed(2);
        raw.set(input::PadButton::A, true);
        feed(2);
        ok(app_.mc_.aiTurn().hitting, "A skips the wait");
        raw.set(input::PadButton::A, false);
        feed(60);
        ok(app_.mc_.phase() != TurnPhase::Aiming || !app_.opponentShot(), "and it hits");
        ok(app_.mc_.lastShot().aimYaw == shot->aimYaw, "along the line it showed");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        frames(2);
        app_.startMatch(app_.choice_);
        frames(2);
    }

    // The cue picked up for each stroke, and what a change of it leaves alone
    void cueInHand() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "cues: " + what); };
        using cues::Type;
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        ui::StartChoice c{};
        c.play = PlayMode::FreePractice;
        const auto mine = [&] { return app_.cueInHand(false).type; };
        for (const GameRulesetType game : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::Snooker}) {
            c.mode = game;
            app_.startMatch(c);
            app_.autoPlaceCueBall();
            frames(2);
            ok(mine() == (game == GameRulesetType::Snooker ? Type::Snooker : Type::Break), "for the break");
            app_.stroke_.setManualElevationDeg(40.0);
            ok(mine() == (game == GameRulesetType::Snooker ? Type::Snooker : Type::Break), "for a raised break");
        }
        c.mode = GameRulesetType::Heyball;
        app_.startMatch(c);
        app_.autoPlaceCueBall();
        MatchSnapshot at = app_.mc_.snapshot();
        at.rules.isBreakShot = false;
        ok(app_.mc_.setUpPractice(at), "the second shot");
        frames(2);
        ok(mine() == Type::Play, "for the second shot");

        input::StrokeInput in{};
        const auto feed = [&] {
            app_.stroke_.update(in, app_.settings_, app_.mc_.table(), app_.mc_.geometry(), app_.humanCanShoot(), 1.0 / 60.0);
            step(1.0 / 60.0);
        };
        const double jump = app_.mc_.geometry().spec().minJumpElevationDeg, r = app_.mc_.geometry().spec().ballRadius;
        const Vec3 white = app_.mc_.table().cueBall().pos;
        app_.stroke_.setAimYaw(0.0); // Up the table
        ok(app_.mc_.moveBallInPractice(1, {white.x, white.z + 2.01 * r}), "a ball goes behind the white");
        app_.stroke_.setTipOffset(0.0, -0.4);
        feed();
        ok(app_.drawnCueElevation() > jump && app_.stroke_.manualElevationDeg() < jump, "the cue lifts over it");
        ok(mine() == Type::Play, "and is still the playing cue");
        app_.mc_.moveBallInPractice(1, {white.x + 0.4, white.z});

        app_.stroke_.resetForNewTurn(0.0);
        app_.stroke_.setTipOffset(0.0, 0.0);
        app_.stroke_.setManualElevationDeg(jump - 1.0);
        in.lmbPressed = in.lmbDown = true;
        feed();
        in.lmbPressed = false;
        in.mouseDy = 20.0;
        for (int i = 0; i < 8; ++i) feed();
        in.mouseDy = 0.0;
        feed();
        const double yaw = app_.stroke_.aimYaw(), power = app_.stroke_.powerPreview(), pull = app_.stroke_.pullBack();
        ok(mine() == Type::Play && power > 0.1, "the playing cue is drawn back");
        app_.stroke_.setManualElevationDeg(jump);
        feed();
        ok(mine() == Type::Jump, "raised far enough it is the jump cue");
        ok(app_.stroke_.strokeArmed() && app_.stroke_.aimYaw() == yaw && app_.stroke_.powerPreview() == power && app_.stroke_.pullBack() == pull,
           "and the stroke is the same");
        app_.stroke_.cancelStroke();

        app_.startCareerMatch(9);
        ok(app_.playUntil([&](const AITurn& t) { return t.cueOut && t.shot.elevationDeg >= jump; }, 4000000), "the computer jumps");
        const cues::Choice theirs = app_.cueInHand(true);
        ok(theirs == cues::Choice{cues::bossPrize(1), Type::Jump}, "with its own jump cue");
        frames(1);
        ok(app_.scene_.cuesReady() && app_.scene_.drawnStyle(theirs) == theirs.style, "which is drawn");
        app_.startMatch(app_.choice_);
        frames(2);
    }

    // Any cue, owned or not, in Practice; the player's own come back however they leave
    void triedCues() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "tried cue: " + what); };
        using cues::Type;
        GameApp& a = app_;
        a.scriptedInput_ = true;
        a.paused_ = false;
        a.screen_ = GameApp::Screen::Playing;
        const cues::Choice crown{cues::styleIndex("crown"), Type::Play};
        const auto held = [&](const cues::Choice& c) { return a.cueInHand(false) == c && a.cueInHand(true) == c; };
        const auto own = [&] { return !a.trying_ && a.cueInHand(false).style == 0; };

        const bool keepsBefore = a.keepMatches_;
        a.keepMatches_ = true;
        ui::StartChoice c = a.choice_;
        c.mode = GameRulesetType::NineBall;
        c.play = PlayMode::VsAI;
        a.choice_ = c;
        a.startMatch(c);
        const bool going = a.playOn([&] {
            a.keepMatch();
            return a.mc_.phase() == TurnPhase::Aiming && a.myTurn() && !a.mc_.rulesState().isBreakShot && a.stats_.player(0).balls + a.stats_.player(1).balls > 0;
        }, 4000000);
        ok(going && a.canTryCue(), "in the middle of a match");
        a.tryCue(crown);
        frames(2);
        ok(a.mc_.isPractice() && a.mc_.config().ruleset == GameRulesetType::NineBall && held(crown), "practice at the same game with it in hand");
        ok(a.scene_.cuesReady() && a.scene_.drawnStyle(crown) == crown.style, "it is drawn");
        { // For a player, one that takes long to paint never holds the game up
            a.scene_.waitForCues(false);
            const cues::Choice slow{cues::styleIndex("seams"), cues::Type::Play};
            const double t0 = GetTime();
            a.scene_.showCue(slow);
            const double took = GetTime() - t0;
            const bool house = a.scene_.drawnStyle(slow) == 0 && a.scene_.cueOnShow().style != slow.style;
            for (int i = 0; i < 4000 && !a.scene_.cuesReady(); ++i) {
                WaitTime(0.005);
                a.scene_.showCue(slow); // Alone, as on the Cues screen, which draws no table
            }
            ok(house && took < 0.1 && a.scene_.drawnStyle(slow) == slow.style && a.scene_.cueOnShow() == slow, "a new one is painted meanwhile, " + std::to_string(took * 1000.0) + " ms");
            a.scene_.waitForCues(true);
            a.scene_.showCue(crown);
        }
        ok(!a.mc_.rulesState().isBreakShot && a.mc_.phase() == TurnPhase::Aiming, "the balls are spread");
        AIPlayer me;
        me.configure(AIDifficulty::Medium, 3);
        bool stays = true;
        for (int i = 0; i < 3; ++i) {
            if (isPlacementPhase(a.mc_.phase())) a.autoPlaceCueBall();
            a.mc_.executeShot(me.planShot(a.mc_.ruleset(), a.mc_.physics(), a.mc_.rulesState(), a.mc_.table()));
            for (int k = 0; k < 60 * 40 && a.mc_.phase() == TurnPhase::Simulating; ++k) a.mc_.update(1.0 / 60.0);
            frames(1);
            stays = stays && held(crown);
        }
        a.stroke_.setManualElevationDeg(40.0);
        ok(stays && held(crown), "for every shot, also a raised one");
        a.mc_.restartFrame();
        frames(1);
        ok(held(crown), "and for the next rack");

        a.toMainMenu();
        frames(1);
        ok(own(), "the main menu brings the player's own back");
        ok(a.saved_ && a.saved_->config.ruleset == GameRulesetType::NineBall && a.saved_->config.playMode == PlayMode::VsAI, "the match waits");
        a.tryCue(crown);
        a.resumeSavedMatch();
        a.enterTable();
        frames(1);
        ok(own() && !a.mc_.isPractice(), "so does Continue match");
        a.positions_.open({});
        a.keepPosition(0);
        a.tryCue(crown);
        a.playPosition(0);
        frames(1);
        ok(own() && a.mc_.isPractice(), "so does a saved position");
        a.tryCue(crown);
        a.startMatch(c);
        frames(1);
        ok(own(), "so does a new match");

        a.tryCue({crown.style, Type::Break});
        ok(a.mc_.rulesState().isBreakShot, "a break cue gets a full rack");
        a.tryCue({crown.style, Type::Snooker});
        frames(1);
        ok(a.mc_.config().ruleset == GameRulesetType::Snooker && held({crown.style, Type::Snooker}), "a snooker cue gets Snooker");
        a.startExercise(0);
        frames(1);
        ok(own() && !a.canTryCue(), "not in a lesson");
        a.tryCue(crown);
        ok(!a.trying_ && a.exercise_, "where nothing happens");
        a.lags_ = true;
        const bool lagBefore = a.settings_.lag;
        a.settings_.lag = true;
        a.startMatch(c);
        ok(a.lagging() && !a.canTryCue(), "nor in the lag");
        a.settings_.lag = lagBefore;
        a.lags_ = false;
        a.saved_.reset();
        a.positions_ = {};
        a.keepMatches_ = keepsBefore;
        a.choice_ = ui::StartChoice{};
        a.startMatch(a.choice_);
        frames(2);
    }

    // The Cues screen: there and back, by mouse, keys and controller
    void cuesScreen() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "cues screen: " + what); };
        using cues::Type;
        using input::PadButton;
        using Screen = GameApp::Screen;
        GameApp& a = app_;
        ImGuiIO& io = ImGui::GetIO();
        const career::Progress before = a.progress_;
        const cues::CueSet cuesBefore = a.settings_.cues;
        const int prize = cues::bossPrize(0), store = cues::styleIndex("crown");
        for (std::size_t i = 0; i <= 4; ++i) a.progress_.rivals[i].won = 1; // Up to the first boss
        a.settings_.cues = {};
        a.paused_ = false;
        a.toMainMenu();
        a.scriptedInput_ = false;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int n) {
            input::PadRaws all{};
            all[0] = raw;
            a.scriptedPad_ = all;
            frames(n);
        };
        const auto press = [&](PadButton b) {
            raw.set(b, true);
            feed(2);
            raw.set(b, false);
            feed(2);
        };
        const auto key = [&](ImGuiKey k) {
            io.AddKeyEvent(k, true);
            frames(2);
            io.AddKeyEvent(k, false);
            frames(2);
        };
        const auto layout = [&] {
            const float w = static_cast<float>(GetScreenWidth()), h = static_cast<float>(GetScreenHeight());
            return ui::cuesLayout(w, h, ui::uiScale(w, h), 0.0f);
        };
        const auto click = [&](const ui::UiRect& r) {
            const Vector2 at{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
            a.scriptedPad_.reset();
            for (const bool down : {false, true, false}) { // Raylib cannot be told of a press
                a.gui_.scriptMouse(ui::ImGuiRaylibBackend::Mouse{at.x, at.y, down});
                frames(2);
            }
            a.gui_.scriptMouse({});
        };

        feed(3);
        for (int i = 0; i < 3; ++i) press(PadButton::Up); // To the chips along the top
        press(PadButton::Left);
        press(PadButton::A);
        ok(a.screen_ == Screen::Cues && a.cueShown_ == cues::Choice{0, Type::Play}, "opens from the home screen on the cue in use");
        for (int i = 0; i < prize; ++i) press(PadButton::Right);
        ok(a.cueShown_.style == prize, "right goes through the styles");
        press(PadButton::A);
        ok(a.settings_.cues == cues::CueSet{prize, 0, 0, 0}, "A uses it");
        ok(a.scene_.drawnStyle(a.cueShown_) == prize, "the one on show is drawn");
        press(PadButton::Down);
        ok(a.cueShown_.type == Type::Break, "down goes through the types");
        press(PadButton::Y);
        ok(a.settings_.cues == cues::CueSet{prize, prize, prize, prize}, "Y uses all four");
        for (int i = prize; i < store; ++i) press(PadButton::Right);
        press(PadButton::A);
        press(PadButton::Y);
        ok(a.cueShown_.style == store && a.settings_.cues == cues::CueSet{prize, prize, prize, prize}, "one that is not owned cannot be used");
        press(PadButton::B);
        ok(a.screen_ == Screen::Start, "B goes home");

        a.scriptedPad_.reset();
        raw.connected = false;
        frames(3);
        a.settings_.cues = {};
        a.openCues();
        frames(3);
        click(layout().next);
        ok(a.cueShown_.style == 1, "the arrow shows the next one");
        click(layout().types[3]);
        ok(a.cueShown_.type == Type::Snooker, "a type is picked with the mouse");
        a.cueShown_.style = prize;
        frames(2);
        click(layout().use);
        ok(a.settings_.cues == cues::CueSet{0, 0, 0, prize}, "the button uses it");
        click(layout().useAll);
        ok(a.settings_.cues == cues::CueSet{prize, prize, prize, prize}, "the other one uses all four");
        a.settings_.cues = {};
        key(ImGuiKey_UpArrow);
        ok(a.cueShown_.type == Type::Jump, "the up arrow");
        key(ImGuiKey_Enter);
        ok(a.settings_.cues == cues::CueSet{0, 0, prize, 0}, "Enter uses it");
        key(ImGuiKey_A);
        ok(a.settings_.cues == cues::CueSet{prize, prize, prize, prize}, "the A key all four");
        key(ImGuiKey_T);
        ok(a.screen_ == Screen::Playing && a.trying_ == cues::Choice{prize, Type::Jump} && a.mc_.isPractice(), "T tries it");

        a.startMatch(ui::StartChoice{});
        a.paused_ = true;
        a.openCues();
        frames(2);
        ok(a.screen_ == Screen::Cues && a.cueShown_ == cues::Choice{prize, Type::Break}, "opens from the pause menu on the cue in hand");
        const int racks = a.mc_.frameNumber();
        a.goBack();
        frames(1);
        ok(a.screen_ == Screen::Playing && a.paused_ && a.mc_.frameNumber() == racks, "and goes back there");
        a.startExercise(0);
        a.openCues();
        frames(2);
        key(ImGuiKey_T);
        ok(a.screen_ == Screen::Cues && !a.trying_, "nothing is tried in a lesson");
        a.goBack();
        a.paused_ = false;

        // Another picture quality with a cue on show
        a.openCues();
        a.cueShown_ = {store, Type::Snooker};
        const GraphicsQuality quality = a.settings_.quality;
        for (const GraphicsQuality q : {GraphicsQuality::High, GraphicsQuality::Low, GraphicsQuality::Ultra, quality}) {
            a.settings_.quality = q;
            a.applyQuality();
            frames(2);
            ok(a.scene_.cuesReady() && a.scene_.drawnStyle(a.cueShown_) == store && a.scene_.cueBytes() <= 50u * 1024u * 1024u, std::string("drawn again on ") + qualityName(q));
        }

        // Every label has room on its button in a small window
        const int w = GetScreenWidth(), h = GetScreenHeight();
        const text::Language language = text::language();
        a.cueShown_ = {0, Type::Play};
        SetWindowSize(1024, 576);
        frames(40, 0.03); // The letters are drawn anew once the size has settled
        for (const text::Language l : {text::Language::English, text::Language::Chinese}) {
            a.newLanguage_ = l;
            frames(3);
            const float s = a.gui_.scale(), pad = 28.0f * s;
            const ui::CuesLayout at = layout();
            const auto fits = [&](ImFont* font, float size, const ui::UiRect& r, const char* label) {
                const float room = r.w - pad, need = ui::theme::textWidth(font, size * s, label);
                ok(need <= room, std::string("room for \"") + label + "\" at 1024x576");
            };
            fits(a.gui_.bold(), 27.0f, at.tryIt, tr("Try on table  (T)"));
            fits(a.gui_.bold(), 27.0f, at.use, tr("Use this cue"));
            fits(a.gui_.bold(), 27.0f, at.use, tr("In use"));
            fits(a.gui_.bold(), 24.0f, at.useAll, tr("Use all four  (A)"));
            fits(a.gui_.body(), 23.0f, at.home, tr("Home"));
            fits(a.gui_.body(), 23.0f, at.home, tr("Back"));
            for (int t = 0; t < cues::kTypes; ++t) fits(a.gui_.body(), 24.0f, at.types[static_cast<std::size_t>(t)], cues::typeName(static_cast<Type>(t)));
            for (int i = 0; i < cues::kStyles; ++i) {
                fits(a.gui_.display(76.0f * s), 76.0f, at.name, tr(cues::styles()[static_cast<std::size_t>(i)].name));
                fits(a.gui_.bold(), 25.0f, at.strip[static_cast<std::size_t>(i)], tr(cues::styles()[static_cast<std::size_t>(i)].name));
                fits(a.gui_.bold(), 27.0f, at.use, cues::howToGet({career::Progress{}}, i, Type::Play).c_str());
            }
        }
        a.newLanguage_ = language;
        SetWindowSize(w, h);
        frames(40, 0.03);

        a.progress_ = before;
        a.settings_.cues = cuesBefore;
        a.scriptedInput_ = true;
        a.cuesFromTable_ = false;
        a.screen_ = Screen::Playing;
        a.startMatch(a.choice_);
        frames(2);
    }

    // A match won: the winning shot again, the result, and the way on
    void moments() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "moments: " + what); };
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        app_.cam_.setMode(input::CameraMode::CueAim);
        ui::StartChoice c = app_.choice_;
        c.mode = GameRulesetType::Heyball;
        c.play = PlayMode::Local2Player;
        c.bestOf = 1;
        app_.startMatch(c);
        app_.winReplays_ = true;
        const auto won = [&] { return app_.playOn([&] { return app_.winShot_.has_value(); }, 200000, AIDifficulty::Pro); };
        ok(won() && app_.mc_.phase() == TurnPhase::MatchOver, "a match is won with a pot");
        if (!app_.winShot_) return;
        frames(2);
        ok(!app_.overlayOpen() && !app_.mc_.replay().isPlaying(), "a pause first, without the result");
        frames(50);
        ok(app_.mc_.replay().isPlaying() && app_.mc_.replay().speed() < 0.75, "then the shot in slow motion");
        ok((app_.viewPose().position - app_.cam_.pose().position).length() > 0.05, "from a view of its own");
        int n = 0;
        for (; n < 60 * 12 && app_.winShot_; ++n) frames(1);
        ok(!app_.winShot_ && !app_.mc_.replay().isPlaying() && app_.overlayOpen(), "the result follows by itself");
        const auto& s = app_.stats_;
        ok(s.player(0).balls + s.player(1).balls >= 8 && s.player(0).breaks + s.player(1).breaks >= 1, "with both players' figures");

        app_.startMatch(c);
        ok(won(), "another one");
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int count) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(count);
        };
        app_.scriptedInput_ = false;
        feed(50);
        ok(app_.mc_.replay().isPlaying(), "the replay runs");
        raw.set(input::PadButton::A, true);
        feed(4);
        ok(!app_.winShot_ && app_.overlayOpen(), "A skips it");
        ok(app_.mc_.phase() == TurnPhase::MatchOver, "and does not answer the result as well");
        ok(!app_.canRestart(), "a match that has been booked cannot be restarted");
        raw.set(input::PadButton::A, false);
        app_.winReplays_ = false;
        app_.startMatch(c);
        ok(app_.playOn([&] { return app_.humanPlacing() && app_.mc_.replay().hasRecording(); }, 400000, AIDifficulty::Easy), "a foul gives the ball in hand");
        app_.toggleReplay();
        feed(5);
        ok(app_.mc_.replay().isPlaying(), "the foul is watched again");
        raw.set(input::PadButton::A, true);
        feed(4);
        ok(!app_.replaying() && app_.humanPlacing(), "A ends that replay and does not put the ball down as well");
        raw.set(input::PadButton::A, false);
        feed(2);
        app_.winReplays_ = true;
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        app_.settings_.winReplay = false;
        app_.startMatch(c);
        for (int i = 0; i < 3 && app_.mc_.phase() != TurnPhase::MatchOver; ++i)
            app_.playOn([&] { return app_.mc_.phase() == TurnPhase::MatchOver; }, 200000, AIDifficulty::Pro);
        frames(2);
        ok(!app_.winShot_ && app_.overlayOpen(), "turned off, the result shows at once");
        app_.settings_.winReplay = true;
        app_.winReplays_ = false;
        app_.startMatch(app_.choice_);
        frames(2);
    }

    // Who breaks: the lag before a match, the coin in its place, and the choice at the end
    void lagForTheBreak() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "lag: " + what); };
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        app_.lags_ = true;
        ui::StartChoice c = app_.choice_;
        c.mode = GameRulesetType::Heyball;
        c.play = PlayMode::VsAI;
        c.bestOf = 3;
        app_.startMatch(c);
        frames(3);
        ok(app_.lagging() && app_.humanCanShoot() && app_.stroke_.aimYaw() == 0.0, "a match starts with it, aimed straight up the table");
        ok(!app_.canRestart() && app_.canTossCoin(), "it cannot be taken back, but a coin can take its place");
        const auto roll = [&](double share) {
            ShotInput s = *app_.mc_.ruleset().onlyShot(app_.mc_.physics(), app_.mc_.table());
            s.cueSpeed *= share;
            return app_.mc_.executeShot(s);
        };
        const auto rest = [&] {
            app_.mc_.setLive(false);
            for (int i = 0; i < 60 * 60 && app_.lagging() && app_.mc_.phase() != TurnPhase::MatchOver && !(i > 0 && app_.humanCanShoot()); ++i) {
                app_.mc_.update(1.0 / 60.0);
                app_.trackLag();
            }
        };
        ok(roll(0.999), "the player rolls");
        rest();
        frames(3);
        ok(app_.mc_.phase() == TurnPhase::MatchOver && app_.mc_.matchWinner() == 0, "a perfect roll wins");
        ok(app_.overlayOpen() && app_.stats_.player(0).balls == 0 && !app_.winShot_, "the result shows, and nothing is booked");

        // The second button: the computer breaks
        app_.scriptedInput_ = false;
        app_.scriptedPad_ = input::PadRaws{};
        auto& raw = (*app_.scriptedPad_)[0];
        raw.connected = true;
        const auto press = [&](input::PadButton b) {
            raw.set(b, true);
            frames(2);
            raw.set(b, false);
            frames(3);
        };
        frames(4);
        press(input::PadButton::Down);
        press(input::PadButton::A);
        ok(!app_.lagging() && app_.mc_.rulesState().breaker == 1 && app_.mc_.config().bestOfFrames == 3, "the winner can let the other player break");

        app_.startMatch(c);
        frames(3);
        press(input::PadButton::View);
        ok(!app_.lagging() && app_.mc_.rulesState().isBreakShot, "the View button tosses a coin");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        app_.settings_.lag = false;
        app_.startMatch(c);
        ok(!app_.lagging(), "turned off, there is a coin only");
        app_.settings_.lag = true;
        app_.startCareerMatch(0);
        app_.beginMatch(app_.afterLag_);
        ok(app_.careerRival_ == 0 && app_.mc_.config().aiPersona.has_value(), "a career match goes on against its rival");
        c.play = PlayMode::FreePractice;
        app_.startMatch(c);
        ok(!app_.lagging(), "practice has none");
        app_.lags_ = false;
        app_.startMatch(app_.choice_);
        frames(2);
    }

    // A match left on the way, with its file: back from the home screen's card, and gone once it is over
    // Chalk: paid for each rack, shown, kept, and never twice
    void chalk() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "chalk: " + what); };
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "3d-pool-e2e-chalk";
        std::filesystem::remove_all(dir, ec);
        const auto file = store::purseFile(dir);
        const auto kept = [&] {
            const auto p = store::loadPurse(file);
            return p ? p->chalk : -1;
        };
        GameApp& a = app_;
        a.purse_ = {};
        a.pursePath_ = file;
        a.scriptedInput_ = true;
        a.paused_ = false;
        a.screen_ = GameApp::Screen::Playing;
        const ui::StartChoice home = a.choice_;
        ui::StartChoice c{};
        c.play = PlayMode::VsAI;
        c.ai = AIDifficulty::Easy;
        c.bestOf = 3;
        const auto rackEnds = [&] { return a.playOn([&] { return isFrameEndPhase(a.mc_.phase()); }, 400000, AIDifficulty::Pro); };
        const auto due = [&](int before) { // What the rack just finished should have paid
            const int extra = a.rackChalk_.clearance;
            return before + (a.mc_.rulesState().frameWinner == 0 ? 20 : 10) + extra;
        };
        a.startMatch(c);
        ok(rackEnds(), "a rack is played");
        int have = due(0);
        frames(3);
        ok(a.purse_.chalk == have && kept() == have && a.matchChalk_ == have, "it pays, and it is written down");
        ok(a.overlayOpen(), "with the result");
        a.mc_.restartFrame(); // From the pause menu
        a.stats_.restartRack();
        a.cardWatch_.restarted();
        ok(rackEnds() && a.purse_.chalk == have, "the same rack again pays nothing more");
        const moments::SavedMatch old{a.mc_.config(), -1, a.mc_.standing(), a.stats_, a.cardWatch_, a.matchChalk_, {}, {}};
        if (a.mc_.phase() == TurnPhase::FrameOver) {
            a.act(MatchAction::of(MatchAction::Kind::NextRack));
            ok(rackEnds(), "the next rack");
            have = due(have);
            ok(a.purse_.chalk == have && kept() == have, "pays too");
            const int second = a.mc_.frameNumber();
            a.startMatch(ui::StartChoice{}); // Two at one PC
            ok(rackEnds() && a.purse_.chalk == have, "two players at one PC earn nothing");
            a.saved_ = old; // The power went before the second rack was written down
            a.resumeSavedMatch();
            ok(a.matchChalk_ == old.chalk, "a continued match knows what it has paid");
            a.act(MatchAction::of(MatchAction::Kind::NextRack));
            ok(rackEnds() && a.mc_.frameNumber() == second && a.purse_.chalk == have, "a rack that was paid before the power went does not pay again");
        }
        c.ai = AIDifficulty::Medium;
        a.purse_ = {};
        a.startMatch(c);
        a.act(MatchAction::of(MatchAction::Kind::Concede));
        frames(3);
        ok(isFrameEndPhase(a.mc_.phase()) && a.purse_.chalk == 0, "a rack given up pays nothing");

        a.progress_.rivals[0] = {1, 1, true, true};
        a.payOnceOnly("+{0} Chalk for your career stars");
        ok(a.purse_.chalk == 45 && kept() == 45, "three stars pay once");
        a.payOnceOnly("+{0} Chalk for your career stars");
        ok(a.purse_.chalk == 45, "and not again");

        a.toMainMenu();
        a.toasts_.clear();
        a.toast(tr("Your settings could not be saved"));
        a.openTable();
        ok(a.toasts_.toasts().size() == 1, "what the files had to say at the start can be read on the home screen");

        std::filesystem::remove_all(dir, ec);
        a.progress_ = {};
        a.purse_ = {};
        a.pursePath_.clear();
        a.saved_.reset();
        a.choice_ = home;
        a.startMatch(a.choice_);
        frames(2);
    }

    void storiesStage() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "stories: " + what); };
        using input::PadButton;
        using story::Page;
        using Screen = GameApp::Screen;
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "3d-pool-e2e-stories";
        std::filesystem::remove_all(dir, ec);
        GameApp& a = app_;
        CardHands hands(*this);
        const auto file = story::progressFile(dir);
        a.stories_ = {};
        a.storiesPath_ = file;
        a.keepMatches_ = true;
        a.matchFile_ = moments::MatchFile(moments::savedMatchFile(dir));
        a.storyFile_ = moments::MatchFile(moments::savedStoryMatchFile(dir));
        a.saved_.reset();
        a.savedStory_.reset();
        a.purse_ = {};
        a.pursePath_ = store::purseFile(dir);
        a.paused_ = false;
        a.scriptedInput_ = true;
        const moments::Records records = a.records_;
        const PlainPictures plain(a);
        const auto closeAndOpen = [&] { // As after the program was closed
            a.saveStories();
            a.stories_ = story::loadProgress(file);
            a.storyFile_.settled();
            a.savedStory_ = a.storyFile_.load();
            a.telling_ = story::Telling();
            a.leaveStoryMatch();
        };
        const auto pass = [&](double seconds) { // By the clock of the pages
            for (const double until = ImGui::GetTime() + seconds; ImGui::GetTime() < until;) frames(1);
        };
        const auto wait = [&] { pass(story::Turning::kSettle + 0.1); }; // Until a page listens
        const auto page = [&] { return a.telling_.page(); };
        const auto read = [&] { // A line to its last word
            for (const double until = ImGui::GetTime() + 12.0; !a.storyScreens_.said() && ImGui::GetTime() < until;) frames(1);
        };

        // A Ladder match is left on the way, and has to be there at the end
        a.startCareerMatch(3);
        a.enterTable();
        a.playOn([&, shots = 0]() mutable { a.keepMatch(); return a.mc_.phase() == TurnPhase::Aiming && ++shots > 400 && a.mc_.isHumanTurn(); }, 400000);
        a.toMainMenu();
        const std::string ladder = a.saved_ ? moments::packMatch(*a.saved_) : "";
        ok(a.saved_ && a.saved_->rival == 3, "a Ladder match waits");

        // With the controller, from the career to the first scene
        a.openCareer();
        hands.feed(3);
        hands.press(PadButton::R1);
        ok(a.screen_ == Screen::Stories, "R1 goes from the Ladder to the stories");
        hands.press(PadButton::R1);
        ok(a.screen_ == Screen::Career, "and back");
        a.scriptedPad_.reset();
        hands.key(ImGuiKey_Tab);
        ok(a.screen_ == Screen::Stories, "Tab does the same");
        a.storyShown_ = 0;
        wait();
        hands.key(ImGuiKey_Enter);
        ok(a.screen_ == Screen::Story && page() == Page::Path && a.telling_.chosen() == 0, "Enter opens the story");
        hands.key(ImGuiKey_RightArrow);
        ok(a.telling_.chosen() == 0, "a closed chapter cannot be marked");
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::Path, "a key pressed twice does not start the chapter");
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::Scene && a.telling_.place().line == 0 && a.storyTable(), "the scene, with the table behind it");
        wait();
        ok(!a.storyScreens_.said(), "the words come as they are said");
        hands.key(ImGuiKey_Space);
        ok(page() == Page::Scene && a.telling_.place().line == 0 && a.storyScreens_.said(), "Space shows all of a line first");
        hands.key(ImGuiKey_Space);
        ok(page() == Page::Scene && a.telling_.place().line == 1, "and then goes on");
        read();
        ok(a.storyScreens_.said() && a.telling_.place().line == 1, "a line that is said waits");
        hands.key(ImGuiKey_Escape);
        a.goBack();
        ok(page() == Page::Path && a.telling_.goesOn(a.stories_), "left in the middle of a scene");
        closeAndOpen();
        a.openStory(0);
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::Scene && a.telling_.place().line == 1, "closed there, it goes on with that line");
        wait();
        a.gui_.holdKey(ImGuiKey_Space);
        pass(story::Turning::kHold + 0.2);
        ok(page() == Page::Card && a.screen_ == Screen::Story, "holding Space skips the scene, and starts nothing");
        a.gui_.holdKey(ImGuiKey_None);
        wait();
        hands.key(ImGuiKey_Enter);
        ok(a.screen_ == Screen::Playing && a.storyMatch_ && a.mc_.phase() != TurnPhase::Simulating, "Enter starts the match, and does not shoot");
        ok(a.playerNames()[0] == tr("Wen Qiao") && a.theirName() == tr("Teacup Benny"), "between the hero and the rival");
        ok(!a.entranceOn() && a.cardSeat() < 0 && a.paySeat() == 0, "the player's card stays out of it");

        // Left in the middle, closed, and gone on with
        a.playOn([&, shots = 0]() mutable { a.keepMatch(); return a.mc_.phase() == TurnPhase::Aiming && ++shots > 300 && a.mc_.isHumanTurn(); }, 400000);
        const auto left = a.mc_.table().cueBall().pos;
        a.toMainMenu();
        ok(a.savedStory_ && a.saved_ && moments::packMatch(*a.saved_) == ladder, "a story match does not touch the Ladder's");
        closeAndOpen();
        a.openStory(0);
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::Card && a.keptStoryMatch(), "the card says that the match goes on");
        wait();
        hands.key(ImGuiKey_Enter);
        const auto back = a.mc_.table().cueBall().pos;
        ok(a.storyMatch_ && back.x == left.x && back.z == left.z, "with the balls where they were");
        ok(a.canRestart(), "the rack can be started again");

        // Killed while the balls run: the same shot goes on
        const bool mine = a.playOn([&] { return a.humanPlacing() || a.humanCanShoot(); }, 400000);
        a.autoPlaceCueBall();
        ShotInput hit{};
        hit.aimYaw = a.stroke_.aimYaw();
        hit.cueSpeed = 3.0;
        const bool struck = mine && a.mc_.executeShot(hit);
        frames(3);
        a.storyFile_.settled();
        const auto killed = a.storyFile_.load();
        const auto finish = [&] {
            a.playOn([&] { return a.mc_.phase() != TurnPhase::Simulating; }, 4000);
            return net::pack(a.mc_.snapshot());
        };
        const net::Bytes should = finish();
        ok(struck && killed && killed->shot, "the shot is written down while the balls run");
        a.toMainMenu();
        a.savedStory_ = killed;
        a.openStory(0);
        a.startStoryMatch(true);
        ok(a.storyMatch_ && a.mc_.phase() == TurnPhase::Simulating && finish() == should, "a killed game takes no shot back");

        // Lost three times
        const auto lose = [&] {
            for (int i = 0; i < 9 && !a.storyResult_; ++i) {
                a.winShot_.reset();
                if (a.mc_.phase() == TurnPhase::FrameOver) a.mc_.startNextFrame();
                a.playOn([&] { return a.mc_.isHumanTurn() && a.mc_.phase() != TurnPhase::Simulating; }, 400000);
                if (!isFrameEndPhase(a.mc_.phase())) a.act(MatchAction::of(MatchAction::Kind::Concede));
                frames(2);
            }
        };
        for (int n = 1; n <= 3; ++n) {
            lose();
            ok(a.storyResult_ && !a.storyResult_->won && a.stories_.at(0, 0).losses == n, "lost " + std::to_string(n));
            ok(a.storyResult_ && a.storyResult_->mayGoOn == (n == 3), n == 3 ? "help is offered" : "no help yet");
            if (n < 3) {
                frames(3);
                hands.key(ImGuiKey_Enter);
                ok(a.storyMatch_ && !a.storyResult_ && a.mc_.framesWon() == std::array<int, 2>{0, 0}, "Enter tries again");
            }
        }
        ui::MenuActions easier{};
        easier.easierRival = true;
        const double skill = story::skillOf(*story::boutAt({}), a.stories_.at(0, 0));
        a.storyActions(easier);
        ok(a.storyMatch_ && (a.storyMatch_->skill < skill || skill == 0.0), "the easier rival is weaker");
        a.winReplays_ = false;
        for (int n = 0; n < 12 && !(a.storyResult_ && a.storyResult_->won); ++n) {
            if (a.storyResult_) a.startStoryMatch(false);
            a.playOn([&] { return a.storyResult_.has_value(); }, 4000000, AIDifficulty::Pro);
        }
        ok(a.storyResult_ && a.storyResult_->chapter && a.stories_.at(0, 0).won, "won");
        const std::string headline = a.storyResult_->headline, wish = a.storyResult_->goals[0], news = a.storyResult_->news;
        const text::Language spoken = text::language();
        a.newLanguage_ = spoken == text::Language::Chinese ? text::Language::English : text::Language::Chinese;
        a.applyLanguage();
        ok(a.storyResult_->headline == tr("Chapter won") && a.storyResult_->headline != headline && a.storyResult_->goals[0] != wish && a.storyResult_->news != news && a.storyResult_->won,
           "the result speaks the other language at once");
        a.newLanguage_ = spoken;
        a.applyLanguage();
        ok(a.storyResult_->headline == headline && a.storyResult_->news == news, "and back");
        ok(a.records_.played == records.played && a.records_.won == records.won, "records are not touched");
        ok(a.purse_.chapters == 1 && a.purse_.chalk >= store::kChapterChalk, "the chapter has paid");
        ok(story::loadProgress(file).places[0].page == Page::After, "closed at the result, the story goes on after the match");
        frames(3);
        hands.key(ImGuiKey_Enter);
        ok(a.screen_ == Screen::Story && page() == Page::After, "Enter leads on to what they say");
        a.telling_.skip();
        a.keepPlace();
        ok(page() == Page::Path && a.telling_.chosen() == 1, "and to the next chapter");
        ok(!a.savedStory_, "a match that is over is not kept");

        // The choice, and the two endings
        for (int c = 1; c < 3; ++c) a.stories_.at(0, c).won = true;
        a.openStory(0);
        a.telling_.play(a.stories_);
        a.telling_.skip();
        a.keepPlace();
        frames(3);
        ok(page() == Page::Choice, "a choice");
        wait();
        a.gui_.holdKey(ImGuiKey_Enter, true);
        frames(3);
        a.gui_.holdKey(ImGuiKey_Enter); // Alt is let go first
        frames(3);
        a.gui_.holdKey(ImGuiKey_None);
        frames(2);
        ok(page() == Page::Choice, "Alt+Enter is full screen, and no answer");
        wait();
        hands.key(ImGuiKey_RightArrow);
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::Before && a.telling_.place().option == 1, "the second way is taken");
        hands.click(ui::sceneLayout(static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()), a.gui_.scale()).back);
        ok(page() == Page::Path, "the mouse on Back leads to the path");
        for (int c = 3; c < story::kChapters; ++c) a.stories_.at(0, c).won = true;
        a.stories_.places = {};
        a.openStory(0);
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::EndChoice && !a.stories_.finished(0), "how does it end?");
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::EndScene, "the first way");
        wait();
        read();
        hands.key(ImGuiKey_Space);
        a.goBack();
        closeAndOpen();
        a.openStory(0);
        wait();
        hands.key(ImGuiKey_Enter);
        ok(page() == Page::EndScene && a.telling_.place().line == 1, "closed in the ending, it goes on there");
        wait();
        a.gui_.holdKey(ImGuiKey_Enter);
        pass(story::Turning::kHold + 0.2);
        a.gui_.holdKey(ImGuiKey_None);
        ok(page() == Page::End && a.storyPrizeNew_ && story::loadProgress(file).finished(0), "the ending, kept");
        ok(card::owned(a.holdings(), card::Part::Frame, card::itemIndex(card::Part::Frame, "brass")), "its prize is the player's");
        wait();
        hands.key(ImGuiKey_O);
        ok(page() == Page::EndChoice, "the other ending can be seen too");
        a.telling_.choose(1);
        a.telling_.skip();
        wait();
        hands.key(ImGuiKey_Enter);
        ok(a.screen_ == Screen::Stories, "and on to all stories");
        ok(a.saved_ && moments::packMatch(*a.saved_) == ladder, "the Ladder match still waits");

        // Alone at the table
        for (int s = 0; s < static_cast<int>(story::stories().size()); ++s)
            for (int c = 0; c < story::kChapters; ++c) {
                if (story::stories()[static_cast<std::size_t>(s)].chapters[static_cast<std::size_t>(c)].alone == 0) continue;
                a.openStoryAt({s, c, 0, 0});
                for (int k = 0; k < c; ++k) a.stories_.at(s, k).won = true;
                a.openStoryAt({s, c, 0, 0});
                a.startStoryMatch(true);
                frames(3);
                ok(a.solo_ && a.humanCanShoot() && !a.canOpenPositions() && !a.canRestart() && a.paySeat() < 0, "alone at the table");
                for (int n = 0; n < story::Solo::kTries; ++n) {
                    ShotInput soft{};
                    soft.aimYaw = 3.0;
                    soft.cueSpeed = 0.3;
                    ok(a.mc_.executeShot(soft), "try " + std::to_string(n + 1));
                    for (int i = 0; i < 400 && a.solo_ && a.solo_->tries.tries() <= n; ++i) frames(1, 0.05);
                    ok(!a.humanCanShoot(), "is over, and nobody else plays");
                    frames(60, 0.05);
                }
                ok(a.storyResult_ && !a.storyResult_->won && a.stories_.at(s, c).losses == 1, "five tries, and the result");
                const auto ballsBehind = [&] {
                    int n = 0;
                    for (const BallState& b : a.mc_.table().balls) n += b.inTable && !b.pocketed && b.id != 0;
                    return n;
                };
                // Left in the visit that has won it
                a.startStoryMatch(false);
                a.solo_->tries = story::Solo(1, 200);
                a.solo_->tries.begun(a.mc_);
                AIPlayer hand;
                hand.configure(AIDifficulty::Pro, 5);
                for (int i = 0; i < 100000 && !a.solo_->tries.reached(); ++i) {
                    if (a.humanCanShoot()) a.mc_.executeShot(hand.plan(a.mc_.ruleset(), a.mc_.physics(), a.mc_.rulesState(), a.mc_.table()).shot);
                    frames(1, 0.05);
                }
                ok(!a.storyResult_ && a.humanCanShoot() && !a.toasts_.toasts().empty(), "the points are there, it is said, and the visit goes on");
                const int paid = a.purse_.chalk;
                a.toMainMenu();
                ok(a.stories_.at(s, c).won && a.purse_.chalk >= paid + store::kChapterChalk, "left now, the chapter is won all the same");
                // Behind a scene the balls lie as they will, not as the last try left them
                a.openStoryAt({s, c, 0, 0});
                a.telling_.play(a.stories_);
                a.showStory();
                ok(!a.storyResult_ && a.laid_ && ballsBehind() == 11, "its table is laid again");
                a.leaveStoryMatch();
            }

        a.storyFile_.settled();
        a.matchFile_.settled();
        std::filesystem::remove_all(dir, ec);
        a.stories_ = {};
        a.storiesPath_.clear();
        a.keepMatches_ = false;
        a.matchFile_ = moments::MatchFile();
        a.storyFile_ = moments::MatchFile();
        a.saved_.reset();
        a.savedStory_.reset();
        a.purse_ = {};
        a.pursePath_.clear();
        a.startMatch(a.choice_);
        a.enterTable();
        frames(2);
    }

    // The newer version on the home screen, with a made-up site and PC
    void updateStage() {
        using input::PadButton;
        using update::Stage;
        using Screen = GameApp::Screen;
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "update: " + what); };
        struct Site {
            std::atomic<int> newest{13}, asked{0}, started{0};
            std::atomic<bool> held{false}, broken{false}, starts{true};
        };
        struct Web : update::Web {
            std::shared_ptr<Site> site;
            bool get(const std::string& path, double, const std::function<bool(const char*, std::size_t)>& piece) override {
                ++site->asked;
                if (path == "/version") {
                    update::Sha256 h;
                    h.add("new game", 8);
                    const std::string a = "{\"number\":" + std::to_string(site->newest) + ",\"size\":8,\"sha256\":\"" + h.hex() + "\"}";
                    return piece(a.data(), a.size());
                }
                if (!piece("new ", 4)) return false;
                while (site->held)
                    if (std::this_thread::sleep_for(std::chrono::milliseconds(1)); !piece("", 0)) return false;
                return !site->broken && piece("game", 4);
            }
        };
        struct Pc : update::Pc {
            std::shared_ptr<Site> site;
            bool rename(const std::filesystem::path&, const std::filesystem::path&) override { return true; }
            bool remove(const std::filesystem::path&) override { return true; }
            bool start(const std::filesystem::path&) override {
                ++site->started;
                return site->starts;
            }
        };
        GameApp& a = app_;
        CardHands hands(*this);
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "3d-pool-e2e-update";
        std::filesystem::create_directories(dir, ec);
        const auto open = [&](const std::shared_ptr<Site>& site) {
            auto web = std::make_unique<Web>();
            auto pc = std::make_unique<Pc>();
            web->site = pc->site = site;
            a.updater_ = std::make_unique<update::Updater>(12, dir / "game.exe", std::move(web), std::move(pc));
        };
        const auto until = [&](Stage s) {
            for (int i = 0; i < 400 && a.updater_->shown().stage != s; ++i) frames(1), std::this_thread::sleep_for(std::chrono::milliseconds(1));
            frames(2);
            return a.updater_->shown().stage == s;
        };
        a.paused_ = false;
        a.toMainMenu();
        a.scriptedInput_ = false;
        hands.feed(2);

        auto site = std::make_shared<Site>();
        site->newest = 12;
        open(site);
        for (int i = 0; i < 400 && (site->asked == 0 || a.updater_->busy()); ++i) frames(1), std::this_thread::sleep_for(std::chrono::milliseconds(1));
        frames(2);
        ok(site->asked == 1 && a.menus_.updateBall().w == 0.0f, "nothing shows while this is the newest");

        // With the controller; a match begun meanwhile is left alone
        site = std::make_shared<Site>();
        site->held = true;
        open(site);
        ok(until(Stage::Offered) && a.menus_.updateBall().w > 0.0f, "a newer one shows");
        for (int i = 0; i < 3; ++i) hands.press(PadButton::Up);
        for (int i = 0; i < 9; ++i) hands.press(PadButton::Left);
        hands.press(PadButton::A);
        ok(until(Stage::Loading) && a.screen_ == Screen::Start, "A loads it");
        a.startMatch(a.choice_);
        a.enterTable();
        frames(3);
        site->held = false;
        ok(until(Stage::Loaded), "it loads on during a match");
        frames(10);
        ok(site->started == 0 && a.screen_ == Screen::Playing && !a.quit_, "which goes on");
        a.toMainMenu();
        frames(10);
        ok(site->started == 0, "back home it waits");
        hands.click(a.menus_.updateBall());
        ok(until(Stage::Started) && a.quit_, "until a click: the new one runs and this one closes");
        a.quit_ = false;

        // With the mouse, straight through; it does not start, so this one goes on
        site = std::make_shared<Site>();
        site->starts = false;
        open(site);
        until(Stage::Offered);
        hands.click(a.menus_.updateBall());
        ok(until(Stage::Failed) && site->started == 1 && !a.quit_, "a new one that does not start leaves this one open");
        ok(a.menus_.updateBall().w > 0.0f && !a.toasts_.toasts().empty(), "and says so");
        hands.key(ImGuiKey_DownArrow);
        ok(a.screen_ == Screen::Start, "which can still be used");

        // With the keys; the line breaks
        a.toasts_.clear();
        site = std::make_shared<Site>();
        site->broken = true;
        open(site);
        until(Stage::Offered);
        for (int i = 0; i < 12; ++i) hands.key(ImGuiKey_UpArrow);
        for (int i = 0; i < 9; ++i) hands.key(ImGuiKey_LeftArrow);
        hands.key(ImGuiKey_Enter);
        ok(until(Stage::Failed) && site->started == 0 && !a.quit_, "a broken download changes nothing");

        a.updater_.reset();
        a.menus_.setUpdate({});
        a.toasts_.clear();
        std::filesystem::remove_all(dir, ec);
        frames(2);
        ok(a.menus_.updateBall().w == 0.0f, "gone again");
        a.scriptedInput_ = true;
    }

    void storeScreen() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "store: " + what); };
        using card::Part;
        using input::PadButton;
        using ui::StoreTab;
        using Screen = GameApp::Screen;
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "3d-pool-e2e-store";
        std::filesystem::remove_all(dir, ec);
        GameApp& a = app_;
        CardHands hands(*this);
        const AppSettings before = a.settings_;
        const auto file = store::purseFile(dir);
        const auto kept = [&] { return store::loadPurse(file).value_or(store::Purse{}); };
        a.settings_.cues = {};
        a.settings_.card = {};
        a.settings_.cloth = 0;
        a.purse_ = {};
        a.purse_.chalk = 1000;
        a.pursePath_ = file;
        a.paused_ = false;
        a.toasts_.clear();
        a.toMainMenu();
        a.scriptedInput_ = false;
        const auto layout = [&] {
            const float w = static_cast<float>(GetScreenWidth()), h = static_cast<float>(GetScreenHeight());
            const ui::StoreChoice& c = a.storeShown_;
            return ui::storeLayout(w, h, ui::uiScale(w, h), c.tab, static_cast<int>(ui::storeStrip(c.tab, c.part).size()), 0.0f);
        };
        const int stain = cues::styleIndex("bluestain"), maple = cues::styleIndex("honey");

        // With the controller, from the home screen
        hands.feed(3);
        for (int i = 0; i < 3; ++i) hands.press(PadButton::Up); // To the chips along the top
        for (int i = 0; i < 8; ++i) hands.press(PadButton::Left);
        hands.press(PadButton::Right);
        hands.press(PadButton::A);
        ok(a.screen_ == Screen::Store && a.storeShown_ == ui::StoreChoice{}, "opens from the home screen");
        ok(ui::storeNumber(a.storeShown_) == stain, "on the first cue for Chalk");
        ok(a.scene_.drawnStyle({stain, cues::Type::Play}) == stain, "which is drawn");
        hands.press(PadButton::A);
        ok(a.menus_.storeAsks() && a.purse_.chalk == 1000, "A asks before anything is spent");
        hands.press(PadButton::Right);
        ok(a.storeShown_.item == 0, "with everything else asleep");
        hands.press(PadButton::B);
        ok(!a.menus_.storeAsks() && a.screen_ == Screen::Store && a.purse_.chalk == 1000, "B closes only the small window");
        hands.press(PadButton::A);
        hands.press(PadButton::A);
        ok(a.purse_.chalk == 800 && a.purse_.bought.has(store::find("cue:bluestain:play")->thing), "A again buys it");
        ok(kept().chalk == 800 && kept().bought.has(store::find("cue:bluestain:play")->thing), "and it is written down");
        ok(a.settings_.cues == cues::CueSet{}, "but it is not in use yet");
        hands.press(PadButton::A);
        ok(!a.menus_.storeAsks() && a.settings_.cues == cues::CueSet{stain, 0, 0, 0}, "the next press uses it");
        hands.press(PadButton::A);
        ok(a.purse_.chalk == 800 && !a.menus_.storeAsks(), "one in use has nothing more to press");
        hands.press(PadButton::Right);
        ok(ui::storeNumber(a.storeShown_) == maple, "right goes on");
        hands.press(PadButton::Y);
        hands.press(PadButton::A);
        ok(a.purse_.chalk == 200 && a.purse_.bought.has(store::find("cue:honey:snooker")->thing), "Y buys all four for less");
        hands.press(PadButton::Y);
        ok(a.settings_.cues == cues::CueSet{maple, maple, maple, maple}, "and then uses all four");
        hands.press(PadButton::Right);
        hands.press(PadButton::Down);
        ok(a.storeShown_ == ui::StoreChoice{StoreTab::Cues, 1, 2}, "down goes through the types");
        hands.press(PadButton::Y);
        ok(a.menus_.storeAsks(), "too little Chalk is told");
        hands.press(PadButton::A);
        ok(a.purse_.chalk == 200 && kept().chalk == 200, "and buys nothing");
        if (a.menus_.storeAsks()) hands.press(PadButton::B);
        ok(!a.menus_.storeAsks() && a.screen_ == Screen::Store, "and goes away");
        a.storeShown_ = *ui::storeAt(StoreTab::Cues, 0, cues::styleIndex("ember"));
        hands.press(PadButton::A);
        hands.press(PadButton::Y);
        ok(!a.menus_.storeAsks() && a.purse_.chalk == 200, "Golden Eights are not Chalk");
        a.storeShown_ = *ui::storeAt(StoreTab::Cues, 0, cues::styleIndex("crown"));
        hands.press(PadButton::A);
        ok(!a.menus_.storeAsks() && a.settings_.cues[0] == maple, "what is won is not sold");

        // The other tabs
        hands.press(PadButton::R1);
        ok(a.storeShown_ == ui::StoreChoice{StoreTab::Card, 0, 0}, "R1 goes to the next tab");
        const card::Look plain = a.settings_.card;
        hands.press(PadButton::X);
        ok(a.screen_ == Screen::Card && a.cardShown_ == ui::CardChoice{Part::Frame, card::itemIndex(Part::Frame, "walnut")} && a.settings_.card == plain, "X shows it on the card");
        hands.press(PadButton::B);
        ok(a.screen_ == Screen::Store && a.storeShown_.tab == StoreTab::Card, "and B leads back to the store");
        hands.press(PadButton::X);
        hands.press(PadButton::Right); // From the frame to the next
        hands.press(PadButton::R1);
        ok(a.screen_ == Screen::Store && ui::storeNumber(a.storeShown_) == card::itemIndex(Part::Frame, "rail"), "R1 leads there too, on what the card showed");
        hands.press(PadButton::R1);
        frames(6);
        ok(a.storeShown_.tab == StoreTab::Tables && a.clothDrawn_ == career::lookIndex("olive"), "the table wears the cloth on show");
        hands.press(PadButton::Right);
        ok(a.clothDrawn_ == career::lookIndex("sand"), "and the next one");
        a.purse_.bought.add("cloth:sand");
        hands.press(PadButton::A);
        ok(a.settings_.cloth == career::lookIndex("sand"), "an owned one is used");
        hands.press(PadButton::Right);
        hands.press(PadButton::R1);
        frames(2);
        ok(a.storeShown_.tab == StoreTab::Sets && a.clothDrawn_ == career::lookIndex("sand"), "off the tab the table has its own again");
        for (int i = 0; i < 3; ++i) hands.press(PadButton::L1);
        ok(a.storeShown_.tab == StoreTab::Cues, "L1 goes back");
        hands.press(PadButton::B);
        ok(a.screen_ == Screen::Start, "B goes home");

        // From the cues and from the card, with keys and the mouse
        a.scriptedPad_.reset();
        hands.raw.connected = false;
        frames(3);
        a.openCues();
        frames(3);
        a.cueShown_ = {cues::styleIndex("jade"), cues::Type::Break};
        frames(2);
        hands.key(ImGuiKey_Enter);
        ok(a.screen_ == Screen::Store && a.storeShown_ == *ui::storeAt(StoreTab::Cues, 1, cues::styleIndex("jade")), "the cues lead to the one they show");
        hands.key(ImGuiKey_Enter);
        ok(a.menus_.storeAsks(), "Enter asks");
        hands.click({4.0f, 4.0f, 2.0f, 2.0f});
        ok(!a.menus_.storeAsks() && a.screen_ == Screen::Store, "a click beside the window closes it");
        hands.click(layout().buy);
        ok(a.menus_.storeAsks(), "the button asks");
        const float w0 = static_cast<float>(GetScreenWidth()), h0 = static_cast<float>(GetScreenHeight()), s0 = ui::uiScale(w0, h0);
        const ui::UiRect window = ui::Menus::storeWindow(w0, h0, s0);
        const ui::UiRect yes{window.x + 60.0f * s0, window.bottom() - 80.0f * s0, 120.0f * s0, 40.0f * s0};
        { std::ofstream(dir / "file") << "x"; }
        a.pursePath_ = dir / "file" / "chalk.ini"; // In no folder: it cannot be written
        hands.click(yes);
        ok(a.purse_.chalk == 200 && !a.purse_.bought.has(store::find("cue:jade:break")->thing) && !a.toasts_.toasts().empty(), "what cannot be saved is not sold, and it is said");
        a.pursePath_ = file;
        hands.click(layout().buy);
        hands.click(yes);
        ok(a.purse_.chalk == 0 && a.purse_.bought.has(store::find("cue:jade:break")->thing), "and the window's buys it");
        hands.click(layout().buy);
        ok(a.settings_.cues[1] == cues::styleIndex("jade"), "now the button uses it");
        hands.key(ImGuiKey_Tab);
        hands.click(layout().parts[3]);
        ok(a.storeShown_ == ui::StoreChoice{StoreTab::Card, 3, 0}, "a part by mouse");
        hands.click(layout().tabs[3]);
        ok(a.storeShown_.tab == StoreTab::Sets, "a tab by mouse");
        hands.click(layout().strip[2]);
        ok(a.storeShown_.item == 2, "an item by mouse");
        hands.click(layout().home);
        ok(a.screen_ == Screen::Cues, "Back leads to the cues it came from");
        a.openStore(*ui::storeAt(StoreTab::Cues, 2, cues::styleIndex("ember")));
        frames(2);
        hands.key(ImGuiKey_T);
        ok(a.screen_ == Screen::Playing && a.trying_ == cues::Choice{cues::styleIndex("ember"), cues::Type::Jump} && a.mc_.isPractice(), "T tries a cue that is not owned");
        a.toMainMenu();
        a.openStore(*ui::storeAt(StoreTab::Tables, 0, career::lookIndex("midnight")));
        frames(2);
        hands.key(ImGuiKey_T);
        ok(a.screen_ == Screen::Playing && a.clothDrawn_ == career::lookIndex("midnight") && a.settings_.cloth == career::lookIndex("sand"), "and a cloth");
        a.settings_.cloth = career::lookIndex("sand"); // From the pause menu
        a.wearCloth();
        ok(a.clothDrawn_ == career::lookIndex("sand"), "one picked while another is tried is put on");
        a.toMainMenu();
        a.openCard();
        frames(2);
        hands.key(ImGuiKey_RightArrow);
        hands.key(ImGuiKey_S);
        ok(a.screen_ == Screen::Store && a.storeShown_ == ui::StoreChoice{StoreTab::Card, 0, 0}, "the card leads to the item it shows");
        hands.key(ImGuiKey_T);
        ok(a.screen_ == Screen::Card, "T goes back to it");
        a.goBack();
        ok(a.screen_ == Screen::Start, "and from there it is one step home");

        // Every label has room in a small window
        const int w = GetScreenWidth(), h = GetScreenHeight();
        const text::Language language = text::language();
        SetWindowSize(1024, 576);
        frames(40, 0.03);
        for (const text::Language l : {text::Language::English, text::Language::Chinese}) {
            a.newLanguage_ = l;
            frames(3);
            const float s = a.gui_.scale(), pad = 28.0f * s;
            const auto fits = [&](ImFont* font, float size, float room, const char* label) {
                ok(ui::theme::textWidth(font, size * s, label) <= room, std::string("room for \"") + label + "\" at 1024x576");
            };
            for (int t = 0; t < ui::kStoreTabs; ++t) {
                a.storeShown_ = {static_cast<StoreTab>(t), 0, 0};
                const ui::StoreLayout at = layout();
                fits(a.gui_.body(), 23.0f, at.tabs[static_cast<std::size_t>(t)].w - pad, ui::storeTabName(static_cast<StoreTab>(t)));
                fits(a.gui_.bold(), 25.0f, at.look.w - pad, t == 1 ? tr("See on my card  (T)") : tr("Try on table  (T)"));
                fits(a.gui_.bold(), 27.0f, at.buy.w - pad, tr("With the Steam version"));
                for (int p = 0; p < std::max(1, ui::storeParts(static_cast<StoreTab>(t))); ++p) {
                    if (!at.parts.empty())
                        fits(a.gui_.body(), 24.0f, at.parts[static_cast<std::size_t>(p)].w - pad, t == 0 ? cues::typeName(static_cast<cues::Type>(p)) : card::partName(static_cast<Part>(p)));
                    for (const int n : ui::storeStrip(static_cast<StoreTab>(t), p)) {
                        const ui::StoreView v = ui::storeView(a.holdings(), a.settings_, *ui::storeAt(static_cast<StoreTab>(t), p, n));
                        fits(a.gui_.display(76.0f * s), 56.0f, at.name.w, v.name.c_str()); // The largest names shrink a little
                        fits(a.gui_.bold(), 24.0f, at.buy.w - pad, v.use.c_str());
                        fits(a.gui_.body(), 17.0f, at.strip[0].w - 32.0f * s, v.how.c_str());
                    }
                }
            }
        }
        a.newLanguage_ = language;
        SetWindowSize(w, h);
        frames(40, 0.03);
        const int mine = kept().chalk;
        a.pursePath_ = file;
        a.keepNothing();
        a.setUpStorePicture();
        a.savePurse();
        ok(a.purse_.chalk != mine && kept().chalk == mine, "a sample picture leaves the player's file alone");
        std::filesystem::remove_all(dir, ec);
        a.settings_ = before;
        a.purse_ = {};
        a.pursePath_.clear();
        a.toasts_.clear();
        a.scriptedInput_ = true;
        a.startMatch(a.choice_);
        a.enterTable();
        frames(3);
    }

    void unfinishedMatch() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "unfinished match: " + what); };
        using input::PadButton;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto press = [&](PadButton b) {
            for (const bool down : {true, false}) {
                raw.set(b, down);
                std::remove_reference_t<decltype(*app_.scriptedPad_)> all{};
                all[0] = raw;
                app_.scriptedPad_ = all;
                frames(2);
            }
        };
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "3d-pool-e2e-match";
        std::filesystem::remove_all(dir, ec);
        const auto file = moments::savedMatchFile(dir);
        app_.matchFile_ = moments::MatchFile(file);
        app_.saved_.reset();
        app_.keepMatches_ = true;
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        const ui::StartChoice home = app_.choice_;
        ui::StartChoice c{};
        c.play = PlayMode::VsAI;
        c.ai = AIDifficulty::Easy;
        c.bestOf = 1;
        app_.startMatch(c);
        frames(3);
        ok(!app_.saved_, "nothing is kept before the first shot");
        const auto shoot = [&] {
            const bool there = app_.playOn([&] { return app_.humanPlacing() || app_.humanCanShoot(); }, 400000);
            app_.autoPlaceCueBall();
            ShotInput s{};
            s.aimYaw = app_.stroke_.aimYaw();
            s.cueSpeed = 3.0;
            return there && app_.mc_.executeShot(s);
        };
        ok(shoot(), "the break is played");
        frames(3);
        app_.toMainMenu(); // With the balls running
        frames(3);
        const net::Bytes left = net::pack(app_.mc_.snapshot());
        ok(app_.saved_ && app_.mc_.phase() != TurnPhase::Simulating, "leaving plays the shot out and keeps the match");
        ok(app_.matchFile_.settled(), "it is written");
        const auto read = app_.matchFile_.load();
        ok(read && net::pack(read->at.now) == left, "and the file holds the same table");

        app_.startMatch(c); // The same from the Cues screen, as when the window is closed there
        app_.enterTable();
        frames(3);
        const bool again = shoot();
        frames(3);
        app_.paused_ = true;
        app_.openCues();
        frames(2);
        const bool rolling = app_.mc_.phase() == TurnPhase::Simulating;
        app_.putMatchAway();
        ok(again && rolling && app_.saved_ && app_.mc_.phase() != TurnPhase::Simulating && net::pack(app_.saved_->at.now) == net::pack(app_.mc_.snapshot()),
           "closing the game on the Cues screen does not take a shot back");
        app_.goBack();
        app_.toMainMenu();
        app_.saved_ = read;

        app_.startMatch(c); // Killed while the balls run: the same shot goes on when it is opened again
        app_.enterTable();
        frames(3);
        const bool struck = shoot();
        frames(3);
        app_.matchFile_.settled();
        const auto killed = app_.matchFile_.load();
        const auto finish = [&] {
            app_.playOn([&] { return app_.mc_.phase() != TurnPhase::Simulating; }, 4000);
            return net::pack(app_.mc_.snapshot());
        };
        const net::Bytes should = finish();
        ok(struck && killed && killed->shot, "the shot is written down while the balls run");
        app_.toMainMenu();
        app_.saved_ = killed;
        app_.resumeSavedMatch();
        ok(app_.mc_.phase() == TurnPhase::Simulating && finish() == should, "a killed game takes no shot back");
        app_.toMainMenu();
        app_.saved_ = read;

        app_.startMatch(c); // Pressed by mistake
        app_.enterTable();
        frames(3);
        app_.toMainMenu();
        ok(app_.saved_ && net::pack(app_.saved_->at.now) == left, "a match without a shot takes nothing away");
        app_.saved_ = read; // As after starting the game again
        app_.scriptedInput_ = false;
        frames(3);
        for (int i = 0; i < 10; ++i) press(PadButton::Up);
        press(PadButton::Down);
        press(PadButton::Right); // The card has one button only
        app_.mc_.setLive(false);
        press(PadButton::A);
        ok(app_.screen_ == GameApp::Screen::Playing && app_.keeper_.started() && app_.mc_.config().playMode == PlayMode::VsAI, "A on the card goes on with it");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        app_.resumeSavedMatch();
        ok(net::pack(app_.mc_.snapshot()) == left, "with the same table and score");
        const bool over = app_.playOn([&] {
            app_.keepMatch();
            return app_.mc_.phase() == TurnPhase::MatchOver;
        }, 400000, AIDifficulty::Pro);
        ok(over && !app_.saved_ && !app_.matchFile_.load() && !std::filesystem::exists(file, ec), "once it is over it is gone, and its file");
        std::filesystem::remove_all(dir, ec);
        app_.matchFile_ = moments::MatchFile();
        app_.keepMatches_ = false;
        app_.choice_ = home;
        app_.screen_ = GameApp::Screen::Playing;
        app_.startMatch(app_.choice_);
        frames(2);
    }

    // Practice: the pause menu's Move balls with a controller, then with the keys' way out
    void movingBalls() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "moving balls: " + what); };
        using input::PadButton;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int n) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(n);
        };
        const auto press = [&](PadButton b) {
            raw.set(b, true);
            feed(2);
            raw.set(b, false);
            feed(2);
        };
        ui::StartChoice c = app_.choice_;
        c.play = PlayMode::FreePractice;
        app_.startMatch(c);
        app_.autoPlaceCueBall();
        app_.cam_.setMode(input::CameraMode::CueAim);
        app_.paused_ = false; // The last stage unplugged its controller
        app_.scriptedInput_ = false;
        feed(3);
        ok(!app_.paused_ && app_.humanCanShoot() && app_.canMoveBalls(), "practice is open");
        press(PadButton::Menu);
        ok(app_.paused_, "the pause menu");
        press(PadButton::Down); // From Resume to the two buttons under it
        press(PadButton::Right);
        press(PadButton::A);
        ok(app_.hand_.active() && !app_.paused_, "Move balls starts from there");
        ok(app_.cam_.mode() == input::CameraMode::TopDown && !app_.humanCanShoot(), "seen from above, with no shot meanwhile");
        if (!app_.hand_.active()) app_.startMovingBalls();
        const auto cue = [&] { return app_.mc_.table().cueBall().pos; };
        const Vec3 was = cue();
        // The view settles first: the stick moves the ball along the screen, not along the table
        const auto screenRight = [&] {
            const auto& pose = app_.cam_.pose();
            const Vec2 ahead{pose.target.x - pose.position.x, pose.target.z - pose.position.z};
            return Vec2{-ahead.z, ahead.x} * (1.0 / std::max(1e-9, ahead.length()));
        };
        Vec2 right = screenRight();
        for (const double end = GetTime() + 20.0; GetTime() < end;) {
            feed(5);
            const Vec2 now = screenRight();
            const double turned = std::hypot(now.x - right.x, now.z - right.z);
            right = now;
            if (turned < 1e-4) break;
        }
        const auto across = [&] { return (cue().x - was.x) * right.x + (cue().z - was.z) * right.z; };
        press(PadButton::A);
        ok(app_.hand_.held() == kCueBallId, "A picks up the ball under the pointer");
        raw.rightX = 1.0f;
        for (const double end = GetTime() + 10.0; across() < 0.1 && GetTime() < end;) feed(1); // As far on a fast PC as on a slow one
        raw.rightX = 0.0f;
        feed(2);
        const Vec3 there = cue();
        ok(across() > 0.05 && across() > 0.95 * (there - was).length(), "the stick carries it, to the right on the screen");
        press(PadButton::A);
        ok(app_.hand_.held() < 0 && (cue() - there).length() < 1e-9, "A puts it down");
        press(PadButton::A);
        raw.rightX = -1.0f;
        feed(10);
        raw.rightX = 0.0f;
        feed(2);
        ok((cue() - there).length() > 0.01, "and again");
        press(PadButton::B);
        ok(app_.hand_.active() && app_.hand_.held() < 0 && (cue() - there).length() < 1e-9, "B puts it back");
        press(PadButton::B);
        ok(!app_.hand_.active() && !app_.paused_ && app_.humanCanShoot(), "B again: ready to shoot");
        ok(app_.cam_.mode() == input::CameraMode::CueAim, "in the view from before");

        // Keep this position, spoil it, and get it back
        ok(app_.mc_.moveBallInPractice(3, {0.3, -0.2}), "a ball leaves the rack, so it is a position");
        const char* label = tr("Saved positions");
        const auto toRow = [&] {
            for (int i = 0; i < 12; ++i) {
                const ImGuiContext& g = *ImGui::GetCurrentContext();
                if (g.NavWindow != nullptr && g.NavId == g.NavWindow->GetID(label)) return true;
                press(PadButton::Down);
            }
            return false;
        };
        press(PadButton::Menu);
        ok(toRow(), "the saved positions can be reached");
        press(PadButton::A);
        ok(app_.showPositions_, "and open");
        press(PadButton::Up); // From Close to the lower row, and the upper one
        for (int i = 0; i < 6 && !app_.positions_.at(0) && !app_.positions_.at(1) && !app_.positions_.at(2); ++i) {
            press(PadButton::Up);
            press(PadButton::A);
        }
        int kept = -1;
        for (int i = 0; i < moments::PositionBook::kPlaces; ++i)
            if (app_.positions_.at(i)) kept = i;
        ok(kept >= 0, "A on an empty place keeps the balls");
        press(PadButton::B);
        ok(!app_.showPositions_ && app_.paused_, "B closes only the sheet");
        press(PadButton::B);
        const Vec3 lay = cue();
        app_.mc_.moveBallInPractice(kCueBallId, {-0.3, 0.7});
        ok((cue() - lay).length() > 0.05, "the ball is elsewhere");
        if (kept >= 0) app_.playPosition(kept);
        feed(2);
        ok((cue() - lay).length() < 1e-9, "the picture puts it back (" + std::to_string((cue() - lay).length() * 1000.0) + " mm away)");
        ok(!app_.paused_ && app_.mc_.isPractice(), "and play goes on in Practice");

        // From a match, which waits meanwhile
        app_.positions_ = {};
        app_.startMatch(app_.choice_);
        app_.autoPlaceCueBall();
        app_.keepPosition(1);
        ok(!app_.positions_.at(1), "a rack before the break is no position");
        ShotInput smash{};
        smash.cueSpeed = 8.0;
        app_.mc_.executeShot(smash);
        for (int i = 0; i < 60 * 40 && app_.mc_.phase() == TurnPhase::Simulating; ++i) app_.mc_.update(1.0 / 60.0);
        for (int i = 0; i < 60 * 60 && !moments::canKeepPosition(app_.mc_); ++i) {
            if (app_.mc_.phase() == TurnPhase::BreakDecision && app_.myTurn()) app_.mc_.applyBreakChoice(BreakChoice::Play);
            app_.mc_.update(1.0 / 60.0);
        }
        app_.keepPosition(1);
        ok(app_.positions_.at(1).has_value(), "one from the middle of a match");
        const int left = ui::ballsLeft(app_.mc_.table());
        app_.playPosition(1);
        feed(2);
        ok(app_.mc_.isPractice() && ui::ballsLeft(app_.mc_.table()) == left, "is played in practice");
        app_.positions_ = {};
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        frames(2);
        app_.startMatch(app_.choice_);
        frames(2);
    }

    void training() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "training: " + what); };
        // The aimed shot, run to rest and past the pause after it
        const auto play = [&](double speed, double tipY, double offM, bool wait = true) {
            const auto& w = app_.mc_.table().cueBall().pos;
            const Vec2 at = app_.exercise_->layout().aimAt;
            ShotInput s{};
            s.aimYaw = std::atan2(at.x + offM - w.x, -(at.z - w.z));
            s.cueSpeed = speed;
            s.tipOffsetY = tipY;
            s.elevationDeg = app_.mc_.geometry().computeMinCueElevationDeg(app_.mc_.table(), s.aimYaw);
            if (!app_.mc_.executeShot(s)) return false;
            frames(2);
            for (int i = 0; i < 60 * 40 && app_.mc_.phase() == TurnPhase::Simulating; ++i) {
                app_.mc_.update(1.0 / 60.0);
                if (i % 60 == 0) frames(1);
            }
            frames(1);
            if (!app_.exercise_->waiting() || app_.humanCanShoot()) return false;
            if (wait) frames(12, 0.25);
            return true;
        };
        app_.scriptedInput_ = true;
        app_.paused_ = false;
        app_.openTraining();
        frames(3);
        ok(app_.screen_ == GameApp::Screen::Training && app_.settings_.trainingOffered, "the list opens, and the home screen's card is answered");
        app_.startExercise(0);
        app_.enterTable();
        frames(3);
        ok(app_.humanCanShoot() && app_.mc_.phase() == TurnPhase::Aiming, "a lesson starts at the table");
        ok(play(1.5, 0.0, 0.6) && !app_.trainingResult_ && app_.humanCanShoot(), "a miss puts the balls back");
        ok(play(1.8, 0.0, 0.0) && app_.trainingResult_ && app_.trained_.lessonsDone() == 1, "a good shot finishes the lesson");
        ok(app_.overlayOpen(), "the result is on the screen");
        app_.startExercise(ui::nextExercise(0));
        frames(3);
        ok(app_.inLesson() && !app_.trainingResult_ && app_.humanCanShoot(), "on to the next lesson");
        app_.skipLesson();
        frames(2);
        ok(app_.exercise_->session().id() == 2, "a lesson can be skipped");
        app_.trained_ = {};
        app_.startExercise(0);
        frames(3);
        ok(play(1.8, 0.0, 0.0, false) && !app_.trainingResult_, "a good shot, with the result still to come");
        app_.skipLesson();
        frames(2);
        ok(app_.exercise_->session().id() == 1 && app_.trained_.lessonsDone() == 1, "moving on at once keeps the lesson done");
        app_.mc_.concedeFrame();
        ok(app_.mc_.phase() == TurnPhase::MatchOver && app_.canRestart(), "an exercise can be tried again even with its rack over");
        app_.startExercise(training::kLessons);
        frames(3);
        for (int i = 0; i < training::kTries; ++i) ok(play(1.8, -0.1, i == 1 ? 0.5 : 0.0), "drill try " + std::to_string(i + 1));
        ok(app_.trainingResult_ && app_.trainingResult_->score == 4 && app_.trainingResult_->news, "the drill counts four of five");
        ok(app_.trained_.stars() == 2, "and is worth two stars");

        // The same way round with a controller alone
        using input::PadButton;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int n) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(n);
        };
        const auto press = [&](PadButton b) {
            raw.set(b, true);
            feed(2);
            raw.set(b, false);
            feed(2);
        };
        app_.scriptedInput_ = false;
        app_.screen_ = GameApp::Screen::Start;
        app_.choice_ = ui::StartChoice{};
        app_.settings_.trainingOffered = false;
        feed(3);
        for (int i = 0; i < 10; ++i) press(PadButton::Up); // Up to the chips from wherever it was
        press(PadButton::Down);
        press(PadButton::A);
        ok(app_.inLesson() && app_.exercise_->session().id() == 0 && app_.settings_.trainingOffered, "A on the new player's card starts lesson 1");
        press(PadButton::View);
        ok(app_.inLesson() && app_.exercise_->session().id() == 1, "the View button skips a lesson");
        app_.openTraining();
        feed(3);
        press(PadButton::Up);
        press(PadButton::Right);
        press(PadButton::A);
        ok(app_.exercise_ && app_.exercise_->session().id() == training::kLessons, "the list is walked and started");
        app_.startExercise(0);
        feed(3);
        ok(play(1.8, 0.0, 0.0) && app_.trainingResult_, "a lesson done again");
        press(PadButton::A);
        ok(app_.inLesson() && app_.exercise_->session().id() == 1 && !app_.trainingResult_, "A goes on to the next lesson");
        app_.openTraining();
        feed(3);
        press(PadButton::B);
        ok(app_.screen_ == GameApp::Screen::Start, "B goes back home");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        frames(2);
        app_.startMatch(app_.choice_);
        frames(3);
        ok(!app_.exercise_ && !app_.trainingResult_ && app_.mc_.phase() != TurnPhase::Aiming, "a match afterwards is a match");
    }

    // A room, a match and its end against a friend in this process, over a real line and through the
    // same screens a player uses
    void online() {
        const auto ok = [&](bool good, const std::string& what) { check(mode_, good, "online: " + what); };
        using input::PadButton;
        using Stage = net::FriendMatch::Stage;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto feed = [&](int n) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(n);
        };
        const auto press = [&](PadButton b) {
            raw.set(b, true);
            feed(2);
            raw.set(b, false);
            feed(2);
        };
        // The line takes real time, the match its own: on a slow machine a shot is far from over when the seconds are
        const auto wait = [&](const auto& done, double seconds, double dt = 1.0 / 60.0) {
            double played = 0.0;
            for (const double end = GetTime() + seconds; !done() && (GetTime() < end || played < seconds); played += dt) frames(1, dt);
            return done();
        };
        const auto write = [&](const char* str) {
            ImGui::GetIO().AddInputCharactersUTF8(str);
            frames(2);
        };
        const std::string nameBefore = app_.settings_.onlineName;
        app_.scriptedInput_ = false;
        app_.screen_ = GameApp::Screen::Start;
        app_.choice_ = ui::StartChoice{};
        app_.openOnline();
        frames(3);
        write("k4-0i2");
        ok(app_.onlineChoice_.code == "K42", "a code is typed without choosing the boxes first");
        app_.onlineChoice_.code.clear();
        feed(3);
        for (int i = 0; i < 4; ++i) press(PadButton::Up);
        press(PadButton::A);
        ok(app_.screen_ == GameApp::Screen::Room && app_.online_, "A makes a room");
        ok(wait([&] { return !app_.hostLine_->code().empty(); }, 5.0), "the room has a code");
        checkViewport("room");
        app_.bot_ = std::make_unique<FriendBot>(std::make_unique<net::GuestLine>(app_.hostLine_->code(), std::nullopt), "Kai");
        ok(wait([&] { return app_.online_->stage() == Stage::Room; }, 8.0) && app_.friendName() == "Kai", "the friend comes in with the code");
        press(PadButton::A);
        ok(wait([&] { return app_.screen_ == GameApp::Screen::Playing; }, 5.0) && app_.online_->stage() == Stage::Playing, "both ready: the match starts");
        frames(3);
        ok(app_.entranceOn() && app_.friendCard(app_.mc_.config().ruleset).look[0] == card::itemIndex(card::Part::Frame, "porcelain"), "with both players' cards");
        ok(app_.mc_.shotClockRemaining() == app_.mc_.config().shotClockSeconds, "and no clock running");
        press(PadButton::A);
        ok(!app_.entranceOn() && !app_.paused_, "which a button ends");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        frames(3);
        ok(app_.paused_, "a controller that goes away opens the menu");
        app_.paused_ = false;

        constexpr double kFast = 1.0 / 20.0; // Three steps of the match for one picture
        AIPlayer me;
        me.configure(AIDifficulty::Medium, 3);
        GameApp& a = app_;
        int mine = 0, theirs = 0;
        bool cueSeen = false, moved = false, friendsCue = false;
        TurnPhase before = a.mc_.phase();
        const auto watch = [&] {
            const TurnPhase now = a.mc_.phase();
            if (now == TurnPhase::Simulating && before != now) ++(a.mc_.activePlayer() == a.online_->seat() ? mine : theirs);
            before = now;
            if (!a.theirTurn()) return;
            cueSeen = cueSeen || (a.theirCue().cueOut && a.buildHud().opponentTurn && !a.humanCanShoot());
            if (a.theirCue().cueOut) {
                const cues::Choice c = a.cueInHand(true);
                friendsCue = c.style == a.bot_->line().cues()[static_cast<std::size_t>(c.type)] && a.scene_.drawnStyle(c) == c.style && c.style != 0;
            }
        };
        const auto play = [&] {
            const auto& r = a.mc_.rulesState();
            if (!a.myTurn()) return;
            if (isPlacement(r.phase)) a.act(MatchAction::place(me.planCuePlacement(a.mc_.ruleset(), r, a.mc_.table())));
            else if (r.phase == TurnPhase::BreakDecision) a.act(MatchAction::of(MatchAction::Kind::Break, static_cast<int>(me.chooseBreakChoice(a.mc_.ruleset(), r, a.mc_.table()))));
            else if (r.phase == TurnPhase::Aiming) {
                const auto plan = me.plan(a.mc_.ruleset(), a.mc_.physics(), r, a.mc_.table());
                a.act(MatchAction::play(plan.shot, plan.calledPocket));
            }
        };
        double played = 0.0; // As in wait
        for (const double end = GetTime() + 60.0; (GetTime() < end || played < 60.0) && !((mine > 0 && theirs > 0) || isFrameEndPhase(a.mc_.phase()));) {
            play();
            frames(1, kFast);
            played += kFast;
            watch();
            if (a.theirTurn() && before == TurnPhase::Simulating && !moved) { // Their balls roll on under a menu
                const Vec3 was = a.mc_.table().cueBall().pos;
                a.paused_ = true;
                frames(6);
                moved = moved || (a.mc_.table().cueBall().pos - was).length() > 1e-6;
                a.paused_ = false;
            }
        }
        ok(mine > 0 && theirs > 0, "both take shots");
        ok(friendsCue && a.theirCues() == a.bot_->line().cues(), "the friend's own cue is seen");
        ok(cues::CueSet(a.bot_->line().friendCues()) == a.myCues(), "and they see the player's");
        ok(cueSeen, "the friend's cue is seen, and the player can not shoot then");
        ok(moved, "a menu does not stop the friend");
        a.paused_ = true;
        a.openCues();
        frames(2);
        ok(a.screen_ == GameApp::Screen::Cues && !a.cuesMatchLine().empty(), "the Cues screen says how the match stands");
        a.goBack();
        a.paused_ = false;
        ok(wait([&] { return a.mc_.phase() != TurnPhase::Simulating && a.bot_->match().phase() != TurnPhase::Simulating &&
                             net::pack(a.mc_.snapshot()) == net::pack(a.bot_->match().snapshot()); }, 30.0, kFast), "both tables are the same");
        ok(a.online_->corrections() == 0, "without a correction");

        a.paused_ = true;
        a.openCues();
        a.bot_.reset(); // As if their PC was switched off
        ok(wait([&] { return a.online_->lost(); }, 15.0), "a friend who is gone is noticed");
        frames(2);
        ok(a.screen_ == GameApp::Screen::Playing && !a.paused_, "also on the Cues screen, which makes way for the table");
        a.screen_ = GameApp::Screen::Playing;
        a.paused_ = false;
        frames(2);
        ok(a.onlinePanelOpen() && !a.myTurn(), "the match waits");
        a.scriptedInput_ = false;
        feed(3);
        press(PadButton::Left); // The first press after a mouse only shows the marker
        press(PadButton::A);
        ok(!a.onlinePanelOpen() && a.online_, "A keeps waiting");
        a.askLeave_ = true;
        feed(3);
        press(PadButton::B);
        ok(!a.askLeave_ && !a.paused_ && a.online_, "B stays in the match");
        a.askLeave_ = true;
        feed(3);
        press(PadButton::Right);
        press(PadButton::A);
        ok(!a.online_ && a.screen_ == GameApp::Screen::Start, "and leaving goes home");

        // The other way round: into a friend's room
        auto line = std::make_unique<net::HostLine>(std::nullopt);
        net::HostLine* door = line.get();
        auto host = net::FriendMatch::host(std::move(line), "Mia", ui::matchConfig(app_.choice_, 4));
        MatchController there;
        const auto both = [&](const auto& done, double seconds) {
            return wait([&] { host->update(1.0 / 60.0, there); return done(); }, seconds);
        };
        ok(both([&] { return !door->code().empty(); }, 5.0), "a friend has a room");
        app_.openOnline();
        feed(2);
        app_.scriptedPad_.reset();
        frames(2);
        write(door->code().c_str());
        feed(3);
        for (int i = 0; i < 4; ++i) press(PadButton::Up);
        press(PadButton::Down);
        press(PadButton::A);
        ok(both([&] { return app_.online_ && app_.online_->stage() == Stage::Room; }, 8.0) && app_.friendName() == "Mia", "their code leads there");
        host->leave();
        ok(wait([&] { return !app_.online_ && app_.screen_ == GameApp::Screen::Online; }, 5.0), "their leaving closes it");
        press(PadButton::B);
        ok(app_.screen_ == GameApp::Screen::Start, "B goes back home from there");
        app_.scriptedPad_.reset();
        app_.scriptedInput_ = true;
        app_.settings_.onlineName = nameBefore;
        frames(2);
        app_.startMatch(app_.choice_);
        frames(3);
    }

    // Flushed at once, so a run that is cut off says how far it got
    void frames(int n, double dt = 1.0 / 60.0) {
        for (int i = 0; i < n && !WindowShouldClose(); ++i) step(dt);
    }
    void step(double dt) {
        const double t0 = GetTime();
        app_.frame(dt, true);
        app_.frameMs_.push_back((GetTime() - t0) * 1000.0);
    }

    void checkViewport(const std::string& when) {
        const int rw = GetRenderWidth(), rh = GetRenderHeight();
        const ImVec2 d = ImGui::GetIO().DisplaySize;
        check(viewport_, rw > 0 && rh > 0, when + ": non-empty framebuffer");
        check(viewport_, app_.lastViewportW_ == rw && app_.lastViewportH_ == rh, when + ": render targets synced");
        check(viewport_, std::lround(d.x) == GetScreenWidth() && std::lround(d.y) == GetScreenHeight(),
              when + ": ImGui display size synced");
    }

    static int ballsOnTable(const TableState& t) {
        int n = 0;
        for (const auto& b : t.balls)
            if (isOnTable(b)) ++n;
        return n;
    }

    void modes() {
        struct M {
            GameRulesetType type;
            int balls;
        };
        const M list[] = {{GameRulesetType::Heyball, 16}, {GameRulesetType::NineBall, 10}, {GameRulesetType::Snooker, 22}, {GameRulesetType::ChineseNineBall, 10}, {GameRulesetType::AmericanEightBall, 16}};
        for (const auto& m : list) {
            ui::StartChoice c{};
            c.chineseNine = m.type == GameRulesetType::ChineseNineBall;
            c.americanEight = m.type == GameRulesetType::AmericanEightBall;
            c.mode = c.chineseNine ? GameRulesetType::NineBall : c.americanEight ? GameRulesetType::Heyball : m.type;
            app_.startMatch(c);
            frames(12);
            check(mode_, app_.sceneReady_, std::string(rulesetDisplayName(m.type)) + ": renderer rebuilt");
            check(mode_, app_.mc_.ruleset().type() == m.type, std::string(rulesetDisplayName(m.type)) + ": ruleset active");
            check(mode_, ballsOnTable(app_.mc_.table()) == m.balls,
                  std::string(rulesetDisplayName(m.type)) + ": rack has " + std::to_string(m.balls) + " balls");
        }
        ui::StartChoice c{};
        c.mode = GameRulesetType::Snooker;
        app_.startMatch(c);
        frames(8);
        check(mode_, app_.mc_.geometry().spec().outerLength > 3.0, "Snooker: the full-size 12-ft table");
        check(mode_, app_.scene_.shaderCompiles() == 1, "changing mode or table keeps the compiled shader (no freeze)");
    }

    // The second player's foul with a controller: Y is the camera, and must not answer the question too
    void foulQuestion() {
        ui::StartChoice c{};
        c.mode = GameRulesetType::Snooker;
        app_.paused_ = false;
        app_.screen_ = GameApp::Screen::Playing;
        app_.startMatch(c);
        ShotInput s{};
        s.aimYaw = 3.0; // Away from the reds: a miss
        s.cueSpeed = 0.6;
        const bool played = app_.playOn([&] { return app_.humanPlacing() || app_.humanCanShoot(); }, 40000);
        app_.autoPlaceCueBall();
        check(mode_, played && app_.mc_.executeShot(s) && app_.playOn([&] { return app_.mc_.phase() == TurnPhase::FoulDecision; }, 400000), "foul question: it is asked");
        app_.scriptedInput_ = false;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::Xbox;
        const auto press = [&](input::PadButton b) {
            for (const bool down : {true, false}) {
                raw.set(b, down);
                input::PadRaws all{};
                all[0] = raw;
                app_.scriptedPad_ = all;
                frames(3);
            }
        };
        press(input::PadButton::Down);
        const auto view = app_.cam_.mode();
        press(input::PadButton::Y);
        press(input::PadButton::X);
        check(mode_, app_.mc_.phase() == TurnPhase::FoulDecision && app_.cam_.mode() != view, "foul question: Y changes the camera and answers nothing");
        press(input::PadButton::A);
        check(mode_, app_.mc_.phase() != TurnPhase::FoulDecision, "foul question: A answers it");
        app_.scriptedPad_.reset();
        frames(2);
        app_.paused_ = false; // Unplugging it pauses the game
        app_.cam_.setMode(input::CameraMode::CueAim);
    }

    // A break that falls short: the panel opens, and choosing goes on with the match
    void weakBreak() {
        ui::StartChoice c{};
        c.mode = GameRulesetType::NineBall;
        c.chineseNine = true;
        app_.startMatch(c);
        app_.autoPlaceCueBall();
        app_.aimAtRack();
        ShotInput soft{};
        soft.aimYaw = app_.stroke_.aimYaw();
        soft.cueSpeed = 1.2;
        check(mode_, app_.mc_.executeShot(soft), "Chinese 9-Ball: break played");
        for (int i = 0; i < 60 * 40 && app_.mc_.phase() == TurnPhase::Simulating; ++i) app_.mc_.update(1.0 / 60.0);
        frames(3);
        check(mode_, app_.mc_.phase() == TurnPhase::BreakDecision && app_.overlayOpen(), "Chinese 9-Ball: a short break asks the opponent");
        check(mode_, app_.cameraContext().question && app_.cameraContext().insets.left > 0.25, "a question is asked beside the table, not over it");
        app_.mc_.applyBreakChoice(BreakChoice::MakeBreakerRebreak);
        frames(3);
        check(mode_, app_.mc_.phase() == TurnPhase::BallInHandBehindHeadString && app_.mc_.activePlayer() == 0,
              "Chinese 9-Ball: the breaker breaks again");
        app_.mc_.concedeFrame();
        frames(3);
        check(mode_, app_.mc_.phase() == TurnPhase::FrameOver && app_.mc_.playerPoints(1) >= 7, "Chinese 9-Ball: rack scored in points");

        c = {};
        c.americanEight = true;
        app_.startMatch(c);
        check(mode_, app_.mc_.config().ruleset == GameRulesetType::AmericanEightBall && app_.mc_.geometry().spec().kind == TableKind::American,
              "American 8-Ball: its own rules on the American table");
        app_.autoPlaceCueBall();
        app_.aimAtRack();
        soft.aimYaw = app_.stroke_.aimYaw();
        check(mode_, app_.mc_.executeShot(soft), "American 8-Ball: break played");
        for (int i = 0; i < 60 * 40 && app_.mc_.phase() == TurnPhase::Simulating; ++i) app_.mc_.update(1.0 / 60.0);
        frames(3);
        check(mode_, app_.mc_.phase() == TurnPhase::BreakDecision && app_.mc_.activePlayer() == 1 && app_.overlayOpen(), "American 8-Ball: a weak break asks the opponent");
        app_.mc_.applyBreakChoice(BreakChoice::Play);
        frames(3);
        check(mode_, app_.mc_.phase() == TurnPhase::Aiming && app_.mc_.activePlayer() == 1, "American 8-Ball: the opponent plays on");
    }

    // The language changes in the middle of a match, and the fonts can draw all of it
    void languages() {
        app_.startMatch(ui::StartChoice{});
        app_.autoPlaceCueBall();
        frames(3);
        const text::Language before = text::language();
        const std::string english = app_.buildHud().banner;
        for (const text::Language l : {text::Language::Chinese, text::Language::English, text::Language::Chinese}) {
            app_.toast(tr("Locked")); // Any message
            app_.newLanguage_ = l;
            frames(2);
            const bool zh = l == text::Language::Chinese;
            const std::string name = zh ? "Chinese" : "English";
            const ui::HudModel m = app_.buildHud();
            check(mode_, text::language() == l && (m.banner == english) == !zh && !m.banner.empty(), name + ": the match is reworded");
            check(mode_, m.players[0].name == tr("Player 1"), name + ": players are renamed");
            check(mode_, app_.toasts_.toasts().empty(), name + ": no message left in the other language");
            const auto draws = [](ImFont* font, const char* str) {
                for (int i = 0, bytes = 0; str[i] != '\0'; i += bytes) {
                    const int c = GetCodepointNext(str + i, &bytes);
                    if (font->FindGlyphNoFallback(static_cast<ImWchar>(c)) == nullptr) return false;
                }
                return true;
            };
            bool labels = true, titles = true;
            for (std::size_t i = 0; i < text::kStringCount; ++i)
                labels = labels && draws(app_.gui_.body(), text::textOf(i, l)) && draws(app_.gui_.bold(), text::textOf(i, l));
            const float big = 124.0f * app_.gui_.scale(), title = 64.0f * app_.gui_.scale();
            for (const text::Key k : text::kBigTitles) titles = titles && draws(app_.gui_.display(big), tr(k)) && draws(app_.gui_.display(title), tr(k));
            for (const text::Key k : text::kTitles) titles = titles && draws(app_.gui_.display(title), tr(k));
            for (const auto& r : career::rivals()) titles = titles && draws(app_.gui_.display(title), tr(r.name));
            for (const text::Key k : ::snooker::story::titles()) titles = titles && draws(app_.gui_.display(title), tr(k));
            check(mode_, labels, name + ": every label can be drawn");
            float least = 1.0f;
            const auto fit = [&](const std::vector<story::Line>& lines) {
                for (const story::Line& line : lines) least = std::min(least, ui::StoryScreens::wordsFit(app_.gui_, tr(line.says)));
            };
            for (const story::Story& s : story::stories()) {
                for (const story::Chapter& c : s.chapters) {
                    fit(c.scene);
                    for (const story::Option& o : c.options) fit(o.before), fit(o.after);
                }
                for (const story::Ending& e : s.endings) fit(e.scene);
            }
            check(mode_, least > 0.99f, name + ": everything said in the stories fits its box in full size, " + std::to_string(least));
            check(mode_, titles, name + ": every title can be drawn");
            check(mode_, draws(app_.gui_.body(), text::kChineseName), name + ": the language button can be drawn");
            bool symbols = true;
            for (int s = 0; s < ui::kPadStyles; ++s)
                for (int k = 0; k < ui::kPadSymbols; ++k)
                    for (ImFont* f : {app_.gui_.body(), app_.gui_.bold()}) // What the buttons are written in
                        symbols = symbols && draws(f, ui::padText(static_cast<ui::PadSymbol>(k), static_cast<input::PadStyle>(s)).c_str());
            check(mode_, symbols, name + ": every controller button can be drawn");
            app_.showControls_ = true;
            for (const ImGuiKey page : {ImGuiKey_GamepadR1, ImGuiKey_GamepadL1}) { // The controller's page, then the keyboard's
                frames(2);
                ImGui::GetIO().AddKeyEvent(page, true);
                frames(1);
                ImGui::GetIO().AddKeyEvent(page, false);
                frames(3);
                ImGuiWindow* w = ImGui::FindWindowByName("##controls");
                const ImGuiTable* keys = w != nullptr ? ImGui::TableFindByID(w->GetID("##keys")) : nullptr;
                const std::string which = name + ": the Controls sheet, page " + (page == ImGuiKey_GamepadR1 ? "2" : "1");
                check(mode_, w != nullptr && w->ScrollMax.y < 1.0f && w->Pos.y >= 0.0f && w->Pos.y + w->Size.y <= ImGui::GetIO().DisplaySize.y, which + " fits the window");
                check(mode_, keys != nullptr && keys->Columns[1].ContentMaxXUnfrozen <= keys->Columns[1].WorkMaxX + 1.0f, which + ": no line is cut off");
            }
            app_.showControls_ = false;
        }
        app_.newLanguage_ = before;
        frames(2);
    }

    // Every quality step takes effect at once, without a restart
    void qualities() {
        const GraphicsQuality before = app_.settings_.quality;
        renderer::takeGlError(); // Whatever came before
        for (const GraphicsQuality q : {GraphicsQuality::Low, GraphicsQuality::High, GraphicsQuality::Low, before}) {
            app_.settings_.quality = q;
            app_.applyQuality();
            frames(3);
            const QualityPreset p = presetFor(q);
            const auto& t = app_.scene_.target();
            const std::string name = qualityName(q);
            check(mode_, app_.sceneReady_, name + ": renderer ready");
            check(mode_, app_.scene_.cuesReady(), name + ": every cue in use has its picture");
            check(mode_, app_.scene_.cueBytes() <= (q == GraphicsQuality::Low ? 13u : 50u) * 1024u * 1024u, name + ": graphics memory of the cues");
            check(mode_, app_.scene_.drawnStyle({cues::styleIndex("crown"), cues::Type::Jump}) == 0, name + ": a cue never asked for is drawn as the house cue");
            for (int type = 0; type < cues::kTypes; ++type) { // Each one in hand while the quality changes
                app_.trying_ = cues::Choice{cues::styleIndex("jade"), static_cast<cues::Type>(type)};
                frames(1);
                app_.applyQuality();
                frames(1);
                check(mode_, app_.cueInHand(false) == *app_.trying_ && app_.scene_.cuesReady() && app_.scene_.drawnStyle(*app_.trying_) == app_.trying_->style,
                      name + ": cue type " + std::to_string(type) + " in hand");
            }
            app_.trying_.reset();
            frames(1);
            check(mode_, renderer::takeGlError() == 0, name + ": no graphics error");
            if (app_.scene_.hdrActive()) continue; // Ultra draws into its own HDR target
            const SceneSize want = sceneSize(p, GetRenderWidth(), GetRenderHeight());
            check(mode_, t.ready() && t.width() == want.width && t.height() == want.height, name + ": 3D scene size");
            check(mode_, (t.samples() > 0) == (p.samples > 0), name + ": edge smoothing");
        }
        check(mode_, app_.scene_.shaderCompiles() == 1, "changing quality keeps the compiled shader");
    }

    static bool finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

    void cameras() {
        ui::StartChoice c{};
        app_.startMatch(c);
        app_.autoPlaceCueBall();
        app_.aimAtRack();
        app_.showcase_.clear();
        const input::RoomBounds room{};
        Vec3 lastFinal{1e9, 1e9, 1e9};
        for (int m = 0; m < 4; ++m) {
            const auto mode = static_cast<input::CameraMode>(m);
            app_.cam_.setMode(mode);
            double maxJump = 0.0;
            bool ok = true;
            Vec3 prev = app_.cam_.pose().position;
            for (int i = 0; i < 45; ++i) {
                step(1.0 / 60.0);
                const Vec3 p = app_.cam_.pose().position;
                ok = ok && finite(p) && std::abs(p.x) <= room.halfX && std::abs(p.z) <= room.halfZ &&
                     p.y >= room.floorY && p.y <= room.ceilingY;
                maxJump = std::max(maxJump, (p - prev).length());
                prev = p;
            }
            const std::string name = input::cameraModeName(mode);
            check(camera_, app_.cam_.mode() == mode, name + ": mode active");
            check(camera_, ok, name + ": pose finite and inside the room");
            check(camera_, maxJump < 0.6, name + ": smooth damped transition");
            check(camera_, (prev - lastFinal).length() > 0.05, name + ": distinct framing");
            lastFinal = prev;
        }
        // The cue raised, by the player here: the balls at the far end do not go under the score bar
        app_.cam_.setMode(input::CameraMode::CueAim);
        app_.stroke_.setManualElevationDeg(50.0);
        for (int i = 0; i < 120; ++i) step(1.0 / 60.0);
        float highest = 1e9f;
        for (const BallState& b : app_.mc_.table().balls)
            if (b.inTable && !b.pocketed) highest = std::min(highest, GetWorldToScreen({static_cast<float>(b.pos.x), static_cast<float>(b.pos.y), static_cast<float>(b.pos.z)}, app_.raylibCamera()).y);
        const double bar = ui::aimTop(static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight())) * GetScreenHeight();
        check(camera_, highest > bar && highest < static_cast<float>(GetScreenHeight()), "a raised cue leaves the balls below the score bar");
        app_.stroke_.setManualElevationDeg(0.0);
        // Damped orbit sweep
        app_.cam_.setMode(input::CameraMode::FreeOrbit);
        for (int i = 0; i < 150 && app_.cam_.transitioning(); ++i) step(1.0 / 60.0);
        check(camera_, !app_.cam_.transitioning(), "Free Orbit: mode transition settles");
        double last = app_.cam_.yaw(), total = 0.0, maxStep = 0.0;
        bool monotonic = true;
        for (int i = 0; i < 60; ++i) {
            app_.camInput_.dragDx = 10.0;
            step(1.0 / 60.0);
            const double d = input::CameraRig::angleDelta(last, app_.cam_.yaw());
            monotonic = monotonic && d >= -1e-9;
            maxStep = std::max(maxStep, std::abs(d));
            total += d;
            last = app_.cam_.yaw();
        }
        check(camera_, monotonic, "Free Orbit: sweep is monotonic");
        check(camera_, total > 1.0, "Free Orbit: sweep progresses");
        check(camera_, maxStep < 0.3, "Free Orbit: sweep is damped");
        app_.cam_.setMode(input::CameraMode::CueAim);
        frames(10);
    }

    void shot() {
        ui::StartChoice c{};
        c.mode = GameRulesetType::Heyball;
        c.play = PlayMode::Local2Player;
        app_.startMatch(c);
        frames(4);
        check(shot_, app_.mc_.phase() == TurnPhase::BallInHandBehindHeadString, "break starts with ball in hand (kitchen)");
        app_.autoPlaceCueBall();
        check(shot_, app_.mc_.phase() == TurnPhase::Aiming, "cue ball placed");
        app_.aimAtRack();
        frames(6);
        const TableState before = app_.mc_.table();
        const int shooter = app_.mc_.activePlayer();

        // Drive the real stroke controller: press, draw back, release.
        app_.scriptedInput_ = true;
        std::optional<ShotInput> fired;
        auto feed = [&](const input::StrokeInput& in) {
            const auto r = app_.stroke_.update(in, app_.settings_, app_.mc_.table(), app_.mc_.geometry(),
                                               app_.humanCanShoot(), 1.0 / 60.0);
            if (r.shot) fired = r.shot;
            step(1.0 / 60.0);
        };
        input::StrokeInput press{};
        press.lmbPressed = press.lmbDown = true;
        feed(press);
        check(shot_, app_.stroke_.strokeArmed(), "stroke armed by LMB");
        input::StrokeInput draw{};
        draw.lmbDown = true;
        draw.mouseDy = 30.0;
        for (int i = 0; i < 12; ++i) feed(draw);
        check(shot_, app_.stroke_.powerPreview() > 0.5, "pull-back builds power");
        input::StrokeInput release{};
        release.lmbReleased = true;
        feed(release);
        check(shot_, fired.has_value(), "release fires the shot");
        if (!fired) return;
        check(shot_, app_.mc_.executeShot(*fired), "match accepts the shot");
        app_.eventsSeen_ = 0;
        int n = 0;
        while (app_.mc_.phase() == TurnPhase::Simulating && n < 1200) {
            step(1.0 / 20.0); // Coarse frame time: the fixed 1/240 s physics still runs every step
            ++n;
        }
        const TableState& after = app_.mc_.table();
        int moved = 0;
        for (std::size_t i = 0; i < after.balls.size(); ++i) {
            if (!before.balls[i].inTable) continue;
            if ((after.balls[i].pos - before.balls[i].pos).length() > 0.01 || after.balls[i].pocketed) ++moved;
        }
        check(shot_, app_.mc_.phase() != TurnPhase::Simulating, "shot comes to rest");
        check(shot_, moved >= 3, "break displaces the rack (" + std::to_string(moved) + " balls moved)");
        bool clack = false;
        for (const auto& e : app_.mc_.lastTelemetry().events) clack = clack || e.type == ImpactType::BallBall;
        check(shot_, clack, "ball-ball impacts recorded for audio");
        const TurnPhase ph = app_.mc_.phase();
        const bool nextTurn = ph == TurnPhase::Aiming || ph == TurnPhase::BallInHandAnywhere ||
                              ph == TurnPhase::BallInHandBehindHeadString || ph == TurnPhase::FrameOver;
        check(shot_, nextTurn && !app_.mc_.rulesState().isBreakShot, "turn transition after the break");
        std::printf("[e2e] break: %d balls moved, player %d -> %d, %llu fixed steps\n", moved, shooter,
                    app_.mc_.activePlayer(), static_cast<unsigned long long>(app_.mc_.fixedStepsTotal()));
        // Instant replay
        check(shot_, app_.mc_.replay().hasRecording(), "replay recorded");
        app_.mc_.replay().startPlayback(1.0);
        frames(20);
        check(shot_, app_.mc_.replay().playbackTime() > 0.1, "replay plays back");
        app_.mc_.replay().stopPlayback();
        app_.scriptedInput_ = false;
        frames(4);
    }

    // A match from the home screen on, played with a controller alone. The buttons go through the
    // same path as a real one's.
    void controller() {
        using input::PadButton;
        input::PadRaw raw{};
        raw.connected = true;
        raw.style = input::PadStyle::PlayStation;
        const auto feed = [&](int n = 1) {
            input::PadRaws all{};
            all[0] = raw;
            app_.scriptedPad_ = all;
            frames(n);
        };
        const auto press = [&](PadButton b) {
            raw.set(b, true);
            feed(2);
            raw.set(b, false);
            feed(2);
        };
        const auto pad = [&](bool ok, const char* what) { check(mode_, ok, std::string("controller: ") + what); };

        app_.scriptedInput_ = false;
        app_.screen_ = GameApp::Screen::Start;
        app_.choice_ = ui::StartChoice{};
        feed(2);
        pad(!app_.gui_.pad(), "plugged in but untouched leaves the keyboard hints");
        press(PadButton::Down); // Touching it puts the marker on the games, then the first option
        pad(app_.gui_.pad() == ui::Pad(input::PadStyle::PlayStation), "touched, its own symbols show");
        press(PadButton::Right);
        pad(app_.choice_.americanEight, "home: the rules change to American");
        press(PadButton::Left);
        pad(!app_.choice_.americanEight, "home: and back to Chinese");
        press(PadButton::Down);
        press(PadButton::Right);
        pad(app_.choice_.play != PlayMode::Local2Player, "home: the opponent changes");
        press(PadButton::Left);
        press(PadButton::Up);
        press(PadButton::Up);
        press(PadButton::Up);
        press(PadButton::A);
        pad(app_.showControls_, "home: the Controls chip opens the sheet");
        press(PadButton::Down); // Must not move the home screen underneath
        press(PadButton::B);
        pad(!app_.showControls_, "B closes the Controls sheet");
        press(PadButton::Down);
        press(PadButton::A);
        pad(app_.screen_ == GameApp::Screen::Playing && app_.humanPlacing(), "home: A starts the match");
        frames(4);

        const double x0 = app_.mc_.table().cueBall().pos.x;
        raw.rightX = 1.0f;
        feed(20);
        raw.rightX = 0.0f;
        feed(1);
        pad(app_.mc_.table().cueBall().pos.x > x0 + 0.05, "the right stick moves the ball in hand");
        press(PadButton::A);
        pad(app_.mc_.phase() == TurnPhase::Aiming, "A puts the cue ball down");

        const double yaw = app_.stroke_.aimYaw();
        raw.rightX = 0.7f;
        feed(10);
        raw.rightX = 0.0f;
        feed(1);
        pad(std::abs(app_.stroke_.aimYaw() - yaw) > 0.01, "the right stick aims");
        raw.set(PadButton::R1, true);
        raw.rightY = 1.0f;
        feed(10);
        raw.set(PadButton::R1, false);
        raw.rightY = 0.0f;
        feed(1);
        pad(app_.stroke_.tipOffsetY() < -0.05, "R1 and the right stick set the spin");
        const input::CameraMode mode = app_.cam_.mode();
        press(PadButton::Y);
        pad(app_.cam_.mode() != mode, "Y changes the view");
        app_.cam_.setMode(mode);

        const auto squeeze = [&](float to) {
            for (int i = 1; i <= 8; ++i) {
                raw.l2 = to * static_cast<float>(i) / 8.0f;
                feed();
            }
        };
        squeeze(0.8f);
        pad(app_.stroke_.strokeArmed() && app_.stroke_.powerPreview() > 0.2, "L2 pulls the cue back");
        press(PadButton::B);
        pad(!app_.stroke_.strokeArmed() && app_.mc_.phase() == TurnPhase::Aiming, "B cancels the shot");
        raw.l2 = 0.0f;
        feed(2);

        press(PadButton::Menu);
        pad(app_.paused_, "Menu pauses");
        std::vector<ImGuiID> seen;
        const float speed = app_.settings_.padAimSpeed;
        bool shaken = false;
        for (int i = 0; i < 40; ++i) {
            press(PadButton::Down);
            const ImGuiContext& g = *ImGui::GetCurrentContext();
            const ImGuiID id = g.NavId;
            if (g.NavWindow != nullptr && id == g.NavWindow->GetID(tr("Controller aim speed")) && app_.settings_.padAimSpeed == speed) {
                press(PadButton::A);
                for (int k = 0; k < 4; ++k) press(PadButton::Right);
                press(PadButton::B);
                pad(app_.settings_.padAimSpeed > speed && app_.paused_, "a slider moves, and B only lets go of it");
            }
            if (g.NavWindow != nullptr && id == g.NavWindow->GetID(tr("Controller vibration")) && !shaken) {
                shaken = true;
                press(PadButton::A);
                pad(!app_.settings_.vibration && !app_.motorsNow_.on(), "vibration can be switched off");
                press(PadButton::A);
                pad(app_.settings_.vibration && app_.motorsNow_.on(), "switching it on gives a sample");
            }
            if (id != 0 && std::find(seen.begin(), seen.end(), id) == seen.end()) seen.push_back(id);
        }
        pad(app_.settings_.padAimSpeed != speed, "the settings sliders can be reached");
        app_.settings_.padAimSpeed = speed;
        pad(shaken, "the vibration switch can be reached");
        pad(seen.size() >= 20, "every row of the pause menu can be reached");
        press(PadButton::B);
        pad(!app_.paused_, "B resumes");
        press(PadButton::Menu);
        press(PadButton::A);
        pad(!app_.paused_, "A on Resume resumes");

        squeeze(0.9f);
        raw.r2 = 0.5f;
        feed(1);
        raw.r2 = 1.0f;
        feed(1);
        pad(app_.mc_.phase() == TurnPhase::Simulating, "R2 plays the shot");
        pad(app_.motorsNow_.on(), "the controller feels the hit");
        raw.set(PadButton::A, true); // Held while the balls run, so it must not answer anything
        const double before = app_.mc_.shotElapsedSeconds();
        feed(6);
        pad(app_.faster_.on() && app_.mc_.shotElapsedSeconds() - before > 0.25, "A held while the balls roll hurries them");
        for (int i = 0; i < 60 * 40 && app_.mc_.phase() == TurnPhase::Simulating; ++i) app_.mc_.update(1.0 / 60.0);
        feed(4);
        pad(app_.mc_.phase() != TurnPhase::Simulating && !app_.stroke_.strokeArmed(), "L2 still held does not start the next shot");
        app_.mc_.concedeFrame();
        feed(4);
        pad(app_.mc_.phase() == TurnPhase::FrameOver, "a held A does not skip the result");
        raw = input::PadRaw{};
        raw.connected = true;
        raw.style = input::PadStyle::PlayStation;
        feed(2);
        press(PadButton::A);
        pad(app_.mc_.phase() != TurnPhase::FrameOver, "A goes on to the next frame");

        raw.connected = false;
        feed(2);
        pad(app_.paused_ && !app_.gui_.pad(), "unplugging it pauses and brings the keyboard hints back");
        app_.paused_ = false;
        app_.scriptedPad_.reset();
        frames(2);
    }

    void fullscreen() {
        const int w0 = GetScreenWidth(), h0 = GetScreenHeight();
        app_.hudFullscreenRequest_ = true;
        frames(14);
        check(full_, app_.window_.display() == DisplayMode::BorderlessFullscreen && IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE),
              "borderless fullscreen on");
        checkViewport("fullscreen");
        app_.hudFullscreenRequest_ = true;
        frames(14);
        check(full_, app_.window_.display() == DisplayMode::Windowed && !IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE),
              "back to windowed");
        frames(6);
        check(full_, std::abs(GetScreenWidth() - w0) <= 2 && std::abs(GetScreenHeight() - h0) <= 2,
              "windowed size restored");
        checkViewport("windowed");
        SetWindowSize(w0 - 160, h0 - 90);
        frames(14);
        check(full_, std::abs(GetScreenWidth() - (w0 - 160)) <= 2, "window resized");
        checkViewport("resized");
        SetWindowSize(w0, h0);
        frames(10);
        checkViewport("restored");
    }

    static double percentile(std::vector<double> v, double p) {
        if (v.empty()) return 0.0;
        std::sort(v.begin(), v.end());
        const double idx = p * static_cast<double>(v.size() - 1);
        const std::size_t lo = static_cast<std::size_t>(std::floor(idx));
        const std::size_t hi = std::min(lo + 1, v.size() - 1);
        return v[lo] + (v[hi] - v[lo]) * (idx - static_cast<double>(lo));
    }

    void writeGroup(std::FILE* f, const char* name, const Group& g, bool last) {
        std::fprintf(f, "  \"%s\": {\"passed\": %d, \"failed\": %d, \"errors\": [", name, g.passed, g.failed);
        for (std::size_t i = 0; i < g.errors.size(); ++i) {
            std::string e = g.errors[i];
            for (auto& ch : e)
                if (ch == '"' || ch == '\\') ch = '\'';
            std::fprintf(f, "%s\"%s\"", i ? ", " : "", e.c_str());
        }
        std::fprintf(f, "]}%s\n", last ? "" : ",");
    }

    void writeTelemetry() {
        if (app_.opts_.telemetryOut.empty()) return;
        std::FILE* f = std::fopen(app_.opts_.telemetryOut.c_str(), "w");
        if (!f) {
            std::printf("[e2e] cannot write %s\n", app_.opts_.telemetryOut.c_str());
            return;
        }
        // Skip the first frames (shader compile / texture upload warm-up)
        std::vector<double> ms(app_.frameMs_.begin() + std::min<std::size_t>(5, app_.frameMs_.size()), app_.frameMs_.end());
        const double p50 = std::max(percentile(ms, 0.50), 0.001);
        const double p95 = std::max(percentile(ms, 0.95), p50);
        const double p99 = std::max(percentile(ms, 0.99), p95);
        const double mx = std::max(ms.empty() ? 0.0 : *std::max_element(ms.begin(), ms.end()), p99);
        std::fprintf(f, "{\n");
        std::fprintf(f, "  \"frame_count\": %zu,\n", app_.frameMs_.size());
        std::fprintf(f, "  \"p50_ms\": %.3f,\n  \"p95_ms\": %.3f,\n  \"p99_ms\": %.3f,\n  \"max_ms\": %.3f,\n", p50, p95, p99, mx);
        std::fprintf(f, "  \"fixed_steps_total\": %llu,\n", static_cast<unsigned long long>(app_.mc_.fixedStepsTotal()));
        std::fprintf(f, "  \"viewport\": [%d, %d],\n", app_.opts_.width, app_.opts_.height);
        writeGroup(f, "viewport_checks", viewport_, false);
        writeGroup(f, "mode_checks", mode_, false);
        writeGroup(f, "camera_checks", camera_, false);
        writeGroup(f, "shot_checks", shot_, false);
        writeGroup(f, "fullscreen_checks", full_, true);
        std::fprintf(f, "}\n");
        std::fclose(f);
    }

    GameApp& app_;
    Group viewport_, mode_, camera_, shot_, full_;
};

int runE2ESuite(GameApp& app) { return E2ESuite(app).run(); }

} // namespace snooker::app
