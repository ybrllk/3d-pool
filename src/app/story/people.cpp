#include "app/story/people.hpp"

#include "app/cues/cue_canvas.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <string_view>
#include <vector>

namespace snooker::story {

namespace {

using cues::hex;
using cues::kPi;
using cues::Picture;
using cues::Rgb;
using cues::V2;

// The page the people are drawn on: x from 30 to 370, y from 20 to 520.
constexpr float kLeft = 30.0f, kTop = 20.0f, kHigh = 500.0f;

struct Layer {
    uint32_t colour;
    std::string_view path; // Below
    float alpha = 1.0f;
};
struct Person {
    uint32_t skin, shade, hair;
    std::string_view back, front; // Hair behind the head and over it
    uint32_t top;                 // The shoulders
    std::vector<Layer> clothes;
    std::vector<Layer> over{};    // Hats, beards, what is worn over the hair
};

// ------------------------------------------------------------------------------------------- shapes
// A path as in the drawings: M, L, H, V, Q, C and Z with absolute places, and three of its own:
// O x y r: a disc; R x y w h r: a round box; S w x y x y ... ; : a line w wide with round ends.
class Outline {
public:
    explicit Outline(std::string_view path) : s_(path) { read(); }
    const std::vector<std::vector<V2>>& loops() const { return loops_; }

private:
    std::string_view s_;
    std::vector<std::vector<V2>> loops_;
    V2 at_{};

    void skip() {
        while (!s_.empty() && (s_.front() == ' ' || s_.front() == ',')) s_.remove_prefix(1);
    }
    bool number() {
        skip();
        return !s_.empty() && (s_.front() == '-' || s_.front() == '.' || (s_.front() >= '0' && s_.front() <= '9'));
    }
    float next() { // Not from_chars for a float: not every compiler has it
        skip();
        const bool minus = !s_.empty() && s_.front() == '-';
        if (minus) s_.remove_prefix(1);
        float v = 0.0f, part = 0.0f;
        while (!s_.empty() && ((s_.front() >= '0' && s_.front() <= '9') || s_.front() == '.')) {
            if (s_.front() == '.') part = 0.1f;
            else if (part > 0.0f) v += part * static_cast<float>(s_.front() - '0'), part *= 0.1f;
            else v = v * 10.0f + static_cast<float>(s_.front() - '0');
            s_.remove_prefix(1);
        }
        return minus ? -v : v;
    }
    V2 point() {
        const float x = next();
        return {x, next()};
    }
    void to(V2 p) { loops_.back().push_back(at_ = p); }
    void disc(V2 c, float r) {
        auto& loop = loops_.emplace_back();
        for (int i = 0; i < 28; ++i) {
            const float a = 2.0f * kPi * static_cast<float>(i) / 28.0f;
            loop.push_back({c.x + r * std::cos(a), c.y + r * std::sin(a)});
        }
    }
    void box(float x, float y, float w, float h, float r) {
        auto& loop = loops_.emplace_back();
        const V2 corners[4] = {{x + w - r, y + h - r}, {x + r, y + h - r}, {x + r, y + r}, {x + w - r, y + r}};
        for (int k = 0; k < 4; ++k)
            for (int i = 0; i <= 6; ++i) {
                const float a = 0.5f * kPi * (static_cast<float>(k) + static_cast<float>(i) / 6.0f);
                loop.push_back({corners[k].x + r * std::cos(a), corners[k].y + r * std::sin(a)});
            }
    }
    void line(V2 a, V2 b, float half) {
        const float dx = b.x - a.x, dy = b.y - a.y, d = std::max(1e-4f, std::hypot(dx, dy)), nx = -dy / d * half, ny = dx / d * half;
        loops_.push_back({{a.x + nx, a.y + ny}, {a.x - nx, a.y - ny}, {b.x - nx, b.y - ny}, {b.x + nx, b.y + ny}});
    }
    void read() {
        char what = 'M';
        while (skip(), !s_.empty()) {
            if (!number()) what = s_.front(), s_.remove_prefix(1);
            switch (what) {
                case 'M': loops_.emplace_back(), to(point()), what = 'L'; break;
                case 'L': to(point()); break;
                case 'H': to({next(), at_.y}); break;
                case 'V': to({at_.x, next()}); break;
                case 'Q': {
                    const V2 a = at_, b = point(), c = point();
                    for (int i = 1; i <= 14; ++i) {
                        const float t = static_cast<float>(i) / 14.0f, u = 1.0f - t;
                        to({u * u * a.x + 2 * u * t * b.x + t * t * c.x, u * u * a.y + 2 * u * t * b.y + t * t * c.y});
                    }
                    break;
                }
                case 'O': {
                    const V2 c = point();
                    disc(c, next());
                    break;
                }
                case 'R': {
                    const V2 p = point(), size = point();
                    box(p.x, p.y, size.x, size.y, next());
                    break;
                }
                case 'S': {
                    const float half = 0.5f * next();
                    V2 a = point();
                    disc(a, half);
                    while (number()) {
                        const V2 b = point();
                        line(a, b, half), disc(b, half);
                        a = b;
                    }
                    break;
                }
                default: break; // Z: every loop is closed anyway
            }
        }
    }
};

// Fills outlines a row of pixels at a time, in eight thin lines each.
class Sheet {
public:
    Sheet(int part, int parts, int h) : pic{part * parts, h, std::vector<uint8_t>(static_cast<std::size_t>(part * parts) * static_cast<std::size_t>(h) * 4)}, unit_(static_cast<float>(h) / kHigh), part_(part), to_(static_cast<float>(part)), cover_(static_cast<std::size_t>(part * parts) + 2) {}

