// The opening, and how one screen gives way to the next.

#include "app/game_app.hpp"

#include "app/branding.hpp"
#include "app/text/strings.hpp"
#include "app/ui/theme.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace snooker::app {

using text::tr;

// The ball whose colour a screen's circle has. 0 is the white.
int GameApp::rimOf(int screen) {
    switch (static_cast<Screen>(screen)) {
        case Screen::Start: return 0;
        case Screen::Store: return 1;
        case Screen::Card: return 3;
        case Screen::Cues: return 5;
        case Screen::Training: return 6;
        case Screen::Online:
        case Screen::Room: return 3;
        default: return 2; // The career and its stories
    }
}

void GameApp::startOpening() {
    opening_ = std::make_unique<opening::Opening>(mc_.geometry(), mc_.config().ruleset, matchSeed());
    openingHeard_ = 0;
    wipes_.ball(8); // Painted now, not as it comes
}

void GameApp::updateOpening(double dt, int key, bool windowKey) {
    bool pressed = false;
    for (; key != 0; key = GetKeyPressed()) pressed = pressed || opening::startsGame(key);
    if (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT) || windowKey) pressed = false; // Alt+Enter, Alt+Tab, F
    for (const int button : {MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT, MOUSE_BUTTON_MIDDLE}) pressed = pressed || (!suppressMouse_ && IsMouseButtonPressed(button));
    for (const bool down : pad_.frame().pressed) pressed = pressed || down;
    pressed = pressed || std::exchange(openingPress_, false);
    if (pressed) {
        letGoFirst_ = true; // It is not for the home screen
        if (!settings_.animations) return leaveOpening(false);
        opening_->press();
    }
    opening_->update(dt);
    // Each hit is heard as long after the last frame's as it happened after them
    const auto& hits = opening_->events();
    const input::CamPose view = opening_->view();
    const Vec3 right = (view.target - view.position).cross(view.up).normalized();
    for (; openingHeard_ < hits.size(); ++openingHeard_) {
        const auto cues = audio::cuesFor(hits, openingHeard_, std::clamp((hits[openingHeard_].position - view.position).dot(right), -0.8, 0.8));
        for (int c = 0; c < cues.count; ++c) {
            audio::SoundCue cue = cues.cue[static_cast<std::size_t>(c)];
            cue.echo = std::max(cue.echo, 0.5);
            audio_.play(cue);
        }
    }
    if (opening_->stage() == opening::Opening::Stage::Over) openingEnds_ = true; // Once this frame has been drawn
}

void GameApp::leaveOpening(bool withCircle) {
    opening_.reset();
    openingEnds_ = false;
    if (!withCircle) return;
    wipes_.takePicture();
    wipe_ = {};
    wipe_.kind = ui::Wipe::Kind::Open;
    wipe_.rim = 8;
}

void GameApp::renderOpening() {
    scene_.setRoom(room());
    renderer::SceneFrame f{};
    const input::CamPose p = opening_->view();
    const auto at = [](const Vec3& v) { return Vector3{static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)}; };
    f.camera = {at(p.position), at(p.target), at(p.up), static_cast<float>(p.fovyDeg), CAMERA_PERSPECTIVE};
    const TableState table = opening_->table();
    f.table = &table;
    scene_.render(f);
}

