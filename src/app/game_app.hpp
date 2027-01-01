#pragma once

#include "app/app_settings.hpp"
#include "app/audio/audio_engine.hpp"
#include "app/dev_account.hpp"
#include "app/launch_options.hpp"
#include "app/user_files.hpp"
#include "app/input/aim_helper.hpp"
#include "app/input/camera_rig.hpp"
#include "app/input/cursor_policy.hpp"
#include "app/input/esc_router.hpp"
#include "app/input/fast_forward.hpp"
#include "app/input/gamepad.hpp"
#include "app/input/pad_motor.hpp"
#include "app/input/ball_hand.hpp"
#include "app/input/placement_drag.hpp"
#include "app/input/stroke_controller.hpp"
#include "app/ball_trails.hpp"
#include "app/opening/opening.hpp"
#include "app/perf_stats.hpp"
#include "app/renderer/gpu_timer.hpp"
#include "app/renderer/scene_renderer.hpp"
#include "app/rooms/room_sound.hpp"
#include "app/rooms/score_board.hpp"
#include "app/text/language.hpp"
#include "app/ui/hud.hpp"
#include "app/ui/hud_layout.hpp"
#include "app/ui/imgui_raylib.hpp"
#include "app/ui/card_view.hpp"
#include "app/ui/menus.hpp"
#include "app/card/card_book.hpp"
#include "app/store/pay.hpp"
#include "app/store/purse.hpp"
#include "app/card/card_items.hpp"
#include "app/card/titles.hpp"
#include "app/career/progress.hpp"
#include "app/moments/match_stats.hpp"
#include "app/moments/records.hpp"
#include "app/moments/positions.hpp"
#include "app/moments/saved_match.hpp"
#include "app/moments/winning_shot.hpp"
#include "app/rank/rank.hpp"
#include "app/story/telling.hpp"
#include "app/training/flow.hpp"
#include "app/training/progress.hpp"
#include "app/ui/career_model.hpp"
#include "app/ui/training_model.hpp"
#include "app/ui/story_screens.hpp"
#include "app/ui/toast_queue.hpp"
#include "app/ui/wipe_view.hpp"
#include "app/update/updater.hpp"
#include "app/window_manager.hpp"
#include "core/lag_rules.hpp"
#include "core/match_action.hpp"
#include "core/match_controller.hpp"
#include "net/friend_match.hpp"
#include "net/room_line.hpp"

#include <functional>
#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace snooker::app {

class FriendBot;

class GameApp {
public:
    explicit GameApp(LaunchOptions opts);
    ~GameApp();
    GameApp(const GameApp&) = delete;
    GameApp& operator=(const GameApp&) = delete;

    int run();

private:
    friend class E2ESuite;

    enum class Screen { Start, Cues, Card, Store, Career, Stories, Story, Training, Online, Room, Playing };