    Picture pic;

    void turnTo(int part) { from_ = static_cast<float>(part * part_), to_ = from_ + static_cast<float>(part_); }

    void fill(std::string_view path, Rgb colour, float alpha = 1.0f, std::string_view inside = {}) {
        const Outline shape(path);
        std::vector<Edge> clip;
        if (!inside.empty()) clip = edges(Outline(inside));
        const std::vector<Edge> all = edges(shape);
        if (all.empty()) return;
        float lo = 1e9f, hi = -1e9f;
        for (const Edge& e : all) lo = std::min(lo, std::min(e.a.y, e.b.y)), hi = std::max(hi, std::max(e.a.y, e.b.y));
        const int y0 = std::max(0, static_cast<int>(lo)), y1 = std::min(pic.h - 1, static_cast<int>(hi));
        for (int y = y0; y <= y1; ++y) {
            std::fill(cover_.begin(), cover_.end(), 0.0f);
            for (int k = 0; k < kLines; ++k) {
                const float at = static_cast<float>(y) + (static_cast<float>(k) + 0.5f) / kLines;
                spans(all, at, one_);
                if (!clip.empty()) spans(clip, at, two_), cut();
                for (const V2& s : one_) add(s.x, s.y);
            }
            for (int x = 0; x < pic.w; ++x)
                if (const float c = cover_[static_cast<std::size_t>(x)]; c > 0.0f) put(x, y, alpha * std::min(1.0f, c / kLines), colour);
        }
    }

private:
    static constexpr int kLines = 6;
    struct Edge {
        V2 a, b;
        int way;
    };
    float unit_;
    int part_;
    float from_ = 0.0f, to_; // The columns painted on
    std::vector<float> cover_;
    std::vector<V2> one_, two_, both_; // From, to
    std::vector<std::pair<float, int>> cross_;

    std::vector<Edge> edges(const Outline& o) const {
        std::vector<Edge> out;
        for (const auto& loop : o.loops()) {
            float area = 0.0f; // Every loop the same way round, so that two over each other are one shape
            for (std::size_t i = 0, j = loop.size() - 1; i < loop.size(); j = i++) area += loop[j].x * loop[i].y - loop[i].x * loop[j].y;
            for (std::size_t i = 0, j = loop.size() - 1; i < loop.size(); j = i++) {
                const V2 a{from_ + (loop[j].x - kLeft) * unit_, (loop[j].y - kTop) * unit_}, b{from_ + (loop[i].x - kLeft) * unit_, (loop[i].y - kTop) * unit_};
                if (a.y != b.y) out.push_back({a, b, (a.y < b.y) == (area > 0.0f) ? 1 : -1});
            }
        }
        return out;
    }
    void spans(const std::vector<Edge>& all, float y, std::vector<V2>& out) {
        out.clear(), cross_.clear();
        for (const Edge& e : all)
            if ((e.a.y <= y) != (e.b.y <= y)) cross_.emplace_back(e.a.x + (y - e.a.y) * (e.b.x - e.a.x) / (e.b.y - e.a.y), e.way);
        std::sort(cross_.begin(), cross_.end());
        int in = 0;
        float from = 0.0f;
        for (const auto& [x, way] : cross_) {
            if (in == 0) from = x;
            in += way;
            if (in == 0) out.push_back({from, x});
        }
    }
    void cut() { // What is in both
        both_.clear();
        for (const V2& a : one_)
            for (const V2& b : two_)
                if (std::max(a.x, b.x) < std::min(a.y, b.y)) both_.push_back({std::max(a.x, b.x), std::min(a.y, b.y)});
        std::swap(one_, both_);
    }
    void add(float from, float to) {
        from = std::clamp(from, from_, to_), to = std::clamp(to, from_, to_);
        if (to <= from) return;
        const int a = static_cast<int>(from), b = static_cast<int>(to);
        if (a == b) {
            cover_[static_cast<std::size_t>(a)] += to - from;
            return;
        }
        cover_[static_cast<std::size_t>(a)] += static_cast<float>(a + 1) - from;
        for (int x = a + 1; x < b; ++x) cover_[static_cast<std::size_t>(x)] += 1.0f;
        cover_[static_cast<std::size_t>(b)] += to - static_cast<float>(b);
    }
    void put(int x, int y, float a, Rgb c) { // Over what is there; what is clear takes the colour whole
        uint8_t* o = &pic.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(pic.w) + static_cast<std::size_t>(x)) * 4];
        const float under = static_cast<float>(o[3]) / 255.0f, all = a + under * (1.0f - a), part = all > 0.0f ? a / all : 0.0f;
        const auto mix = [part](uint8_t from, uint8_t to) { return static_cast<uint8_t>(std::lround(static_cast<float>(from) + (static_cast<float>(to) - static_cast<float>(from)) * part)); };
        o[0] = mix(o[0], c.r), o[1] = mix(o[1], c.g), o[2] = mix(o[2], c.b);
        o[3] = static_cast<uint8_t>(std::lround(255.0f * all));
    }
};

