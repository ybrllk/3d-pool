#include "app/ui/online_model.hpp"

#include "app/text/names.hpp"
#include "app/text/strings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace snooker::ui {

using text::tr;
using text::trf;

namespace {

constexpr int kGames = 5;

int gameIndex(const StartChoice& c) {
    switch (playedMode(c)) {
        case GameRulesetType::Heyball: return 0;
        case GameRulesetType::AmericanEightBall: return 1;
        case GameRulesetType::NineBall: return 2;
        case GameRulesetType::ChineseNineBall: return 3;
        case GameRulesetType::Snooker: return 4;
    }
    return 0;
}

std::size_t lastCharacter(std::string_view text) { // Where it starts
    std::size_t i = text.size();
    while (i > 0) {
        --i;
        if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) break;
    }
    return i;
}

} // namespace

// ------------------------------------------------------------------------------------------- Play a friend
OnlineLayout onlineLayout(float width, float height, float scale) {
    OnlineLayout l{};
    const float s = scale, barH = std::min(180.0f * s, height * 0.28f), pad = 44.0f * s;
    l.bar = {0.0f, height - barH, width, barH};
    l.steam = {0.0f, 0.0f, width * 0.5f, l.bar.y};
    l.codes = {l.steam.w, 0.0f, width - l.steam.w, l.bar.y};
    l.card = {pad - 16.0f * s, 186.0f * s, l.steam.w - 2.0f * (pad - 16.0f * s), 150.0f * s};

    const float x = l.codes.x + pad, w = l.codes.w - 2.0f * pad;
    l.make = {x, 240.0f * s, w, 100.0f * s};
    const float gap = 10.0f * s, boxH = 96.0f * s, joinW = 164.0f * s, y = 436.0f * s;
    const float boxW = std::min(78.0f * s, (w - joinW - 26.0f * s - gap * 5.0f) / 6.0f);
    for (std::size_t i = 0; i < l.boxes.size(); ++i) l.boxes[i] = {x + static_cast<float>(i) * (boxW + gap), y, boxW, boxH};
    l.join = {x + w - joinW, y, joinW, boxH};

    const float tileGap = 18.0f * s, tileH = std::min(112.0f * s, barH * 0.64f);
    const float tileW = (width - 2.0f * pad - tileGap * static_cast<float>(kOnlineTiles - 1)) / static_cast<float>(kOnlineTiles);
    for (int i = 0; i < kOnlineTiles; ++i)
        l.tiles.push_back({pad + (tileW + tileGap) * static_cast<float>(i), l.bar.y + (barH - tileH) * 0.5f, tileW, tileH});
    return l;
}

HomeOption onlineOption(const StartChoice& c, const std::string& name, int tile) {
    if (tile == 0) return {tr("Game"), text::modeName(playedMode(c)), gameIndex(c), kGames, true};
    if (tile == kNameTile) return {tr("Your name"), name.empty() ? tr("Player") : name, 0, 0, true};
    StartChoice person = c;
    person.play = PlayMode::Local2Player;
    return homeOption(person, tile);
}

void stepOnlineOption(StartChoice& c, int tile, int dir) {
    c.play = PlayMode::Local2Player;
    if (tile == 0) {
        const int i = (gameIndex(c) + dir + kGames) % kGames;
        c.mode = i < 2 ? GameRulesetType::Heyball : (i == 4 ? GameRulesetType::Snooker : GameRulesetType::NineBall);
        if (c.mode == GameRulesetType::Heyball) c.americanEight = i == 1;
        if (c.mode == GameRulesetType::NineBall) c.chineseNine = i == 3;
    } else if (tile != kNameTile) {
        stepHomeOption(c, tile, dir);
    }
}

int stepOnlineFocus(int focus, int down) {
    if (down == 0) return focus;
    if (focus == kFocusNone) return kOnMake; // The first press only shows where it is
    return std::clamp(focus + down, kOnMake, kOnTiles + kOnlineTiles - 1);
}

// ------------------------------------------------------------------------------------------- The room
RoomLayout roomLayout(float width, float height, float scale) {
    RoomLayout l{};
    const float s = scale, barH = std::min(180.0f * s, height * 0.28f), pad = 44.0f * s, mid = width * 0.5f;
    l.bar = {0.0f, height - barH, width, barH};
    const float w = 92.0f * s, gap = 10.0f * s, h = 112.0f * s, y = 172.0f * s;
    const float x = mid - (w * 6.0f + gap * 5.0f) * 0.5f;
    for (std::size_t i = 0; i < l.code.size(); ++i) l.code[i] = {x + static_cast<float>(i) * (w + gap), y, w, h};
    l.codeLabelY = y - 32.0f * s;
    l.copy = {mid - 95.0f * s, y + h + 22.0f * s, 190.0f * s, 46.0f * s};
    const float top = l.copy.bottom() + 26.0f * s, names = 104.0f * s; // The balls take what is left above the names
    l.ball = std::min(95.0f * s, (l.bar.y - 26.0f * s - names - top) * 0.5f);
    l.ballY = top + l.ball;
    l.ballX[0] = mid - 306.0f * s;
    l.ballX[1] = mid + 306.0f * s;
    l.nameY = l.ballY + l.ball + 36.0f * s;
    l.stateY = l.nameY + 48.0f * s;
    const float readyW = 240.0f * s, readyH = std::min(120.0f * s, barH * 0.68f);
    l.ready = {width - pad - readyW, l.bar.y + (barH - readyH) * 0.5f, readyW, readyH};
    return l;
}

