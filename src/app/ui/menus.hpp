#pragma once

#include "app/app_settings.hpp"
#include "app/text/language.hpp"
#include "app/ui/career_model.hpp"
#include "app/ui/card_model.hpp"
#include "app/card/how_you_play.hpp"
#include "app/ui/cues_model.hpp"
#include "app/ui/home_model.hpp"
#include "app/update/updater.hpp"
#include "app/ui/imgui_raylib.hpp"
#include "app/ui/moments_model.hpp"
#include "app/ui/store_model.hpp"
#include "app/ui/positions_model.hpp"
#include "app/ui/rank_model.hpp"
#include "app/ui/online_model.hpp"
#include "app/ui/lag_model.hpp"
#include "app/ui/theme.hpp"
#include "app/ui/story_model.hpp"
#include "app/ui/training_model.hpp"
#include "core/ruleset_types.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace snooker::ui {

// What a decision modal needs to show. Only shown when a human must decide.
struct DecisionModel {
    TurnPhase phase = TurnPhase::Aiming;
    bool snooker = false; // Plays frames; the others play racks
    std::string foulReason;
    int penalty = 0;
    bool replayAvailable = false;
    bool freeBall = false;
    bool secondMiss = false; // One more loses the frame
    std::string deciderName;
    std::string frameWinner;
    std::string matchWinner;
    int frameScore[2] = {0, 0};
    int frames[2] = {0, 0};
    // A break that does not stand (Chinese 9-ball, American 8-ball)
    uint32_t breakChoices = 0;    // A bit per BreakChoice
    int breakCrossings = 0;
    NoticeId why = NoticeId::WeakBreak; // ... or ShortBreak or EightOnBreak
    int breakRails = 0;
    std::string breakerName;
    RackResult result = RackResult::None;
    int resultPoints = 0;
    int target = 0;               // The match is to this many points, shown in `frames`
    bool practice = false;
    std::optional<CareerResult> career; // Match over: against a career rival
    std::string moment;                 // "Break and run", for the rack that has just ended
    std::array<std::string, 2> names;
    std::vector<StatRow> stats;         // Match over: what both did
    std::string record;                 // A record this match has beaten
    std::optional<StoryResult> story;   // Match over: a chapter's
    std::string chalk;                  // What the rack paid
    std::string rank;                   // What the match did to the player's rank
    std::optional<LagResult> lag;       // The lag for the break is over
    std::optional<FriendWait> online;   // Against a friend: they have a say in what comes next
    bool besideCard = false;            // Match over: the winner's card is on the left
};

struct MenuActions {
    bool startMatch = false;
    bool career = false, stories = false; // The two halves of the career
    bool easierRival = false, goOnWithout = false, storyOn = false, storyPath = false; // After a chapter's match
    bool training = false;     // The Training screen
    bool offerStart = false, offerSkip = false; // "New here?"
    bool resumeMatch = false;  // The unfinished one
    bool exerciseAgain = false, exerciseNext = false;
    bool resume = false;
    bool restartFrame = false;
    bool concede = false;
    bool moveBalls = false;    // Practice
    bool positions = false;    // The saved ones
    std::optional<int> keepPosition, playPosition, forgetPosition; // Which place
    bool mainMenu = false;
    bool cues = false;         // The Cues screen
    bool useCue = false, useAllCues = false, tryCue = false; // The one on show there
    bool store = false;        // The Store, from a screen on the item it shows
    std::optional<StoreAsk> buy;
    bool useGood = false, tryGood = false; // The one on show in the store
    bool myCard = false;       // The "My card" screen
    std::optional<card::Look> card; // Something else was put on it there
    bool update = false;       // The newer version
    bool quit = false;
    bool settingsChanged = false;
    bool vibrationChanged = false;
    std::optional<text::Language> language; // Picked
    bool qualityChanged = false;
    bool lookChanged = false; // Cloth or cue
    std::optional<rooms::Room> room; // For the kind of match being played
    bool roomEverywhere = false, usualRooms = false;
    bool displayToggle = false;
    bool fpsChanged = false;
    bool showControls = false;
    bool replay = false;      // Pause drawer quick actions (the HUD keeps only the menu button)
    bool cycleCamera = false;
    bool mute = false;
    bool foulChoiceMade = false;
    FoulChoice foulChoice = FoulChoice::PlayFromHere;
    bool pushOutChoiceMade = false;
    bool pushOutPlayFromHere = true;
    std::optional<BreakChoice> breakChoice;
    std::optional<int> firstBreaker; // After the lag
    bool nextFrame = false;
    bool newMatch = false;
    bool online = false;       // The "Play a friend" screen
    bool makeRoom = false, joinRoom = false;
    bool ready = false;        // In the room: the button was pressed
    bool copyCode = false;
};