// ------------------------------------------------------------------------------------------- the people
constexpr std::string_view kHead = "M130 176Q130 92 202 92Q274 92 274 176Q274 288 202 290Q130 288 130 176Z";
constexpr std::string_view kShoulders = "M30 520Q36 350 150 312L254 312Q366 350 372 520Z";
// Wider ones
constexpr std::string_view kCollar = "M150 306L202 366L254 306L276 324L202 430L128 324Z";
constexpr std::string_view kCrew = "M148 312Q202 356 256 312L268 326Q202 384 136 326Z";

const Person& personOf(Who who) {
    static const std::array<Person, kCast> kAll{{
        {}, // Nobody
        // Wen: a green apron with a tip shaper and a red pencil
        {0xe8b894, 0xcf9672, 0x17171b, "M120 150Q110 60 205 62Q296 66 286 170L292 262Q262 286 250 250L150 250Q136 288 108 262Z", "M128 172Q120 84 205 84Q286 88 276 176Q262 132 214 126Q176 158 128 172Z", 0xf3efe2,
         {{0x0f7a48, "M130 330L272 330L300 520L100 520Z"}, {0x0f7a48, "S16 134 330 146 308 S16 270 330 258 308"}, {0x0b5c37, "R150 412 104 70 8"}, {0xd9b27a, "R176 380 20 40 4"}, {0xc81e2a, "R206 388 14 32 4"}}},
        // Odile: a baker's jacket with a blue scarf
        {0xf0c4a4, 0xd79f7d, 0x8a3b1e, "O216 62 41 M118 190Q104 70 204 74Q300 76 284 196Z", "M126 178Q122 92 200 92Q284 92 278 182Q268 138 236 124Q168 122 126 178Z", 0xfbfaf6,
         {{0xd9d5c8, "S5 200 330 200 520"}, {0xc9c4b4, "O180 384 6 O222 384 6 O180 434 6 O222 434 6"}, {0x1f4fd0, "M150 306L200 352L250 306L262 322L204 380L140 322Z"}}},
        // Dell: a red cap and a hood
        {0xd9a27c, 0xb98058, 0x2a1a12, "M118 178Q112 100 200 98Q290 98 284 180L286 226L268 226L262 180L138 180L132 226L116 226Z", "", 0x2b2e3a,
         {{0x20222c, "M132 300Q200 372 268 300L290 332Q200 420 110 332Z"}, {0xe4e6ee, "S6 176 384 176 470 S6 224 384 224 452"}},
         {{0xc81e2a, "M118 150Q116 72 200 70Q286 72 284 150Z"}, {0x8f1520, "M112 146H256Q316 150 326 172Q260 160 112 164Z"}}},
        // Tomas: a grey beard, a purple waistcoat and a black tie
        {0xe6b795, 0xc99370, 0x8b8f9a, "M122 176Q112 78 202 78Q292 78 282 178Z", "M126 170Q120 88 206 88Q284 90 278 170Q268 128 226 120Q160 118 126 170Z M130 204Q134 292 200 296Q268 292 272 204Q262 238 236 236Q200 224 166 236Q138 238 130 204Z", 0xf4f4f7,
         {{0x3d1670, "M112 336L168 306L200 430L234 306L290 336L310 520L92 520Z"}, {0x17171b, "M182 318H220L210 340H192Z M192 340H210L218 414L201 432L184 414Z"}}},
        // Kofi: an orange tour shirt with a name plate
        {0x7a4a2c, 0x5f3720, 0x120d0b, "M116 168Q104 58 202 56Q300 58 286 170Z", "M126 160Q122 84 202 84Q284 84 278 160Q258 128 202 126Q148 128 126 160Z M166 262Q200 296 236 262L230 288Q200 306 172 288Z", 0xee7d18,
         {{0xfbf7ee, "M160 306L200 380L242 306L270 320L214 420L186 420L132 320Z"}, {0xb9560a, "S5 200 422 200 520"}, {0xfbf7ee, "R250 404 58 26 6"}}},
        // Juno: long hair, and headphones round the neck
        {0xc98d66, 0xa86d48, 0x17233f, "M112 176Q104 62 204 62Q304 64 290 184L300 330L246 330L250 200L152 200L156 330L102 330Z", "M124 196Q116 82 206 82Q290 86 280 184Q262 150 176 122Q172 176 124 196Z", 0x1f4fd0,
         {{0xfbf7ee, "M150 300Q200 352 252 300L262 318Q200 380 138 318Z"}, {0x17171b, "S10 112 266 116 296 128 320 150 340 S10 292 266 288 296 276 320 252 340"}, {0xf8a51b, "R138 322 28 46 12 R238 322 28 46 12"}}},
        // Teacup Benny: ginger curls, a mustard cardigan, and the cup
        {0xf2cbae, 0xd9a585, 0xc8692a, "O134 132 26 O160 100 30 O202 86 34 O244 100 30 O270 132 26 O124 164 18 O280 164 18", "O150 128 22 O184 112 24 O220 112 24 O254 128 22 M132 128Q140 80 202 80Q264 80 272 128Z", 0xd59a1f,
         {{0xfbf7ee, "M152 308L202 520L252 308Z"}, {0xa8740f, "S5 160 330 202 520 S5 244 330 202 520"}, {0xf4f4f7, "M222 430H296L286 476Q259 494 232 476Z S9 294 440 312 448 306 466 290 468"}, {0x1f4fd0, "R224 436 70 7 3"}, {0xffffff, "S6 246 416 240 402 250 390 S6 270 416 264 402 274 390", 0.75f}}},
        // Loud Marlow: a high flat top, a yellow shirt with large leaves
        {0x8d5a3a, 0x70432a, 0x16100e, "M120 176L112 62Q202 44 292 62L284 176Z", "M124 158L118 74Q202 58 286 74L280 158Q262 126 202 126Q142 126 124 158Z", 0xf3b81c,
         {{0x0f7a48, "M84 420Q130 380 142 440Q110 470 84 420Z M262 452Q300 398 330 448Q300 498 262 452Z M96 500Q150 470 170 520H100Z"}, {0xc81e2a, "O286 392 15 O120 478 12 O246 500 14"}, {0xfbd35a, "M150 306L202 376L254 306L290 334L230 404L202 380L174 404L114 334Z"}},
         {{0x16100e, "M168 250Q202 238 236 250Q230 262 202 256Q174 262 168 250Z"}}},
        // Auntie Fen: a grey bun with a red stick, a quilted teal waistcoat
        {0xefc6a2, 0xd5a27c, 0x9a9da8, "O202 60 34 M118 184Q108 74 202 72Q296 74 286 184Z", "M126 184Q118 88 206 88L206 116Q160 122 126 184Z M278 184Q286 88 198 88L198 116Q244 122 278 184Z", 0xd7dce6,
         {{0x0d7f83, "M118 334L160 306L202 392L244 306L286 334L306 520H98Z"}, {0x0a6467, "S4 122 380 170 430 122 480 S4 282 380 234 430 282 480 S4 202 396 202 520"}, {0xf1d483, "S8 186 420 218 420 S8 186 462 218 462"}},
         {{0xc81e2a, "S8 150 46 256 72"}, {0xf1d483, "O148 45 8"}}},
        // Quick Dominic: hair combed back, blue shirt, a stop watch
        {0xe2ad86, 0xc48a64, 0x1d1a1c, "M120 174Q104 76 190 66Q304 58 286 178Z", "M126 166Q122 80 216 80Q288 84 278 166Q268 118 246 112Q170 106 126 166Z", 0x2f6fe0,
         {{0x1b4bb0, "M150 306L202 372L254 306L282 328L222 410L202 384L182 410L122 328Z"}, {0x17171b, "S5 150 318 176 400 202 432 S5 254 318 228 400 202 432"}, {0xc9ccd4, "O202 456 30 R194 418 16 12 3"}, {0xffffff, "O202 456 22"}, {0xc81e2a, "S5 202 456 202 440 S5 202 456 214 462"}}},
        // The Landlord: bald on top, a moustache, a dark red coat
        {0xe9c0a0, 0xcc9a78, 0x3c3f4a, "", "M122 200Q112 120 128 118Q136 150 134 200Z M282 200Q292 120 276 118Q268 150 270 200Z M160 232Q202 212 244 232Q228 250 202 242Q176 250 160 232Z", 0x6d1420,
         {{0xf4f4f7, "M150 306L200 372L252 306L276 322L200 440L126 322Z"}, {0xd6b062, "M190 366H212L220 456L201 476L182 456Z"}, {0x570f19, "M126 322L200 440L170 520H96Z M276 322L200 440L232 520H306Z"}}},
        // Ruby Vance: long red waves, a ruby jacket
        {0xb57a55, 0x945c3b, 0xa11d2b, "M112 180Q98 58 204 58Q310 60 292 184Q318 236 298 280Q324 326 286 352L240 330L250 200L152 200L164 330L118 352Q80 326 106 280Q86 236 112 180Z", "M126 190Q116 84 208 82Q290 86 280 190Q276 138 232 118Q180 124 126 190Z", 0xc81e2a,
         {{0xffffff, "M156 308Q202 350 248 308L250 520H154Z"}, {0x8f1520, "M150 306L122 322L112 380L152 372L160 520H176L166 330Z M254 306L282 322L292 380L252 372L244 520H228L238 330Z"}, {0xf1d483, "O286 420 13"}, {0xffffff, "O286 420 6"}}},
        // Coin-Flip Carlo: a hat, a brown jacket, the coin in its pocket
        {0xecbf98, 0xcf9a72, 0x4a2c1a, "M122 190Q114 110 202 108Q290 110 282 190Z", "M128 196Q126 150 140 146L146 180Q140 196 128 196Z M276 196Q278 150 264 146L258 180Q264 196 276 196Z", 0x7c4a22,
         {{0xf3e3c3, "M154 306L202 400L250 306Z"}, {0x5f3718, "M150 306L120 324L150 372L136 392L196 520H208L268 392L254 372L284 324L254 306L202 420Z"}, {0x5f3718, "R244 436 62 9 3"}, {0xf1c040, "O276 428 17"}, {0x5f3718, "R246 436 60 30 3"}},
         {{0x4d6a5a, "M136 142Q132 58 176 62Q202 76 230 62Q272 58 268 142Z"}, {0x3a5346, "M84 146Q202 112 320 146Q300 170 202 160Q104 170 84 146Z"}, {0xf3b81c, "M136 128Q202 114 268 128V144Q202 130 136 144Z"}}},
        // Mei Harrow: a straight fringe with a silver streak, a waistcoat and a bow tie
        {0xf0caa8, 0xd6a583, 0x25202b, "M114 170Q108 60 202 60Q296 60 290 170L298 246L250 252L250 190L154 190L154 252L106 246Z", "M124 168Q118 82 202 82Q286 82 280 168Q202 152 124 168Z", 0xf7f7fb,
         {{0x7a1420, "M118 334L166 306L202 420L238 306L286 334L304 520H100Z"}, {0x17171b, "M202 338L170 320V360Z M202 338L234 320V360Z O202 340 9"}, {0xf1d483, "O202 446 6 O202 480 6"}},
         {{0xd8dbe4, "M226 84Q248 90 262 108L266 164L248 160Q246 112 226 84Z"}, {0xd8dbe4, "M282 170L292 246L276 248L270 172Z"}}},
        // Hammer Ostrow: bald, a large ginger beard, dungarees with the hammer
        {0xf0c09c, 0xd29b75, 0xb4501e, "", "M130 200Q126 318 202 334Q278 318 274 200Q264 238 238 232Q202 220 166 232Q140 238 130 200Z", 0xe9e2d2,
         {{0x2c4a7c, "M130 392H274L292 520H112Z S20 142 396 110 330 S20 262 396 294 330"}, {0xf1c040, "O142 398 8 O262 398 8"}, {0x233c66, "R158 436 88 60 6"}, {0xb98a52, "R212 384 13 76 4"}, {0x5b606c, "R190 368 56 24 5"}, {0x233c66, "R160 438 84 34 4"}}},
        // Captain Sable: a captain's cap and brass buttons
        {0x9c6b4a, 0x7d5236, 0xd7d9df, "M122 200Q116 120 202 118Q288 120 282 200Z", "M128 204Q126 158 138 152L144 190Q140 204 128 204Z M276 204Q278 158 266 152L260 190Q264 204 276 204Z M146 246Q150 292 202 294Q254 292 258 246Q240 270 202 268Q164 270 146 246Z", 0x16233f,
         {{0xffffff, "M160 306L202 372L244 306Z"}, {0x0e172b, "M150 306L118 324L188 430L202 392Z M254 306L286 324L216 430L202 392Z"}, {0x0e172b, "S4 202 420 202 520"}, {0xe8bd4b, "O168 440 8 O236 440 8 O168 486 8 O236 486 8"}, {0xe8bd4b, "R62 412 44 7 3 R64 426 42 7 3 R298 412 44 7 3 R298 426 42 7 3"}},
         {{0xf7f7fb, "M112 116Q108 60 202 58Q296 60 292 116L276 146H128Z"}, {0x16233f, "M128 126Q202 112 276 126V150Q202 136 128 150Z"}, {0x0b0f1c, "M124 148Q202 132 280 148Q250 174 202 170Q154 174 124 148Z"}, {0xe8bd4b, "O202 104 14"}}},
        // Professor Quill: white tufts, tweed, a green bow tie and a pen
        {0xf3d2b8, 0xdaaf91, 0xf1f1f4, "O120 170 26 O114 200 22 O284 170 26 O290 200 22 O128 140 18 O276 140 18", "", 0x7a6a4c,
         {{0xf7f4ea, "M156 306L202 384L248 306Z"}, {0x5f523a, "M150 306L118 326L144 372L132 392L198 520H206L272 392L260 372L286 326L254 306L202 412Z"}, {0x0f7a48, "M202 336L164 318V356Z M202 336L240 318V356Z O202 336 10"}, {0x5f523a, "R256 440 56 8 3"}, {0xffffff, "M278 440Q268 392 304 366Q312 402 288 440Z"}, {0xb9bcc6, "S3 282 440 298 382"}}},
        // Jet Moreno: spikes, a black leather jacket
        {0xc58a5e, 0xa46c45, 0x0f1016, "M118 178L100 122L128 126L122 78L156 98L172 44L202 84L238 40L248 94L290 74L278 122L308 124L286 178Z", "M126 168L122 118L150 128L160 92L188 120L212 86L228 120L258 96L260 130L284 122L278 168Q262 140 202 138Q146 140 126 168Z M128 146Q132 82 202 82Q272 82 276 146Q262 128 202 126Q142 128 128 146Z", 0x1a1b22,
         {{0xe4e6ee, "M160 308Q202 344 244 308L236 520H172Z"}, {0x2c2e3a, "M150 306L108 330L128 398L176 372L160 330Z M254 306L296 330L276 398L228 372L244 330Z"}, {0xc9ccd4, "S5 172 380 176 520 S5 232 380 228 520"}, {0xc9ccd4, "S5 92 440 128 452 S5 312 440 276 452"}}},
        // Lin Ashdown: hair tied to one side, a light blue shirt
        {0xe3b087, 0xc58c62, 0x2a3d63, "M120 178Q108 66 204 64Q296 66 284 180Z M266 118Q334 120 322 220Q330 300 290 344Q276 300 290 240Q292 170 266 160Z", "M126 184Q116 82 208 84Q288 88 278 184Q264 134 240 122Q200 134 170 122Q140 136 126 184Z", 0x8fd0f5,
         {{0xffffff, "M150 306L202 366L254 306L278 326L224 394L202 372L180 394L126 326Z"}, {0x5aa9d8, "S5 202 380 202 440"}, {0x2a3d63, "R66 436 40 9 4 R66 454 40 9 4"}, {0xee7d18, "O272 432 17"}, {0xffffff, "O272 432 8"}},
         {{0xee7d18, "O276 134 13"}}},
        // Wildcard Ines: a great cloud of curls, a green jacket with a star
        {0xa96f49, 0x885535, 0x5b2414, "O202 110 78 O140 108 46 O264 108 46 O118 152 42 O286 152 42 O112 200 34 O292 200 34 O130 240 26 O274 240 26", "O150 122 26 O184 108 28 O222 108 28 O256 122 26", 0x1c8a5a,
         {{0xf8d64a, "M154 308Q202 352 250 308L244 520H160Z"}, {0x146a44, "M150 306L122 322L134 420L160 520H176L166 340Z M254 306L282 322L270 420L244 520H228L238 340Z"}, {0xffffff, "M296 396L303 414L322 415L307 427L312 446L296 435L280 446L285 427L270 415L289 414Z"}}},
        // Thunder Brandt: a blond crest, a black shirt with the lightning
        {0xf1c6a6, 0xd6a07c, 0xe9c25a, "M130 180Q122 116 146 104L258 104Q282 116 274 180Z", "M148 128Q136 40 208 40Q284 44 262 128Q234 104 202 108Q170 104 148 128Z", 0x17171b,
         {{0x2c2e36, "M150 308Q202 350 254 308L266 322Q202 376 138 322Z"}, {0xf8c81b, "M214 384L158 456H196L180 516L250 434H210L232 384Z"}},
         {{0xe9c25a, "M154 240Q202 220 250 240L262 268Q246 264 240 250Q202 242 164 250Q158 264 142 268Z"}}},
        // Silk Okoro: a shaved head, an ivory shirt and a lilac scarf
        {0x5d3823, 0x462817, 0x1a100b, "", "", 0xf6efdc,
         {{0xe3d9bf, "S4 202 420 202 520 S4 120 400 104 520 S4 284 400 300 520"}, {0xb48be0, "M142 296Q202 352 262 296L276 326Q202 398 128 326Z"}, {0x9468c8, "M176 366L228 360L250 486L206 500Z"}, {0xb48be0, "M160 372L204 362L200 508L150 500Z"}}},
        // The Locksmith: a flat cap, a long grey coat, a ring of keys
        {0xd8ad90, 0xb98a6c, 0x55504c, "M124 200Q118 130 202 128Q286 130 280 200Z", "M150 250Q202 268 254 250Q246 292 202 294Q158 292 150 250Z", 0x4b5160,
         {{0x2c303b, "M162 306L202 366L242 306Z"}, {0x3a3f4c, "M150 300L104 330L150 420L202 380L254 420L300 330L254 300L202 366Z"}, {0xe8bd4b, "O202 446 26"}, {0x4b5160, "O202 446 18"}, {0xe8bd4b, "R186 468 9 44 3 R180 498 12 8 2 R200 470 9 46 3 R204 502 12 8 2 R216 464 9 36 3 R220 490 12 7 2"}},
         {{0x2f333e, "M108 146Q104 84 196 80Q296 78 298 140Q290 156 262 150Q180 140 128 158Z"}, {0x20232c, "M112 150Q190 132 270 148Q240 172 176 168Q130 168 112 150Z"}}},
        // Hal Pottinger: a side parting, a knitted waistcoat and a tie
        {0xf4cfb4, 0xdcab8c, 0xc9a35e, "M120 178Q110 72 202 72Q294 72 284 178Z", "M126 176Q118 84 206 84Q288 86 278 176Q272 130 252 118Q196 134 160 104Q140 130 126 176Z", 0xeef2fb,
         {{0x2f8f86, "M116 336L162 308L202 418L242 308L288 336L306 520H98Z"}, {0xf3e3c3, "M98 470L120 448L142 470L164 448L186 470L208 448L230 470L252 448L274 470L296 448L304 456V470L296 462L274 484L252 462L230 484L208 462L186 484L164 462L142 484L120 462L98 484Z"}, {0xc81e2a, "M190 316H214L208 334H196Z M196 334H208L214 386L202 402L190 386Z"}}},
        // Dora Finch: a spotted headscarf, a small bird on her coat
        {0xd9a077, 0xb97e56, 0x3a2119, "M122 190Q114 90 202 88Q290 90 282 190L290 232L262 226L258 180L146 180L142 226L114 232Z", "", 0xf0a7a0,
         {{0xfbf7ee, "M150 306L202 352L254 306L272 330Q240 372 202 354Q164 372 132 330Z"}, {0xd98078, "S4 202 366 202 520"}, {0x1f4fd0, "M252 418Q268 396 290 406L306 400L296 416Q292 440 264 438L246 446Z"}, {0xf8a51b, "M303 401L316 404L302 409Z"}},
         {{0xc81e2a, "M116 176Q104 62 202 60Q300 62 288 176Q202 104 116 176Z M276 164L322 196L300 214L276 190Z M282 160L330 164L322 186L284 176Z"}, {0xffffff, "O150 108 6 O182 84 6 O222 84 6 O254 108 6 O202 106 6 O130 142 5 O274 142 5"}}},
        // Bram Teller: a woollen hat, short beard, a work waistcoat
        {0xe9b48c, 0xcb9068, 0x5a3420, "M124 190Q118 130 202 128Q286 130 280 190Z", "M132 214Q138 288 202 292Q266 288 272 214Q262 244 236 240Q202 230 168 240Q142 244 132 214Z", 0x3b4252,
         {{0xf27d16, "M122 332L164 306L196 392V520H98Z M282 332L240 306L208 392V520H306Z"}, {0xf4f1c0, "M110 420H196V442H106Z M208 420H294L298 442H208Z"}, {0xf4f1c0, "S14 142 330 152 420 S14 262 330 252 420"}},
         {{0x1f4fd0, "M122 146Q116 58 202 56Q288 58 282 146Z"}, {0x173c9e, "R114 126 176 38 14"}, {0xffffff, "O202 48 17"}}},
        // Rosa Quint: a braid over the shoulder, a rose
        {0xc4875c, 0xa26842, 0x1c1414, "M116 182Q106 62 202 62Q298 62 288 182Z M118 180Q96 220 118 252Q96 282 120 308Q100 336 122 362Q110 388 134 410Q156 388 144 362Q164 336 142 308Q164 282 142 252Q160 220 142 180Z", "M126 188Q116 84 202 84Q288 84 278 188Q268 132 202 112Q136 132 126 188Z", 0x6a2048,
         {{0xfbf7ee, "M148 306Q202 372 256 306L276 326Q246 388 202 374Q158 388 128 326Z"}, {0xf1d483, "O202 402 6 O202 438 6 O202 474 6"}},
         {{0xe0263a, "O272 118 24"}, {0xf76a72, "O266 112 11 O280 124 9"}, {0x1c8a5a, "M246 126Q236 146 254 148Q262 138 258 128Z"}}},
        // The reporter: a bob with a pencil behind the ear, a light coat, the notebook
        {0xeebd96, 0xd2966e, 0x6b4a34, "M112 176Q104 66 202 64Q300 66 292 176L296 236Q274 252 254 236L250 190L154 190L150 236Q130 252 108 236Z", "M126 190Q118 84 196 86L190 112Q146 128 126 190Z M278 190Q288 86 192 86L190 112Q254 124 278 190Z", 0xd9c29a,
         {{0x4a5a78, "M158 306Q202 350 246 306L232 380L202 410L172 380Z"}, {0xc2a877, "M150 304L104 330L160 420L202 392L244 420L300 330L254 304L202 384Z"}, {0xc2a877, "S5 202 400 202 520"}, {0x17171b, "R226 430 72 90 8"}, {0xffffff, "R236 442 52 8 3 R236 458 52 8 3 R236 474 36 8 3"}},
         {{0xf3b81c, "S8 262 164 312 128"}, {0x17171b, "O314 126 4"}}},
        // The coach: a grey crew cut, a tracksuit and a whistle
        {0xdba983, 0xbb8560, 0x767a85, "M124 172Q118 84 202 84Q286 84 280 172Z", "M130 156Q128 84 202 84Q276 84 274 156Q246 132 202 132Q158 132 130 156Z", 0xb81c28,
         {{0xffffff, "S9 74 420 96 366 134 330 S9 330 420 308 366 270 330"}, {0x8f1520, "M150 300Q202 330 254 300L262 346Q202 372 142 346Z"}, {0xffffff, "S5 202 362 202 520"}, {0x17171b, "S4 152 342 190 430 S4 252 342 214 430"}, {0xe8bd4b, "O206 446 17 R204 430 34 14 4"}, {0xb81c28, "O206 446 7"}}},
        // The sponsor: dark glasses pushed up, a white suit, a phone
        {0xf0c39c, 0xd49c74, 0x3b2416, "M120 178Q106 72 206 68Q300 72 284 178Z", "M126 172Q118 82 204 82Q288 84 278 172Q264 122 222 116Q162 116 126 172Z", 0xf6f6fa,
         {{0xf35c9a, "M158 306L202 392L246 306Z"}, {0xdcdde6, "M150 304L112 326L146 380L132 398L198 520H206L272 398L258 380L292 326L254 304L202 420Z"}, {0x17171b, "R248 420 46 78 8"}, {0x7fd0f5, "R254 428 34 56 3"}},
         {{0x17171b, "R136 96 58 32 14 R210 96 58 32 14 S6 190 106 214 106"}, {0x4a5a78, "S5 150 118 166 104 S5 224 118 240 104"}}},
        // Juno's father: greying at the sides, a green jumper
        {0xc08259, 0x9f6540, 0x20202a, "M120 178Q110 74 202 72Q294 74 284 178Z", "M128 166Q124 86 204 86Q282 88 276 166Q266 122 202 118Q140 122 128 166Z M160 266Q202 284 244 266Q236 292 202 294Q168 292 160 266Z", 0x2f6b4f,
         {{0x24563f, "M144 300Q202 346 260 300L268 330Q202 374 136 330Z"}, {0x24563f, "S6 130 420 130 520 S6 166 420 166 520 S6 202 420 202 520 S6 238 420 238 520 S6 274 420 274 520"}},
         {{0xa9acb6, "M124 184Q120 144 134 132L142 172Q138 188 124 184Z M280 184Q284 144 270 132L262 172Q266 188 280 184Z"}}},
    }};
    return kAll[static_cast<std::size_t>(who)];
}

} // namespace