void GameApp::drawOpening() {
    using namespace ui::theme;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float s = gui_.scale();
    const double hit = opening_->sinceHit();
    const auto shade = [&](float from, float to, float strength) { // So that white can be read on whatever the room is
        dl->AddRectFilledMultiColor(ImVec2(0.0f, from), ImVec2(size.x, to), withAlpha(rgb(6, 7, 12), from < to ? strength : 0.0f), withAlpha(rgb(6, 7, 12), strength), withAlpha(rgb(6, 7, 12), 0.0f), withAlpha(rgb(6, 7, 12), 0.0f));
    };
    shade(0.0f, 0.62f * size.y, 0.72f);

    // The name, letter by letter
    const std::string_view name = brand::kName;
    ImFont* font = gui_.display(190.0f * s);
    const float want = std::min(190.0f * s, 190.0f * s * 0.86f * size.x / std::max(1.0f, textWidth(font, 190.0f * s, brand::kName)));
    const float total = textWidth(font, want, brand::kName);
    const float in = static_cast<float>(std::clamp(opening_->waited() / 0.7, 0.0, 1.0));
    float x = 0.5f * (size.x - total);
    const float y = 0.27f * size.y;
    for (std::size_t i = 0; i < name.size(); ++i) {
        const char one[2] = {name[i], 0};
        const float w = textWidth(font, want, one);
        const opening::Letter l = opening::letterAt(static_cast<int>(i), static_cast<int>(name.size()), hit);
        const float alpha = l.alpha * in;
        if (alpha > 0.0f) {
            const int from = dl->VtxBuffer.Size;
            ui::theme::text(dl, font, want, ImVec2(x, y + 0.035f * want), 0.0f, withAlpha(rgb(0, 0, 0), 0.45f * alpha), one);
            ui::theme::text(dl, font, want, ImVec2(x, y), 0.0f, withAlpha(kWhite, alpha), one);
            const ImVec2 c(x + 0.5f * w, y);
            const float a = l.turn * 3.14159265f / 180.0f, cs = std::cos(a), sn = std::sin(a);
            for (int v = from; v < dl->VtxBuffer.Size; ++v) {
                ImVec2& p = dl->VtxBuffer[v].pos;
                const float px = p.x - c.x, py = p.y - c.y;
                p = {c.x + px * cs - py * sn + l.x * want, c.y + px * sn + py * cs + l.y * want};
            }
        }
        x += w;
    }

    if (opening_->stage() == opening::Opening::Stage::Waiting) {
        const char* press = gui_.pad() ? tr("Press any button") : tr("Press any key");
        const float beat = 0.5f + 0.5f * std::cos(static_cast<float>(opening_->waited()) * 2.6f);
        ui::theme::text(dl, gui_.bold(), 38.0f * s, ImVec2(0.5f * size.x, 0.45f * size.y), 0.5f, withAlpha(kWhite, in * (0.45f + 0.55f * beat)), press);
    }
    if (const float t = static_cast<float>(opening_->cover()); t > 0.0f) { // The 8 comes
        const input::CamPose p = opening_->view();
        const auto v = [](const Vec3& q) { return Vector3{static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z)}; };
        const Camera3D cam{v(p.position), v(p.target), v(p.up), static_cast<float>(p.fovyDeg), CAMERA_PERSPECTIVE};
        const TableState table = opening_->table();
        Vec3 from{0.0, 0.03, -0.6};
        for (const BallState& b : table.balls)
            if (b.inTable && !b.pocketed && b.number == 8 && b.id != kCueBallId) from = b.pos;
        const Vector2 start = GetWorldToScreen(v(from), cam);
        const float k = t * t * (3.0f - 2.0f * t), grow = std::pow(t, 2.6f);
        const float r = 0.02f * size.y + 0.54f * std::hypot(size.x, size.y) * grow; // In the end its edge is just out of sight
        const ImVec2 c(start.x + (0.5f * size.x - start.x) * k, start.y + (0.5f * size.y - start.y) * k);
        ui::rollingBall(dl, wipes_.ball(8), c, r, -2.2f * (1.0f - k));
    }
}

// ------------------------------------------------------------------------------------------- from one screen to the next
ui::Shown GameApp::shownNow() const {
    ui::Shown s{};
    s.screen = static_cast<int>(screen_);
    s.depth = screen_ == Screen::Playing ? ui::Shown::kTable : screen_ == Screen::Start ? 0 : screen_ == Screen::Story || screen_ == Screen::Room ? 2 : 1;
    s.match = tablesLaid_;
    s.lag = lagging();
    return s;
}

