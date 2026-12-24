// Play a friend, the room, and the panels of an online match.
#include "app/ui/menus.hpp"

#include "app/text/names.hpp"
#include "app/text/strings.hpp"
#include "app/ui/theme.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace snooker::ui {

using namespace theme;
using text::tr;
using text::trf;

namespace {

constexpr ImGuiWindowFlags kScreenFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                          ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;

bool hit(const char* id, const UiRect& r) {
    ImGui::SetCursorScreenPos(ImVec2(r.x, r.y));
    return ImGui::InvisibleButton(id, ImVec2(r.w, r.h));
}
void fill(ImDrawList* dl, const UiRect& r, ImU32 col, float rounding) {
    dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), col, rounding);
}
void ring(ImDrawList* dl, const UiRect& r, ImU32 col, float rounding, float s) {
    const float e = 5.0f * s;
    dl->AddRect(ImVec2(r.x - e, r.y - e), ImVec2(r.right() + e, r.bottom() + e), col, rounding + e, 0, 4.0f * s);
}
void middle(ImDrawList* dl, ImFont* f, float size, const UiRect& r, float room, ImU32 col, const char* str) {
    theme::text(dl, f, fitSize(f, size, r.w - room, str), ImVec2(r.x + r.w * 0.5f, r.y + r.h * 0.5f), 0.5f, col, str);
}

// Covers the window, with no margins.
bool beginScreen(const char* id) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    return ImGui::Begin(id, nullptr, kScreenFlags);
}
void endScreen() {
    ImGui::End();
    ImGui::PopStyleVar(2);
}

// The way out, top right
bool exitChip(ImDrawList* dl, const ImGuiRaylibBackend& gui, const char* label) {
    const float s = gui.scale(), size = 22.0f * s, h = size * 1.9f;
    const std::string str = gui.pad() ? keyLabel(label, true, padText(PadSymbol::B, *gui.pad())) : std::string(label);
    const float w = chipWidth(gui.body(), size, str.c_str());
    const UiRect r{ImGui::GetIO().DisplaySize.x - 44.0f * s - w, 36.0f * s, w, h};
    const bool clicked = hit("exit", r), hot = ImGui::IsItemHovered();
    chip(dl, gui.body(), size, ImVec2(r.x, r.y + h * 0.5f), 0.0f, hot ? kInk : kWhite, hot ? kWhite : kInk, str.c_str());
    return clicked;
}

} // namespace

void Menus::openOnline(const std::string& news) {
    onlineNews_ = news;
    typing_ = Typing::None;
}

void Menus::padLetters(std::string& written, const MenuKeys& k, std::string_view letters, std::size_t most) {
    if (written.empty()) turnLetter(written, 1, letters);
    turnLetter(written, k.down, letters);
    if (k.right > 0) addLetter(written, most, letters);
    if (k.right < 0 && characters(written) > 1) eraseLast(written);
}

bool Menus::writeName(std::string& name, const MenuKeys& k, bool pad) {
    ImGui::SetNextFrameWantCaptureKeyboard(true);
    for (const ImWchar c : ImGui::GetIO().InputQueueCharacters) typeName(name, c);
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) eraseLast(name);
    if (pad) padLetters(name, k, nameLetters(), net::kNameLength);
    return k.ok || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
}

void Menus::stopTyping() { typing_ = Typing::None; }

