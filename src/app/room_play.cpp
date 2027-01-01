// What the people in the room do while a match is played (rooms/room_sound.hpp says when).

#include "app/game_app.hpp"

#include "app/ui/board_paint.hpp"

#include <utility>

namespace snooker::app {

bool GameApp::watched() const { return screen_ == Screen::Playing && !mc_.isPractice() && !drilling(); }

void GameApp::syncBoard() {
    if (room() != rooms::Room::Arena) return;
    rooms::ScoreBoard b;
    if (watched()) {
        const auto& cfg = mc_.config();
        const auto& r = mc_.rulesState();
        b.match = true;
        b.names = playerNames();
        const bool oneFrame = r.targetPoints <= 0 && cfg.bestOfFrames <= 1;
        b.score = oneFrame && r.ruleset == GameRulesetType::Snooker ? r.scores : mc_.matchScore();
        b.length = r.targetPoints > 0 ? text::trf("First to {0}", {std::to_string(r.targetPoints)}) : oneFrame ? std::string(text::tr("Single frame")) : ui::matchLengthText(cfg.bestOfFrames);
    }
    if (boardShown_ == b) return;
    scene_.setBoard(ui::paintBoard(b));
    boardShown_ = std::move(b);
}

void GameApp::soundRoom(double dt) {
    rooms::Now now;
    now.room = room();
    now.atTable = screen_ == Screen::Playing;
    now.match = watched();
    now.walkOn = entranceOn();
    now.hush = !now.walkOn && !isFrameEndPhase(mc_.phase());
    if (!opening_) roomSound_.update(dt, now); // The opening is quiet but for its balls
    audio_.setRoom(roomSound_.levels(settings_.roomVolume, settings_.musicVolume), settings_.roomVolume > 0.0f || settings_.musicVolume > 0.0f);
    // The players are clapped in
    const bool clapped = now.walkOn && now.match && entranceDrawn_;
    if (clapped && !std::exchange(walkOnClapped_, true))
        if (const auto c = rooms::clapsFor(now.room, rooms::Event::WalkOn)) audio_.clap(*c, settings_.roomVolume);
    if (!now.walkOn) walkOnClapped_ = false;
}

void GameApp::applaud(const moments::News& news) {
    const bool running = mc_.phase() == TurnPhase::Simulating, ended = std::exchange(shotSeen_, running) && !running;
    if (running) breakSeen_ = mc_.rulesState().isBreakShot;
    std::optional<rooms::Event> what;
    if (news.matchOver) what = rooms::Event::Match;
    else if (news.breakMark >= 147) what = rooms::Event::Maximum;
    else if (news.breakMark >= 100) what = rooms::Event::Hundred;
    else if (news.rackOver) what = news.moment != moments::RackMoment::None ? rooms::Event::FineRack : rooms::Event::Rack;
    else if (news.breakMark > 0) what = rooms::Event::Fifty;
    else if (ended && !breakSeen_ && !mc_.rulesState().lastFoul.occurred && mc_.replay().hasRecording() && rooms::fineShot(mc_.replay().sample(0.0), mc_.lastTelemetry(), mc_.geometry())) what = rooms::Event::FineShot;
    if (!what) return;
    seen_ = what;
    if (const auto c = rooms::clapsFor(room(), *what)) audio_.clap(*c, settings_.roomVolume);
}

} // namespace snooker::app
