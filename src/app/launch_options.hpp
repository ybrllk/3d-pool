#pragma once

#include <string>

namespace snooker::app {

// Command line (PROJECT.md section 4: CLI Automation & E2E Contract).
struct LaunchOptions {
    bool noMenu = false;
    std::string mode = "heyball";   // heyball | 9ball | snooker
    std::string table = "joyq8";    // joyq8 | wpbsa12
    std::string play = "2p";        // 2p | ai | practice
    std::string ai = "medium";      // easy | medium | pro
    std::string quality;            // low | medium | high | ultra (empty: settings file)
    std::string view;               // 0..3 | hero | cue | orbit | overhead | pocket | legs | side_elevated
    int width = 1280;
    int height = 760;
    std::string screenshot;
    bool noAudio = false;
    bool e2eSuite = false;
    std::string telemetryOut;
    std::string settingsPath = "3d-pool.ini";
    std::string overlay;            // Screenshot aid: pause | controls
    std::string tableStyle;         // Cabinet prototype: joy (default) | xframe
    std::string pockets;            // pro | club | standard (empty: settings file)
};

// Parses argv; returns an error message for bad input (empty on success).
std::string parseLaunchOptions(int argc, char** argv, LaunchOptions& out);

} // namespace snooker::app