void GameApp::seeScreens(bool drawn) {
    if (drawn && framesRun_ == 5 && (opts_.overlay.starts_with("roll_") || opts_.overlay.starts_with("circle_"))) return poseWipe();
    if (drawn && wipesOn_ && settings_.animations && !opening_) wipes_.prepare();
    const ui::Shown now = shownNow();
    // The game's own doing, or a key's, before anything was drawn: there is no picture of the old screen. A friend's
    // start is one of those, so in the room every picture is kept.
    const bool begun = !drawn && shown_.screen == static_cast<int>(Screen::Room) && now.depth == ui::Shown::kTable && wipes_.hasPicture();
    if (drawn && wipesOn_ && settings_.animations && screen_ == Screen::Room && now == shown_) wipes_.takePicture();
    const ui::Shown was = std::exchange(shown_, now);
    if (now == was || (!drawn && !begun) || !wipesOn_ || !settings_.animations) return;
    const ui::Wipe::Kind kind = ui::wipeBetween(was, now);
    if (kind == ui::Wipe::Kind::None) return;
    if (kind == ui::Wipe::Kind::Ball) {
        wipe_ = ui::ballWipe((lagging() ? afterLag_ : mc_.config()).ruleset);
    } else {
        wipe_ = {};
        wipe_.kind = kind;
        const ImVec2 m = ImGui::GetIO().MousePos, size = ImGui::GetIO().DisplaySize;
        if (!device_.pad() && !scriptedPad_ && m.x >= 0.0f && m.y >= 0.0f && m.x <= size.x && m.y <= size.y) wipe_.x = m.x / size.x, wipe_.y = m.y / size.y;
        wipe_.rim = rimOf(now.depth == ui::Shown::kTable || (was.depth != ui::Shown::kTable && was.depth > now.depth) ? was.screen : now.screen);
    }
    if (drawn) wipes_.takePicture();
}

void GameApp::poseWipe() {
    wipes_.takePicture();
    const std::string_view which = opts_.overlay;
    if (which.starts_with("roll_")) {
        screen_ = Screen::Playing;
        wipe_ = ui::ballWipe(which == "roll_nine" ? GameRulesetType::NineBall : which == "roll_gold" ? GameRulesetType::ChineseNineBall : which == "roll_red" ? GameRulesetType::Snooker : GameRulesetType::Heyball);
        wipe_.at = 0.5 * ui::kBallWipe - 0.05;
        return;
    }
    const bool close = which == "circle_close";
    screen_ = close ? Screen::Start : Screen::Store;
    wipe_ = {};
    wipe_.kind = close ? ui::Wipe::Kind::Close : ui::Wipe::Kind::Open;
    wipe_.rim = close ? 5 : 1;
    wipe_.x = 0.66f, wipe_.y = close ? 0.4f : 0.1f;
    wipe_.at = 0.5 * ui::kCircleWipe - 0.05;
}

bool GameApp::wipeHolds() const { return wipe_.kind == ui::Wipe::Kind::Ball && !online_; }

bool GameApp::updateWipe(double dt, bool pressed) {
    if (!wipe_.on()) return false;
    const bool ball = wipe_.kind == ui::Wipe::Kind::Ball;
    for (const bool down : pad_.frame().pressed) pressed = pressed || down;
    pressed = pressed || ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Space, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    if (ball && pressed && !online_) {
        wipe_ = {};
        letGoFirst_ = true;
        audio_.setRolling({});
        return true;
    }
    ui::advance(wipe_, dt);
    if (ball) { // It is heard going by
        audio::RollingGain g{};
        if (wipe_.on()) audio::addRolling(g, {3.0, 2.0 * std::clamp(wipe_.at / ui::kBallWipe, 0.0, 1.0) - 1.0});
        audio_.setRolling(audio::rollingLevel(g));
    }
    return false;
}

void GameApp::drawWipe() {
    if (!wipe_.on() || !wipes_.hasPicture()) return;
    wipes_.draw(ImGui::GetForegroundDrawList(), wipe_);
}

} // namespace snooker::app
