#pragma once

// The update button's Windows half: its own HTTPS, files, and starting the new game. Elsewhere there is none of it.

#include "app/update/updater.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace snooker::update {

// Follows no redirects, keeps no cookies. `secure` is only false in the tests.
std::unique_ptr<Web> windowsWeb(const std::string& host, int port, bool secure);
std::unique_ptr<Pc> windowsPc(double startSeconds = 60.0); // A virus scanner may look at the new game first

std::filesystem::path ownExe();
void sayRunning(); // The first picture is on the screen: the game that started this one may close
void openSite();   // In the browser

} // namespace snooker::update
