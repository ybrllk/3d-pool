#include "app/audio/mixer.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace snooker::audio {

namespace {

constexpr double kSoundInRack = 130.0; // m/s through touching balls
constexpr double kHardBreak = 1.0;     // N s on the first ball
constexpr double kFullEcho = 1.02;     // N s: a 6 m/s ball

bool isGame(Sfx s) { return s <= Sfx::TableThump; }

struct Plan {
    int layers;
    int takes;
};
Plan planFor(Sfx s) {
    switch (s) {
        case Sfx::BallClack: return {9, 4};
        case Sfx::CueStrike: return {6, 3};
        case Sfx::RailThump: return {5, 3};
        case Sfx::PocketRattle: return {4, 2};
        case Sfx::PocketDrop: return {1, 5};
        default: return {1, 1};
    }
}

} // namespace

ImpactCues cuesFor(const std::vector<ImpactEvent>& shot, std::size_t i, double pan) {
    constexpr double kFaintest = 0.0015; // N s
    const ImpactEvent& e = shot[i];
    const double impulse = std::abs(e.impulse);
    ImpactCues out{};
    if (e.type != ImpactType::BallPocketed && impulse < kFaintest) return out;
    SoundCue c{sfxForImpact(e.type), impactHardness(e.type, impulse), pan, 0.8, 0.0};
    if (e.type == ImpactType::BallPocketed) c.delay = 0.09; // It has to fall first
    if (e.type == ImpactType::CueStrike || e.type == ImpactType::BallBall) {
        const double k = std::min(impulse / kFullEcho, 1.0);
        c.echo = 0.55 + 0.9 * k * k; // Hard hits wake the room
    }
    if (e.type == ImpactType::BallBall) {
        const auto first = std::find_if(shot.begin(), shot.end(), [](const ImpactEvent& x) { return x.type == ImpactType::BallBall; });
        if (e.time - first->time < 1e-6) c.delay = std::hypot(e.position.x - first->position.x, e.position.z - first->position.z) / kSoundInRack;
        if (impulse > kHardBreak && e.time - first->time < 0.01)
            out.cue[static_cast<std::size_t>(out.count++)] = {Sfx::TableThump, c.hardness, pan, c.echo, c.delay};
    }
    out.cue[static_cast<std::size_t>(out.count++)] = c;
    return out;
}

void addRolling(RollingGain& to, const RollingBall& ball) {
    if (ball.speed <= 0.0) return;
    const StereoGain p = panLaw(std::clamp(ball.pan, -1.0, 1.0) * 0.6);
    const double low = 0.0052 * std::pow(ball.speed, 0.9), high = 0.0012 * std::pow(std::max(ball.speed - 0.4, 0.0), 1.2);
    to.lowLeft += low * low * p.left * p.left;
    to.lowRight += low * low * p.right * p.right;
    to.highLeft += high * high * p.left * p.left;
    to.highRight += high * high * p.right * p.right;
}

RollingGain rollingLevel(const RollingGain& s) {
    return {std::sqrt(s.lowLeft), std::sqrt(s.lowRight), std::sqrt(s.highLeft), std::sqrt(s.highRight)};
}

Mixer::Mixer() : reverb_(roomEcho()) {
    for (int t = 0; t < kSfxCount; ++t) {
        const auto type = static_cast<Sfx>(t);
        const Plan plan = planFor(type);
        Bank& b = bank_[static_cast<std::size_t>(t)];
        b.takes = plan.takes;
        for (int l = 0; l < plan.layers; ++l) {
            // Evenly spaced to the ear, up to the hardest hit
            b.hardness.push_back(plan.layers > 1 ? std::pow(0.02, 1.0 - static_cast<double>(l) / (plan.layers - 1)) : 1.0);
            for (int v = 0; v < plan.takes; ++v)
                b.sounds.push_back(synthesize(type, b.hardness.back(), static_cast<uint32_t>(1 + v * 7 + l * 31)).samples);
        }
    }
    Rng rng(77);
    for (std::size_t i = 0; i < noise_.size(); ++i) {
        const std::vector<double> x = i < 2 ? bandNoise(rng, 1u << 17, 70.0, 420.0) : bandNoise(rng, 1u << 17, 500.0, 2600.0);
        double energy = 0.0;
        for (double v : x) energy += v * v;
        const double k = std::sqrt(static_cast<double>(x.size()) / energy);
        for (double v : x) noise_[i].push_back(static_cast<float>(v * k));
    }
}