Rgb skinOf(Who who) { return hex(personOf(who).skin); }
Rgb shadeOf(Who who) { return hex(personOf(who).shade); }

int personHeight(float shown) { return std::clamp((static_cast<int>(std::ceil(shown)) + 47) / 48 * 48, 192, 960); }

Picture paintPerson(Who who, int height) {
    const Person& p = personOf(who);
    Sheet s(static_cast<int>(std::lround(static_cast<float>(height) * kPersonWide)), kPersonParts, height);
    const Rgb hair = hex(p.hair), skin = hex(p.skin), shade = hex(p.shade);
    if (!p.back.empty()) s.fill(p.back, hair);
    s.turnTo(1);
    s.fill(kShoulders, hex(p.top));
    s.fill("M166 250H238V312Q202 348 166 312Z", shade);
    for (const Layer& l : p.clothes) s.fill(l.path, hex(l.colour), l.alpha, kShoulders);
    s.fill("M262 312Q366 350 372 520H298Z", {0, 0, 0}, 0.12f, kShoulders);
    s.turnTo(2);
    s.fill("O130 196 15", skin);
    s.fill("O274 196 15", shade);
    s.fill(kHead, skin);
    s.fill("M224 80L300 80V300H196Q232 260 222 214L206 208Z", shade, 1.0f, kHead);
    if (!p.front.empty()) s.fill(p.front, hair);
    for (const Layer& l : p.over) s.fill(l.path, hex(l.colour), l.alpha);
    return std::move(s.pic);
}

} // namespace snooker::story