MenuActions Menus::drawOnline(OnlineChoice& o, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    ImGuiIO& io = ImGui::GetIO();
    const float s = gui.scale();
    const bool pad = gui.pad().has_value();
    std::string& name = o.name;
    if (pad && onlineFocus_ == kFocusNone) onlineFocus_ = kOnMake;
    const auto setTyping = [&](Typing t) {
        typing_ = t;
        if (t == Typing::Name) nameBefore_ = name;
    };
    const auto nameDone = [&] {
        name = net::cleanName(name);
        a.settingsChanged = name != nameBefore_;
        typing_ = Typing::None;
    };
    const auto join = [&] {
        if (o.code.size() == net::kCodeLength) a.joinRoom = true;
        else setTyping(Typing::Code);
    };
    const auto choose = [&](int spot) {
        if (spot == kOnMake) a.makeRoom = true;
        else if (spot == kOnCode) o.code.size() == net::kCodeLength ? join() : setTyping(Typing::Code);
        else if (spot == kOnJoin) join();
        else if (spot == kOnTiles + kNameTile) setTyping(Typing::Name);
        else stepOnlineOption(o.match, spot - kOnTiles, 1);
    };

    if (!covered_) {
        const Typing before = typing_;
        const MenuKeys k = menuKeys();
        // A keyboard writes at any time: into the name once it was chosen, into the code otherwise
        ImGui::SetNextFrameWantCaptureKeyboard(true);
        std::string& written = typing_ == Typing::Name ? name : o.code;
        const std::string old = written;
        for (const ImWchar c : io.InputQueueCharacters) typing_ == Typing::Name ? typeName(written, c) : typeCode(written, c);
        if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) eraseLast(written);
        if (typing_ != Typing::Name && io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V, false)) {
            const char* pasted = ImGui::GetClipboardText();
            if (const std::string code = net::tidyCode(pasted != nullptr ? pasted : ""); !code.empty()) o.code = code;
        }
        if (written != old) onlineNews_.clear();
        const bool leaves = ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
        if (typing_ == Typing::None) {
            onlineFocus_ = stepOnlineFocus(onlineFocus_, k.down);
            if (k.right != 0) {
                if (onlineFocus_ == kOnCode && k.right > 0) onlineFocus_ = kOnJoin;
                else if (onlineFocus_ == kOnJoin && k.right < 0) onlineFocus_ = kOnCode;
                else if (onlineFocus_ >= kOnTiles) stepOnlineOption(o.match, onlineFocus_ - kOnTiles, k.right);
            }
            if (k.ok) {
                if (onlineFocus_ != kFocusNone) choose(onlineFocus_);
                else if (!o.code.empty()) join(); // Typed with nothing marked
                else onlineFocus_ = kOnMake;
            }
        } else if (typing_ == before) {
            const std::string_view letters = typing_ == Typing::Name ? nameLetters() : codeLetters();
            const std::size_t most = typing_ == Typing::Name ? net::kNameLength : net::kCodeLength;
            if (pad) padLetters(written, k, letters, most);
            if (k.ok || leaves) {
                if (typing_ == Typing::Name) {
                    nameDone();
                } else {
                    typing_ = Typing::None;
                    if (k.ok && o.code.size() == net::kCodeLength) onlineFocus_ = kOnJoin;
                }
            }
        }
    }
    if (!pad && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) && typing_ == Typing::None) onlineFocus_ = kFocusNone;

    const OnlineLayout L = onlineLayout(io.DisplaySize.x, io.DisplaySize.y, s);
    if (beginScreen("##online")) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        fill(dl, L.steam, kBlue, 0.0f);
        fill(dl, L.codes, kGreen, 0.0f);
        fill(dl, L.bar, kWhite, 0.0f);

        // Left: where the Steam friends will be
        const float x = 44.0f * s;
        dl->PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(L.steam.right(), L.steam.bottom()), true);
        const float R = 190.0f * s;
        theme::ball(dl, gui.ballDigits(), ImVec2(L.steam.w * 0.72f, L.steam.bottom() + R * 0.18f), R, 9, kWhite);
        dl->AddCircle(ImVec2(L.steam.w * 0.34f, L.steam.bottom() + R * 0.08f), R + 4.0f * s, withAlpha(kWhite, 0.28f), 0, 7.0f * s);
        theme::ball(dl, gui.ballDigits(), ImVec2(L.steam.w * 0.34f, L.steam.bottom() + R * 0.08f), R, 8, kWhite);
        dl->PopClipRect();
        theme::text(dl, gui.display(66.0f * s), fitSize(gui.display(66.0f * s), 66.0f * s, L.steam.w - 2.0f * x, tr("Play a friend")), ImVec2(x, 62.0f * s), 0.0f, kWhite, tr("Play a friend"));
        theme::text(dl, gui.display(38.0f * s), 38.0f * s, ImVec2(x, 142.0f * s), 0.0f, kWhite, tr("Steam friends"));
        fill(dl, L.card, withAlpha(kWhite, 0.14f), 20.0f * s);
        const float cx = L.card.x + 26.0f * s, cw = L.card.w - 52.0f * s;
        theme::text(dl, gui.bold(), fitSize(gui.bold(), 30.0f * s, cw, tr("Not here yet")), ImVec2(cx, L.card.y + 38.0f * s), 0.0f, kWhite, tr("Not here yet"));
        theme::paragraph(dl, gui.body(), 22.0f * s, ImVec2(cx, L.card.y + 66.0f * s), cw, withAlpha(kWhite, 0.88f),
                         tr("Inviting friends comes with the Steam version of the game. Until then, use a room code."));

        // Right: the room code
        const float rx = L.make.x, rw = L.make.w;
        theme::text(dl, gui.display(38.0f * s), 38.0f * s, ImVec2(rx, 142.0f * s), 0.0f, kWhite, tr("Room code"));
        const char* how = o.server ? tr("One of you makes a room, the other types its code.")
                                   : tr("One of you makes a room, the other types its code. For now you both have to be on the same Wi-Fi or network.");
        theme::paragraph(dl, gui.body(), 22.0f * s, ImVec2(rx, 172.0f * s), rw, withAlpha(kWhite, 0.92f), how);
        if (hit("make", L.make)) choose(kOnMake);
        fill(dl, L.make, ImGui::IsItemHovered() ? kInk : kWhite, L.make.h * 0.5f);
        middle(dl, gui.display(50.0f * s), 50.0f * s, L.make, 60.0f * s, ImGui::IsItemHovered() ? kWhite : kInk, tr("Make a room"));
        if (onlineFocus_ == kOnMake) ring(dl, L.make, kAmber, L.make.h * 0.5f, s);

        theme::text(dl, gui.bold(), 28.0f * s, ImVec2(rx, L.boxes[0].y - 30.0f * s), 0.0f, kWhite, tr("Got a code?"));
        for (std::size_t i = 0; i < L.boxes.size(); ++i) {
            const UiRect& b = L.boxes[i];
            ImGui::PushID(static_cast<int>(i));
            if (hit("box", b)) setTyping(Typing::Code), onlineFocus_ = kOnCode;
            ImGui::PopID();
            const bool full = i < o.code.size();
            fill(dl, b, full ? kWhite : withAlpha(kWhite, 0.2f), 16.0f * s);
            if (full) {
                const char letter[2] = {o.code[i], '\0'};
                theme::text(dl, gui.bold(), 54.0f * s, ImVec2(b.x + b.w * 0.5f, b.y + b.h * 0.5f), 0.5f, kInk, letter);
            }
            const std::size_t at = typing_ == Typing::Code && pad && !o.code.empty() ? o.code.size() - 1 : o.code.size();
            if (typing_ != Typing::Name && i == at) dl->AddRect(ImVec2(b.x, b.y), ImVec2(b.right(), b.bottom()), kAmber, 16.0f * s, 0, 5.0f * s);
        }
        if (onlineFocus_ == kOnCode && typing_ == Typing::None)
            ring(dl, {L.boxes[0].x, L.boxes[0].y, L.boxes[5].right() - L.boxes[0].x, L.boxes[0].h}, kAmber, 16.0f * s, s);
        const bool whole = o.code.size() == net::kCodeLength;
        if (hit("join", L.join)) choose(kOnJoin);
        fill(dl, L.join, whole ? (ImGui::IsItemHovered() ? kOrange : kInk) : withAlpha(kWhite, 0.2f), L.join.h * 0.5f);
        middle(dl, gui.bold(), 34.0f * s, L.join, 36.0f * s, withAlpha(kWhite, whole ? 1.0f : 0.7f), tr("Join"));
        if (onlineFocus_ == kOnJoin) ring(dl, L.join, kAmber, L.join.h * 0.5f, s);

        // Under the code: what went wrong, or how to write it
        const float ny = L.boxes[0].bottom() + 26.0f * s;
        std::string line = onlineNews_;
        if (typing_ != Typing::None && pad)
            line = trf("{0}: change the letter    {1}: next, back    {2}: done", {padText(PadSymbol::DpadUpDown, *gui.pad()), padText(PadSymbol::DpadSides, *gui.pad()), padText(PadSymbol::A, *gui.pad())});
        if (!line.empty()) {
            const float h = paragraphHeight(gui.body(), 23.0f * s, rw - 44.0f * s, line.c_str()) + 26.0f * s;
            dl->AddRectFilled(ImVec2(rx, ny), ImVec2(rx + rw, ny + h), kAmber, 18.0f * s);
            theme::paragraph(dl, gui.body(), 23.0f * s, ImVec2(rx + 22.0f * s, ny + 13.0f * s), rw - 44.0f * s, kInk, line.c_str());
        } else {
            theme::paragraph(dl, gui.body(), 22.0f * s, ImVec2(rx, ny), rw, withAlpha(kWhite, 0.88f), tr("Letters and numbers, 6 in all. Ctrl+V pastes a code."));
        }

        // The room to make
        for (int i = 0; i < kOnlineTiles; ++i) {
            const UiRect& r = L.tiles[static_cast<std::size_t>(i)];
            ImGui::PushID(100 + i);
            const bool clicked = hit("option", r), hot = ImGui::IsItemHovered(), back = ImGui::IsItemClicked(ImGuiMouseButton_Right);
            ImGui::PopID();
            const bool editing = i == kNameTile && typing_ == Typing::Name;
            if (clicked && !editing) choose(kOnTiles + i);
            if (back && i != kNameTile) stepOnlineOption(o.match, i, -1);
            const HomeOption v = onlineOption(o.match, name, i);
            fill(dl, r, hot ? kPaperHover : kPaper, 22.0f * s);
            if (editing) dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), kAmber, 22.0f * s, 0, 5.0f * s);
            else if (onlineFocus_ == kOnTiles + i) dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), kBlue, 22.0f * s, 0, 4.0f * s);
            const float tx = r.x + 24.0f * s, room = r.w - 48.0f * s;
            theme::text(dl, gui.body(), fitSize(gui.body(), 23.0f * s, room, v.label.c_str()), ImVec2(tx, r.y + r.h * 0.30f), 0.0f, kMuted, v.label.c_str());
            const std::string value = editing ? name : v.value;
            const float vs = fitSize(gui.bold(), 36.0f * s, room, value.c_str());
            theme::text(dl, gui.bold(), vs, ImVec2(tx, r.y + r.h * 0.58f), 0.0f, kInk, value.c_str());
            if (editing && std::fmod(ImGui::GetTime(), 1.0) < 0.6) {
                const float ex = tx + (value.empty() ? 0.0f : textWidth(gui.bold(), vs, value.c_str())) + 3.0f * s;
                dl->AddRectFilled(ImVec2(ex, r.y + r.h * 0.58f - 16.0f * s), ImVec2(ex + 3.0f * s, r.y + r.h * 0.58f + 16.0f * s), kInk);
            }
            for (int k = 0; k < v.count; ++k)
                dl->AddCircleFilled(ImVec2(tx + 3.0f * s + static_cast<float>(k) * 12.0f * s, r.y + r.h * 0.84f), 3.2f * s, k == v.index ? kBlue : rgb(187, 193, 210));
            if (typing_ == Typing::Name && !editing && clicked) nameDone();
        }
        if (typing_ == Typing::Name && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsMouseHoveringRect(ImVec2(L.tiles[kNameTile].x, L.tiles[kNameTile].y), ImVec2(L.tiles[kNameTile].right(), L.tiles[kNameTile].bottom())))
            nameDone();

        if (exitChip(dl, gui, tr("Back"))) a.mainMenu = true;
    }
    endScreen();
    if ((a.makeRoom || a.joinRoom || a.mainMenu) && typing_ == Typing::Name) nameDone();
    return a;
}