void Mixer::play(const SoundCue& c) {
    if (muted_.load(std::memory_order_relaxed) || c.hardness <= 0.0) return;
    Bank& b = bank_[static_cast<std::size_t>(c.sfx)];
    std::size_t layer = 0;
    for (std::size_t l = 1; l < b.hardness.size(); ++l)
        if (c.hardness * c.hardness > b.hardness[l - 1] * b.hardness[l]) layer = l;
    const std::size_t take = static_cast<std::size_t>(b.next);
    b.next = (b.next + 1) % b.takes;
    // The nearest layer has the right tone; this makes it exactly as loud as the hit
    const double gain = mixLevel(c.sfx) * hardnessGain(c.hardness) / hardnessGain(b.hardness[layer]);
    const StereoGain p = panLaw(std::clamp(c.pan, -1.0, 1.0) * (isGame(c.sfx) ? 0.6 : 1.0));
    Voice v{};
    v.sound = &b.sounds[layer * static_cast<std::size_t>(b.takes) + take];
    v.wait = static_cast<std::size_t>(std::clamp(c.delay, 0.0, 1.0) * kSampleRate);
    v.left = static_cast<float>(gain * p.left);
    v.right = static_cast<float>(gain * p.right);
    v.echo = static_cast<float>(gain * c.echo);
    const std::size_t w = written_.load(std::memory_order_relaxed);
    if (w - read_.load(std::memory_order_acquire) >= kQueue) return; // The sound card has stopped asking
    queue_[w % kQueue] = v;
    written_.store(w + 1, std::memory_order_release);
}

void Mixer::setRolling(const RollingGain& g) {
    const double all[] = {g.lowLeft, g.lowRight, g.highLeft, g.highRight};
    for (std::size_t i = 0; i < rolling_.size(); ++i) rolling_[i].store(static_cast<float>(all[i]), std::memory_order_relaxed);
    rollingBeat_.fetch_add(1, std::memory_order_relaxed);
}

double clapLevel(Clapping c) {
    switch (c) {
        case Clapping::Few: return 0.40;
        case Clapping::Polite: return 0.30;
        case Clapping::Warm: return 0.45;
        case Clapping::Long: return 0.68;
        case Clapping::Count: break;
    }
    return 0.0;
}

void Mixer::setRoomSounds(std::unique_ptr<const RoomSounds> sounds) {
    if (roomSounds_ || !sounds) return;
    roomSounds_ = std::move(sounds);
    roomReady_.store(roomSounds_.get(), std::memory_order_release);
}

void Mixer::setRoom(const RoomLevels& l) {
    const float all[] = {l.air, l.club, l.hall, l.music, l.walkOn};
    for (std::size_t i = 0; i < roomWanted_.size(); ++i) roomWanted_[i].store(all[i], std::memory_order_relaxed);
}

void Mixer::clap(Clapping c, double volume) {
    const RoomSounds* room = roomSounds_.get();
    if (!room || volume <= 0.0 || c >= Clapping::Count || muted_.load(std::memory_order_relaxed)) return;
    const std::size_t w = clapsWritten_.load(std::memory_order_relaxed);
    if (w - clapsRead_.load(std::memory_order_acquire) >= kClapQueue) return;
    clapTake_ = 1 - clapTake_;
    clapQueue_[w % kClapQueue] = {&room->claps[static_cast<std::size_t>(c)][static_cast<std::size_t>(clapTake_)], 0, static_cast<float>(clapLevel(c) * std::min(volume, 1.0))};
    clapsWritten_.store(w + 1, std::memory_order_release);
}

void Mixer::renderRoom(float* left, float* right) {
    constexpr std::size_t n = Reverb::kBlock;
    constexpr float kUnit = 1.0f / 32767.0f;
    const RoomSounds* room = roomReady_.load(std::memory_order_acquire);
    if (!room) return;
    const std::array<const WideSound*, 5> loops = {&room->air, &room->club, &room->hall, &room->music, &room->walkOn};
    for (std::size_t l = 0; l < loops.size(); ++l) {
        const float target = roomWanted_[l].load(std::memory_order_relaxed), from = roomNow_[l];
        float to = from + (target - from) * 0.03f; // Over about 90 ms, so that no change is heard as a step
        if (to < 1e-5f) to = 0.0f;
        roomNow_[l] = to;
        if (from == 0.0f && to == 0.0f) {
            if (l == 4) roomAt_[l] = 0; // The walk-on begins at its beginning each time
            continue;
        }
        const std::vector<int16_t>& s = loops[l]->samples;
        const std::size_t frames = loops[l]->frames();
        for (std::size_t i = 0; i < n; ++i) {
            const float k = (from + (to - from) * static_cast<float>(i) / static_cast<float>(n)) * kUnit;
            const std::size_t at = (roomAt_[l] + i) % frames * 2;
            left[i] += s[at] * k;
            right[i] += s[at + 1] * k;
        }
        roomAt_[l] = (roomAt_[l] + n) % frames;
    }
    const std::size_t w = clapsWritten_.load(std::memory_order_acquire);
    std::size_t r = clapsRead_.load(std::memory_order_relaxed);
    for (; r != w; ++r) { // A free place, or the one that has gone on longest
        Clap* to = &claps_[0];
        for (Clap& c : claps_)
            if (!c.sound || (to->sound && c.at > to->at)) to = &c;
        *to = clapQueue_[r % kClapQueue];
    }
    clapsRead_.store(r, std::memory_order_release);
    for (Clap& c : claps_) {
        if (!c.sound) continue;
        const std::size_t count = std::min(n, c.sound->frames() - c.at);
        const int16_t* s = c.sound->samples.data() + c.at * 2;
        for (std::size_t i = 0; i < count; ++i) {
            left[i] += s[i * 2] * c.gain * kUnit;
            right[i] += s[i * 2 + 1] * c.gain * kUnit;
        }
        c.at += count;
        if (c.at == c.sound->frames()) c.sound = nullptr;
    }
}

