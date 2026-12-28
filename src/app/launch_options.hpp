#pragma once

#include <string>

namespace snooker::app {

// Command line (PROJECT.md section 4: CLI Automation & E2E Contract).
struct LaunchOptions {
    bool noMenu = false;
    bool modeGiven = false; // Else the 8-ball and 9-ball rules of last time
    std::string mode = "8ball";     // 8ball (Chinese) | 8ball-us | 9ball | 9ball-cn | snooker
    std::string play = "2p";        // 2p | ai | practice
    std::string ai = "medium";      // easy | medium | pro
    std::string lang;               // en | zh (empty: settings file, then the system)
    std::string quality;            // low | medium | high | ultra (empty: settings file)
    std::string view;               // 0..3 | hero | cue | orbit | overhead | pocket | legs | side_elevated
    int width = 1280;
    int height = 760;
    std::string screenshot;
    bool noAudio = false;
    bool e2eSuite = false;
    bool dev = false;               // The test account (dev_account.hpp)
    std::string e2eStages;          // Only these of its stages, by name: "cues,online"; empty: all
    std::string telemetryOut;
    std::string settingsPath;       // Empty: the per-user folder (user_files.hpp)
    int seed = 0;                   // Racks and AI errors; 0: a new one every match
    std::string overlay;            // Screenshot aid: pause | controls | perf | career | training | new_here | training_result
                                    // | opponent[_hit|_jump|_pushout] (a rival's turn in a real match), jump_foul (snooker)
                                    // | update[_loading|_failed] (a newer version, on the home screen)
                                    // | online | room | friend_turn | friend_lost | friend_result ...
    std::string pad;                // Screenshot aid: as if a controller were in use, by its symbols: letters | shapes | swapped (A and B)
    std::string cue;                // Screenshot aid: this cue in hand, owned or not: porcelain:play | :break | :jump | :snooker
    std::string cloth;              // The same for a cloth: midnight
    std::string recordsPath;        // The same for the records
    std::string careerPath;         // Empty: the per-user folder; automated runs keep none
    std::string storiesPath;        // The same for the stories
    int story = 0, chapter = 0;     // For pictures of them; chapters count from 1
    std::string cardPath;           // The same for the player's card
    std::string chalkPath;          // The same for the Chalk
    std::string rankPath;           // The same for the rank
    std::string trainingPath;       // The same for training.ini
    std::string matchPath;          // The same for the unfinished match
    int exercise = -1;              // Starts in this lesson or drill (core/training.hpp)
    std::string room;               // Rooms to choose from: plain (default) | club | arena | loft | studio
    std::string tableStyle;         // Of the Chinese table: tour (default) | xframe
    std::string server;             // Room server, host:port (empty: settings file, then online_server.hpp)
    std::string pockets;            // pro | club | standard (empty: settings file)
};

// Parses argv; returns an error message for bad input (empty on success).
std::string parseLaunchOptions(int argc, char** argv, LaunchOptions& out);

} // namespace snooker::app