// What the player picks on "Play a friend".
struct OnlineChoice {
    StartChoice match{};
    std::string name;
    std::string code;    // Typed so far
    bool server = false; // A room server is set up, so the friend can be anywhere
};

struct RoomModel {
    bool hosting = false;
    std::string code;     // Empty until there is a room
    bool nearOnly = false; // Only a friend on the same network can come
    bool copied = false;
    bool together = false; // The friend is here
    std::string name, friendName;
    bool ready = false, friendReady = false;
    std::string game, settings;
};

// The Cues screen, besides the cue on show.
struct CuesScreen {
    bool fromTable = false; // Opened from the pause menu, and goes back there
    bool canTry = false;
    bool nextMatch = false; // Online: a new cue waits for it
    std::string match;      // Online: how the match behind it stands, amber while its clock runs out
    bool hurry = false;
    std::array<unsigned int, cues::kStyles> pictures{}; // Textures of the small views; 0 for one still to come
};

// The "My card" screen, besides the item with the marker and the name while it is written.
struct CardScreen {
    items::Holdings holdings;
    card::Look mine{};
    cues::Choice cue{};
    std::string name; // As the card says it
    CardFigures figures;
    std::array<card::Score, card::kSides> sides{};
    bool goesBack = false; // To the store, not home
    std::optional<rank::Place> rank;
    double time = 1.0; // s, for what moves on it
};

class CardView;
struct CardFace;

// The Store, besides the item on show.
struct StoreScreen {
    items::Holdings holdings;
    const app::AppSettings& used;
    int chalk = 0;
    bool canTry = false;
    bool goesBack = false;          // To the screen it was opened from, not home
    const CardFace* face = nullptr; // The player's card
    std::array<std::array<unsigned int, cues::kStyles>, cues::kTypes> cues{}; // Textures of the small views; 0 for one still to come
};

class Menus {
public:
    // Another panel lies over the home or career screen and has the keys
    void setCovered(bool covered) { covered_ = covered; }
    struct HomeRank {
        const rank::Standing& standing;
        const moments::SavedMatch* unfinished = nullptr; // The ranked one
        double t = 0.0;                                  // s, for what moves round the emblem
        CardView& cards;
    };
    MenuActions drawStart(StartChoice& choice, bool newHere, const moments::SavedMatch* unfinished, const HomeRank& mine, const ImGuiRaylibBackend& gui);
    // The ladder. `rival` is the chosen one; startMatch, mainMenu and showControls may come back.
    MenuActions drawCareer(const career::Progress& progress, int& rival, const ImGuiRaylibBackend& gui);
    // `shown` is the cue on show, which the scene draws behind; useCue, useAllCues, tryCue or mainMenu may come back.
    MenuActions drawCues(const items::Holdings& mine, const cues::CueSet& used, cues::Choice& shown, const CuesScreen& m, const ImGuiRaylibBackend& gui);
    void openCues() { cueScroll_ = 0.0f, cueScrollTo_ = -1.0f; }
    // buy, useGood, useAllCues, tryGood or mainMenu may come back.
    MenuActions drawStore(const StoreScreen& m, StoreChoice& shown, CardView& cards, const ImGuiRaylibBackend& gui);
    void openStore();
    bool storeAsks() const { return storeAsk_.has_value(); } // Its small window is open
    void stopAsking() { storeAsk_.reset(); }
    void askFor(const StoreAsk& ask) { storeAsk_ = ask; }
    static UiRect storeWindow(float width, float height, float scale);
    // The player's card. card, settingsChanged (the name) or mainMenu may come back.
    MenuActions drawCard(const CardScreen& m, CardChoice& shown, std::string& name, CardView& cards, const ImGuiRaylibBackend& gui);
    void openCard(bool turned = false);
    // The player's card before a match. Any press ends it, so its button is only a picture.
    struct EntranceScreen {
        const CardFace& mine;
        const CardFace* theirs = nullptr; // A friend's
        std::string name, line;           // The computer's
        std::string words;                // What is played
        double t = 0.0;                   // s since it began
        std::optional<rank::Place> rank{}; // The computer's, in a ranked match
    };
    void drawEntrance(const EntranceScreen& m, CardView& cards, const ImGuiRaylibBackend& gui);
    void drawWinCard(const CardFace& face, double t, float panelWidth, CardView& cards, const ImGuiRaylibBackend& gui);
    bool cardTurned() const { return cardTurned_ > 0.5f; } // Its back is up
    bool cardMoving() const { return cardPlay_ >= 0.0; }
    static float resultWidth(bool figures, float scale) { return (figures ? 640.0f : 560.0f) * scale; }
    // Lessons and drills. `chosen` is the one with the marker; startMatch or mainMenu may come back.
    MenuActions drawTraining(const training::Progress& progress, int& chosen, const ImGuiRaylibBackend& gui);
    MenuActions drawTrainingResult(const TrainingResult& r, const ImGuiRaylibBackend& gui);
    // training: an exercise is being played
    const std::array<UiRect, rooms::kRooms>& roomTiles() const { return roomTiles_; } // Where the pause menu last drew them
    void setUpdate(const update::Shown& u) { update_ = u; } // The newer version, on the home screen
    const UiRect& updateBall() const { return updateBall_; } // Where it was last drawn
    void setTestAccount(bool on) { testAccount_ = on; } // Said under the name on the home screen
    MenuActions drawPause(app::AppSettings& settings, const items::Holdings& mine, const moments::Records& records, bool fullscreen, bool snooker, bool canRestart, bool canConcede, bool replayAvailable,
                          std::optional<bool> moveBalls, bool positions, bool training, bool online, const char* cameraName, rooms::Place place, rooms::Room room, const ImGuiRaylibBackend& gui);
    // The places, `canKeep` when the balls on the table can go into an empty one.
    MenuActions drawPositions(bool* open, const moments::PositionBook& book, bool canKeep, bool practice, bool matchWaits, const ImGuiRaylibBackend& gui);
    void drawControls(bool* open, const ImGuiRaylibBackend& gui);
    MenuActions drawDecision(const DecisionModel& d, const ImGuiRaylibBackend& gui);

