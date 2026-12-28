#include "app/settings_io.hpp"

#include "app/branding.hpp"
#include "app/career/looks.hpp"
#include "app/user_files.hpp"
#include "net/codec.hpp"
#include "net/room_line.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <fstream>
#include <sstream>

namespace snooker::app {

namespace {

std::string_view trim(std::string_view v) {
    while (!v.empty() && std::isspace(static_cast<unsigned char>(v.front()))) v.remove_prefix(1);
    while (!v.empty() && std::isspace(static_cast<unsigned char>(v.back()))) v.remove_suffix(1);
    return v;
}

std::string lower(std::string_view v) {
    std::string out(v);
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool parseFloat(std::string_view v, float& out) {
    // std::from_chars for floats is not available on every MinGW / libstdc++ we target.
    std::string tmp(v);
    char* end = nullptr;
    const float f = std::strtof(tmp.c_str(), &end);
    if (end == tmp.c_str() || *end != '\0') return false;
    if (!(f == f)) return false; // NaN
    out = f;
    return true;
}

bool parseInt(std::string_view v, int& out) {
    int x = 0;
    const auto r = std::from_chars(v.data(), v.data() + v.size(), x);
    if (r.ec != std::errc() || r.ptr != v.data() + v.size()) return false;
    out = x;
    return true;
}

bool parseBool(std::string_view v, bool& out) {
    const std::string l = lower(v);
    if (l == "1" || l == "true" || l == "yes" || l == "on") { out = true; return true; }
    if (l == "0" || l == "false" || l == "no" || l == "off") { out = false; return true; }
    return false;
}

template <typename E, std::size_t N>
bool parseEnum(std::string_view v, const char* const (&names)[N], E& out) {
    const std::string l = lower(v);
    for (std::size_t i = 0; i < N; ++i) {
        if (l == lower(names[i])) {
            out = static_cast<E>(i);
            return true;
        }
    }
    int idx = 0;
    if (parseInt(v, idx) && idx >= 0 && static_cast<std::size_t>(idx) < N) {
        out = static_cast<E>(idx);
        return true;
    }
    return false;
}

constexpr const char* kLanguage[] = {"auto", "en", "zh"};
constexpr const char* kQuality[] = {"Low", "Medium", "High", "Ultra"};
constexpr const char* kDisplay[] = {"Windowed", "BorderlessFullscreen"};
constexpr const char* kFps[] = {"VSync", "60", "120", "144", "Uncapped"};
constexpr const char* kAim[] = {"Full", "Short", "Off"};
constexpr const char* kStroke[] = {"PullBackRelease", "VelocityPushThrough"};
constexpr const char* kPockets[] = {"Pro", "Club", "Standard"};
constexpr const char* kNineRules[] = {"American", "Chinese"};
constexpr const char* kEightRules[] = {"Chinese", "American"};

constexpr std::string_view kCueKeys[cues::kTypes] = {"cue_play", "cue_break", "cue_jump", "cue_snooker"};

constexpr std::string_view kCardKeys[card::kParts] = {"frame", "background", "title", "ball", "entrance"};

bool parseCardItem(card::Part part, std::string_view v, int& out) {
    const std::string id = lower(v);
    out = card::itemIndex(part, id);
    return card::itemsOf(part)[static_cast<std::size_t>(out)].id == id;
}

bool parseCue(std::string_view v, int& out) {
    const std::string id = lower(v);
    out = cues::styleIndex(id);
    return cues::styles()[static_cast<std::size_t>(out)].id == id;
}

// Until December 2026 there were five cloths, saved by their number.
bool parseCloth(std::string_view v, int& out) {
    int n = 0;
    if (parseInt(v, n)) {
        if (n < 0 || n > 4) return false;
        out = n;
        return true;
    }
    const std::string id = lower(v);
    out = career::lookIndex(id);
    return career::cloths()[static_cast<std::size_t>(out)].id == id;
}

// Until December 2026 there was one cue, saved by its number.
bool parseOldCue(std::string_view v, cues::CueSet& out) {
    constexpr const char* kOld[] = {"house", "harbour", "rosewood", "carbon", "crown"};
    int n = 0;
    if (!parseInt(v, n) || n < 0 || n >= static_cast<int>(std::size(kOld))) return false;
    out.fill(cues::styleIndex(kOld[n]));
    return true;
}

const char* fmtFloat(float f, char (&buf)[32]) {
    std::snprintf(buf, sizeof(buf), "%.3f", static_cast<double>(f));
    return buf;
}

} // namespace

AppSettings sanitized(AppSettings s) {
    s.strokeSensitivity = std::clamp(s.strokeSensitivity, 0.4f, 2.5f);
    s.aimSensitivity = std::clamp(s.aimSensitivity, 0.3f, 2.0f);
    s.padAimSpeed = std::clamp(s.padAimSpeed, 0.3f, 2.0f);
    s.microAimStepDeg = std::clamp(s.microAimStepDeg, 0.01f, 0.5f);
    s.precisionFactor = std::clamp(s.precisionFactor, 0.05f, 1.0f);
    s.cameraDamping = std::clamp(s.cameraDamping, 2.0f, 30.0f);
    s.fieldOfView = std::clamp(s.fieldOfView, 30.0f, 75.0f);
    s.defaultCamera = std::clamp(s.defaultCamera, 0, 3);
    if (s.targetPoints != 20 && s.targetPoints != 50 && s.targetPoints != 100) s.targetPoints = 30;
    s.masterVolume = std::clamp(s.masterVolume, 0.0f, 1.0f);
    s.roomVolume = std::clamp(s.roomVolume, 0.0f, 1.0f);
    s.musicVolume = std::clamp(s.musicVolume, 0.0f, 1.0f);
    s.aiLevel = std::clamp(s.aiLevel, 0, 2);
    s.cloth = std::clamp(s.cloth, 0, career::kLooks - 1);
    for (int& cue : s.cues)
        if (cue < 0 || cue >= cues::kStyles) cue = 0;
    s.card = card::known(s.card);
    s.onlineName = net::cleanName(s.onlineName);
    if (!net::parseServer(s.onlineServer)) s.onlineServer.clear();
    return s;
}

std::string serializeSettings(const AppSettings& in) {
    const AppSettings s = sanitized(in);
    char b[32];
    std::ostringstream o;
    o << "; " << brand::kName << " settings (edit freely; invalid values fall back to defaults)\n";
    o << "[ui]\nlanguage=" << kLanguage[static_cast<int>(s.language)] << "\n\n[graphics]\n";
    o << "quality=" << kQuality[static_cast<int>(s.quality)] << "\n";
    o << "display=" << kDisplay[static_cast<int>(s.display)] << "\n";
    o << "fps_cap=" << kFps[static_cast<int>(s.fpsCap)] << "\n";
    o << "show_fps=" << (s.showFps ? 1 : 0) << "\n";
    o << "\n[controls]\n";
    o << "aim_assist=" << kAim[static_cast<int>(s.aimAssist)] << "\n";
    o << "stroke=" << kStroke[static_cast<int>(s.stroke)] << "\n";
    o << "stroke_sensitivity=" << fmtFloat(s.strokeSensitivity, b) << "\n";
    o << "aim_sensitivity=" << fmtFloat(s.aimSensitivity, b) << "\n";
    o << "pad_aim_speed=" << fmtFloat(s.padAimSpeed, b) << "\n";
    o << "vibration=" << (s.vibration ? 1 : 0) << "\n";
    o << "micro_aim_step_deg=" << fmtFloat(s.microAimStepDeg, b) << "\n";
    o << "precision_factor=" << fmtFloat(s.precisionFactor, b) << "\n";
    o << "miscues=" << (s.miscues ? 1 : 0) << "\n";
    o << "\n[camera]\n";
    o << "damping=" << fmtFloat(s.cameraDamping, b) << "\n";
    o << "fov=" << fmtFloat(s.fieldOfView, b) << "\n";
    o << "default_view=" << s.defaultCamera << "\n";
    o << "tv_camera=" << (s.tvCamera ? 1 : 0) << "\n";
    o << "shot_overview=" << (s.shotOverview ? 1 : 0) << "\n";
    o << "winning_replay=" << (s.winReplay ? 1 : 0) << "\n";
    o << "ball_trails=" << (s.ballTrails ? 1 : 0) << "\n";
    o << "\n[looks]\ncloth=" << career::cloths()[static_cast<std::size_t>(s.cloth)].id << "\n";
    for (std::size_t t = 0; t < s.cues.size(); ++t)
        o << kCueKeys[t] << "=" << cues::styles()[static_cast<std::size_t>(s.cues[t])].id << "\n";
    o << "\n[rooms]\n"; // auto: the usual one for that kind of match
    for (int p = 0; p < rooms::kPlaces; ++p) {
        const auto& room = s.rooms[static_cast<std::size_t>(p)];
        o << rooms::wordOf(static_cast<rooms::Place>(p)) << "=" << (room ? rooms::wordOf(*room) : "auto") << "\n";
    }
    o << "\n[card]\n";
    for (std::size_t p = 0; p < s.card.size(); ++p)
        o << kCardKeys[p] << "=" << card::itemsOf(static_cast<card::Part>(p))[static_cast<std::size_t>(s.card[p])].id << "\n";
    o << "entrances=" << (s.entrances ? 1 : 0) << "\n";
    o << "animations=" << (s.animations ? 1 : 0) << "\n";
    o << "\n[training]\noffered=" << (s.trainingOffered ? 1 : 0) << "\n";
    o << "\n[audio]\n";
    o << "muted=" << (s.muted ? 1 : 0) << "\n";
    o << "volume=" << fmtFloat(s.masterVolume, b) << "\n";
    o << "room=" << fmtFloat(s.roomVolume, b) << "\n";
    o << "music=" << fmtFloat(s.musicVolume, b) << "\n";
    o << "\n[match]\n";
    o << "shot_clock=" << (s.shotClock ? 1 : 0) << "\n";
    o << "ai_level=" << s.aiLevel << "\n";
    o << "pockets=" << kPockets[static_cast<int>(s.pockets)] << "\n";
    o << "eight_ball_rules=" << kEightRules[s.americanEight ? 1 : 0] << "\n";
    o << "nine_ball_rules=" << kNineRules[s.chineseNine ? 1 : 0] << "\n";
    o << "lag=" << (s.lag ? 1 : 0) << "\n";
    o << "target_points=" << s.targetPoints << "\n";
    o << "\n[online]\nname=" << s.onlineName << "\nserver=" << s.onlineServer << "\nshot_clock=" << (s.onlineClock ? 1 : 0) << "\n";
    return o.str();
}

AppSettings parseSettings(std::string_view text, std::vector<std::string>* warnings) {
    AppSettings s{};
    std::string section;
    std::size_t lineNo = 0;
    auto warn = [&](const std::string& msg) {
        if (warnings) warnings->push_back("line " + std::to_string(lineNo) + ": " + msg);
    };
    while (!text.empty()) {
        const std::size_t nl = text.find('\n');
        std::string_view line = trim(text.substr(0, nl));
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        ++lineNo;
        if (line.empty() || line.front() == ';' || line.front() == '#') continue;
        if (line.front() == '[') {
            const std::size_t close = line.find(']');
            section = lower(trim(line.substr(1, close == std::string_view::npos ? std::string_view::npos : close - 1)));
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) {
            warn("ignored (no '=')");
            continue;
        }
        const std::string key = section + "." + lower(trim(line.substr(0, eq)));
        const std::string_view val = trim(line.substr(eq + 1));
        bool ok = true;
        if (key == "ui.language") ok = parseEnum(val, kLanguage, s.language);
        else if (key == "graphics.quality") ok = parseEnum(val, kQuality, s.quality);
        else if (key == "graphics.display") ok = parseEnum(val, kDisplay, s.display);
        else if (key == "graphics.fps_cap") ok = parseEnum(val, kFps, s.fpsCap);
        else if (key == "graphics.show_fps") ok = parseBool(val, s.showFps);
        else if (key == "controls.aim_assist") ok = parseEnum(val, kAim, s.aimAssist);
        else if (key == "controls.stroke") ok = parseEnum(val, kStroke, s.stroke);
        else if (key == "controls.stroke_sensitivity") ok = parseFloat(val, s.strokeSensitivity);
        else if (key == "controls.aim_sensitivity") ok = parseFloat(val, s.aimSensitivity);
        else if (key == "controls.pad_aim_speed") ok = parseFloat(val, s.padAimSpeed);
        else if (key == "controls.vibration") ok = parseBool(val, s.vibration);
        else if (key == "controls.micro_aim_step_deg") ok = parseFloat(val, s.microAimStepDeg);
        else if (key == "controls.precision_factor") ok = parseFloat(val, s.precisionFactor);
        else if (key == "controls.miscues") ok = parseBool(val, s.miscues);
        else if (key == "camera.damping") ok = parseFloat(val, s.cameraDamping);
        else if (key == "camera.fov") ok = parseFloat(val, s.fieldOfView);
        else if (key == "camera.default_view") ok = parseInt(val, s.defaultCamera);
        else if (key == "camera.tv_camera") ok = parseBool(val, s.tvCamera);
        else if (key == "camera.shot_overview") ok = parseBool(val, s.shotOverview);
        else if (key == "camera.winning_replay") ok = parseBool(val, s.winReplay);
        else if (key == "camera.ball_trails") ok = parseBool(val, s.ballTrails);
        else if (key == "looks.cloth") ok = parseCloth(val, s.cloth);
        else if (key == "looks.cue") ok = parseOldCue(val, s.cues);
        else if (key.starts_with("looks.cue_")) {
            const auto type = std::find(std::begin(kCueKeys), std::end(kCueKeys), key.substr(6));
            if (type == std::end(kCueKeys)) warn("unknown key '" + key + "'");
            else ok = parseCue(val, s.cues[static_cast<std::size_t>(type - std::begin(kCueKeys))]);
        }
        else if (key.starts_with("rooms.")) {
            int p = 0;
            while (p < rooms::kPlaces && rooms::wordOf(static_cast<rooms::Place>(p)) != key.substr(6)) ++p;
            const std::string word = lower(val);
            if (p == rooms::kPlaces) warn("unknown key '" + key + "'");
            else if (word != "auto") ok = (s.rooms[static_cast<std::size_t>(p)] = rooms::roomNamed(word)).has_value();
        }
        else if (key == "card.entrances") ok = parseBool(val, s.entrances);
        else if (key == "card.animations") ok = parseBool(val, s.animations);
        else if (key.starts_with("card.")) {
            const auto part = std::find(std::begin(kCardKeys), std::end(kCardKeys), key.substr(5));
            const auto p = part - std::begin(kCardKeys);
            if (part == std::end(kCardKeys)) warn("unknown key '" + key + "'");
            else ok = parseCardItem(static_cast<card::Part>(p), val, s.card[static_cast<std::size_t>(p)]);
        }
        else if (key == "training.offered") ok = parseBool(val, s.trainingOffered);
        else if (key == "audio.muted") ok = parseBool(val, s.muted);
        else if (key == "audio.volume") ok = parseFloat(val, s.masterVolume);
        else if (key == "audio.room") ok = parseFloat(val, s.roomVolume);
        else if (key == "audio.music") ok = parseFloat(val, s.musicVolume);
        else if (key == "match.shot_clock") ok = parseBool(val, s.shotClock);
        else if (key == "match.ai_level") ok = parseInt(val, s.aiLevel);
        else if (key == "match.snooker_full_size" || key == "match.snooker_12ft") {} // From when snooker had a choice of tables
        else if (key == "match.lag") ok = parseBool(val, s.lag);
        else if (key == "match.pockets") ok = parseEnum(val, kPockets, s.pockets);
        else if (key == "match.eight_ball_rules") {
            int rules = 0;
            ok = parseEnum(val, kEightRules, rules);
            if (ok) s.americanEight = rules == 1;
        } else if (key == "match.nine_ball_rules") {
            int rules = 0;
            ok = parseEnum(val, kNineRules, rules);
            if (ok) s.chineseNine = rules == 1;
        } else if (key == "match.target_points") ok = parseInt(val, s.targetPoints);
        else if (key == "online.name") s.onlineName = net::cleanName(std::string(val));
        else if (key == "online.server") s.onlineServer = val, ok = val.empty() || net::parseServer(s.onlineServer).has_value();
        else if (key == "online.shot_clock") ok = parseBool(val, s.onlineClock);
        else warn("unknown key '" + key + "'");
        if (!ok) warn("bad value for '" + key + "', using default");
    }
    return sanitized(s);
}

bool saveSettings(const AppSettings& s, const std::filesystem::path& path) {
    return writeFileSafely(path, serializeSettings(s));
}

AppSettings loadSettings(const std::filesystem::path& path, bool* existed) {
    // Every file we write has sections; an empty or cut-off one falls back to the backup
    const auto text = readFileOrBackup(path, [](const std::string& t) { return t.find('[') != std::string::npos; });
    if (existed) *existed = text.has_value();
    return text ? parseSettings(*text) : AppSettings{};
}

std::filesystem::path settingsFile(const std::string& requested, const std::filesystem::path& userDir) {
    if (!requested.empty()) return requested;
    return userDir.empty() ? std::filesystem::path("3d-pool.ini") : userDir / "settings.ini";
}

AppSettings loadSettingsOrLegacy(const std::filesystem::path& path, const std::filesystem::path& legacy) {
    bool existed = false;
    const AppSettings s = loadSettings(path, &existed);
    return existed ? s : loadSettings(legacy);
}

} // namespace snooker::app