MenuActions Menus::drawRoom(const RoomModel& m, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const ImGuiIO& io = ImGui::GetIO();
    const float s = gui.scale();
    if (!covered_ && menuKeys().ok && m.together) a.ready = true;
    const RoomLayout L = roomLayout(io.DisplaySize.x, io.DisplaySize.y, s);
    if (beginScreen("##room")) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float w = io.DisplaySize.x, mid = w * 0.5f;
        fill(dl, {0.0f, 0.0f, w, L.bar.y}, kBlue, 0.0f);
        fill(dl, L.bar, kWhite, 0.0f);
        const std::string title = m.hosting ? tr("Your room") : (m.friendName.empty() ? tr("Room") : trf("{0}'s room", {m.friendName}));
        theme::text(dl, gui.display(66.0f * s), fitSize(gui.display(66.0f * s), 66.0f * s, w * 0.6f, title.c_str()), ImVec2(44.0f * s, 62.0f * s), 0.0f, kWhite, title.c_str());

        const char* label = m.code.empty() ? tr("Making the room") : (m.hosting ? tr("Tell your friend this code") : tr("Room code"));
        theme::text(dl, gui.body(), 26.0f * s, ImVec2(mid, L.codeLabelY), 0.5f, kWhite, label);
        for (std::size_t i = 0; i < L.code.size(); ++i) {
            const UiRect& r = L.code[i];
            fill(dl, r, m.code.empty() ? withAlpha(kWhite, 0.25f) : kWhite, 18.0f * s);
            if (i >= m.code.size()) continue;
            const char letter[2] = {m.code[i], '\0'};
            theme::text(dl, gui.bold(), 64.0f * s, ImVec2(r.x + r.w * 0.5f, r.y + r.h * 0.5f), 0.5f, kInk, letter);
        }
        const float cy = L.copy.y + L.copy.h * 0.5f;
        if (m.hosting && !m.code.empty()) {
            if (hit("copy", L.copy)) a.copyCode = true;
            fill(dl, L.copy, withAlpha(kWhite, ImGui::IsItemHovered() ? 0.35f : 0.2f), L.copy.h * 0.5f);
            middle(dl, gui.body(), 24.0f * s, L.copy, 24.0f * s, kWhite, m.copied ? tr("Copied") : tr("Copy code"));
            if (m.nearOnly) // Beside it, so it is read before the code is passed on
                theme::paragraph(dl, gui.body(), 20.0f * s, ImVec2(L.code[5].right() + 30.0f * s, L.code[0].y + 14.0f * s), w - L.code[5].right() - 74.0f * s,
                                 withAlpha(kWhite, 0.92f), tr("Works for a friend on the same Wi-Fi or network."));
        } else if (!m.hosting && !m.together) {
            theme::text(dl, gui.body(), 24.0f * s, ImVec2(mid, cy), 0.5f, kWhite, tr("Looking for the room"));
        }

        // The two players
        const std::string names[2] = {m.name, m.together ? m.friendName : std::string(tr("Waiting for your friend"))};
        const bool ready[2] = {m.ready, m.friendReady};
        for (int i = 0; i < 2; ++i) {
            const ImVec2 c(L.ballX[i], L.ballY);
            if (i == 1 && !m.together) {
                const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 2.4f);
                dl->AddCircleFilled(c, L.ball, withAlpha(kWhite, 0.10f + 0.08f * pulse));
                theme::text(dl, gui.display(72.0f * s), 72.0f * s, c, 0.5f, withAlpha(kWhite, 0.75f), "?");
            } else {
                theme::ball(dl, gui.bold(), c, L.ball, i == 0 ? 8 : 9, kWhite);
            }
            const float ns = fitSize(gui.bold(), 38.0f * s, 480.0f * s, names[i].c_str());
            theme::text(dl, gui.bold(), i == 1 && !m.together ? std::min(ns, 28.0f * s) : ns, ImVec2(c.x, L.nameY), 0.5f, kWhite, names[i].c_str());
            if (m.together) {
                const char* state = ready[i] ? tr("state|Ready") : tr("Not ready yet");
                if (ready[i]) chip(dl, gui.body(), 22.0f * s, ImVec2(c.x, L.stateY), 0.5f, kGreen, kWhite, state);
                else theme::text(dl, gui.body(), 23.0f * s, ImVec2(c.x, L.stateY), 0.5f, withAlpha(kWhite, 0.8f), state);
            }
        }
        theme::text(dl, gui.display(48.0f * s), 48.0f * s, ImVec2(mid, L.ballY), 0.5f, withAlpha(kWhite, 0.65f), tr("vs"));

        // What is played, and Ready
        if (!m.game.empty()) {
            const float room = L.ready.x - 460.0f * s;
            theme::text(dl, gui.bold(), fitSize(gui.bold(), 38.0f * s, room, m.game.c_str()), ImVec2(44.0f * s, L.bar.y + L.bar.h * 0.34f), 0.0f, kInk, m.game.c_str());
            theme::text(dl, gui.body(), fitSize(gui.body(), 24.0f * s, room, m.settings.c_str()), ImVec2(44.0f * s, L.bar.y + L.bar.h * 0.62f), 0.0f, kMuted, m.settings.c_str());
        }
        const char* starts = tr("Starts when you are both ready");
        theme::text(dl, gui.body(), fitSize(gui.body(), 23.0f * s, 340.0f * s, starts), ImVec2(L.ready.x - 28.0f * s, L.bar.y + L.bar.h * 0.5f), 1.0f, kMuted, starts);
        if (hit("ready", L.ready) && m.together) a.ready = true;
        const bool hot = ImGui::IsItemHovered() && m.together;
        fill(dl, L.ready, !m.together ? withAlpha(kInk, 0.3f) : (m.ready ? kGreen : (hot ? kOrange : kInk)), L.ready.h * 0.5f);
        middle(dl, gui.display(62.0f * s), 62.0f * s, L.ready, 60.0f * s, kWhite, tr("Ready"));
        if (gui.pad() && m.together) ring(dl, L.ready, kInk, L.ready.h * 0.5f, s);

        if (exitChip(dl, gui, tr("Leave"))) a.mainMenu = true;
    }
    endScreen();
    return a;
}