    // ---- lifecycle ----
    bool initWindowAndRenderer();
    void shutdown();
    void startMatch(const ui::StartChoice& c);
    void startCareerMatch(int rival);
    void beginMatch(const MatchConfig& cfg);
    void resumeSavedMatch(bool ranked = false);
    void goOnFrom(const moments::SavedMatch& saved);
    // The player's card (card_play.cpp)
    void loadCard(bool automated);
    items::Holdings holdings() const { return {progress_, cardBook_.deeds, &purse_.bought, nullptr, stories_.finishedStories(), rank_.points, opts_.dev}; }
    std::filesystem::path userDir() const { return accountDir(userDataDir(), opts_.dev); }
    void openCard();
    void drawCardScreen();
    cues::Type cardCue(GameRulesetType game) const { return game == GameRulesetType::Snooker ? cues::Type::Snooker : cues::Type::Play; }
    net::CardWords cardWords() const; // The player's, for a friend
    ui::CardFace friendCard(GameRulesetType game) const;
    ui::CardFace myCard(GameRulesetType game) const; // As it goes to a match
    // The card at a match: before it, and beside the result of one that was won
    void startEntrance(card::Begins how);
    bool entranceOn() const { return entranceFor_ >= 0.0; }
    bool updateEntrance(double dt, bool pressed); // True when a press ended it, which is then used up
    void drawEntrance();
    bool cardAtResult() const;
    bool winCardReady();                          // Its pictures are painted; asking starts it
    bool anythingHeld() const;                    // A key, a button or a trigger
    void setUpRankPicture();
    void setUpCardPicture(); // Everything won, and a good look at it
    int cardSeat() const; // Of the player this PC keeps figures for; -1 in a match that does not count
    int paySeat() const;  // Of the one who is paid Chalk: a story's match pays too
    void watchForCard(const moments::News& news);
    void giveTitles(uint32_t deeds);
    void saveCard();
    // Chalk and the store (store_play.cpp)
    bool firstTestRun(const std::filesystem::path& file) const { return opts_.dev && !std::filesystem::exists(file); }
    void loadPurse(bool automated);
    void payRack(const moments::News& news, bool cleared);                    // The rack that has just ended
    void payOnceOnly(text::Key words);             // Stars and lessons that are new
    void savePurse();
    // The stories (story_play.cpp)
    void loadStories(bool automated);
    void saveStories();
    void openStories();         // The heroes
    void openStory(int which);  // The path of one
    void openStoryAt(const story::At& at);
    void showStory();           // The page it is on
    void drawStoriesScreen();
    void drawStoryPage();
    void keepPlace();
    bool storyTable() const;  // The table is behind the page
    bool storiesMove() const; // Not in pictures of the game, nor with the screen animations off
    void layStoryTable();
    void startChapterAgain();
    ui::CardFace storyPrize() const;
    story::At nextStoryMatch() const;
    const moments::SavedMatch* keptStoryMatch() const; // When it is the next one
    void startStoryMatch(bool goOn);
    void leaveStoryMatch();     // Another match begins
    void trackSolo(double dt);
    void putSoloAway();
    void bookStory(const story::At& at, const story::Result& result);
    void storyActions(const ui::MenuActions& a); // After its match
    void setUpStoryPicture();
    bool drilling() const { return exercise_ || solo_; } // Alone at the table, one try after another
    void keepMatch();    // Writes an unfinished match down as it changes, and forgets it once it is over
    void saveMatch();
    void putMatchAway(); // The player leaves the table: a shot under way is played out first
    void matchBegan(const MatchConfig& before); // Everything but the match itself, which has been started
    uint64_t matchSeed() const;
    std::array<std::string, 2> playerNames() const;
    void applyLanguage(); // A change waits for the next frame, so none is half and half
    void sayRead(bool unreadable, bool fromBackup, text::Key lost);
    void enterTable();   // From a menu to the match
    void openCareer();
    void openTraining();
    void openCues();     // From the home screen or the pause menu, and back to it
    void drawCuesScreen();
    std::string cuesMatchLine() const; // Online: how the match behind that screen stands
    void pickCues(const cues::CueSet& set);
    void startExercise(int id);
    void setUpTry(); // The balls of the present try
    void trackTraining(double dt);
    void skipLesson();
    // The lag for the break, before the match it is for
    bool lagging() const { return mc_.config().lag; }
    bool canTossCoin() const { return lagging() && ui::coinOnOffer(mc_.rulesState()); }
    void openMatch(const MatchConfig& cfg); // Whose break it is comes first
    void tossCoin(const MatchConfig& cfg);
    void trackLag(); // What there is to say between the rolls
    bool cardAtSide() const { return lagging() || inLesson(); } // In place of the score bar
    bool inLesson() const { return exercise_ && training::isLesson(exercise_->session().id()); }
    void trackMatch();   // Figures and moments, shot by shot; books the match when it ends
    void bookCareer();
    void loadRank(bool automated);
    void startRankedMatch();
    void keepRankedFromHere();
    void bookRank();
    bool drawRankNews();        // What a ranked match changed, before its result; true while it shows
    double emblemTime() const;  // For what moves round an emblem; still when nothing is to move
    std::optional<rank::Place> myRank() const; // None before the first ranked match
    std::optional<moments::SavedMatch>& kept() { return storyMatch_ ? savedStory_ : ranked_ ? savedRanked_ : saved_; } // Where the match being played waits
    moments::MatchFile& keptFile() { return storyMatch_ ? storyFile_ : ranked_ ? rankedFile_ : matchFile_; }
    void bookRecords();
    void showWinningShot(int ball); // Starts it, unless it is turned off or not the player's
    void playWinningShot(double dt);
    bool replaying() const { return winShot_ || mc_.replay().isPlaying(); }
    // From the pause menu. A finished match has been booked; a career match is played as it falls.
    bool canRestart() const { return !online_ && !lagging() && !solo_ && !ranked_ && (exercise_ || (careerRival_ < 0 && mc_.phase() != TurnPhase::MatchOver)); }
    void skipReplay();
    const input::CamPose& viewPose() const; // The camera's, or the winning shot's
    void rebuildScene();
    rooms::Place place() const; // What kind of match is on the table
    rooms::Room room() const;   // Where it stands
    void syncBoard();           // The arena's screens show the match
    std::optional<rooms::ScoreBoard> boardShown_;
    void paintRoomsAhead();     // On other threads
    void applyQuality();
    void applyLooks();
    void wearCloth(); // The one in the settings, though another was being tried
    void openTable(); // The first match, at start-up
    void keepNothing(); // Sample pictures (--overlay) play with made-up things: none of it goes into the player's files
    void saveSettingsIfDirty();