std::string roomSettings(const MatchConfig& c) {
    std::string s = c.ruleset == GameRulesetType::ChineseNineBall ? trf("First to {0}", {std::to_string(c.targetPoints)}) : matchLengthText(c.bestOfFrames);
    s += "  ·  " + trf("{0} pockets", {text::pocketsName(c.pockets)});
    if (c.shotClockEnabled) s += "  ·  " + trf("{0} s a shot", {std::to_string(std::lround(c.shotClockSeconds))});
    return s;
}

// ------------------------------------------------------------------------------------------- Typing
std::string_view codeLetters() { return net::kCodeLetters; }
std::string_view nameLetters() { return "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-"; }

std::size_t characters(std::string_view text) {
    return static_cast<std::size_t>(std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}

void typeCode(std::string& code, unsigned character) {
    if (character >= 'a' && character <= 'z') character -= 'a' - 'A';
    if (code.size() < net::kCodeLength && character > 0 && character < 0x80 && codeLetters().find(static_cast<char>(character)) != std::string_view::npos)
        code += static_cast<char>(character);
}

void typeName(std::string& name, unsigned c) {
    std::string next = name;
    if (c < 0x80) {
        next += static_cast<char>(c);
    } else if (c < 0x800) {
        next += static_cast<char>(0xC0 | (c >> 6));
        next += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        next += static_cast<char>(0xE0 | (c >> 12));
        next += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        next += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        return; // Little pictures: no font here has them
    }
    if (c == ' ' ? !name.empty() && name.back() != ' ' && characters(name) < net::kNameLength : net::cleanName(next) == next) name = next;
}

void eraseLast(std::string& text) { text.resize(lastCharacter(text)); }

void turnLetter(std::string& text, int dir, std::string_view letters) {
    if (dir == 0) return;
    if (text.empty()) {
        text = letters.front();
        return;
    }
    const std::size_t at = lastCharacter(text);
    const std::size_t i = letters.find(text.substr(at));
    const int n = static_cast<int>(letters.size());
    text.resize(at);
    text += i == std::string_view::npos ? letters.front() : letters[static_cast<std::size_t>((static_cast<int>(i) + dir + n) % n)];
}

void addLetter(std::string& text, std::size_t most, std::string_view letters) {
    if (characters(text) >= most) return;
    const std::size_t small = letters.find('a'); // A name goes on in small letters
    text += text.empty() || small == std::string_view::npos ? letters.front() : letters[small];
}

// ------------------------------------------------------------------------------------------- Words
std::string endText(net::FriendMatch::End end, net::Line::Trouble trouble, const std::string& name, bool server) {
    using End = net::FriendMatch::End;
    using Trouble = net::Line::Trouble;
    const std::string who = name.empty() ? tr("Your friend") : name;
    switch (end) {
        case End::None:
        case End::YouLeft: return {};
        case End::FriendLeft: return trf("{0} has left.", {who});
        case End::FriendGone: return trf("{0} did not come back.", {who});
        case End::OtherVersion: return tr("You two have different versions of the game. Both need the newest one.");
        case End::OutOfStep: return tr("The two games no longer agree. Please make a new room.");
        case End::LineTrouble: break;
    }
    switch (trouble) {
        case Trouble::None: return {};
        case Trouble::NoServer: return tr("The room server does not answer. Check your internet connection, or try again later.");
        case Trouble::NoRoom:
            return server ? tr("There is no room with that code. Check it with your friend.")
                          : tr("No room with that code on this network. You both have to be on the same Wi-Fi or network.");
        case Trouble::RoomFull: return tr("Two players are in that room already.");
        case Trouble::Refused: return tr("The room server is busy. Try again in a minute.");
        case Trouble::RoomClosed: return tr("The room has closed.");
    }
    return {};
}

std::string clockText(double seconds) {
    const int s = std::max(0, static_cast<int>(std::ceil(seconds)));
    char b[16];
    std::snprintf(b, sizeof(b), "%d:%02d", s / 60, s % 60);
    return b;
}

int connectionBars(int delayMs) {
    if (delayMs < 0) return 0;
    return delayMs <= 90 ? 4 : (delayMs <= 180 ? 3 : (delayMs <= 350 ? 2 : 1));
}

bool isPlacing(TurnPhase p) {
    return p == TurnPhase::PlaceCueInD || p == TurnPhase::BallInHandBehindHeadString || p == TurnPhase::BallInHandAnywhere;
}

std::string matchLine(bool mine, TurnPhase phase, const std::string& name, const ShotClockState& clock) {
    if (phase == TurnPhase::MatchOver) return tr("Match over");
    const std::string who = mine ? std::string(tr("Your turn")) : friendLine(phase, name);
    if (phase == TurnPhase::Simulating || isFrameEndPhase(phase) || who.empty()) return tr("The match goes on while this is open.");
    if (!clock.enabled) return who;
    return who + "  \u00b7  " + trf("{0} s", {std::to_string(static_cast<int>(std::ceil(clock.remainingSeconds)))});
}

std::string friendLine(TurnPhase phase, const std::string& name) {
    if (isPlacing(phase)) return trf("{0} is placing the cue ball", {name});
    switch (phase) {
        case TurnPhase::Aiming: return trf("{0} is lining up", {name});
        case TurnPhase::FoulDecision:
        case TurnPhase::PushOutDecision:
        case TurnPhase::BreakDecision: return trf("{0} is choosing", {name});
        default: return {};
    }
}

std::string waitText(const FriendWait& w, bool match) {
    if (w.gone) return trf("{0} has left.", {w.name});
    if (w.asked) return trf("Waiting for {0}", {w.name});
    if (w.friendAsked) return match ? trf("{0} wants a rematch", {w.name}) : trf("{0} is ready", {w.name});
    return {};
}

} // namespace snooker::ui