    // Play a friend. news: why the last room came to nothing
    void openOnline(const std::string& news = {});
    MenuActions drawOnline(OnlineChoice& choice, const ImGuiRaylibBackend& gui);
    MenuActions drawRoom(const RoomModel& m, const ImGuiRaylibBackend& gui);
    int drawNotice(const Notice& n, const ImGuiRaylibBackend& gui); // The button pressed: 1, 2, or 0
    bool typing() const { return typing_ != Typing::None; } // A code or a name is being written
    void stopTyping();

private:
    void lagOver(const LagResult& r, MenuActions& a, float width, const ImGuiRaylibBackend& gui);
    void rackResult(const DecisionModel& d, MenuActions& a, float width, const ImGuiRaylibBackend& gui);
    void onwards(const DecisionModel& d, MenuActions& a, float inner, const char* next, const ImGuiRaylibBackend& gui);
    void careerResult(const DecisionModel& d, MenuActions& a, float width, const ImGuiRaylibBackend& gui);
    void storyResult(const DecisionModel& d, MenuActions& a, float width, const ImGuiRaylibBackend& gui);
    void settingsBody(app::AppSettings& s, const items::Holdings& mine, const moments::Records& records, bool fullscreen, rooms::Place place, rooms::Room room, MenuActions& a, const ImGuiRaylibBackend& gui);

    enum class Typing : uint8_t { None, Code, Name };
    Typing typing_ = Typing::None;
    bool writeName(std::string& name, const theme::MenuKeys& k, bool pad); // This frame's keys; true once it is written
    void padLetters(std::string& written, const theme::MenuKeys& k, std::string_view letters, std::size_t most);
    int onlineFocus_ = kFocusNone;
    std::string onlineNews_, nameBefore_;

    void askInStore(const StoreScreen& m, const theme::MenuKeys& keys, bool answers, MenuActions& a, const ImGuiRaylibBackend& gui);
    std::optional<StoreAsk> storeAsk_;
    float storeScroll_ = 0.0f, storeScrollTo_ = -1.0f;
    double storePlay_ = -1.0; // s into the entrance on show

    bool covered_ = false;
    bool testAccount_ = false;
    update::Shown update_{};
    UiRect updateBall_{};
    std::array<UiRect, rooms::kRooms> roomTiles_{};
    float cueScroll_ = 0.0f, cueScrollTo_ = -1.0f; // Below zero: to the cue on show, once the width is known
    float cardScroll_ = 0.0f, cardScrollTo_ = -1.0f, cardTurned_ = 0.0f;
    bool cardBack_ = false;
    double cardPlay_ = -1.0; // s into the entrance; below zero while none is played
    CardChoice cardWas_{};
    int forgetAsked_ = -1;        // The place whose Delete was pressed once
    int controlsPage_ = 0;        // 0 keyboard and mouse, 1 controller
    std::array<float, 3> grow_{}; // Home columns easing toward the chosen game; 0 = not shown yet
    int focus_ = kFocusNone;      // Home screen, for keys and controllers (home_model.hpp)
    std::array<float, career::kStages> stageGrow_{};
};

} // namespace snooker::ui