    // ---- the opening, and from one screen to the next (opening_play.cpp) ----
    void startOpening();
    void updateOpening(double dt, int key, bool windowKey);
    void leaveOpening(bool withCircle);
    void renderOpening();
    void drawOpening();
    ui::Shown shownNow() const;
    void seeScreens(bool drawn); // Asked before and after a frame is drawn; begins a transition when it changed in between
    static int rimOf(int screen);
    bool wipeHolds() const;      // The table waits for it
    bool updateWipe(double dt, bool pressed); // True when a press ended it, which is then used up
    void drawWipe();
    void poseWipe(); // For the pictures of them

    // ---- a newer version of the game (update_play.cpp) ----
    void setUpUpdates();
    void updateUpdates(); // Every frame
    void pressUpdate();
    bool changingOver() const; // The new one is starting: nothing here may change any more

    // ---- online (online_play.cpp) ----
    std::optional<net::ServerName> roomServer() const;
    std::string onlineName() const;
    std::string friendName() const;
    void openOnline(const std::string& news = {});
    void keepOnlineChoice();
    void makeRoom();
    void joinRoom(const std::string& code);
    void enterRoom(std::unique_ptr<net::FriendMatch> match);
    void leaveOnline();
    void updateOnline(double dt); // On every screen: the line lives on under a menu
    void showMyCue();             // To the friend
    void goBack();                // One screen up from the career, the training or an online screen
    void toMainMenu();            // From a match
    void drawOnlineScreens();
    bool onlinePanelOpen() const;
    bool friendMissing() const; // Online: gone, or not there for now
    void drawOnlinePanel();
    void onlineHud(ui::HudModel& m) const;
    ui::FriendWait friendWait() const;
    // For pictures and checks: a friend from this same process
    bool pumpOnline(const std::function<bool()>& done, double seconds);
    bool meetBot(const std::string& name);
    void setUpOnlinePicture();

    // The player here, or the other one (the computer, or a friend online) at the table. Neither
    // between racks; while a line is down it is nobody's turn to act.
    bool myTurn() const;
    bool theirTurn() const;
    AITurn theirCue() const;
    std::string theirName() const;
    bool act(const MatchAction& action); // Everything the player here does to the match

    // ---- per frame ----
    void frame(double dt, bool deterministic);
    void handleGlobalKeys();
    void routeEscapeKey();
    void handleGameplayInput(double dt);
    void readPad(double dt, bool deterministic); // Which controller, and whether it or the mouse is in use
    void handlePadButtons();
    bool canCallPocket() const;
    void cyclePocket(int dir);
    void cycleCamera();
    void toggleReplay();
    bool canMoveBalls() const;
    void startMovingBalls();
    void stopMovingBalls(); // Puts down whatever is in hand
    void ballHandBack();    // The ball in hand back where it was, or finished
    void updateBallHand(const input::PlacementInput& in, bool press);
    void undoShot();
    void retryShot();
    void callPushOut();
    void updatePocketCall();
    void updateCamera(double dt);
    void updateVibration(double dt);
    bool canOpenPositions() const;
    bool matchWaits() const; // Leaving the table keeps this match
    void keepPosition(int place);
    void playPosition(int place);
    void closeSheet(); // The controls or the saved positions
    void processAudio();
    void soundRoom(double dt);                  // room_play.cpp
    void applaud(const moments::News& news);    // ... after each look at the match
    bool watched() const;                       // A match with people round it
    void postShotFeedback();
    ui::HudModel buildHud() const;
    void drawUi();
    void renderScene();
    void syncViewport();
    void paceFrames(double dt); // Fewer frames while nobody is playing
    bool overlayOpen() const;
    bool menusOpen() const; // A screen or panel has the keys
    void updateCursorLock(bool deterministic);

