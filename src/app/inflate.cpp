#include "app/inflate.hpp"

#include <algorithm>
#include <array>

namespace snooker {
namespace {

struct Bits {
    std::span<const uint8_t> in;
    std::size_t at = 0;
    uint32_t held = 0;
    int count = 0;
    bool bad = false;

    int bit() {
        if (count == 0) {
            if (at >= in.size()) {
                bad = true;
                return 0;
            }
            held = in[at++];
            count = 8;
        }
        const int b = static_cast<int>(held & 1u);
        held >>= 1;
        --count;
        return b;
    }
    int take(int n) {
        int v = 0;
        for (int i = 0; i < n; ++i) v |= bit() << i;
        return v;
    }
};

struct Codes {
    std::array<uint16_t, 16> count{};   // How many codes have each length
    std::array<uint16_t, 288> symbol{}; // In order of their codes

    bool build(std::span<const uint8_t> lengths) {
        count.fill(0);
        for (const uint8_t l : lengths) ++count[l];
        count[0] = 0;
        std::array<uint16_t, 16> next{};
        int left = 1;
        for (std::size_t l = 1; l < 16; ++l) {
            left = left * 2 - count[l];
            if (left < 0) return false;
            if (l < 15) next[l + 1] = static_cast<uint16_t>(next[l] + count[l]);
        }
        for (std::size_t s = 0; s < lengths.size(); ++s)
            if (lengths[s] != 0) symbol[next[lengths[s]]++] = static_cast<uint16_t>(s);
        return true;
    }
    int read(Bits& b) const {
        int code = 0, first = 0, index = 0;
        for (std::size_t l = 1; l < 16; ++l) {
            code |= b.bit();
            const int n = count[l];
            if (code - first < n) return symbol[static_cast<std::size_t>(index + code - first)];
            index += n;
            first = (first + n) * 2;
            code *= 2;
        }
        b.bad = true;
        return 0;
    }
};

constexpr std::array<uint16_t, 29> kLength{3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::array<uint8_t, 29> kLengthBits{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr std::array<uint16_t, 30> kBack{1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr std::array<uint8_t, 30> kBackBits{0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

bool readCodes(Bits& b, Codes& text, Codes& back) {
    constexpr std::array<uint8_t, 19> kOrder{16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    const std::size_t nText = static_cast<std::size_t>(b.take(5)) + 257, nBack = static_cast<std::size_t>(b.take(5)) + 1, nCode = static_cast<std::size_t>(b.take(4)) + 4;
    if (nText > 286 || nBack > 30) return false;
    std::array<uint8_t, 19> small{};
    for (std::size_t i = 0; i < nCode; ++i) small[kOrder[i]] = static_cast<uint8_t>(b.take(3));
    Codes how;
    if (!how.build(small)) return false;
    std::array<uint8_t, 316> lengths{};
    for (std::size_t i = 0; i < nText + nBack;) {
        const int s = how.read(b);
        if (b.bad) return false;
        if (s < 16) {
            lengths[i++] = static_cast<uint8_t>(s);
            continue;
        }
        if (s == 16 && i == 0) return false;
        const uint8_t value = s == 16 ? lengths[i - 1] : uint8_t{0};
        const std::size_t times = static_cast<std::size_t>(s == 16 ? 3 + b.take(2) : s == 17 ? 3 + b.take(3) : 11 + b.take(7));
        if (i + times > nText + nBack) return false;
        std::fill_n(lengths.begin() + static_cast<std::ptrdiff_t>(i), times, value);
        i += times;
    }
    const std::span<const uint8_t> all(lengths);
    return text.build(all.first(nText)) && back.build(all.subspan(nText, nBack));
}

} // namespace

std::optional<std::vector<uint8_t>> inflate(std::span<const uint8_t> packed, std::size_t size) {
    Bits b{packed};
    std::vector<uint8_t> out;
    out.reserve(size);
    for (bool last = false; !last;) {
        last = b.bit() == 1;
        const int kind = b.take(2);
        if (b.bad || kind == 3) return std::nullopt;
        if (kind == 0) {
            b.count = 0;
            const int n = b.take(16), check = b.take(16);
            if (b.bad || (n ^ 0xFFFF) != check || out.size() + static_cast<std::size_t>(n) > size) return std::nullopt;
            for (int i = 0; i < n; ++i) out.push_back(static_cast<uint8_t>(b.take(8)));
            if (b.bad) return std::nullopt;
            continue;
        }
        Codes text, back;
        if (kind == 1) {
            std::array<uint8_t, 288> l{};
            for (std::size_t i = 0; i < l.size(); ++i) l[i] = i < 144 ? uint8_t{8} : i < 256 ? uint8_t{9} : i < 280 ? uint8_t{7} : uint8_t{8};
            std::array<uint8_t, 30> d{};
            d.fill(5);
            text.build(l);
            back.build(d);
        } else if (!readCodes(b, text, back)) {
            return std::nullopt;
        }
        for (;;) {
            const int s = text.read(b);
            if (b.bad) return std::nullopt;
            if (s == 256) break;
            if (s < 256) {
                if (out.size() >= size) return std::nullopt;
                out.push_back(static_cast<uint8_t>(s));
                continue;
            }
            const std::size_t k = static_cast<std::size_t>(s - 257);
            if (k >= kLength.size()) return std::nullopt;
            const std::size_t n = kLength[k] + static_cast<std::size_t>(b.take(kLengthBits[k]));
            const std::size_t d = static_cast<std::size_t>(back.read(b));
            if (b.bad || d >= kBack.size()) return std::nullopt;
            const std::size_t far = kBack[d] + static_cast<std::size_t>(b.take(kBackBits[d]));
            if (b.bad || far > out.size() || out.size() + n > size) return std::nullopt;
            for (std::size_t i = 0; i < n; ++i) out.push_back(out[out.size() - far]);
        }
    }
    if (out.size() != size) return std::nullopt;
    return out;
}

} // namespace snooker