void Mixer::start(const Voice& v) {
    // A free voice, or the one nearest its end
    Voice* to = &voices_[0];
    std::size_t least = static_cast<std::size_t>(-1);
    for (Voice& o : voices_) {
        const std::size_t left = o.sound ? o.wait + o.sound->size() - o.at : 0;
        if (left < least) {
            least = left;
            to = &o;
        }
    }
    *to = v;
}

void Mixer::renderBlock() {
    constexpr std::size_t n = Reverb::kBlock;
    std::array<float, n> left{}, right{}, echo{};
    const std::size_t w = written_.load(std::memory_order_acquire);
    std::size_t r = read_.load(std::memory_order_relaxed);
    for (; r != w; ++r) start(queue_[r % kQueue]);
    read_.store(r, std::memory_order_release);

    for (Voice& v : voices_) {
        if (!v.sound) continue;
        const std::size_t from = std::min(v.wait, n), count = std::min(n - from, v.sound->size() - v.at);
        v.wait -= from;
        const float* s = v.sound->data() + v.at;
        for (std::size_t i = 0; i < count; ++i) {
            left[from + i] += s[i] * v.left;
            right[from + i] += s[i] * v.right;
            echo[from + i] += s[i] * v.echo;
        }
        v.at += count;
        if (v.at == v.sound->size()) v.sound = nullptr;
    }

    // If the game stops for a moment (a window being dragged), the balls stop sounding too
    const uint32_t beat = rollingBeat_.load(std::memory_order_relaxed);
    sinceBeat_ = beat != beatSeen_ ? 0 : sinceBeat_ + n;
    beatSeen_ = beat;
    const bool alive = sinceBeat_ < static_cast<std::size_t>(kSampleRate) / 4;
    for (std::size_t c = 0; c < rolling_.size(); ++c) {
        const float target = alive ? rolling_[c].load(std::memory_order_relaxed) : 0.0f, from = rollingNow_[c];
        float to = from + (target - from) * 0.12f; // Over about 20 ms
        if (to < 1e-6f) to = 0.0f;
        rollingNow_[c] = to;
        if (from == 0.0f && to == 0.0f) continue;
        std::array<float, n>& side = c % 2 == 0 ? left : right;
        for (std::size_t i = 0; i < n; ++i)
            side[i] += noise_[c][(noiseAt_ + i) % noise_[c].size()] * (from + (to - from) * static_cast<float>(i) / static_cast<float>(n));
    }
    noiseAt_ = (noiseAt_ + n) % noise_[0].size();

    reverb_.process(echo.data(), left.data(), right.data());
    renderRoom(left.data(), right.data());
    const float want = muted_.load(std::memory_order_relaxed) ? 0.0f : 1.0f;
    for (std::size_t i = 0; i < n; ++i) {
        open_ += std::clamp(want - open_, -0.002f, 0.002f); // 10 ms
        limiter_.process(left[i], right[i]);
        block_[i * 2] = left[i] * open_;
        block_[i * 2 + 1] = right[i] * open_;
    }
}

void Mixer::render(float* out, std::size_t frames) {
    while (frames > 0) {
        if (blockLeft_ == 0) {
            renderBlock();
            blockLeft_ = Reverb::kBlock;
        }
        const std::size_t n = std::min(frames, blockLeft_);
        std::copy_n(block_.data() + (Reverb::kBlock - blockLeft_) * 2, n * 2, out);
        out += n * 2;
        frames -= n;
        blockLeft_ -= n;
    }
}

} // namespace snooker::audio