    // ---- helpers ----
    Camera3D raylibCamera() const;
    std::optional<Vec2> mouseOnSlate() const;
    input::CameraContext cameraContext() const;
    std::optional<ShotInput> opponentShot() const; // The one the computer is lining up or has just hit
    double drawnCueElevation() const;
    cues::Choice cueInHand(bool theirs) const;
    cues::CueSet myCues() const;
    cues::CueSet theirCues() const; // The other side's four
    bool atTable() const { return screen_ == Screen::Playing || (screen_ == Screen::Cues && cuesFromTable_); }
    bool canTryCue() const;         // Not online, in a lesson or in the lag
    void tryCloth(int look);
    void openStore(ui::StoreChoice on = {}); // From the home screen, the cues or the card, and back to it
    void drawStoreScreen();
    void buyInStore(const ui::StoreAsk& ask);
    void useFromStore();
    void lookAtGood();                       // Tried at the table, or on the card
    bool clothOnShow() const { return screen_ == Screen::Store && storeShown_.tab == ui::StoreTab::Tables; }
    void setUpStorePicture();
    int clothOnTable() const;
    void tryCue(const cues::Choice& cue); // Puts the match away and opens Practice with it
    void syncCues();                // The scene has the cues now in use
    const TableState& displayTable() const;
    bool humanCanShoot() const;
    bool humanPlacing() const;
    void autoPlaceCueBall();
    // For pictures and checks: plays on, with a second computer player on the player's side, until
    // the opponent's turn is as asked. False if it never was.
    bool playUntil(const std::function<bool(const AITurn&)>& wanted, int maxSteps);
    // The same until `wanted` says so, asked before every step; `skill` plays for the player.
    bool playOn(const std::function<bool()>& wanted, int maxSteps, AIDifficulty skill = AIDifficulty::Medium);
    const AimPreview& aimPreview(); // Shot-aware preview for the current aim and spin, cached
    void aimAtRack();
    void faceBallOn(); // The start of a turn: towards a ball that may be hit
    double panFor(const Vec3& p) const;
    void toast(const std::string& t, ui::ToastKind k = ui::ToastKind::Info, double life = 3.0) { toasts_.push(t, k, life); }
    std::optional<Camera3D> showcaseCamera() const;

    LaunchOptions opts_;
    std::filesystem::path settingsPath_;
    AppSettings settings_{};
    bool settingsDirty_ = false;
    std::optional<text::Language> newLanguage_;

    MatchController mc_;
    ui::StartChoice choice_{};

    career::Progress progress_{};
    std::filesystem::path careerPath_; // Empty: nothing is kept
    int careerChoice_ = 0;             // Rival shown on the career screen
    int careerRival_ = -1;             // Rival being played, -1 in any other match
    moments::MatchStats stats_;
    std::string rackMoment_;           // Of the rack that has just ended
    moments::Records records_{};
    std::filesystem::path recordsPath_; // Empty: nothing is kept
    std::string recordNews_;
    card::Book cardBook_{};            // Titles won and the last 200 shots
    card::Watch cardWatch_{};
    std::filesystem::path cardPath_;   // Empty: nothing is kept
    bool cardDirty_ = false;
    store::Purse purse_{};
    std::filesystem::path pursePath_;  // Empty: nothing is kept
    store::RackPay rackChalk_{};       // Of the rack that has just ended
    int matchChalk_ = 0;               // Of this match so far
    moments::PositionBook positions_;
    bool showPositions_ = false;
    bool keepMatches_ = true;          // Off in automated runs unless they ask for it
    std::optional<moments::SavedMatch> saved_; // The unfinished one
    moments::MatchKeeper keeper_;
    moments::MatchFile matchFile_;
    bool matchSaveFailed_ = false;     // Said once a match
    std::optional<moments::WinningShot> winShot_; // Being shown again
    double winPause_ = 0.0;            // Before it starts
    bool skipReplay_ = false;             // Over with the next frame, so that the key does not answer the result too
    bool lags_ = true;                 // Off in automated runs unless they ask for it
    MatchConfig afterLag_{};           // The match a lag is for
    RulesState lagBefore_{};
    bool winReplays_ = true;           // Off in automated runs unless they ask for it
    std::optional<ui::CareerResult> careerResult_;