int Menus::drawNotice(const Notice& n, const ImGuiRaylibBackend& gui) {
    int pressed = 0;
    const float s = gui.scale();
    const ImVec2 d = ImGui::GetIO().DisplaySize;
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), d, withAlpha(kInk, 0.55f));
    const float W = std::min(560.0f * s, d.x * 0.92f);
    ImGui::SetNextWindowPos(ImVec2(d.x * 0.5f, d.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(W, 0.0f), ImGuiCond_Always);
    if (ImGui::Begin("##notice", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 w = ImGui::GetWindowPos();
        const float pad = 28.0f * s, inner = W - pad * 2.0f, x = w.x + pad, top = 100.0f * s;
        const bool warn = n.tone == Notice::Tone::Warning;
        dl->AddRectFilled(w, ImVec2(w.x + W, w.y + top), warn ? kAmber : kBlue, ImGui::GetStyle().WindowRounding, ImDrawFlags_RoundCornersTop);
        theme::text(dl, gui.display(48.0f * s), fitSize(gui.display(48.0f * s), 48.0f * s, inner, n.title.c_str()), ImVec2(x, w.y + top * 0.5f), 0.0f, warn ? kInk : kWhite, n.title.c_str());
        float y = w.y + top + 24.0f * s;
        y += theme::paragraph(dl, gui.body(), 25.0f * s, ImVec2(x, y), inner, kInk, n.text.c_str());
        if (n.left >= 0.0) {
            y += 62.0f * s;
            theme::text(dl, gui.display(92.0f * s), 92.0f * s, ImVec2(w.x + W * 0.5f, y), 0.5f, kInk, clockText(n.left).c_str());
            y += 62.0f * s;
            const float f = static_cast<float>(std::clamp(n.left / std::max(n.total, 1.0), 0.0, 1.0)), h = 12.0f * s;
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + inner, y + h), kPaper, h * 0.5f);
            if (f > 0.02f) dl->AddRectFilled(ImVec2(x, y), ImVec2(x + inner * f, y + h), kBlue, h * 0.5f);
            y += h;
        }
        if (!n.note.empty()) {
            y += 18.0f * s;
            y += theme::paragraph(dl, gui.body(), 22.0f * s, ImVec2(x, y), inner, kMuted, n.note.c_str());
        }
        y += 26.0f * s;
        const float gap = 14.0f * s, bh = 64.0f * s, bw = n.second.empty() ? inner : (inner - gap) * 0.5f;
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, bh * 0.5f);
        if (theme::button(n.first.c_str(), ImVec2(bw, bh), kInk, kInkHover, kWhite)) pressed = 1;
        ImGui::SetItemDefaultFocus();
        if (!n.second.empty()) {
            ImGui::SameLine(0.0f, gap);
            if (theme::button(n.second.c_str(), ImVec2(bw, bh), kPaper, kPaperHover, kInk)) pressed = 2;
        }
        ImGui::PopStyleVar();
        ImGui::SetCursorScreenPos(ImVec2(x, y + bh));
        ImGui::Dummy(ImVec2(inner, 8.0f * s));
    }
    ImGui::End();
    gui.padLegend(false);
    return pressed;
}

} // namespace snooker::ui