    std::unique_ptr<update::Updater> updater_; // Only in the testers' game
    bool updateGoesOn_ = false;                // Pressed, and the player has stayed on the home screen since
    bool updateFailed_ = false;                // Has been said

    rank::Standing rank_{};
    std::filesystem::path rankPath_;   // Empty: nothing is kept
    bool ranked_ = false;              // The match being played counts for the rank
    int rankedAt_ = 0;                 // Points when it began: how good its rival is
    std::optional<moments::SavedMatch> savedRanked_; // The unfinished one
    moments::MatchFile rankedFile_;
    std::optional<rank::Change> rankChange_; // By the match that has just ended
    double rankFor_ = 0.0;             // s it has been on the screen
    bool rankSaid_ = true;
    double uiClock_ = 0.0, uiDt_ = 0.0;

    story::Progress stories_{};
    std::filesystem::path storiesPath_; // Empty: nothing is kept
    bool storiesDirty_ = false;
    std::optional<moments::SavedMatch> savedStory_; // The unfinished one of a chapter
    moments::MatchFile storyFile_;
    std::optional<story::Watch> storyMatch_; // The one being played
    struct StorySolo {
        story::At at{};
        story::Solo tries;
    };
    std::optional<StorySolo> solo_;          // Or the hero alone at the table
    story::At storyBooked_{};   // What storyResult_ is about, to word it again in the other language
    story::News storyNews_{};
    std::optional<ui::StoryResult> storyResult_;
    std::optional<story::At> laid_;          // Whose table is behind the pages
    story::Telling telling_;
    ui::StoryScreens storyScreens_;
    int storyShown_ = 0;                     // Its hero is open on the screen
    bool storyPrizeNew_ = false;

    std::unique_ptr<net::FriendMatch> online_; // A room or a match with a friend
    net::HostLine* hostLine_ = nullptr;        // Its line, in a room made here
    std::unique_ptr<FriendBot> bot_;
    ui::OnlineChoice onlineChoice_{};
    std::string joinedCode_, friendWas_;
    int onlineMatches_ = 0;
    double roomFor_ = 0.0, copiedFor_ = 0.0;
    bool keepWaiting_ = false, askLeave_ = false;

    training::Progress trained_{};
    std::filesystem::path trainingPath_; // Empty: nothing is kept
    int trainingChoice_ = 0;             // Marked on the Training screen
    std::optional<training::Flow> exercise_; // The one being played
    bool trainingNews_ = false;          // The exercise just finished set a new best
    std::optional<ui::TrainingResult> trainingResult_;
    renderer::SceneRenderer scene_;
    input::CameraRig cam_;
    input::StrokeController stroke_;
    audio::AudioEngine audio_;
    WindowManager window_;
    ui::ImGuiRaylibBackend gui_;
    ui::Hud hud_;
    ui::HintFader hint_;     // Bottom-left control hint: first few shots only
    ui::MiscueNote miscueNote_;
    ui::BannerFader banner_; // Rule banners show for a few seconds, then fade
    int humanShots_ = 0;
    // The aim line simulates the stroke up to first contact; redo it only when its inputs change.
    struct AimCache {
        bool valid = false;
        ShotInput shot{};
        std::array<Vec3, kMaxBalls> ballPos{};
        double simTime = 0.0;
        AimPreview preview{};
    } aimCache_;
    input::PocketCaller caller_; // Heyball 8-ball called pocket (human turns)
    ui::Menus menus_;
    ui::ToastQueue toasts_;

    Screen screen_ = Screen::Playing;
    bool paused_ = false;
    bool showControls_ = false;
    bool quit_ = false;
    bool sceneReady_ = false;
    cues::Choice cueShown_{};      // On the Cues screen
    bool cuesFromTable_ = false;
    float cueTurn_ = -0.8f; // The patterns towards the player
    renderer::CueViews cueViews_;
    ui::CardChoice cardShown_{};   // On the "My card" screen
    ui::StoreChoice storeShown_{};
    Screen storeFrom_ = Screen::Start; // Where Back leads from the store
    bool cardFromStore_ = false;       // The card was opened there, to see an item on it
    int clothDrawn_ = 0;
    std::string cardName_;         // The name while it is written there
    ui::CardView cards_;
    double entranceFor_ = -1.0;    // s; below zero while there is none
    bool entranceDrawn_ = false;   // It is on the screen, and moving
    bool letGoFirst_ = false;      // What skipped the entrance is still held: it is not for the table
    double wonFor_ = 0.0;          // s the card has been beside the result
    std::unique_ptr<opening::Opening> opening_; // The game has only just started
    std::size_t openingHeard_ = 0;
    bool openingEnds_ = false, openingPress_ = false; // The second for the E2E suite
    ui::Wipe wipe_{};
    ui::WipeView wipes_;
    bool wipesOn_ = true;    // Off in automated runs unless they ask for it
    ui::Shown shown_{};    // What the last picture was of
    int tablesLaid_ = 0;     // Matches begun and racks set up since the start
    bool goBackSoon_ = false; // Once the screen that is left has been drawn
    std::optional<cues::Choice> trying_; // Practice with this cue for every shot ("Try on table")
    std::optional<int> triedCloth_;     // The same for a cloth
    std::string showcase_;           // Fixed presentation view until the user takes the camera
    int lastViewportW_ = 0, lastViewportH_ = 0;
    bool suppressMouse_ = false;
    bool rmbCameraDrag_ = false;
    int dragBall_ = -1;
    input::BallHand hand_;                                // Practice: arranging the balls...
    std::optional<input::CameraMode> viewBeforeMoving_;   // ... seen from above, and back
    bool handRoom_ = true;
    bool placeValid_ = true;
    input::PlacementDrag placeDrag_;
    bool wasPlacing_ = false;
    bool hudFullscreenRequest_ = false;
    TurnPhase prevPhase_ = TurnPhase::Aiming;
    std::size_t eventsSeen_ = 0;
    double soundTime_ = 0.0;     // Shot time up to which the hits have been heard
    rooms::RoomSound roomSound_;
    std::optional<rooms::Event> seen_; // What the room last saw, clapped for or not
    bool shotSeen_ = false, breakSeen_ = false, walkOnClapped_ = false;
    bool wasSimulating_ = false; // ... at the last look
    std::size_t replayEventIdx_ = 0;
    double prevClock_ = 1e9;
    double startOrbitYaw_ = 0.0;
    double fpsTimer_ = 0.0;
    int fpsFrames_ = 0, fps_ = 0;
    std::vector<double> frameMs_;
    renderer::GpuTimer gpuTimer_;
    PerfStats perf_;
    BallTrails trails_;
    FrameSample sample_{};
    double prevFrameStart_ = -1.0;
    input::EscAction escAction_ = input::EscAction::None; // This frame's Esc owner
    bool perfOverlay_ = false;       // F3 readout: GPU name, frame-time breakdown, bottleneck
    input::CameraInput camInput_{};
    bool pendingCancel_ = false;
    bool scriptedInput_ = false;     // E2E drives the stroke controller directly
    std::string captureNow_;         // Screenshot path to grab before the buffer swap
    bool prevTableOpen_ = true;
    double idleSeconds_ = 0.0; // Since the last mouse input
    int framesRun_ = 0;
    input::CursorPolicy cursor_;
    input::GamepadInput pad_;
    input::DeviceTracker device_;
    input::FastForward faster_; // The balls roll faster while Space or A is held
    double rollRate_ = 1.0;
    input::Vibration vibration_;
    input::PadMotor motor_;
    input::Motors motorsNow_{};             // What the controller was last told
    bool ownShot_ = false;             // The shot being played is the player's, not the computer's or a friend's
    bool motorsPaused_ = false;
    input::PadMenuGate padMenu_;
    std::optional<input::PadRaws> scriptedPad_; // E2E: stands in for the hardware
    bool pointerHidden_ = false;
    bool padEditing_ = false;    // A slider is being moved with the controller
    bool padHinted_ = false;     // The controller's own hint has had its turn
    bool padUnknownTold_ = false;
    int hintFrom_ = 0;           // Shots taken when the present hint appeared
    Vector2 cursorRestore_{0.0f, 0.0f};
};

int runApp(int argc, char** argv);
int runE2ESuite(GameApp& app); // e2e_suite.cpp

} // namespace snooker::app
